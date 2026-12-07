#pragma once
#include "config.h"
#include "pe_image.h"
#include "win.h"

namespace rlrfix {

// Lifts the game's hard-coded 60 FPS frame-pacer request (priority 1, two float globals set to 60.0
// at startup) by writing the configured target into those globals. Data-only: no code is modified.
class Framerate {
public:
    bool Init(const rlr::ImageInfo& img, const Config& cfg);
    void Tick();  // call periodically (~every 50 ms): re-applies the value and handles the cycle hotkey
    // Caps the frame rate to `fps` until called again with 0 (only lowers it: never raises a lower target).
    void SetTemporaryCap(float fps);

private:
    void Apply();
    static float ToEngineValue(float fps);

    float* prio1Max_ = nullptr;
    float* prio1Min_ = nullptr;
    Config cfg_;
    float target_ = 0.f;
    float tempCap_ = 0.f;
    size_t presetIdx_ = 0;
    rlr::KeyEdge cycleKey_;
};

}  // namespace rlrfix
