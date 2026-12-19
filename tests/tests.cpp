// Offline tests.
//   rlr_tests --unit            : pattern parser / scanner unit tests
//   rlr_tests --exe <path.exe>  : every signature must resolve to exactly one match in the on-disk game exe,
//                                 and (for this build) to its documented RVA. Run after every game update.
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "pattern.h"
#include "pe_image.h"
#include "signatures.h"
#include "win.h"
#include "config.h"
#include "movie.h"

using namespace rlr;

namespace {
int g_failures = 0;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                              \
        }                                                              \
    } while (0)

void UnitTests() {
    // parsing
    auto p = ParsePattern("48 8B ?? 05");
    CHECK(p.has_value());
    CHECK(p->size() == 4);
    CHECK(p->bytes[0] == 0x48 && p->bytes[1] == 0x8B && p->bytes[3] == 0x05);
    CHECK(p->mask[0] && p->mask[1] && !p->mask[2] && p->mask[3]);
    CHECK(ParsePattern("  aB  cd ").has_value());
    CHECK(!ParsePattern("").has_value());
    CHECK(!ParsePattern("?? ??").has_value());  // all wildcards
    CHECK(!ParsePattern("4").has_value());      // odd token
    CHECK(!ParsePattern("4G").has_value());     // non-hex
    CHECK(!ParsePattern("123").has_value());    // token too long

    // scanning
    const uint8_t buf[] = {0x00, 0x48, 0x8B, 0x11, 0x05, 0x48, 0x8B, 0x22, 0x05, 0x48};
    auto hits = Scan(buf, sizeof(buf), *ParsePattern("48 8B ?? 05"), 10);
    CHECK(hits.size() == 2);
    CHECK(hits.size() == 2 && hits[0] == buf + 1 && hits[1] == buf + 5);
    CHECK(Scan(buf, sizeof(buf), *ParsePattern("48 8B ?? 05"), 1).size() == 1);  // maxHits honoured
    CHECK(Scan(buf, sizeof(buf), *ParsePattern("05 48 8B 33"), 10).empty());
    // leading wildcard + match touching the end of the buffer
    hits = Scan(buf, sizeof(buf), *ParsePattern("?? 05 48"), 10);
    CHECK(hits.size() == 2 && hits[1] == buf + 7);
    CHECK(Scan(buf, 3, *ParsePattern("48 8B ?? 05"), 10).empty());  // buffer shorter than pattern

    // TargetFPS=auto source: refresh rate of the monitor (machine dependent: only sanity-checked)
    const int hz = DisplayRefreshRate(GetDesktopWindow());
    std::printf("display refresh rate: %d Hz\n", hz);
    CHECK(hz >= 0 && hz < 1000);

    // TargetFPS
    auto tf = rlrfix::ParseTargetFps(L" Auto ");
    CHECK(tf && tf->automatic);
    tf = rlrfix::ParseTargetFps(L"144");
    CHECK(tf && !tf->automatic && tf->fps == 144.f);
    tf = rlrfix::ParseTargetFps(L"10");
    CHECK(tf && tf->fps == 20.f);  // engine minimum
    tf = rlrfix::ParseTargetFps(L"0");
    CHECK(tf && !tf->automatic && tf->fps == 0.f);  // unlimited
    CHECK(!rlrfix::ParseTargetFps(L"") && !rlrfix::ParseTargetFps(L"fast") && !rlrfix::ParseTargetFps(L"nan"));

    // ini float lists (FPS presets)
    auto l = rlrfix::ParseFloatList(L" 60, 120,144 , 0,abc,-5,165.5");
    CHECK(l.size() == 5);
    CHECK(l.size() == 5 && l[0] == 60.f && l[1] == 120.f && l[2] == 144.f && l[3] == 0.f && l[4] == 165.5f);
    CHECK(rlrfix::ParseFloatList(L"").empty());
    CHECK(rlrfix::ParseFloatList(L",,").empty());
    CHECK(rlrfix::ParseFloatList(L"nan,inf,60").size() == 1);

    // FPS sanitizing (TargetFPS and presets)
    CHECK(rlrfix::SanitizeFps(0.f) == 0.f);
    CHECK(rlrfix::SanitizeFps(5.f) == 20.f);
    CHECK(rlrfix::SanitizeFps(0.5f) == 20.f);
    CHECK(rlrfix::SanitizeFps(165.f) == 165.f);
    CHECK(rlrfix::SanitizeFps(-3.f) == 0.f);
    CHECK(rlrfix::SanitizeFps(5000.f) == 0.f);
    CHECK(rlrfix::SanitizeFps(std::nanf("")) == 0.f);

    // cutscene fit (3440x1440 screen)
    using M = rlrfix::Movie;
    M::Rect o{};
    // 2560x1200 video fitted to height: 3072x1440 at x=184 -> auto cover (5.35% crop per side <= 6.25%)
    CHECK(M::ComputeFit({184, 0, 3072, 1440}, 3440, 1440, M::Fit::Auto, 0.0625f, o));
    CHECK(std::fabs(o.w - 3440) < 0.5f && std::fabs(o.h - 1612.5f) < 0.5f && std::fabs(o.y + 86.25f) < 0.5f && std::fabs(o.x) < 0.5f);
    // 16:9 video: needs 12.8% crop -> auto leaves it, cover forces it
    CHECK(!M::ComputeFit({440, 0, 2560, 1440}, 3440, 1440, M::Fit::Auto, 0.0625f, o));
    CHECK(M::ComputeFit({440, 0, 2560, 1440}, 3440, 1440, M::Fit::Cover, 0.0625f, o));
    // off / small preview / off-centre / already full-screen
    CHECK(!M::ComputeFit({184, 0, 3072, 1440}, 3440, 1440, M::Fit::Off, 0.0625f, o));
    CHECK(!M::ComputeFit({1320, 495, 800, 450}, 3440, 1440, M::Fit::Cover, 0.0625f, o));
    CHECK(!M::ComputeFit({0, 0, 3072, 1440}, 3440, 1440, M::Fit::Cover, 0.0625f, o));
    CHECK(!M::ComputeFit({0, 0, 3440, 1440}, 3440, 1440, M::Fit::Cover, 0.0625f, o));
    CHECK(!M::ComputeFit({0, 0, 0, 0}, 3440, 1440, M::Fit::Cover, 0.0625f, o));
}

void ExeTests(const std::wstring& path) {
    std::string err;
    auto img = LoadImageFromDisk(path, &err);
    if (!img) {
        std::printf("FAIL cannot load exe: %s\n", err.c_str());
        ++g_failures;
        return;
    }
    std::printf("code section rva %#llx size %#zx\n", static_cast<unsigned long long>(img->code.begin - img->base),
                img->code.size);
    for (const auto& def : AllSignatures()) {
        const auto r = Resolve(*img, def);
        const bool rvaOk = r.rva() == def.knownRva;
        std::printf("%s %-26s matches=%zu rva=%#x known=%#x\n", (r.ok() && rvaOk) ? "ok  " : "FAIL", def.name,
                    r.matches, r.rva(), def.knownRva);
        CHECK(r.ok());
        CHECK(rvaOk);
    }
    // interpolation.cpp reads the manager's ACTIVE-list offsets from the walker's two loads (disp32 at +11/+27).
    if (const auto w = Resolve(*img, *FindSigDef("interp.active_walker")); w.ok()) {
        uint32_t count = 0, data = 0;
        std::memcpy(&count, w.address + 11, sizeof(count));
        std::memcpy(&data, w.address + 27, sizeof(data));
        std::printf("%s interp active list        +%#x/+%#x (known +0xc10/+0xc18)\n",
                    count == 0xC10 && data == 0xC18 ? "ok  " : "FAIL", count, data);
        CHECK(data == count + 8);
        CHECK(count == 0xC10);
    }
    // ...and the world-active flag from interp.world_gate, which must load the same manager global as interp.mgr_ptr.
    const auto g = Resolve(*img, *FindSigDef("interp.world_gate"));
    const auto m = Resolve(*img, *FindSigDef("interp.mgr_ptr"));
    if (g.ok() && m.ok()) {
        int32_t disp = 0;
        uint32_t flag = 0;
        std::memcpy(&disp, g.address + 39, sizeof(disp));
        std::memcpy(&flag, g.address + 45, sizeof(flag));
        const bool same = g.address + 43 + disp == m.address;
        std::printf("%s interp world flag         +%#x same manager %d (known +0x210)\n",
                    flag == 0x210 && same ? "ok  " : "FAIL", flag, same);
        CHECK(same);
        CHECK(flag == 0x210);
    }
    FreeLoadedImage(*img);
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    bool ran = false;
    for (int i = 1; i < argc; ++i) {
        if (std::wcscmp(argv[i], L"--unit") == 0) { UnitTests(); ran = true; }
        else if (std::wcscmp(argv[i], L"--exe") == 0 && i + 1 < argc) { ExeTests(argv[++i]); ran = true; }
    }
    if (!ran) { UnitTests(); ran = true; }
    std::printf(g_failures ? "%d FAILURE(S)\n" : "all tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
