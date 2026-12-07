#include "results.h"

#include <windows.h>

#include <atomic>

#include <safetyhook.hpp>

#include "log.h"
#include "signatures.h"

namespace rlrfix {

namespace {
constexpr ULONGLONG kHeartbeatMs = 300;  // still "active" this long after the last component update

SafetyHookMid g_hookA, g_hookB;
std::atomic<ULONGLONG> g_lastSeen{0};
bool g_diag = false;

// Called on the engine's job threads, possibly concurrently.
void Seen(char which, uintptr_t component) {
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG before = g_lastSeen.exchange(now, std::memory_order_relaxed);
    if (g_diag && now - before > kHeartbeatMs)
        RLOG("results: component %c (%p) updating on thread %lu", which, reinterpret_cast<void*>(component),
             GetCurrentThreadId());
}
void OnA(safetyhook::Context& ctx) { Seen('A', ctx.rcx); }
void OnB(safetyhook::Context& ctx) { Seen('B', ctx.rcx); }

SafetyHookMid Hook(const rlr::ImageInfo& img, const char* sig, safetyhook::MidHookFn fn) {
    const auto r = rlr::Resolve(img, *rlr::FindSigDef(sig));
    if (!r.ok()) {
        RLOG("results: signature %s not found (matches=%zu)", sig, r.matches);
        return {};
    }
    return safetyhook::create_mid(r.address, fn);
}
}  // namespace

bool Results::Init(const rlr::ImageInfo& img, const Config& cfg) {
    g_diag = cfg.resultsDiagnostics;
    if (!cfg.resultsCap60) return false;
    g_hookA = Hook(img, "results.widget_a", OnA);
    g_hookB = Hook(img, "results.widget_b", OnB);
    RLOG("results: hooks A=%s B=%s diagnostics=%d", g_hookA ? "ok" : "FAILED", g_hookB ? "ok" : "FAILED", g_diag);
    return g_hookA || g_hookB;
}

bool Results::Active() const {
    const ULONGLONG last = g_lastSeen.load(std::memory_order_relaxed);
    return last != 0 && GetTickCount64() - last < kHeartbeatMs;
}

}  // namespace rlrfix
