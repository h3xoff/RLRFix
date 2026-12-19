#include "interpolation.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "signatures.h"
#include "win.h"

namespace rlrfix {

namespace {

// ---- engine layout (verified in builds 10927033, 26941194 and 27387622; see docs/TECHNICAL.md) ----
constexpr uint32_t kPickableCrc = 0x2371CC09;
constexpr int kFwMode = 0xA8, kFwInterpFlag = 0xB4, kFwTicksThisFrame = 0xC0, kFwAlpha = 0xD8;
// The manager's layout changed in build 27387622 (the ACTIVE list {u32 count; u32* refs} moved from +0xBF0 to
// +0xC10), so its field offsets are read at startup from the engine's own code instead of being fixed here:
// - interp.active_walker: the ACTIVE-list walker; disp32 of its count/data loads at +11/+27;
// - interp.world_gate: the activity push; it loads the manager global (RIP disp32 at +39, insn end +43) and tests
//   the world-active flag (disp32 at +45).
constexpr int kWalkerCountDisp = 11, kWalkerDataDisp = 27;
constexpr int kGateMgrDisp = 39, kGateMgrEnd = 43, kGateFlagDisp = 45;
constexpr int kObjAlive = 0x14, kObjBridge = 0x190, kObjCompCount = 0x270, kObjComps = 0x278, kObjPos = 0x5C;
constexpr int kBridgeNodes = 0x20, kBridgeNodeCount = 0x28;
constexpr int kCompProxy = 0x20;
constexpr int kProxyPrevPos = 0x3D0, kProxyCurPos = 0x410, kProxyOut = 0x420, kProxyOutPos = 0x450,
              kProxyDeferred = 0x398;
// byte: 1 once the proxy has a valid output. With 0 (a freshly reset proxy) the engine's node interpolation
// first rewrites prev from cur, which the save/restore of `out` below would not undo, so such objects are skipped.
constexpr int kProxyOutValid = 0x460;
constexpr size_t kProxyOutSize = 0x40;
constexpr int kVtIsA = 1, kVtInterp = 8, kCompVtInterp = 7;
constexpr size_t kMaxProxies = 64;

using IsAFn = bool(__fastcall*)(void* self, uint32_t crc);
using InterpFn = void(__fastcall*)(void* self, float alpha);
using NodeFlushFn = void(__fastcall*)(void* node);

// ---- resolved addresses ----
uint8_t** g_mgrPtr = nullptr;
uint8_t** g_idsPtr = nullptr;
uint32_t g_mgrWorldActive = 0, g_mgrActiveCount = 0, g_mgrActiveData = 0;
void* g_actorInterp = nullptr;
void* g_compInterp = nullptr;
NodeFlushFn g_nodeFlush = nullptr;

SafetyHookMid g_timestepHook;
SafetyHookInline g_endHook;
SafetyHookMid g_camHook;

std::atomic<uint8_t*> g_fw{nullptr};
std::atomic<bool> g_enabled{false};
std::atomic<bool> g_faulted{false};
bool g_diag = false;

// ---- statistics (written on the ITF job thread, read once per second on the main thread) ----
struct Stats {
    std::atomic<uint64_t> frames{0}, zeroTickFrames{0}, gateOff{0}, worldOff{0}, passes{0};
    std::atomic<uint64_t> objects{0}, lerped{0}, skippedStatic{0}, skippedFresh{0}, proxies{0}, deferredProxies{0},
        nonActor{0}, tooMany{0};
    std::atomic<uint64_t> camAfterEnd{0}, camBeforeEnd{0}, camSameAlpha{0};
};
Stats g_stats;
// Statistics are only maintained when diagnostics are enabled.
#define STAT(expr) \
    do {                \
        if (g_diag) expr; \
    } while (0)
std::atomic<bool> g_endSinceCam{false};
std::atomic<uint32_t> g_lastAlphaBits{0};

struct PlayerSnapshot {
    bool valid = false;
    uint8_t* actor = nullptr;
    uint8_t* proxy = nullptr;
    bool proxyInBridge = false;
    uint8_t deferred = 0;
    float actorPos[3]{}, prev[3]{}, cur[3]{}, out[3]{};
};
std::mutex g_snapMutex;
PlayerSnapshot g_snap;
std::atomic<bool> g_snapRequested{false};

template <typename T>
T Rd(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}
bool SamePos(const uint8_t* a, const uint8_t* b) { return std::memcmp(a, b, 12) == 0; }

// Resolves an ObjectRef handle through the IdServer (same decode as the engine's manager walkers).
uint8_t* ResolveRef(uint8_t* ids, uint32_t ref) {
    uint8_t* tbl = Rd<uint8_t*>(ids + (ref & 0xF) * 0x60 + 0x48);
    if (!tbl) return nullptr;
    uint8_t* e = tbl + (ref & 0xFFFFF0);
    if (Rd<uint32_t>(e) != (ref >> 24)) return nullptr;
    return Rd<uint8_t*>(e + 8);
}

// Collects every render proxy that Actor::interpolate will write (all bridge nodes + the player visual
// component's proxy). Returns false if they don't fit in `out` — the caller must then skip the object, since
// the engine would touch proxies whose output we could not save/restore.
bool CollectProxies(uint8_t* obj, uint8_t* bridge, uint8_t** out, size_t& n, bool& hasPlayerComp, uint8_t*& playerProxy) {
    n = 0;
    const uint32_t nodeCnt = Rd<uint32_t>(bridge + kBridgeNodeCount);
    uint8_t** nodes = Rd<uint8_t**>(bridge + kBridgeNodes);
    for (uint32_t j = 0; nodes && j < nodeCnt; ++j) {
        if (!nodes[j]) continue;
        if (n == kMaxProxies) return false;
        out[n++] = nodes[j];
    }
    const uint32_t compCnt = Rd<uint32_t>(obj + kObjCompCount);
    uint8_t** comps = Rd<uint8_t**>(obj + kObjComps);
    for (uint32_t j = 0; comps && j < compCnt; ++j) {
        uint8_t* c = comps[j];
        if (!c) continue;
        void** cvt = Rd<void**>(c);
        if (!cvt || cvt[kCompVtInterp] != g_compInterp) continue;
        hasPlayerComp = true;
        if (uint8_t* p = Rd<uint8_t*>(c + kCompProxy)) {
            if (n == kMaxProxies) return false;
            playerProxy = p;
            out[n++] = p;
        }
    }
    return true;
}

void TakeSnapshot(uint8_t* actor, uint8_t* proxy) {
    PlayerSnapshot s;
    s.valid = true;
    s.actor = actor;
    s.proxy = proxy;
    uint8_t* bridge = Rd<uint8_t*>(actor + kObjBridge);
    if (bridge) {
        const uint32_t cnt = Rd<uint32_t>(bridge + kBridgeNodeCount);
        uint8_t** nodes = Rd<uint8_t**>(bridge + kBridgeNodes);
        for (uint32_t j = 0; nodes && j < cnt; ++j) s.proxyInBridge |= nodes[j] == proxy;
    }
    s.deferred = Rd<uint8_t>(proxy + kProxyDeferred);
    std::memcpy(s.actorPos, actor + kObjPos, 12);
    std::memcpy(s.prev, proxy + kProxyPrevPos, 12);
    std::memcpy(s.cur, proxy + kProxyCurPos, 12);
    std::memcpy(s.out, proxy + kProxyOutPos, 12);
    std::lock_guard lock(g_snapMutex);
    g_snap = s;
}

// The pass itself. Plain C-style so it can run under SEH.
void RunPass(uint8_t* fw) {
    const float alpha = Rd<float>(fw + kFwAlpha);
    uint8_t* mgr = *g_mgrPtr;
    uint8_t* ids = *g_idsPtr;
    if (!mgr || !ids) return;
    if (Rd<uint32_t>(mgr + g_mgrWorldActive) == 0) { STAT(g_stats.worldOff++); return; }
    const uint32_t count = Rd<uint32_t>(mgr + g_mgrActiveCount);
    uint32_t* refs = Rd<uint32_t*>(mgr + g_mgrActiveData);
    if (!refs) return;

    const bool enabled = g_enabled.load(std::memory_order_relaxed);
    const bool wantSnap = g_snapRequested.load(std::memory_order_relaxed);
    if (enabled) STAT(g_stats.passes++);

    uint8_t* proxies[kMaxProxies];
    uint8_t saved[kMaxProxies][kProxyOutSize];
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t ref = refs[i];
        if (!ref) continue;
        uint8_t* obj = ResolveRef(ids, ref);
        if (!obj || Rd<uint32_t>(obj + kObjAlive) == 0) continue;
        void** vt = Rd<void**>(obj);
        if (!vt || !reinterpret_cast<IsAFn>(vt[kVtIsA])(obj, kPickableCrc)) continue;
        STAT(g_stats.objects++);
        // Only Actors: their tick Update writes the raw transform before the history save, so prev/cur are
        // P(k-1)/P(k) like the camera. Other Pickables (e.g. Frise platforms) get their raw transform after the
        // save and would be drawn one tick late — leave them exactly as the vanilla game shows them.
        if (vt[kVtInterp] != g_actorInterp) { STAT(g_stats.nonActor++); continue; }
        uint8_t* bridge = Rd<uint8_t*>(obj + kObjBridge);
        if (!bridge) continue;  // engine interpolate dereferences it unconditionally

        bool hasPlayerComp = false;
        uint8_t* playerProxy = nullptr;
        size_t n = 0;
        if (!CollectProxies(obj, bridge, proxies, n, hasPlayerComp, playerProxy)) { STAT(g_stats.tooMany++); continue; }
        if (wantSnap && hasPlayerComp && playerProxy) {
            TakeSnapshot(obj, playerProxy);
            g_snapRequested = false;
        }
        if (!enabled || n == 0) continue;

        bool fresh = false;
        for (size_t k = 0; k < n && !fresh; ++k) fresh = Rd<uint8_t>(proxies[k] + kProxyOutValid) == 0;
        if (fresh) { STAT(g_stats.skippedFresh++); continue; }

        bool moving = hasPlayerComp;
        for (size_t k = 0; k < n && !moving; ++k) {
            const uint8_t* p = proxies[k];
            moving = !SamePos(p + kProxyPrevPos, p + kProxyCurPos) || !SamePos(p + kProxyOutPos, p + kProxyCurPos);
        }
        if (!moving) { STAT(g_stats.skippedStatic++); continue; }

        for (size_t k = 0; k < n; ++k) std::memcpy(saved[k], proxies[k] + kProxyOut, kProxyOutSize);
        // Engine lerp: writes out = lerp(prev, cur, alpha); pushes immediately only non-deferred nodes.
        reinterpret_cast<InterpFn>(vt[kVtInterp])(obj, alpha);
        // Deferred nodes (+0x398 == 1, e.g. the player) are normally pushed by the engine's deferred flush,
        // which already ran inside the original update-end. Push them the same way the flush does.
        for (size_t k = 0; k < n; ++k) {
            if (Rd<uint8_t>(proxies[k] + kProxyDeferred) == 1) {
                g_nodeFlush(proxies[k]);
                STAT(g_stats.deferredProxies++);
            }
        }
        for (size_t k = 0; k < n; ++k) std::memcpy(proxies[k] + kProxyOut, saved[k], kProxyOutSize);
        STAT(g_stats.lerped++);
        STAT(g_stats.proxies += n);
    }
}

bool RunPassGuarded(uint8_t* fw) {
    __try {
        RunPass(fw);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall HkUpdateEnd(uint8_t* fwArg) {
    // unsafe_call: the hook lives for the whole process; the locking call() would hold a mutex on a job
    // thread across the original, which can hang the static destructor at process exit.
    g_endHook.unsafe_call<void>(fwArg);
    uint8_t* fw = fwArg ? fwArg : g_fw.load();
    if (!fw) return;
    if (g_diag) {
        g_stats.frames++;
        if (Rd<int32_t>(fw + kFwTicksThisFrame) == 0) g_stats.zeroTickFrames++;
        float a = Rd<float>(fw + kFwAlpha);
        uint32_t bits;
        std::memcpy(&bits, &a, 4);
        g_lastAlphaBits = bits;
        g_endSinceCam = true;
    }

    if (g_faulted) return;
    if (Rd<int32_t>(fw + kFwMode) != 2 || !(Rd<uint8_t>(fw + kFwInterpFlag) & 1)) { STAT(g_stats.gateOff++); return; }
    if (!g_enabled && !(g_diag && g_snapRequested)) return;
    if (!RunPassGuarded(fw)) {
        g_faulted = true;
        g_enabled = false;
        RLOG("interp: EXCEPTION inside the pass - interpolation disabled for this session");
    }
}

void OnTimestep(safetyhook::Context& ctx) { g_fw.store(reinterpret_cast<uint8_t*>(ctx.rcx), std::memory_order_relaxed); }

void OnCameraLerp(safetyhook::Context&) {
    if (g_endSinceCam.exchange(false)) g_stats.camAfterEnd++; else g_stats.camBeforeEnd++;
    if (uint8_t* fw = g_fw.load()) {
        float a = 0;
        rlr::SafeCopy(&a, fw + kFwAlpha, 4);
        uint32_t bits;
        std::memcpy(&bits, &a, 4);
        if (bits == g_lastAlphaBits.load()) g_stats.camSameAlpha++;
    }
}

Config g_cfg;
rlr::KeyEdge g_toggleKey;
ULONGLONG g_lastDiag = 0;

uint64_t Take(std::atomic<uint64_t>& v) { return v.exchange(0); }

}  // namespace

bool Interpolation::Init(const rlr::ImageInfo& img, const Config& cfg) {
    g_cfg = cfg;
    g_diag = cfg.interpDiagnostics;
    g_toggleKey.SetKey(cfg.interpToggleKey);
    if (!cfg.interpAvailable) { RLOG("interp: disabled in ini"); return false; }

    auto res = [&](const char* n) { return rlr::Resolve(img, *rlr::FindSigDef(n)); };
    const auto rMgr = res("interp.mgr_ptr"), rIds = res("interp.idserver_ptr"), rEnd = res("interp.update_end"),
               rActor = res("interp.actor_interp"), rComp = res("interp.comp_interp"), rTs = res("time.itf_timestep"),
               rCam = res("interp.camera_lerp"), rFlush = res("interp.node_flush"), rWalk = res("interp.active_walker"),
               rGate = res("interp.world_gate");
    if (!rMgr.ok() || !rIds.ok() || !rEnd.ok() || !rActor.ok() || !rComp.ok() || !rTs.ok() || !rFlush.ok() ||
        !rWalk.ok() || !rGate.ok()) {
        RLOG("interp: signature missing (mgr=%zu ids=%zu end=%zu actor=%zu comp=%zu ts=%zu flush=%zu walker=%zu "
             "gate=%zu) - feature disabled",
             rMgr.matches, rIds.matches, rEnd.matches, rActor.matches, rComp.matches, rTs.matches, rFlush.matches,
             rWalk.matches, rGate.matches);
        return false;
    }
    // ACTIVE list offsets: {u32 count; u32 pad; u32* refs}, so the data pointer follows the count by 8 bytes.
    std::memcpy(&g_mgrActiveCount, rWalk.address + kWalkerCountDisp, sizeof(uint32_t));
    std::memcpy(&g_mgrActiveData, rWalk.address + kWalkerDataDisp, sizeof(uint32_t));
    // World-active flag, read where the engine tests it on the same manager global.
    int32_t mgrDisp = 0;
    std::memcpy(&mgrDisp, rGate.address + kGateMgrDisp, sizeof(mgrDisp));
    std::memcpy(&g_mgrWorldActive, rGate.address + kGateFlagDisp, sizeof(uint32_t));
    const bool sameMgr = rGate.address + kGateMgrEnd + mgrDisp == rMgr.address;
    if (g_mgrActiveCount < 0x400 || g_mgrActiveCount > 0x4000 || g_mgrActiveData != g_mgrActiveCount + 8 || !sameMgr ||
        g_mgrWorldActive >= g_mgrActiveCount) {
        RLOG("interp: unexpected manager layout (world +%#x, active +%#x/+%#x, same manager %d) - feature disabled",
             g_mgrWorldActive, g_mgrActiveCount, g_mgrActiveData, sameMgr);
        return false;
    }
    g_mgrPtr = reinterpret_cast<uint8_t**>(rMgr.address);
    g_idsPtr = reinterpret_cast<uint8_t**>(rIds.address);
    g_actorInterp = rActor.address;
    g_compInterp = rComp.address;
    g_nodeFlush = reinterpret_cast<NodeFlushFn>(rFlush.address);

    g_timestepHook = safetyhook::create_mid(rTs.address, OnTimestep);
    // Create disabled and enable only once stored, so HkUpdateEnd never sees an empty trampoline.
    g_endHook = safetyhook::create_inline(rEnd.address, reinterpret_cast<void*>(&HkUpdateEnd),
                                          safetyhook::InlineHook::StartDisabled);
    if (g_endHook) (void)g_endHook.enable();
    if (g_diag && rCam.ok()) g_camHook = safetyhook::create_mid(rCam.address, OnCameraLerp);
    g_enabled = cfg.interpEnabled;
    RLOG("interp: hooks timestep=%s end=%s camera=%s | world +%#x active +%#x/+%#x | start %s | toggle key %#x | "
         "diagnostics %d",
         g_timestepHook ? "ok" : "FAILED", g_endHook ? "ok" : "FAILED", g_camHook ? "ok" : "off", g_mgrWorldActive,
         g_mgrActiveCount, g_mgrActiveData,
         g_enabled ? "ON" : "OFF", cfg.interpToggleKey, g_diag);
    return static_cast<bool>(g_endHook);
}

void Interpolation::Tick() {
    {
        if (g_toggleKey.Pressed()) {
            if (g_faulted) {
                RLOG("interp: toggle ignored (pass faulted earlier this session)");
            } else {
                g_enabled = !g_enabled;
                RLOG("interp: toggled %s", g_enabled ? "ON" : "OFF");
            }
        }
    }
    if (!g_diag) return;
    const ULONGLONG now = GetTickCount64();
    if (now - g_lastDiag < 1000) return;
    g_lastDiag = now;

    RLOG("interp[%s] frames=%llu zeroTick=%llu gateOff=%llu worldOff=%llu passes=%llu objs=%llu nonActor=%llu tooMany=%llu "
         "lerped=%llu static=%llu fresh=%llu proxies=%llu deferredPushed=%llu | camera: afterEnd=%llu beforeEnd=%llu sameAlpha=%llu",
         g_faulted ? "FAULT" : (g_enabled ? "ON" : "off"), Take(g_stats.frames), Take(g_stats.zeroTickFrames),
         Take(g_stats.gateOff), Take(g_stats.worldOff), Take(g_stats.passes), Take(g_stats.objects),
         Take(g_stats.nonActor), Take(g_stats.tooMany),
         Take(g_stats.lerped), Take(g_stats.skippedStatic), Take(g_stats.skippedFresh), Take(g_stats.proxies), Take(g_stats.deferredProxies),
         Take(g_stats.camAfterEnd), Take(g_stats.camBeforeEnd), Take(g_stats.camSameAlpha));
    PlayerSnapshot s;
    {
        std::lock_guard lock(g_snapMutex);
        s = g_snap;
        g_snap.valid = false;
    }
    if (s.valid) {
        RLOG("interp player actor=%p proxy=%p inBridge=%d deferred=%d | actorPos=(%.3f,%.3f,%.3f) prev=(%.3f,%.3f,%.3f) "
             "cur=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f)",
             s.actor, s.proxy, s.proxyInBridge, s.deferred, s.actorPos[0], s.actorPos[1], s.actorPos[2], s.prev[0],
             s.prev[1], s.prev[2], s.cur[0], s.cur[1], s.cur[2], s.out[0], s.out[1], s.out[2]);
    }
    g_snapRequested = true;  // capture one player snapshot during the next second
}

}  // namespace rlrfix
