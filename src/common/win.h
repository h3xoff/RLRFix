#pragma once
// Small Win32 helpers.
#include <windows.h>

#include <string>

namespace rlr {

// Directory (with trailing separator) of the given module.
std::wstring ModuleDir(HMODULE module);

// The foreground window, if it is a main window of this process (visible, unowned, not a tool window,
// client area > 320x200); otherwise nullptr.
HWND ForegroundGameWindow();

// The game's main window: the foreground window when it belongs to this process, otherwise the largest
// main window of this process (same rules as above), or nullptr.
HWND FindGameWindow();

// Refresh rate (Hz) of the monitor that shows `window`, or 0 if it cannot be read.
int DisplayRefreshRate(HWND window);

// True when a window of the current process is the foreground window.
bool GameHasFocus();

// Rising-edge detector for a virtual key. Only reports presses while the game has focus (hotkeys pressed in
// other applications are ignored) and without Ctrl/Alt/Shift/Win held (those combinations usually belong to
// overlays such as Alt+F9/Alt+F10). vk == 0 disables it.
class KeyEdge {
public:
    explicit KeyEdge(int vk = 0) : vk_(vk) {}
    void SetKey(int vk) { vk_ = vk; down_ = false; }
    bool Pressed();

private:
    int vk_;
    bool down_ = false;
};

}  // namespace rlr
