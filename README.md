# RLRFix — Rayman Legends Retold fix

**Ultrawide / any aspect ratio, frame rates above 60 FPS, smooth motion and fullscreen cutscenes** mod for
*Rayman Legends Retold* (PC). Also: a fix for the results screen above 60 FPS, chromatic aberration and
vignette options, and an option to skip the startup screens.

**Safety.** RLRFix works only in memory, while the game runs. It never modifies game files or touch Denuvo's DRM.

**Game updates.** Every change is located by signature. If an update changes the game, the affected feature turns
itself off with a note in the log instead of patching the wrong place.

## Before / after

3440x1440 (21:9). Uncapped FPS.

| Vanilla | With RLRFix |
|---|---|
| ![Gameplay, vanilla: 16:9 with side bars, 60 FPS](docs/images/gameplay_before.jpg) | ![Gameplay with RLRFix: full 21:9, wider view, above 60 FPS](docs/images/gameplay_after.jpg) |
| ![Cutscene, vanilla: boxed video](docs/images/cutscene_before.jpg) | ![Cutscene with RLRFix: fills the screen](docs/images/cutscene_after.jpg) |

* The frame rate you get depends on your hardware and graphics settings. RLRFix just removes the 60 FPS cap; it does not
make rendering faster.

## Features

| Feature | Description | Hotkey |
|---|---|---|
| **Any aspect ratio** | Removes the forced 16:9 viewport and its bars. Wider screens (21:9, 32:9) see more on the sides (Hor+); narrower ones (16:10, 4:3) see more above and below; HUD and menus adapt by themselves. | — |
| **High frame rate** | Lifts the hard 60 FPS cap. Default: your monitor's refresh rate (`TargetFPS=auto`). Any value ≥ 20 or unlimited is possible. Game logic stays at 60 Hz, so the game speed is unchanged. | **F9** cycles presets |
| **Smooth motion** | Above 60 FPS, Rayman, enemies and other actors are interpolated between logic steps with the engine's own interpolation, so they no longer judder at 60 Hz. | **F10** on/off |
| **Fullscreen cutscenes** | Pre-rendered cutscenes fill the screen without distortion, and the black bands drawn over them are hidden. | **F8** on/off |
| **Results screen fix** | The end-of-level results screen (lum count, medals) freezes above 60 FPS. RLRFix limits the frame rate to 60 only while that screen is shown. | — |
| **Chromatic aberration / vignette** | Optional: turn off either effect. Both are game graphics settings that the options menu does not show. Off by default (`[PostFX] Enabled=0`): the game's own values are left alone. | — |
| **Skip startup screens** | Optional: start without the "read before playing" health notice and the Snowdrop and Ubisoft logo videos. Off by default. | — |

The hotkeys only react while the game window has focus. All of them can be changed in `RLRFix.ini`.

## Installation

1. Download `RLRFix-vX.Y.Z.zip` from [Releases](https://github.com/h3xoff/RLRFix/releases).
2. Extract it into the game folder, the one that contains `RaymanLegendsRetold_steam.exe`. You should end up with:
   ```
   Rayman Legends Retold/
   ├── RaymanLegendsRetold_steam.exe
   ├── winmm.dll                          <- Ultimate ASI Loader (loads the mod)
   ├── RLRFix-README.txt
   └── scripts/
       ├── RLRFix.asi                     <- the mod
       ├── RLRFix.ini                     <- settings
       ├── RLRFix-LICENSE.txt
       └── RLRFix-THIRD_PARTY_NOTICES.md
   ```
3. Start the game. `scripts/RLRFix.log` lists which features were enabled.

Note: If you added a `-fpslimit` launch option in Steam, remove it: the mod controls the limit now.

**Uninstall:** delete `winmm.dll`, `RLRFix-README.txt` and the `RLRFix*` files in `scripts/` (including
`RLRFix.log`, created at runtime). If you turned off chromatic aberration or vignette, set them back to `1`
(with `Enabled=1`) and start the game once first: the game saves these two settings itself, and its options
menu cannot turn them back on.

**Already have an ASI loader?** Put only `RLRFix.asi` and `RLRFix.ini` in its `scripts` folder.

**Steam Deck / Proton:** use the launch option `WINEDLLOVERRIDES="winmm=n,b" %command%` (untested).

## Configuration (`scripts/RLRFix.ini`)

| Section | Key | Default | Meaning |
|---|---|---|---|
| `[Framerate]` | `TargetFPS` | `auto` | `auto` = monitor refresh rate (read at startup, never below 60), `0` = unlimited, or a number (values below 20 become 20, 1000 or more = unlimited) |
| | `Presets` | `60,120,144,165,240,0` | values cycled by `CycleKey` (`0` = unlimited) |
| | `CycleKey` | `120` (F9) | |
| `[Ultrawide]` | `RemovePillarbox` | `1` | remove the forced 16:9 viewport / side bars |
| | `HorPlusFOV` | `1` | keep the 16:9 vertical field of view on wider screens |
| | `FOVMultiplier` | `1.0` | extra horizontal FOV (0.5–2.0, experimental) |
| `[Interpolation]` | `Available` / `StartEnabled` | `1` / `1` | install the feature / initial state |
| | `ToggleKey` | `121` (F10) | |
| `[Cutscenes]` | `Fit` | `1` | `0` original, `1` auto (fill if the crop per side ≤ `MaxCrop`), `2` always fill |
| | `MaxCrop` | `0.0625` | maximum crop per side in auto mode |
| | `RemoveMask` | `1` | hide the black bands drawn over the video |
| | `ToggleKey` | `119` (F8) | |
| `[ResultsScreen]` | `LimitTo60` | `1` | limit to 60 FPS while the end-of-level results screen is shown |
| `[PostFX]` | `Enabled` | `0` | `1` applies the two values below, `0` leaves both effects as the game has them |
| | `ChromaticAberration` | `1` | `1` shows the effect (game default), `0` removes it |
| | `Vignette` | `1` | `1` shows the effect (game default), `0` removes it |
| `[Intro]` | `Skip` | `0` | `1` skips the health notice and the logo videos at startup |
| `[General]` | `StartDelayMs` | `3000` | wait after the game window appears before patching |

`[Framerate]`, `[Ultrawide]` and `[Cutscenes]` also have `Enabled=1` (`0` turns that feature off), and
`[Interpolation]`, `[Cutscenes]` and `[ResultsScreen]` have `Diagnostics=0` (extra log output);
`RLRFix.ini` documents every key. Hotkeys are ignored while Ctrl, Alt, Shift or Win is held, so overlay shortcuts
such as Alt+F9/Alt+F10 do not trigger them.

## Compatibility

- **Game version:** Steam, `RaymanLegendsRetold_steam.exe` build 27387622 (December 19, 2026). Other builds, such as
  the Ubisoft Connect version, may work if the signatures still match; check the log.
- **Aspect ratios:** verified in game at 16:9, 16:10, 4:3, 5:4, 21:9 (3440x1440, borderless) and 32:9 (windowed).
  - **Screens wider than 16:9** show more on the sides (Hor+).
  - **Narrower screens** show more above and below (Vert+); the game itself already does this once the 16:9
    viewport is removed.

  | 4:3 | 32:9 |
  |---|---|
  | ![4:3: full screen, more visible above and below](docs/images/aspect_4x3.jpg) | ![32:9: full screen, much wider view](docs/images/aspect_32x9.jpg) |
- **Cutscenes:** videos produced in 16:9 keep their side bars on ultrawide screens in auto mode, because filling
  them would crop ~13% of the top and bottom. Use `Fit=2` to fill them anyway.

## Troubleshooting

- **Nothing changes:**
  - Check that `winmm.dll` sits next to the game executable and that `scripts/RLRFix.log` is created.
  - If the log is missing, the loader is not being loaded. Another mod may use the name `winmm.dll`; rename the
    loader to `version.dll` (see Ultimate ASI Loader's list of supported names).
- **"signature not found" in the log:** the game was updated and that feature disabled itself. Please open an
  issue with the log attached.
- **Stutter at very high frame rates:** set `TargetFPS` to your refresh rate, or use the game's VSync.

## Known limitations

- **Smooth motion:**
  - It interpolates position only. Rotation and scale still update at 60 Hz.
  - A few scene objects that are not actors keep the original 60 Hz motion and
  may cause visual glitches.

## Building from source

See [docs/TECHNICAL.md](docs/TECHNICAL.md) for how each feature works and how to build:
- Visual Studio 2022 (or the Build Tools) with the C++ workload, plus Git and an internet connection for the
  first build; then run `build.cmd`.
- `package.cmd` creates the release zip.

## Credits

- [keton/RaymanLegendsRetoldUltrawide](https://github.com/keton/RaymanLegendsRetoldUltrawide) for identifying the
  aspect-ratio gate and the FOV code paths. RLRFix is an independent, signature-based implementation.
- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG.
- [safetyhook](https://github.com/cursey/safetyhook) by cursey, and [Zydis](https://github.com/zyantific/zydis).

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for their licenses.

## Disclaimer

This is an unofficial fan project, not affiliated with or endorsed by Ubisoft. *Rayman* and *Rayman Legends* are
trademarks of Ubisoft Entertainment; all other trademarks (Snowdrop, Steam, Denuvo, ...) belong to their respective
owners. The screenshots show the game for illustration only. RLRFix is provided "as
is", without warranty of any kind.

## License

[MIT](LICENSE)

---

*AI-assisted project.*
