#pragma once
#include "config.h"
#include "pe_image.h"

namespace rlrfix {

// Ultrawide support:
//  - RemovePillarbox: the aspect-ratio layout widget (preset 16:9 over the full window) is forced onto its
//    unconstrained path, so the 3D view fills the whole window.
//  - HorPlusFOV: Snowdrop cameras use a fixed *horizontal* FOV (Vert- when widened). Two mid-hooks scale
//    tan(fov/2) by aspect*9/16 for cameras wider than 16:9, which keeps the 16:9 vertical view (Hor+).
//    The aspect is read from each camera (+0x104), so any resolution (e.g. 3440x1440 = 2.3889) is exact.
class Ultrawide {
public:
    bool Init(const rlr::ImageInfo& img, const Config& cfg);
};

}  // namespace rlrfix
