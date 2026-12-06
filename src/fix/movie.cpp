#include "movie.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <utility>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "signatures.h"
#include "win.h"

// Cutscene videos (see docs/TECHNICAL.md).
//  Q   (cover):  in the movie UI node, right before AddImage, rewrite the quad corners of the node's own stack
//                draw descriptor so that — through the widget's world matrix — the image covers the screen.
//                UVs stay 0..1, so there is no distortion. Works per frame (F8 A/B is immediate).
//  NB1 (mask):   while a fullscreen movie is active, hide opaque black full-width bands (~1/16 of the screen
//                height) touching the movie's top/bottom edge, by giving that widget an empty primitive list
//                in the per-widget draw walk. Nothing else is touched; outside movies the hook returns at once.
//                These bands are separate UI widgets drawn over the movie, not part of the video quad: without
//                this, the cover would leave 90 px bars at the top and bottom.
//  HDR:          same cover rule for the HDR composite path (unused with SDR output).

namespace rlrfix {

namespace {

// ---- widget layout (UI layout node "L") ----
constexpr int kLSize = 0xC;      // float w, h (local)
constexpr int kLWorld = 0x60;    // float[16] world matrix (row-major, translation in [12],[13])
constexpr int kLPrims = 0x118;   // primitive list {T* data; ...; u32 count @+0x10}, 32-byte entries, obj @+0x18
constexpr int kLParent = 0x150;
constexpr int kLVisible = 0x128;
constexpr int kPrimColor = 0x78;
constexpr int kDescQuad = 0x70;  // movie node stack draw descriptor (rsp+0x20): quad x0,y0,x1,y1 at rsp+0x70

SafetyHookMid g_hdrHook, g_quadAtFrameHook, g_quadHook, g_drawWalkHook, g_infoHook;
std::atomic<bool> g_active{true};  // F8 A/B
Movie::Fit g_fit = Movie::Fit::Auto;
float g_maxCrop = 0.0625f;
bool g_maskRemove = true, g_maskAggressive = false, g_diag = false;
Config g_cfg;
rlr::KeyEdge g_toggleKey;
HWND g_hwnd = nullptr;
std::atomic<float> g_winW{0.f}, g_winH{0.f};

// movie state shared between the movie node hook and the draw-walk hook (UI build thread)
std::atomic<ULONGLONG> g_movieTick{0};
std::atomic<uint8_t*> g_movieL{nullptr};
std::atomic<void*> g_imagePrimVt{nullptr};
constexpr int kMaxAncestors = 16;
uint8_t* g_ancestors[kMaxAncestors]{};
std::atomic<int> g_ancestorCount{0};
std::atomic<float> g_movieY0{0.f}, g_movieY1{0.f}, g_movieW{0.f};  // movie screen rect before our change
alignas(16) uint8_t g_emptyPrims[32]{};

// diagnostics
std::mutex g_logMutex;
uint8_t* g_loggedL[300]{};
int g_loggedCount = 0;
struct Seen { std::atomic<uint32_t> a{0}, b{0}, c{0}, d{0}; };
Seen g_seenHdr, g_seenQuad, g_seenInfo;

uint32_t Bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
bool Changed(Seen& s, float a, float b, float c, float d) {
    const bool ca = s.a.exchange(Bits(a)) != Bits(a);
    const bool cb = s.b.exchange(Bits(b)) != Bits(b);
    const bool cc = s.c.exchange(Bits(c)) != Bits(c);
    const bool cd = s.d.exchange(Bits(d)) != Bits(d);
    return ca || cb || cc || cd;
}
Movie::Fit CurrentFit() { return g_active ? g_fit : Movie::Fit::Off; }
bool MovieActive() { return GetTickCount64() - g_movieTick.load(std::memory_order_relaxed) < 250; }

// Screen-space axis-aligned transform of a widget: X = tx + x*sx, Y = ty + y*sy. False if rotated/sheared.
bool ReadWorld(const uint8_t* worldPtr, float& sx, float& sy, float& tx, float& ty) {
    float M[16];
    if (!rlr::SafeCopy(M, worldPtr, sizeof(M))) return false;
    sx = M[0]; sy = M[5]; tx = M[12]; ty = M[13];
    if (!(sx > 1e-6f) || !(std::fabs(sy) > 1e-6f)) return false;
    return std::fabs(M[1]) < 1e-3f * sx && std::fabs(M[4]) < 1e-3f * sx;
}

// ---------------------------------------------------------------- Q: cover via quad corners
void PublishMovie(uint8_t* L, float X0, float Y0, float X1, float Y1) {
    if (g_movieL.exchange(L) != L) {
        int n = 0;
        for (uint8_t* p = L; p && n < kMaxAncestors;) {
            uint8_t* parent = nullptr;
            if (!rlr::SafeCopy(&parent, p + kLParent, sizeof(parent)) || !parent) break;
            g_ancestors[n++] = parent;
            p = parent;
        }
        g_ancestorCount = n;
        uint8_t* prims = nullptr;
        uint32_t cnt = 0;
        rlr::SafeCopy(&prims, L + kLPrims, sizeof(prims));
        rlr::SafeCopy(&cnt, L + kLPrims + 0x10, sizeof(cnt));
        uint8_t* obj = nullptr;
        void* vt = nullptr;
        if (prims && cnt && rlr::SafeCopy(&obj, prims + 0x18, sizeof(obj)) && obj && rlr::SafeCopy(&vt, obj, sizeof(vt)))
            g_imagePrimVt = vt;
        if (g_diag) RLOG("movie: fullscreen movie widget L=%p, %d ancestors, image prim vt=%p", L, n, g_imagePrimVt.load());
    }
    g_movieY0 = Y0;
    g_movieY1 = Y1;
    g_movieW = X1 - X0;
    g_movieTick = GetTickCount64();
}

void OnQuad(uint8_t* L, uint8_t* rsp, const char* tag) {
    float q[4];
    float sx, sy, tx, ty;
    if (!L || !rlr::SafeCopy(q, rsp + kDescQuad, sizeof(q)) || !ReadWorld(L + kLWorld, sx, sy, tx, ty)) return;
    const float W = g_winW.load(), H = g_winH.load();
    const float X0 = tx + q[0] * sx, X1 = tx + q[2] * sx;
    const float Ya = ty + q[1] * sy, Yb = ty + q[3] * sy;
    const float Y0 = (std::min)(Ya, Yb), Y1 = (std::max)(Ya, Yb);
    const Movie::Rect scr{X0, Y0, X1 - X0, Y1 - Y0};
    Movie::Rect out, probe;
    const bool change = Movie::ComputeFit(scr, W, H, CurrentFit(), g_maxCrop, out);
    const bool fullscreen = change || Movie::ComputeFit(scr, W, H, Movie::Fit::Cover, 1.f, probe) ||
                            (scr.w >= 0.98f * W && scr.h >= 0.98f * H);

    if (g_diag && Changed(g_seenQuad, X0, Y0, X1, Y1))
        RLOG("movie[%s] L=%p quad=(%.1f,%.1f)-(%.1f,%.1f) world s=(%.4f,%.4f) t=(%.1f,%.1f) screen=(%.1f,%.1f %.1fx%.1f) "
             "win=%.0fx%.0f -> %s",
             tag, L, q[0], q[1], q[2], q[3], sx, sy, tx, ty, X0, Y0, scr.w, scr.h, W, H, change ? "cover" : "unchanged");

    if (fullscreen) PublishMovie(L, X0, Y0, X1, Y1);
    if (!change) return;
    float lx0 = (out.x - tx) / sx, lx1 = (out.x + out.w - tx) / sx;
    float ly0 = (out.y - ty) / sy, ly1 = (out.y + out.h - ty) / sy;
    if (sy < 0.f) std::swap(ly0, ly1);
    const float nq[4] = {lx0, ly0, lx1, ly1};
    rlr::SafeCopy(rsp + kDescQuad, nq, sizeof(nq));
}
void OnQuadAtFrame(safetyhook::Context& ctx) {
    OnQuad(reinterpret_cast<uint8_t*>(ctx.r15), reinterpret_cast<uint8_t*>(ctx.rsp), "webm@frame");
}
void OnQuadWebm(safetyhook::Context& ctx) {
    uint8_t* L = nullptr;
    rlr::SafeCopy(&L, reinterpret_cast<void*>(ctx.rdi), sizeof(L));
    OnQuad(L, reinterpret_cast<uint8_t*>(ctx.rsp), "webm");
}

// ---------------------------------------------------------------- NB1: mask suppression in the draw walk
bool IsOpaqueBlack(const uint8_t* obj) {
    uint8_t c[4];
    if (!rlr::SafeCopy(c, obj + kPrimColor, 4)) return false;
    // byte order unknown (RGBA or ARGB): accept alpha in the first or the last byte
    const bool a3 = c[3] >= 0xF0 && c[0] <= 8 && c[1] <= 8 && c[2] <= 8;
    const bool a0 = c[0] >= 0xF0 && c[1] <= 8 && c[2] <= 8 && c[3] <= 8;
    return a3 || a0;
}

void LogWidget(uint8_t* L, float X0, float Y0, float w, float h, uint32_t cnt, const uint8_t* prims, bool hidden) {
    std::lock_guard lock(g_logMutex);
    for (int i = 0; i < g_loggedCount; ++i)
        if (g_loggedL[i] == L) return;
    if (g_loggedCount >= 300) return;
    g_loggedL[g_loggedCount++] = L;
    char desc[256] = {};
    int pos = 0;
    for (uint32_t k = 0; prims && k < cnt && k < 4 && pos < 200; ++k) {
        uint8_t* obj = nullptr;
        void* vt = nullptr;
        uint32_t color = 0;
        if (!rlr::SafeCopy(&obj, prims + k * 32 + 0x18, sizeof(obj)) || !obj) continue;
        rlr::SafeCopy(&vt, obj, sizeof(vt));
        rlr::SafeCopy(&color, obj + kPrimColor, 4);
        pos += snprintf(desc + pos, sizeof(desc) - pos, " [vt=%p color=%08X]", vt, color);
    }
    uint32_t vis = 0;
    rlr::SafeCopy(&vis, L + kLVisible, 4);
    RLOG("movie-walk L=%p rect=(%.1f,%.1f %.1fx%.1f) vis=%u prims=%u%s%s", L, X0, Y0, w, h, vis, cnt, desc,
         hidden ? " -> HIDDEN" : "");
}

void OnDrawWalk(safetyhook::Context& ctx) {
    if (!MovieActive()) return;  // cheap exit outside cutscenes
    auto* L = reinterpret_cast<uint8_t*>(ctx.rbx);
    if (!L || L == g_movieL.load()) return;
    const int na = g_ancestorCount.load();
    for (int i = 0; i < na; ++i)
        if (g_ancestors[i] == L) return;
    float sz[2], sx, sy, tx, ty;
    if (!rlr::SafeCopy(sz, L + kLSize, 8) || !ReadWorld(reinterpret_cast<uint8_t*>(ctx.rax), sx, sy, tx, ty)) return;
    const float X0 = tx, w = sz[0] * sx;
    const float Ya = ty, Yb = ty + sz[1] * sy;
    const float Y0 = (std::min)(Ya, Yb), h = std::fabs(sz[1] * sy);
    const float W = g_winW.load(), H = g_winH.load();
    auto* list = reinterpret_cast<uint8_t*>(ctx.r8);
    uint8_t* prims = nullptr;
    uint32_t cnt = 0;
    rlr::SafeCopy(&prims, list, sizeof(prims));
    rlr::SafeCopy(&cnt, list + 0x10, sizeof(cnt));

    bool hide = false;
    if (g_active && g_maskRemove && cnt > 0 && prims && H > 0.f) {
        const bool wide = w >= 0.98f * (std::min)(W, g_movieW.load());
        const bool bandHeight = h >= 0.05f * H && h <= 0.075f * H;
        const bool atEdge = std::fabs(Y0 - g_movieY0.load()) <= 2.f || std::fabs(Y0 + h - g_movieY1.load()) <= 2.f;
        uint32_t vis = 0;
        rlr::SafeCopy(&vis, L + kLVisible, 4);
        if (wide && bandHeight && atEdge && vis > 0) {
            hide = true;
            void* imgVt = g_imagePrimVt.load();
            for (uint32_t k = 0; k < cnt && hide; ++k) {
                uint8_t* obj = nullptr;
                void* vt = nullptr;
                if (!rlr::SafeCopy(&obj, prims + k * 32 + 0x18, sizeof(obj)) || !obj || !rlr::SafeCopy(&vt, obj, sizeof(vt))) {
                    hide = false;
                    break;
                }
                if (!g_maskAggressive && vt != imgVt) hide = false;
                if (hide && !IsOpaqueBlack(obj)) hide = false;
            }
        }
    }
    if (g_diag && (Y0 < 100.f || Y0 + h > H - 100.f || w >= 0.98f * W)) LogWidget(L, X0, Y0, w, h, cnt, prims, hide);
    if (hide) ctx.r8 = reinterpret_cast<uintptr_t>(g_emptyPrims);
}

// ---------------------------------------------------------------- HDR path
void OnHdrRect(safetyhook::Context& ctx) {
    float r[4];
    if (!rlr::SafeCopy(r, reinterpret_cast<void*>(ctx.rax), sizeof(r))) return;
    const float W = ctx.xmm2.f32[2], H = ctx.xmm2.f32[3];
    Movie::Rect out;
    const bool change = Movie::ComputeFit({r[0], r[1], r[2], r[3]}, W, H, CurrentFit(), g_maxCrop, out);
    if (g_diag && Changed(g_seenHdr, r[0], r[1], r[2], r[3]))
        RLOG("movie[HDR] rect=(%.1f,%.1f %.1fx%.1f) screen=%.0fx%.0f -> %s", r[0], r[1], r[2], r[3], W, H,
             change ? "cover" : "unchanged");
    if (!change) return;
    ctx.xmm0.f32[0] = -out.x / out.w;
    ctx.xmm0.f32[1] = -out.y / out.h;
    ctx.xmm0.f32[2] = W / out.w;
    ctx.xmm0.f32[3] = H / out.h;
}

void OnMovieInfo(safetyhook::Context& ctx) {
    uint32_t wh[2];
    if (!rlr::SafeCopy(wh, reinterpret_cast<uint8_t*>(ctx.r12) + 0x114, 8)) return;
    if (Changed(g_seenInfo, float(wh[0]), float(wh[1]), 0, 0)) {
        RLOG("movie: sequencer video %ux%u", wh[0], wh[1]);
        std::lock_guard lock(g_logMutex);
        g_loggedCount = 0;  // allow a fresh widget dump for each new video
    }
}

}  // namespace

bool Movie::ComputeFit(const Rect& in, float W, float H, Fit mode, float maxCrop, Rect& out) {
    out = in;
    if (mode == Fit::Off || !(in.w > 1.f) || !(in.h > 1.f) || !(W > 1.f) || !(H > 1.f)) return false;
    // Fullscreen videos only: centred (1%) and touching the screen on at least one axis.
    const bool centred = std::fabs(in.x + in.w * 0.5f - W * 0.5f) <= 0.01f * W &&
                         std::fabs(in.y + in.h * 0.5f - H * 0.5f) <= 0.01f * H;
    const bool touches = in.w >= 0.98f * W || in.h >= 0.98f * H;
    if (!centred || !touches) return false;
    const float k = (std::max)(W / in.w, H / in.h);
    const float nw = in.w * k, nh = in.h * k;
    if (std::fabs(nw - in.w) < 0.5f && std::fabs(nh - in.h) < 0.5f) return false;  // already covers
    const float cropSide = (1.f - (std::min)(W / nw, H / nh)) * 0.5f;
    if (mode == Fit::Auto && cropSide > maxCrop + 1e-4f) return false;
    out = {(W - nw) * 0.5f, (H - nh) * 0.5f, nw, nh};
    return true;
}

bool Movie::Init(const rlr::ImageInfo& img, const Config& cfg) {
    g_cfg = cfg;
    g_toggleKey.SetKey(cfg.movieToggleKey);
    if (!cfg.movieEnabled) { RLOG("movie: disabled in ini"); return false; }
    g_fit = cfg.movieFit == 2 ? Fit::Cover : (cfg.movieFit == 0 ? Fit::Off : Fit::Auto);
    g_maxCrop = cfg.movieMaxCrop;
    g_maskRemove = cfg.movieMaskRemove;
    g_maskAggressive = cfg.movieMaskAggressive;
    g_diag = cfg.movieDiagnostics;
    auto res = [&](const char* n) { return rlr::Resolve(img, *rlr::FindSigDef(n)); };
    const auto h = res("movie.hdr_rect"), qa = res("movie.quad_atframe"), q = res("movie.quad"),
               dw = res("movie.draw_walk"), i = res("movie.info");
    if (h.ok()) g_hdrHook = safetyhook::create_mid(h.address, OnHdrRect);
    if (qa.ok()) g_quadAtFrameHook = safetyhook::create_mid(qa.address, OnQuadAtFrame);
    if (q.ok()) g_quadHook = safetyhook::create_mid(q.address, OnQuadWebm);
    if (dw.ok()) g_drawWalkHook = safetyhook::create_mid(dw.address, OnDrawWalk);
    if (g_diag && i.ok()) g_infoHook = safetyhook::create_mid(i.address, OnMovieInfo);
    RLOG("movie: hooks hdr=%s quad@frame=%s quad=%s drawWalk=%s info=%s | fit=%d maxCrop=%.4f mask=%d aggressive=%d key %#x",
         g_hdrHook ? "ok" : "FAILED", g_quadAtFrameHook ? "ok" : "FAILED", g_quadHook ? "ok" : "FAILED",
         g_drawWalkHook ? "ok" : "FAILED", g_infoHook ? "ok" : "off", cfg.movieFit, g_maxCrop, g_maskRemove,
         g_maskAggressive, cfg.movieToggleKey);
    return g_quadAtFrameHook || g_quadHook || g_hdrHook;
}

void Movie::Tick() {
    // Game window size. The foreground window of this process is authoritative; the last known / largest
    // window is only a fallback while the game is unfocused (caching the largest window once could lock onto
    // another window of the process and silently disable the cover).
    if (HWND fg = rlr::ForegroundGameWindow()) g_hwnd = fg;
    else if (!g_hwnd || !IsWindow(g_hwnd)) g_hwnd = rlr::FindGameWindow();
    RECT cr{};
    if (g_hwnd && GetClientRect(g_hwnd, &cr) && cr.right > 0 && cr.bottom > 0) {
        static HWND loggedHwnd = nullptr;
        static RECT loggedRect{};
        if (g_hwnd != loggedHwnd || cr.right != loggedRect.right || cr.bottom != loggedRect.bottom) {
            wchar_t cls[64] = L"";
            GetClassNameW(g_hwnd, cls, static_cast<int>(std::size(cls)));
            RLOG("movie: game window %p class '%ls' client %ldx%ld", static_cast<void*>(g_hwnd), cls, cr.right, cr.bottom);
            loggedHwnd = g_hwnd;
            loggedRect = cr;
        }
        g_winW = float(cr.right);
        g_winH = float(cr.bottom);
    }
    if (g_toggleKey.Pressed()) {
        g_active = !g_active;
        RLOG("movie: cover+mask %s", g_active ? "ON" : "OFF (vanilla)");
    }
}

}  // namespace rlrfix
