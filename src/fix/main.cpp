// RLRFix.asi — ultrawide + high frame rate fix for Rayman Legends Retold.
// Loaded by Ultimate ASI Loader (winmm.dll). Patches only the running process; the exe on disk is never
// modified. All game locations are found by AOB signatures (src/common/signatures.cpp).
#include <windows.h>

#include <string>

#include "config.h"
#include "framerate.h"
#include "interpolation.h"
#include "intro.h"
#include "log.h"
#include "movie.h"
#include "pe_image.h"
#include "postfx.h"
#include "results.h"
#include "ultrawide.h"
#include "win.h"

namespace {

HMODULE g_self = nullptr;

DWORD WINAPI MainThread(LPVOID) {
    const std::wstring dir = rlr::ModuleDir(g_self);
    rlr::log::Open(dir + L"RLRFix.log");
    const rlrfix::Config cfg = rlrfix::LoadConfig(dir + L"RLRFix.ini");
    const std::string target = cfg.targetAuto ? "auto" : std::to_string(static_cast<int>(cfg.targetFps));
    RLOG("RLRFix " RLRFIX_VERSION " | fps enabled=%d target=%s | ultrawide enabled=%d pillarbox=%d horplus=%d fovmul=%.2f",
         cfg.fpsEnabled, target.c_str(), cfg.uwEnabled, cfg.removePillarbox, cfg.horPlusFov, cfg.fovMultiplier);

    auto img = rlr::DescribeImage(reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)));
    if (!img) { RLOG("cannot parse main module headers - aborting"); return 0; }
    rlrfix::Intro intro;
    intro.Init(*img, cfg);  // before the game boots

    // Wait until the game has started and created its window.
    for (int i = 0; i < 1200 && !rlr::FindGameWindow(); ++i) Sleep(250);
    Sleep(static_cast<DWORD>(cfg.startDelayMs));

    rlrfix::Ultrawide ultrawide;
    ultrawide.Init(*img, cfg);

    rlrfix::Framerate framerate;
    const bool fpsOn = cfg.fpsEnabled && framerate.Init(*img, cfg);

    rlrfix::Results results;
    const bool resultsOn = fpsOn && results.Init(*img, cfg);

    rlrfix::Interpolation interpolation;
    const bool interpOn = interpolation.Init(*img, cfg);

    rlrfix::Movie movie;
    const bool movieOn = movie.Init(*img, cfg);

    rlrfix::PostFx postfx;
    postfx.Init(*img, cfg);  // works from the game's frame thread; nothing to tick

    if (!fpsOn && !interpOn && !movieOn) return 0;
    for (;;) {
        Sleep(50);
        if (fpsOn) {
            // The results screen breaks above 60 FPS (see results.h): cap it while it runs.
            framerate.SetTemporaryCap(resultsOn && results.Active() ? 60.f : 0.f);  // logged on change
            framerate.Tick();
        }
        if (interpOn) interpolation.Tick();
        if (movieOn) movie.Tick();
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        DisableThreadLibraryCalls(module);
        if (HANDLE t = CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
