#include "ultrawide.h"

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "signatures.h"

namespace rlrfix {

namespace {
constexpr float kBaseAspect = 16.f / 9.f;
constexpr int kCamAspectOffset = 0x104;  // Snowdrop camera: +0x100 horizontal FOV (rad), +0x104 aspect

float g_fovMultiplier = 1.0f;
SafetyHookMid g_projHook;
SafetyHookMid g_frustumHook;

// Factor applied to tan(hfov/2): Hor+ above 16:9 (vanilla at 16:9 or narrower), times FOVMultiplier.
float HorPlusFactor(const uint8_t* camera) {
    float aspect = 0.f;
    if (!rlr::SafeCopy(&aspect, camera + kCamAspectOffset, sizeof(aspect))) return 1.f;
    if (!(aspect > 0.1f && aspect < 8.f)) return 1.f;  // unreadable/garbage aspect (also rejects NaN)
    const float horPlus = aspect > kBaseAspect + 0.001f ? aspect / kBaseAspect : 1.f;
    return horPlus * g_fovMultiplier;
}

// Both sites run right after tanf(): xmm0 = tan(fov/2), rsi = camera.
void OnTanResult(safetyhook::Context& ctx) {
    ctx.xmm0.f32[0] *= HorPlusFactor(reinterpret_cast<const uint8_t*>(ctx.rsi));
}
}  // namespace

bool Ultrawide::Init(const rlr::ImageInfo& img, const Config& cfg) {
    if (!cfg.uwEnabled) { RLOG("ultrawide: disabled in ini"); return false; }
    g_fovMultiplier = cfg.fovMultiplier;
    bool any = false;

    if (cfg.removePillarbox) {
        const auto r = rlr::Resolve(img, *rlr::FindSigDef("view.aspect_gate"));
        // je rel8 (74 4B) -> jmp rel8 (EB 4B): always take the "Free aspect" path.
        if (r.ok() && rlr::PatchBytes(r.address, {0xEB}, {0x74})) {
            RLOG("ultrawide: pillarbox gate patched at rva %#x", r.rva());
            any = true;
        } else {
            RLOG("ultrawide: pillarbox gate NOT patched (matches=%zu)", r.matches);
        }
    }

    if (cfg.horPlusFov) {
        const auto p = rlr::Resolve(img, *rlr::FindSigDef("view.cam_projection"));
        const auto f = rlr::Resolve(img, *rlr::FindSigDef("view.cam_frustum_scale"));
        if (p.ok() && f.ok()) {
            g_projHook = safetyhook::create_mid(p.address, OnTanResult);
            g_frustumHook = safetyhook::create_mid(f.address, OnTanResult);
            RLOG("ultrawide: Hor+ hooks projection=%s (rva %#x) frustum=%s (rva %#x) fovMultiplier=%.3f",
                 g_projHook ? "ok" : "FAILED", p.rva(), g_frustumHook ? "ok" : "FAILED", f.rva(), g_fovMultiplier);
            any = any || (g_projHook && g_frustumHook);
        } else {
            RLOG("ultrawide: Hor+ signatures not found (projection matches=%zu, frustum matches=%zu)", p.matches, f.matches);
        }
    }
    return any;
}

}  // namespace rlrfix
