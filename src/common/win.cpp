#include "win.h"

namespace rlr {

std::wstring ModuleDir(HMODULE module) {
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
    std::wstring p(path, n);
    return p.substr(0, p.find_last_of(L"\\/") + 1);
}

namespace {
// A visible, unowned, non-tool top-level window of this process with a real client area (> 320x200).
// Returns its client area (0 if it does not qualify).
LONG MainWindowArea(HWND h) {
    DWORD pid = 0;
    RECT r{};
    if (!h || !GetWindowThreadProcessId(h, &pid) || pid != GetCurrentProcessId() || !IsWindowVisible(h) ||
        GetWindow(h, GW_OWNER) != nullptr || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ||
        !GetClientRect(h, &r) || r.right <= 320 || r.bottom <= 200)
        return 0;
    return r.right * r.bottom;
}
}  // namespace

HWND ForegroundGameWindow() {
    HWND fg = GetForegroundWindow();
    return MainWindowArea(fg) ? fg : nullptr;
}

HWND FindGameWindow() {
    if (HWND fg = ForegroundGameWindow()) return fg;  // the window the player is looking at
    struct Ctx {
        HWND best;
        LONG bestArea;
    } ctx{nullptr, 0};
    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<Ctx*>(lp);
            const LONG area = MainWindowArea(h);
            if (area > c->bestArea) {
                c->best = h;
                c->bestArea = area;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    return ctx.best;
}

int DisplayRefreshRate(HWND window) {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY);
    if (!mon || !GetMonitorInfoW(mon, &mi)) return 0;
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm)) return 0;
    // 0 and 1 mean "hardware default" in DEVMODE, not a real rate
    return dm.dmDisplayFrequency > 1 ? static_cast<int>(dm.dmDisplayFrequency) : 0;
}

bool GameHasFocus() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    return fg && GetWindowThreadProcessId(fg, &pid) && pid == GetCurrentProcessId();
}

bool KeyEdge::Pressed() {
    if (!vk_) return false;
    const bool down = (GetAsyncKeyState(vk_) & 0x8000) != 0;
    // Ctrl/Alt/Shift/Win + key belongs to someone else (e.g. Alt+F9/Alt+F10 overlay shortcuts)
    const bool modifier = ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU) | GetAsyncKeyState(VK_SHIFT) |
                            GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) != 0;
    const bool pressed = down && !down_ && !modifier && GameHasFocus();
    down_ = down;
    return pressed;
}

}  // namespace rlr
