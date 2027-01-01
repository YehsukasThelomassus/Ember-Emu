// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

#include "yuzu/fritchii/ember_mouse_input.h"

#include <optional>

#include <mmsystem.h>

namespace Ember {

using namespace Common::MousePlay;

namespace {

bool Down(int key) {
    return GetAsyncKeyState(key) < 0;
}

/// The physical button for the left click (GetAsyncKeyState does not know swapped buttons).
int LeftButton() {
    return GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
}

} // Anonymous namespace

MouseInput::MouseInput(Keys keys_, const MouseOverlay::Keys& names, int level,
                       bool acceleration, Events events_)
    : keys{keys_}, events{std::move(events_)}, overlay{names} {
    helper.level = level;
    helper.mc_accel = acceleration;
    helper.message = [this](const std::string& text, int bars, u32 ms) {
        RECT r = rect;
        if (list ? GetWindowRect(list, &r) : have_rect) overlay.Message(text, bars, ms, r);
    };
    helper.save = [this] { events.changed(helper.level, helper.mc_accel); };
    helper.close_emulator = [this](bool ask) { events.close(ask); };
    thread = std::thread{[this] { Run(); }};
}

MouseInput::~MouseInput() {
    stop = true;
    thread.join();
}

void MouseInput::SetHost(const Host& now) {
    std::scoped_lock lock{mutex};
    host = now;
}

void MouseInput::SetFeel(int level, bool acceleration) {
    std::scoped_lock lock{mutex};
    feel = {level, acceleration};
}

void MouseInput::ToggleFree() {
    toggle = true;
}

void MouseInput::NewGame() {
    new_game = true;
}

void MouseInput::Say(const std::string& text, DWORD ms) {
    HWND picture;
    double aspect;
    {
        std::scoped_lock lock{mutex};
        picture = host.picture;
        aspect = host.aspect;
    }
    RECT r;
    if (!picture || !GetWindowRect(picture, &r) || r.right - r.left < 64) return;
    Rect fit;
    mc_fit_aspect({r.left, r.top, r.right, r.bottom}, aspect, fit);
    overlay.Message(text, -1, ms, {fit.left, fit.top, fit.right, fit.bottom});
}

/// A menu of the window, or the window being moved or resized by its frame.
bool MouseInput::InMenu(HWND top) const {
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return GetGUIThreadInfo(GetWindowThreadProcessId(top, nullptr), &info) &&
           (info.flags & (GUI_INMENUMODE | GUI_INMOVESIZE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE));
}

void MouseInput::Capture(bool on) {
    RAWINPUTDEVICE mouse{.usUsagePage = 1, .usUsage = 2, .dwFlags = 0, .hwndTarget = raw_window};
    if (on == active) {
        if (on) { // Windows drops the clip by itself, for example when another window was in front
            const LONG x = (rect.left + rect.right) / 2, y = (rect.top + rect.bottom) / 2;
            const RECT middle{x, y, x + 1, y + 1};
            RECT clip;
            if (!GetClipCursor(&clip) || !EqualRect(&clip, &middle)) ClipCursor(&middle);
        }
        return;
    }
    active = on;
    SetCaptured(on);
    if (on) {
        // No RIDEV_INPUTSINK: Windows itself ends it when another program is in front.
        registered = RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
        have_absolute = false;
        moved_x = moved_y = 0;
        StopPointer();
        Capture(true);
    } else {
        ClipCursor(nullptr);
        if (registered) {
            mouse.dwFlags = RIDEV_REMOVE;
            mouse.hwndTarget = nullptr;
            RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
            registered = false;
        }
        StopPointer();
        SetOverride(std::nullopt);
    }
    events.captured(on);
}

void MouseInput::ReadRaw(LPARAM l) {
    RAWINPUT raw;
    UINT size = sizeof(raw);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(l), RID_INPUT, &raw, &size,
                        sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1) ||
        raw.header.dwType != RIM_TYPEMOUSE || !active) {
        return;
    }
    const RAWMOUSE& m = raw.data.mouse;
    LONG dx = m.lLastX, dy = m.lLastY;
    if (m.usFlags & MOUSE_MOVE_ABSOLUTE) { // tablets, remote desktops and virtual machines
        const bool desktop = m.usFlags & MOUSE_VIRTUAL_DESKTOP;
        const LONG x = MulDiv(dx, GetSystemMetrics(desktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN), 65535);
        const LONG y = MulDiv(dy, GetSystemMetrics(desktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN), 65535);
        dx = have_absolute ? x - absolute_x : 0;
        dy = have_absolute ? y - absolute_y : 0;
        absolute_x = x;
        absolute_y = y;
        have_absolute = true;
    }
    if (dx == 0 && dy == 0) {
        return;
    }
    auto [x, y] = mover.Move(dx, dy, helper.level, helper.mc_accel, rect.right - rect.left, dpi);
    if (invert) y = -y;
    moved_x += x;
    moved_y += y;
    MovePointer(x, y);
    // The camera patch's own degrees, so that an aim turns as far as the camera does.
    TurnAim(x * 0.15 * aim_speed, y * 0.13 * aim_speed);
}

Input MouseInput::ReadKeys(const Host& h, u32 now) {
    const PadSeen pad = ReadPad();
    Input in;
    in.active = true;
    in.now = now;
    in.alt = Down(VK_MENU);
    in.ctrl = Down(VK_CONTROL);
    in.shift = Down(VK_SHIFT);
    in.pad = pad.pad;
    if (h.keys_are_game) { // the keyboard: one button may have a second key, and Alt+Tab is no Tab
        if (h.second_a && Down(keys.f)) in.pad |= PadA;
        if (in.alt) in.pad = 0;
    } else if (in.pad & PadA) {
        // An analog keyboard in its game profile sends Shift only as the gamepad's A, so Shift+Esc
        // would arrive as Esc alone.
        in.shift = true;
    }
    // Y from the left click means A in conversations; Y from a controller stays Y.
    if (Down(LeftButton())) left_seen = now ? now : 1;
    if (pad.attack && !attack_was) attack_is_click = left_seen && now - left_seen < 150;
    attack_was = pad.attack;
    in.click = pad.attack && attack_is_click;
    in.aim_held = pad.aim;
    in.esc = Down(VK_ESCAPE);
    in.up = Down(VK_UP);
    in.right = Down(VK_RIGHT);
    in.down = Down(VK_DOWN);
    in.left = Down(VK_LEFT);
    in.enter = Down(VK_RETURN);
    in.speed_key = Down(VK_F13) || Down(VK_PRIOR);
    in.accel_key = Down(VK_F14) || Down(VK_NEXT);
    in.help_key = Down(keys.k);
    in.letters = Down(keys.w) || Down(keys.a) || Down(keys.s) || Down(keys.d);
    in.pad_used = pad.used;
    in.pad_packet = pad.packet;
    in.keys_are_game = h.keys_are_game;
    in.talk_keys = h.talk_keys;
    return in;
}

/// Who is in front, and where the picture is.
void MouseInput::Look(u32 now) {
    Host h;
    {
        std::scoped_lock lock{mutex};
        h = host;
        if (feel) {
            helper.level = feel->first;
            helper.mc_accel = feel->second;
            feel.reset();
        }
    }
    invert = h.invert;
    aim_speed = h.aim_speed;
    const HWND front = GetForegroundWindow(), root = front ? GetAncestor(front, GA_ROOT) : nullptr;
    const HWND top = h.picture ? GetAncestor(h.picture, GA_ROOT) : nullptr;
    const bool focused = top && root == top && !IsIconic(top);
    if (focused && (top != rect_of || now - rect_time > 200)) {
        RECT r;
        have_rect = GetWindowRect(h.picture, &r) && r.right - r.left >= 64 && r.bottom - r.top >= 36;
        if (have_rect) {
            Rect fit;
            mc_fit_aspect({r.left, r.top, r.right, r.bottom}, h.aspect, fit);
            rect = {fit.left, fit.top, fit.right, fit.bottom};
            dpi = static_cast<int>(GetDpiForWindow(top));
        }
        rect_of = top;
        rect_time = now;
    }
    if (!focused) rect_of = nullptr;
    POINT pt{};
    const bool over = have_rect && GetCursorPos(&pt) && PtInRect(&rect, pt);
    if (toggle.exchange(false)) {
        freed = active;
    } else if (freed && focused && h.allowed && over && Down(LeftButton()) && !InMenu(top)) {
        freed = false; // a click on the picture takes the mouse again
    }
    Capture(capture_step(active, {.focused = focused,
                                  .have_rect = have_rect,
                                  .allowed = h.allowed && !(focused && InMenu(top)),
                                  .pointer_in_picture = over,
                                  .freed = freed}));
    list = h.list;
    helper.list_step(Down(VK_ESCAPE), h.list && root == h.list && h.talk_keys, now);
}

void MouseInput::Run() {
    SetThreadDescription(GetCurrentThread(), L"EmberMouse");
    // The emulator keeps every core busy. This loop mostly sleeps, so it may come first when due.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    timeBeginPeriod(1);
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                TIMER_ALL_ACCESS);
    raw_window = CreateWindowExW(0, L"Message", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
    LARGE_INTEGER frequency, last{};
    QueryPerformanceFrequency(&frequency);
    while (!stop) {
        // While the game has the mouse: twice in a millisecond, and with every movement.
        LARGE_INTEGER due;
        due.QuadPart = -5000;
        if (!active) {
            Sleep(20);
        } else if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
            MsgWaitForMultipleObjects(1, &timer, FALSE, 5, QS_RAWINPUT);
        } else {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 1, QS_RAWINPUT);
        }
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_INPUT) ReadRaw(m.lParam);
            DispatchMessageW(&m);
        }
        const u32 now = GetTickCount();
        if (new_game.exchange(false)) {
            helper.NewGame();
            freed = false;
        }
        const auto ctx = ReadCtx();
        helper.ctx_step(ctx ? &*ctx : nullptr, now);
        Look(now);

        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        const double dt = static_cast<double>(q.QuadPart - last.QuadPart) /
                          static_cast<double>(frequency.QuadPart);
        last = q;
        if (!active) {
            helper.zm_tick({.now = now});
            overlay.Show({});
            continue;
        }
        Host h;
        {
            std::scoped_lock lock{mutex};
            h = host;
        }
        Input in = ReadKeys(h, now);
        in.dx = std::exchange(moved_x, 0);
        in.dy = std::exchange(moved_y, 0);
        in.dt = dt;
        in.motion_aim = MotionAim();
        if (in.aim_held && !aim_was) LevelAim();
        aim_was = in.aim_held;
        const auto shot = trigger.Step(h.click_shoots, in.aim_held, in.click, now);
        const bool no_attack = in.click && !shot.click;
        in.click = shot.click;
        helper.zm_tick(in);
        const bool other_y = attack_was && !attack_is_click;
        SetOverride(Override{.stick = helper.stick,
                             .buttons = helper.pad_bits | (other_y && in.talk_keys ? OutY : 0U),
                             .back = helper.back,
                             .replace = in.talk_keys,
                             .let_go = shot.release,
                             .no_attack = no_attack});
        overlay.Show({.active = true,
                      .help = helper.ui_help,
                      .strip = !helper.ui_played,
                      .picture = rect});
    }
    Capture(false);
    helper.zm_tick({.now = GetTickCount()});
    if (raw_window) DestroyWindow(raw_window);
    if (timer) CloseHandle(timer);
    timeEndPeriod(1);
}

} // namespace Ember
