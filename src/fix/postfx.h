#pragma once
#include "config.h"
#include "pe_image.h"

namespace rlrfix {

// Chromatic aberration and vignette. Both are Snowdrop graphics settings ("chromatic aberration", "vignette")
// that the game's options menu does not show. The values from RLRFix.ini are written to the setting and
// applied through the setting's own Apply(), the same path the options menu uses (docs/TECHNICAL.md).
// Runs on the game's frame thread; re-checked once per second, so a game reload of the settings is undone.
// Off by default ([PostFX] Enabled=0): the game's own values are then never touched.
class PostFx {
public:
    bool Init(const rlr::ImageInfo& img, const Config& cfg);
};

}  // namespace rlrfix
