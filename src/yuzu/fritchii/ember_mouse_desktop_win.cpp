// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

// The Windows side of mouse and keyboard play, ported from mc_run() of the ZeldaMouse helper
// (helper/mouse_capture.h, MIT: LICENSES/MIT-MouseCamera.txt).

#include "yuzu/fritchii/ember_mouse_desktop.h"

#include <windows.h>

#include <mmsystem.h>

namespace Ember {

struct Desktop::Own {
    std::function<void(int, int)> moved;
    HANDLE timer{};
    HWND raw_window{};
    bool held{}, registered{}, have_absolute{};
    LONG absolute_x{}, absolute_y{};

    void Read(LPARAM l) {
        RAWINPUT raw;
        UINT size = sizeof(raw);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(l), RID_INPUT, &raw, &size,
                            sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1) ||
            raw.header.dwType != RIM_TYPEMOUSE || !held) {
            return;
        }
        const RAWMOUSE& m = raw.data.mouse;
        LONG dx = m.lLastX, dy = m.lLastY;
        if (m.usFlags & MOUSE_MOVE_ABSOLUTE) { // tablets, remote desktops and virtual machines
            const bool desktop = m.usFlags & MOUSE_VIRTUAL_DESKTOP;
            const LONG x =
                MulDiv(dx, GetSystemMetrics(desktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN), 65535);
            const LONG y =
                MulDiv(dy, GetSystemMetrics(desktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN), 65535);
            dx = have_absolute ? x - absolute_x : 0;
            dy = have_absolute ? y - absolute_y : 0;
            absolute_x = x;
            absolute_y = y;
            have_absolute = true;
        }
        if (dx != 0 || dy != 0) moved(dx, dy);
    }
};

namespace {

HWND Window(WindowId window) {
    return reinterpret_cast<HWND>(window);
}
HWND Root(HWND window) {
    return window ? GetAncestor(window, GA_ROOT) : nullptr;
}

} // Anonymous namespace

Desktop::Desktop(std::function<void(int, int)> moved) : own{std::make_unique<Own>()} {
    own->moved = std::move(moved);
    // The emulator keeps every core busy. This loop mostly sleeps, so it may come first when due.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    timeBeginPeriod(1);
    own->timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_ALL_ACCESS);
    own->raw_window = CreateWindowExW(0, L"Message", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                      GetModuleHandleW(nullptr), nullptr);
}

Desktop::~Desktop() {
    Hold(std::nullopt);
    if (own->raw_window) DestroyWindow(own->raw_window);
    if (own->timer) CloseHandle(own->timer);
    timeEndPeriod(1);
}

void Desktop::Wait(bool held) {
    // While the game has the mouse: twice in a millisecond, and with every movement.
    LARGE_INTEGER due;
    due.QuadPart = -5000;
    if (!held) {
        Sleep(20);
    } else if (own->timer && SetWaitableTimer(own->timer, &due, 0, nullptr, nullptr, FALSE)) {
        MsgWaitForMultipleObjects(1, &own->timer, FALSE, 5, QS_RAWINPUT);
    } else {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 1, QS_RAWINPUT);
    }
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        if (m.message == WM_INPUT) own->Read(m.lParam);
        DispatchMessageW(&m);
    }
}

bool Desktop::DownAt(int code) {
    return GetAsyncKeyState(code) < 0;
}

bool Desktop::Down(Key key) {
    switch (key) {
    case Key::Alt: return DownAt(VK_MENU);
    case Key::Ctrl: return DownAt(VK_CONTROL);
    case Key::Shift: return DownAt(VK_SHIFT);
    case Key::Esc: return DownAt(VK_ESCAPE);
    case Key::Up: return DownAt(VK_UP);
    case Key::Right: return DownAt(VK_RIGHT);
    case Key::Down: return DownAt(VK_DOWN);
    case Key::Left: return DownAt(VK_LEFT);
    case Key::Enter: return DownAt(VK_RETURN);
    case Key::Faster: return DownAt(VK_F13) || DownAt(VK_PRIOR);
    case Key::Slower: return DownAt(VK_F14) || DownAt(VK_NEXT);
    case Key::Click: // the physical button: GetAsyncKeyState does not know swapped ones
        return DownAt(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON);
    }
    return false;
}

std::optional<Desktop::Rect> Desktop::Place(WindowId window) {
    RECT r;
    if (!window || !GetWindowRect(Window(window), &r)) return std::nullopt;
    return Rect{r.left, r.top, r.right, r.bottom};
}

bool Desktop::InFront(WindowId window) {
    const HWND top = Root(Window(window));
    return top && Root(GetForegroundWindow()) == top && !IsIconic(top);
}

bool Desktop::InMenu(WindowId window) {
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return GetGUIThreadInfo(GetWindowThreadProcessId(Root(Window(window)), nullptr), &info) &&
           (info.flags & (GUI_INMENUMODE | GUI_INMOVESIZE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE));
}

int Desktop::Dpi(WindowId window) {
    return static_cast<int>(GetDpiForWindow(Root(Window(window))));
}

std::optional<Desktop::Point> Desktop::Pointer() {
    POINT p;
    if (!GetCursorPos(&p)) return std::nullopt;
    return Point{p.x, p.y};
}

void Desktop::Hold(const std::optional<Rect>& picture) {
    RAWINPUTDEVICE mouse{.usUsagePage = 1, .usUsage = 2, .dwFlags = 0, .hwndTarget = own->raw_window};
    if (!picture) {
        if (!own->held) return;
        own->held = false;
        ClipCursor(nullptr);
        if (own->registered) {
            mouse.dwFlags = RIDEV_REMOVE;
            mouse.hwndTarget = nullptr;
            RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
            own->registered = false;
        }
        return;
    }
    if (!own->held) {
        own->held = true;
        own->have_absolute = false;
        // No RIDEV_INPUTSINK: Windows itself ends it when another program is in front.
        own->registered = RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    }
    // Windows drops the clip by itself, for example when another window was in front.
    const LONG x = (picture->left + picture->right) / 2, y = (picture->top + picture->bottom) / 2;
    const RECT middle{x, y, x + 1, y + 1};
    RECT clip;
    if (!GetClipCursor(&clip) || !EqualRect(&clip, &middle)) ClipCursor(&middle);
}

int KeyCodeAt(int place) {
    return static_cast<int>(
        MapVirtualKeyExW(static_cast<UINT>(place), MAPVK_VSC_TO_VK_EX, GetKeyboardLayout(0)));
}

int CharacterAt(int place) {
    const int key = KeyCodeAt(place);
    if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z')) return key;
    return static_cast<int>(MapVirtualKeyExW(static_cast<UINT>(key), MAPVK_VK_TO_CHAR,
                                             GetKeyboardLayout(0)) &
                            0xFFFF);
}

u32 Milliseconds() {
    return GetTickCount();
}

} // namespace Ember
