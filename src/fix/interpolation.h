#pragma once
#include "config.h"
#include "pe_image.h"

namespace rlrfix {

// Render-only actor interpolation (see docs/TECHNICAL.md).
//
// The engine runs UbiArt logic at a fixed 60 Hz (mode 2 accumulator) and only the camera is interpolated
// per rendered frame. Actors (Rayman, enemies, platforms) are pushed to the renderer at their raw tick
// transform, so they move at 60 Hz. At the end of each frame's ITF job (after every engine write), this pass
// walks the ACTIVE actor list and calls the engine's own Pickable/Actor::interpolate with the camera's alpha,
// which lerps and pushes the render transform; then it restores the actor's output transform so the next
// logic tick (history save, physics, events) still sees the raw value.
class Interpolation {
public:
    bool Init(const rlr::ImageInfo& img, const Config& cfg);
    void Tick();  // mod worker thread: hotkey + once-per-second diagnostics
};

}  // namespace rlrfix
