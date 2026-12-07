# Changelog

## 1.2.0

**Game update**
- Supports the Steam build 26941194 (December 2026 update). All signatures were updated for it.

**Results screen**
- Fixes the end-of-level results screen (lum count, medals) freezing above 60 FPS: the frame rate is limited to
  60 only while that screen is shown (`[ResultsScreen] LimitTo60`).

**Post-processing**
- New `[PostFX]` options to turn off chromatic aberration and vignette. Off by default (`Enabled=0`): the
  game's own values are left alone.

**Startup screens**
- New `[Intro] Skip` option: starts without the "read before playing" health notice and the Snowdrop and Ubisoft
  logo videos. Off by default.

## 1.1.0 — first public release

**Aspect ratio**
- Removes the forced 16:9 viewport and its bars.
- Hor+ field of view on screens wider than 16:9 and Vert+ on narrower ones.
- Verified at 16:9, 16:10, 4:3, 5:4, 21:9 and 32:9.
- `FOVMultiplier` for an extra horizontal FOV.

**Frame rate**
- Lifts the hard 60 FPS cap.
- `TargetFPS=auto` (new default) uses the monitor's refresh rate; presets can be cycled with F9.

**Smooth motion**
- Render interpolation of actors above 60 FPS, using the engine's own interpolation (F10).

**Cutscenes**
- Fullscreen pre-rendered cutscenes without distortion, with the black bands over the video hidden (F8).
- Auto mode limits the crop to 1/16 per side.

**Robustness**
- Every location is found by signature; a feature whose signature does not match turns itself off and logs it.
- Hotkeys only react while the game has focus.
