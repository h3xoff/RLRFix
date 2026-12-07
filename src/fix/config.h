#pragma once
#include <optional>
#include <string>
#include <vector>

namespace rlrfix {

struct Config {
    // [Framerate]
    bool fpsEnabled = true;
    bool targetAuto = true;                     // TargetFPS=auto: the refresh rate of the game's monitor
    float targetFps = 0.f;                      // used when targetAuto is false; 0 = unlimited
    std::vector<float> fpsPresets{60, 120, 144, 165, 240, 0};
    int fpsCycleKey = 0x78;                     // F9

    // [Ultrawide]
    bool uwEnabled = true;
    bool removePillarbox = true;
    bool horPlusFov = true;
    float fovMultiplier = 1.0f;                 // extra horizontal FOV scale on top of Hor+ (1.0 = off)

    // [Interpolation]
    bool interpAvailable = true;                // install hooks (feature present)
    bool interpEnabled = true;                  // initial state of the pass (toggle with the hotkey)
    int interpToggleKey = 0x79;                 // F10
    bool interpDiagnostics = false;             // once-per-second stats in RLRFix.log

    // [Cutscenes]
    bool movieEnabled = true;
    int movieFit = 1;                           // 0 = off (vanilla), 1 = auto (cover if crop <= MaxCrop), 2 = always cover
    float movieMaxCrop = 0.0625f;               // max fraction cropped per side in auto mode (game already hides 1/16)
    bool movieMaskRemove = true;                // hide the game's black top/bottom bands during fullscreen videos
    bool movieMaskAggressive = false;           // also hide non-image primitives matching the band geometry
    int movieToggleKey = 0x77;                  // F8: A/B toggle
    bool movieDiagnostics = false;

    // [ResultsScreen]
    bool resultsCap60 = true;                   // cap to 60 FPS while the end-of-level results screen runs
    bool resultsDiagnostics = false;            // log when the results-screen components start updating

    // [PostFX]
    bool postFxEnabled = false;                 // off: the game's own values are left alone
    bool chromaticAberration = true;            // the game's default look
    bool vignette = true;

    // [Intro]
    bool skipIntro = false;                     // skip the notice and logo videos shown at startup

    // [General]
    int startDelayMs = 3000;
};

Config LoadConfig(const std::wstring& iniPath);

// Exposed for tests: parse "60, 120,144 ,0" -> {60,120,144,0}; invalid/non-finite tokens skipped.
std::vector<float> ParseFloatList(const std::wstring& text);

// TargetFPS value: "auto" (any case) -> automatic; a number -> SanitizeFps(number); anything else -> nullopt.
struct TargetFps {
    bool automatic = false;
    float fps = 0.f;
};
std::optional<TargetFps> ParseTargetFps(const std::wstring& text);

// FPS rule shared by TargetFPS and every preset: 0 = unlimited; non-finite, negative or >= 1000 -> 0
// (unlimited); values in (0, 20) -> 20 (the engine's own minimum).
float SanitizeFps(float fps);

}  // namespace rlrfix
