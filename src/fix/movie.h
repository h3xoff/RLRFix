#pragma once
#include "config.h"
#include "pe_image.h"

namespace rlrfix {

// Fullscreen cutscene videos (WebM, drawn by UI movie nodes). The game fits a video *inside* the screen
// ("contain"): a 2560x1200 video on a 3440x1440 screen gets 184 px side bars. This module scales
// fullscreen videos to "cover" the screen instead, but only when the crop stays small (Auto mode).
// SDR: rewrites the movie node's draw quad through the widget world matrix (docs/TECHNICAL.md).
// HDR: rewrites the composite UV offset/scale.
class Movie {
public:
    bool Init(const rlr::ImageInfo& img, const Config& cfg);
    void Tick();  // samples the game window size (required by the cover) + A/B hotkey

    // Pure fit math, exposed for unit tests.
    struct Rect { float x, y, w, h; };
    enum class Fit { Off, Auto, Cover };
    // Returns true and writes `out` if the rect should be changed.
    static bool ComputeFit(const Rect& in, float screenW, float screenH, Fit mode, float maxCrop, Rect& out);
};

}  // namespace rlrfix
