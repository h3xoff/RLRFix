#include "postfx.h"

#include <windows.h>

#include <cstring>
#include <iterator>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "signatures.h"

namespace rlrfix {

namespace {
// Graphics settings manager layout (docs/TECHNICAL.md, "Post-processing")
constexpr size_t kMgrLoading = 0x158;            // byte: 1 while the game loads its settings file
struct ListOffsets { size_t data; size_t count; };
constexpr ListOffsets kLists[] = {{0x88, 0x90}, {0xA0, 0xA8}};  // Video, Graphics
constexpr size_t kEntryStride = 0x18;            // {key, setting*}; the setting pointer is at +0x10
constexpr size_t kEntrySetting = 0x10;
constexpr size_t kSetKey = 0x10;                 // 16-byte engine small string
constexpr size_t kSetState = 0x20;               // int: 1 while loading (Apply does nothing)
constexpr size_t kSetProp = 0x28;                // property object holding the value
constexpr size_t kVtApply = 7 * sizeof(void*);   // vtable slot of Apply()
constexpr size_t kBoolValue = 0xA8;              // byte: the bool value
constexpr uint32_t kMaxSettings = 4096;
constexpr ULONGLONG kCheckEveryMs = 1000;

struct Wanted {
    const char* key;
    bool value;
    bool failedLogged;  // "not found" already logged
    bool disabled;      // Apply() faulted once: never retried
};

uint8_t** g_mgrPtr = nullptr;
void* g_boolApply = nullptr;
Wanted g_wanted[2]{};
SafetyHookMid g_frameHook;

template <typename T>
bool Read(const void* p, T& out) { return p && rlr::SafeCopy(&out, p, sizeof(T)); }

// Engine small string: up to 15 inline chars; byte 15 != 0 means a heap pointer in the first 8 bytes.
bool KeyEquals(const uint8_t* p, const char* want) {
    uint8_t raw[16];
    if (!rlr::SafeCopy(raw, p, sizeof(raw))) return false;
    const size_t n = std::strlen(want);
    if (raw[15] == 0) return n < 16 && std::memcmp(raw, want, n + 1) == 0;
    const char* heap = nullptr;
    std::memcpy(&heap, raw, sizeof(heap));
    char buf[64]{};
    if (n >= sizeof(buf) || !rlr::SafeCopy(buf, heap, n + 1)) return false;
    return std::memcmp(buf, want, n + 1) == 0;
}

// The bool setting object for `key`, or nullptr (not found, or `wrongType` set when it is not a bool setting).
uint8_t* FindBoolSetting(uint8_t* mgr, const char* key, bool& wrongType) {
    wrongType = false;
    for (const auto& list : kLists) {
        uint8_t* data = nullptr;
        uint32_t count = 0;
        if (!Read(mgr + list.data, data) || !Read(mgr + list.count, count) || !data || count >= kMaxSettings) continue;
        for (uint32_t i = 0; i < count; ++i) {
            uint8_t* obj = nullptr;
            if (!Read(data + i * kEntryStride + kEntrySetting, obj) || !obj || !KeyEquals(obj + kSetKey, key)) continue;
            uint8_t* vt = nullptr;
            void* apply = nullptr;
            wrongType = !Read(obj, vt) || !Read(vt + kVtApply, apply) || apply != g_boolApply;
            if (wrongType) return nullptr;
            return obj;
        }
    }
    return nullptr;
}

bool CallApply(void* obj) {
    __try {
        reinterpret_cast<void(__fastcall*)(void*)>(g_boolApply)(obj);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Writes the value and applies it; restores the old value (and gives up on this setting) if Apply() faults.
void Enforce(uint8_t* mgr, Wanted& w) {
    if (w.disabled) return;
    bool wrongType = false;
    uint8_t* obj = FindBoolSetting(mgr, w.key, wrongType);
    uint8_t* prop = nullptr;
    int state = 0;
    uint8_t cur = 0;
    if (!obj || !Read(obj + kSetProp, prop) || !prop || !Read(obj + kSetState, state) || !Read(prop + kBoolValue, cur)) {
        if (!w.failedLogged) RLOG("postfx: setting '%s' %s", w.key, wrongType ? "is not a bool setting" : "not found");
        w.failedLogged = true;
        return;
    }
    const uint8_t want = w.value ? 1 : 0;
    if (state == 1 || cur == want) return;
    if (!rlr::SafeWrite(prop + kBoolValue, want)) return;
    if (!CallApply(obj)) {
        rlr::SafeWrite(prop + kBoolValue, cur);
        RLOG("postfx: '%s' Apply() faulted - value restored, setting left alone from now on", w.key);
        w.disabled = true;
        return;
    }
    RLOG("postfx: '%s' %s -> %s", w.key, cur ? "on" : "off", want ? "on" : "off");
}

// Game frame thread, once per rendered frame.
void OnFrame(safetyhook::Context&) {
    static ULONGLONG next = 0;
    const ULONGLONG now = GetTickCount64();
    if (now < next) return;
    next = now + kCheckEveryMs;
    uint8_t* mgr = nullptr;
    uint8_t loading = 1;
    if (!Read(g_mgrPtr, mgr) || !mgr || !Read(mgr + kMgrLoading, loading) || loading) return;
    for (auto& w : g_wanted) Enforce(mgr, w);
}
}  // namespace

bool PostFx::Init(const rlr::ImageInfo& img, const Config& cfg) {
    if (!cfg.postFxEnabled) return false;
    g_wanted[0] = {"chromatic aberration", cfg.chromaticAberration, false, false};
    g_wanted[1] = {"vignette", cfg.vignette, false, false};
    const auto mgr = rlr::Resolve(img, *rlr::FindSigDef("settings.mgr"));
    const auto apply = rlr::Resolve(img, *rlr::FindSigDef("settings.bool_apply"));
    const auto frame = rlr::Resolve(img, *rlr::FindSigDef("app.frame"));
    if (!mgr.ok() || !apply.ok() || !frame.ok()) {
        RLOG("postfx: signature not found (mgr=%zu apply=%zu frame=%zu matches) - feature disabled", mgr.matches,
             apply.matches, frame.matches);
        return false;
    }
    g_mgrPtr = reinterpret_cast<uint8_t**>(mgr.address);
    g_boolApply = apply.address;
    g_frameHook = safetyhook::create_mid(frame.address, OnFrame);
    RLOG("postfx: chromatic aberration=%d vignette=%d, frame hook %s", cfg.chromaticAberration, cfg.vignette,
         g_frameHook ? "ok" : "FAILED");
    return static_cast<bool>(g_frameHook);
}

}  // namespace rlrfix
