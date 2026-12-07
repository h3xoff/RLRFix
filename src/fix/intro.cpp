#include "intro.h"

#include <windows.h>

#include <cstring>

#include "log.h"
#include "memory.h"
#include "signatures.h"

namespace rlrfix {

namespace {
constexpr size_t kSwitchValue = 0x10;  // bool value inside the engine switch object
// The game writes the switch's default (off) while it starts, after the mod has loaded, so the value is
// re-asserted until well past the boot sequence (one byte read every few milliseconds). In testing the game
// reset it within half a second of the mod loading, seconds before the boot sequence starts.
constexpr ULONGLONG kEnforceMs = 30000;

uint8_t* g_value = nullptr;

DWORD WINAPI EnforceThread(LPVOID) {
    const ULONGLONG end = GetTickCount64() + kEnforceMs;
    int writes = 0;
    while (GetTickCount64() < end) {
        uint8_t cur = 1;
        if (rlr::SafeCopy(&cur, g_value, 1) && cur == 0 && rlr::SafeWrite(g_value, uint8_t{1})) ++writes;
        Sleep(1);
    }
    RLOG("intro: 'nointros' kept on for %llu s (%d write%s)", kEnforceMs / 1000, writes, writes == 1 ? "" : "s");
    return 0;
}
}  // namespace

void Intro::Init(const rlr::ImageInfo& img, const Config& cfg) {
    if (!cfg.skipIntro) return;
    const auto sw = rlr::Resolve(img, *rlr::FindSigDef("intro.nointros"));
    const auto name = rlr::Resolve(img, *rlr::FindSigDef("intro.nointros_name"));
    char text[9]{};
    if (!sw.ok() || !name.ok() || !rlr::SafeCopy(text, name.address, sizeof(text)) ||
        std::memcmp(text, "nointros", sizeof(text)) != 0) {
        RLOG("intro: 'nointros' switch not found (matches=%zu) - startup screens not skipped", sw.matches);
        return;
    }
    g_value = sw.address + kSwitchValue;
    if (HANDLE t = CreateThread(nullptr, 0, EnforceThread, nullptr, 0, nullptr)) {
        CloseHandle(t);
        RLOG("intro: skipping the startup screens ('nointros' switch at rva 0x%x)", sw.rva());
    } else {
        RLOG("intro: cannot start the switch thread - startup screens not skipped");
    }
}

}  // namespace rlrfix
