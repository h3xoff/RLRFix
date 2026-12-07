#pragma once
#include "config.h"
#include "pe_image.h"

namespace rlrfix {

// End-of-level results screen (lums count and medals). The counting is a Snowdrop visual script that runs
// once per rendered frame and assumes 60 FPS: above 60 FPS it stops at the first medal. The screen is detected
// by two UI components that only update while it is shown; while it is, Framerate caps the game to 60 FPS
// (docs/TECHNICAL.md).
class Results {
public:
    bool Init(const rlr::ImageInfo& img, const Config& cfg);
    // True while the results screen is shown (one of its components updated in the last few hundred ms).
    bool Active() const;
};

}  // namespace rlrfix
