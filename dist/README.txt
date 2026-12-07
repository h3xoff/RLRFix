RLRFix - Rayman Legends Retold fix (ultrawide / any aspect ratio, high FPS, smooth motion, fullscreen cutscenes,
results-screen fix, chromatic aberration / vignette options, startup-screen skip)
https://github.com/h3xoff/RLRFix

INSTALL
  Extract everything into the game folder (the one with RaymanLegendsRetold_steam.exe):
    winmm.dll                            <- Ultimate ASI Loader (loads the mod)
    RLRFix-README.txt                    <- this file
    scripts\RLRFix.asi                   <- the mod
    scripts\RLRFix.ini                   <- settings (frame-rate limit, hotkeys, cutscene fit, effects, ...)
    scripts\RLRFix-LICENSE.txt, scripts\RLRFix-THIRD_PARTY_NOTICES.md
  Remove any "-fpslimit" Steam launch option. Start the game; scripts\RLRFix.log shows what was enabled.

HOTKEYS (only while the game has focus and without Ctrl/Alt/Shift/Win; changeable in RLRFix.ini)
  F8   fullscreen cutscenes on/off
  F9   cycle frame-rate presets
  F10  smooth motion (interpolation) on/off

UNINSTALL
  Delete winmm.dll (unless another mod uses it), RLRFix-README.txt and the RLRFix* files in scripts\
  (including RLRFix.log, created at runtime). If you turned off chromatic aberration or vignette, set them
  back to 1 (with Enabled=1) and start the game once first: the game saves these two settings itself.

The mod works only in memory: no game file is modified and the game's DRM is not touched.
Licenses: scripts\RLRFix-LICENSE.txt (RLRFix, MIT) and scripts\RLRFix-THIRD_PARTY_NOTICES.md.

AI-assisted project.
