# How RLRFix works

RLRFix is an ASI plugin. [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (`winmm.dll`)
loads `scripts/RLRFix.asi` into the game process. All changes happen **in memory, in the running game**:

- No game file is modified. The executable on disk is never touched.
- The executable is protected by Denuvo. RLRFix does not interact with the DRM in any way. It only reads and
  changes the game's own code and data while the game runs.
- Every location the mod uses is found at runtime by a byte-pattern (AOB) **signature**, never by a fixed address
  (`src/common/signatures.cpp`).
- **If a game update changes the code**, the affected signature stops matching and that feature turns itself
  off, with a message in `scripts/RLRFix.log`. RLRFix never patches bytes it did not identify.

Supported build: Steam, `RaymanLegendsRetold_steam.exe` build 27387622. The game uses the **Snowdrop** engine for
rendering and frame pacing, and the **UbiArt** framework for gameplay.

## Frame rate (`[Framerate]`)

The Snowdrop frame pacer combines several frame-rate requests. The game adds a high-priority request pinned to
60 FPS, so the in-game frame-rate options cannot raise the cap.

- RLRFix writes the configured target into the two values of that request (minimum and maximum). It changes
  data only, no code.
- It re-applies the target every 50 ms, in case the game writes 60 again.
- `TargetFPS=auto` reads the refresh rate of the monitor that shows the game window, once at startup (after
  `StartDelayMs`), and never goes below 60. Moving the game to another monitor or changing the refresh rate takes
  effect after a game restart.
- "Unlimited" is stored as 1000 FPS. The engine treats zero, negative values and "no request" differently, so a
  very high cap is the safe way to express "uncapped".

**Game logic stays at 60 Hz.** UbiArt advances the simulation in fixed 1/60 s steps and carries leftover time
forward. A higher frame rate therefore does not speed up the game. It only renders more frames between logic
steps.

## Smooth motion (`[Interpolation]`)

**The problem.** With fixed 60 Hz logic, the engine already interpolates the **camera** between logic steps on
every rendered frame. Characters, enemies and other actors, however, are sent to the renderer at their
logic-step position. Above 60 FPS the camera moves smoothly while the actors visibly judder.

**What RLRFix does**, at the end of each frame's UbiArt job:

1. Walks the engine's list of active objects. Only actors are touched. The position of that list inside the
   engine's manager changed in build 27387622, so RLRFix reads it (and the manager's "world active" flag) at startup
   from the engine's own code that uses them, instead of assuming fixed offsets.
2. Calls the engine's **own** actor interpolation, with the same interpolation factor the camera uses.
3. Flushes the result to the render proxies, including the deferred ones.
4. Restores each actor's logic transform, so the next logic step, physics and events never see the interpolated
   value.

An actor whose render proxies have not received a first output yet (just spawned or reset) is left to the engine
for that frame: the engine's interpolation would also rewrite their history in that state, which RLRFix could not
restore.

**Fault protection.** A memory fault inside this pass turns the feature off instead of crashing the game.

**Known limits:**
- The engine interpolates position only. Rotation and scale still update at 60 Hz, which is hard to notice in
  a 2.5D game.
- Very fast moves (teleports) skip interpolation for that step, because the engine has a threshold for them.
- A few scene objects that are not actors keep the original behaviour.

## Aspect ratio and field of view (`[Ultrawide]`)

**Removing the bars.** The game has an aspect-ratio widget that forces a 16:9 viewport, with decorative bars
filling the rest of the screen. RLRFix changes one conditional jump, in memory, so the widget always takes its
"free aspect" path. The scene then uses the whole window. The HUD and the menus already lay themselves out for
the real window size.

**Field of view.** The Snowdrop camera stores a **horizontal** field of view:

- **Wider than 16:9** (21:9, 32:9, ...): with a fixed horizontal FOV, the view would lose height (Vert-).
  RLRFix scales `tan(hfov/2)` by `aspect / (16/9)` right after the engine computes it, in both the projection
  and the frustum code. The vertical FOV of 16:9 is kept, and the sides show more of the scene (Hor+). The
  aspect value is the camera's own, so the correction matches whatever window size is used.
- **16:9 or narrower** (16:10, 4:3, ...): the horizontal FOV is left alone, so the engine shows more above and
  below.
- **`FOVMultiplier`** applies an extra scale on top of this, at any aspect ratio.

## Cutscenes (`[Cutscenes]`)

The pre-rendered cutscenes are WebM videos (for example 2560x1200) drawn by a UI node. The game fits the video
inside the screen ("contain") and draws black bands over its top and bottom.

**Fill.** Right before the video is drawn, RLRFix rewrites the corners of its draw quad, using the widget's own
world matrix, so the video covers the screen. The texture coordinates are unchanged, so there is no distortion:
the overflow is simply off-screen.

**Fit modes:**
- `Fit=1` (auto) only fills when the crop per side stays at or below `MaxCrop`.
- `Fit=2` always fills.
- In auto mode, videos produced in 16:9 keep their side bars on ultrawide screens. Filling them would cut
  about 13% of the top and bottom.

**Bands (`RemoveMask=1`).** While a fullscreen video plays, RLRFix hides the black full-width bands that touch
the video's top and bottom edges. It does this by giving those widgets an empty primitive list in the UI draw
walk. Nothing else is touched, and outside videos the hook returns immediately.

## Results screen (`[ResultsScreen]`)

**The problem.** The end-of-level results screen (lum count, medals) is driven by a Snowdrop visual script that
runs once per rendered frame. Above 60 FPS that sequence freezes, and the screen never finishes.

**What RLRFix does.** Two Snowdrop UI components only update while the results screen is shown. RLRFix hooks
their update functions and only records the time of the last update; nothing in the game is changed there. The
worker thread then caps the frame rate to 60 while either component has updated in the last 300 ms, and
restores the configured limit afterwards. The cap can only lower the target: with `TargetFPS=60` or below,
nothing changes. It needs `[Framerate] Enabled=1`.

## Post-processing (`[PostFX]`)

Chromatic aberration and vignette are Snowdrop graphics settings (`chromatic aberration`, `vignette`) that the
game's options menu does not show.

- The graphics settings manager keeps lists of settings, each with a name and a setting object. RLRFix looks the
  two settings up by name and checks that each is a boolean setting.
- It writes the value from `RLRFix.ini` and calls the setting's own `Apply()`, the same path the options menu
  uses for the settings it shows. If `Apply()` faults, the old value is written back and that setting is left
  alone for the rest of the session.
- This runs on the game's frame thread (a hook in the per-frame function, placed after its prologue), once per
  second, and is skipped while the game is loading its settings. A reload of the settings is therefore undone
  within a second.

**Off by default.** With `Enabled=0` (the default) nothing is hooked and both settings keep whatever value the
game has.

**The value is saved by the game.** The game stores both settings in its own graphics settings file. If you set
one to `0` and later remove RLRFix, the effect stays off: set it back to `1` and start the game once before
uninstalling.

## Startup screens (`[Intro]`)

The "read before playing" health notice and the Snowdrop and Ubisoft logo videos form the game's boot
sequence. The engine has a boolean switch, `nointros` ("Do not use boot level transition"), that boots without
it. The game then goes straight to its loading screen.

- `Skip=1` turns that switch on. Nothing in the game's code is patched.
- RLRFix finds the switch through the code that registers it. The signature includes the switch's registration
  line, which tells it apart from the other switches registered the same way, and the switch's name is checked
  as well.
- The game writes the switch's default while it starts, after the mod has loaded. A worker thread therefore
  re-asserts the value (one byte read every few milliseconds) for the first 30 seconds, then stops. In testing
  the game reset it within half a second of the mod loading, seconds before the boot sequence starts.

## Threading and safety

**Hooks.** All hooks use [safetyhook](https://github.com/cursey/safetyhook): mid-function hooks plus one inline
hook.

**Memory access.** Reads of engine memory are SEH-guarded, either per read or around the whole interpolation
pass, so an unexpected pointer disables the feature instead of crashing the game. The few unguarded reads use
pointers the engine has just passed to the hooked function.

**Threads.**
- Hotkeys and periodic work (re-applying the frame-rate target, the results-screen cap, sampling the window size)
  run on the mod's own worker thread.
- The post-processing settings are applied on the game's frame thread.
- The startup-screen switch is held by a short-lived thread of its own (first 30 seconds).
- Hotkeys only react while the game window has focus.

## Building and updating

**Prerequisites:**
- Visual Studio 2022 (or the Build Tools) with the C++ workload, which includes CMake and Ninja;
- Git on PATH and an internet connection for the first build (CMake FetchContent clones safetyhook, Zydis and
  Zycore).

`build.cmd` then does three steps:

1. configures the project, which downloads the dependencies on the first run;
2. builds the Release version;
3. runs the unit tests.

**Signature check.** To check every signature against your copy of the game, pass the executable path. This is
useful after a game update:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRLR_GAME_EXE="C:/.../RaymanLegendsRetold_steam.exe"
cmake --build build && ctest --test-dir build --output-on-failure
```

The test reports, for each signature, whether it still matches exactly once and whether it is still at the
known address of the supported build. After an update, a moved signature fails the test until the table is
updated. A signature that no longer matches needs a new pattern.

**Release zip.** `package.cmd` builds it. It needs `dist/winmm.dll`: the x64 `dinput8.dll` from Ultimate ASI
Loader v10.0.4, renamed. The script verifies the DLL's SHA-256. The zip contains `winmm.dll`, `RLRFix-README.txt`
and, in `scripts/`, `RLRFix.asi`, `RLRFix.ini`, `RLRFix-LICENSE.txt` and `RLRFix-THIRD_PARTY_NOTICES.md`.

## Project layout

```
src/common/   AOB scanner, PE helpers, signature table, guarded memory writes, log, Win32 helpers
src/fix/      config, framerate, ultrawide, interpolation, movie (cutscenes), results (results screen),
              postfx (chromatic aberration, vignette), intro (startup screens), main (RLRFix.asi)
tests/        unit tests + optional signature test against the game executable
dist/         default RLRFix.ini (and winmm.dll for packaging, not in git)
docs/         this file and the README images
```
