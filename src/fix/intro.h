#pragma once
#include "config.h"
#include "pe_image.h"

namespace rlrfix {

// Startup screens: the "read before playing" notice and the Snowdrop and Ubisoft logo videos.
// They are skipped by turning on the engine's own boolean switch "nointros" (described in the game as
// "Do not use boot level transition"); the game then goes straight to its loading screen. No code is patched.
class Intro {
public:
    // Call right after the mod loads: the switch is read while the game boots, before its window exists.
    void Init(const rlr::ImageInfo& img, const Config& cfg);
};

}  // namespace rlrfix
