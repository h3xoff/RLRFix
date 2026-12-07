#include "framerate.h"

#include <windows.h>

#include <algorithm>
#include <cmath>

#include "log.h"
#include "memory.h"
#include "signatures.h"

namespace rlrfix {

namespace {
// "Unlimited": a high finite cap instead of FLT_MAX/<=0, which take other engine paths
// (FLT_MAX = "no request", min <= 0 = idle wait path). 1000 FPS is effectively uncapped.
constexpr float kUnlimited = 1000.f;
constexpr float kAutoFallbackFps = 60.f;  // TargetFPS=auto when the monitor's refresh rate cannot be read
}  // namespace

float Framerate::ToEngineValue(float fps) { return fps <= 0.f ? kUnlimited : fps; }

bool Framerate::Init(const rlr::ImageInfo& img, const Config& cfg) {
    cfg_ = cfg;
    target_ = cfg.targetFps;
    if (cfg.targetAuto) {
        const int hz = rlr::DisplayRefreshRate(rlr::FindGameWindow());
        // never below 60: 59.94 Hz modes are reported as 59, and a 59 cap with 60 Hz logic would stutter
        target_ = hz > 0 ? (std::max)(kAutoFallbackFps, SanitizeFps(static_cast<float>(hz))) : kAutoFallbackFps;
        RLOG("framerate: TargetFPS=auto -> %.0f (%s)", target_, hz > 0 ? "monitor refresh rate" : "refresh rate unknown");
    }
    const auto rMax = rlr::Resolve(img, *rlr::FindSigDef("fps.prio1_max"));
    const auto rMin = rlr::Resolve(img, *rlr::FindSigDef("fps.prio1_min"));
    if (!rMax.ok() || !rMin.ok()) {
        RLOG("framerate: signature not found (max matches=%zu, min matches=%zu) - feature disabled", rMax.matches, rMin.matches);
        return false;
    }
    prio1Max_ = reinterpret_cast<float*>(rMax.address);
    prio1Min_ = reinterpret_cast<float*>(rMin.address);
    // Start "before" the first preset unless TargetFPS is one of them, so the first press selects presets[0].
    presetIdx_ = cfg_.fpsPresets.empty() ? 0 : cfg_.fpsPresets.size() - 1;
    for (size_t i = 0; i < cfg_.fpsPresets.size(); ++i)
        if (std::fabs(cfg_.fpsPresets[i] - target_) < 0.5f) { presetIdx_ = i; break; }
    cycleKey_.SetKey(cfg_.fpsCycleKey);
    RLOG("framerate: prio1 globals at rva %#x/%#x, target %.0f%s", rMax.rva(), rMin.rva(), target_,
         target_ <= 0.f ? " (unlimited)" : "");
    Apply();
    return true;
}

void Framerate::SetTemporaryCap(float fps) {
    if (fps == tempCap_) return;
    tempCap_ = fps;
    RLOG(fps > 0.f ? "framerate: temporary cap %.0f FPS" : "framerate: temporary cap released", fps);
}

void Framerate::Apply() {
    float v = ToEngineValue(target_);
    if (tempCap_ > 0.f && v > tempCap_) v = tempCap_;
    float curMax = 0.f, curMin = 0.f;
    rlr::SafeCopy(&curMax, prio1Max_, sizeof(float));
    rlr::SafeCopy(&curMin, prio1Min_, sizeof(float));
    if (curMax == v && curMin == v) return;
    // min and max get the same value (> 0 by construction: SanitizeFps/ToEngineValue never yield <= 0).
    rlr::SafeWrite(prio1Max_, v);
    rlr::SafeWrite(prio1Min_, v);
    RLOG("framerate: frame pacer limit %.1f -> %.1f", curMax, v);
}

void Framerate::Tick() {
    if (!prio1Max_) return;
    if (!cfg_.fpsPresets.empty() && cycleKey_.Pressed()) {
        presetIdx_ = (presetIdx_ + 1) % cfg_.fpsPresets.size();
        target_ = cfg_.fpsPresets[presetIdx_];
        RLOG("framerate: hotkey -> target %.0f%s", target_, target_ <= 0.f ? " (unlimited)" : "");
    }
    Apply();  // also restores the value if the game re-initialises it (e.g. at startup after our first write)
}

}  // namespace rlrfix
