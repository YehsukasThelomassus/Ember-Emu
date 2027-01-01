// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

#include "yuzu/fritchii/ember_mouse_input.h"

#include <chrono>
#include <utility>

#include "common/thread.h"

namespace Ember {

using namespace Common::MousePlay;

using Key = Desktop::Key;

MouseInput::MouseInput(Keys keys_, const MouseOverlay::Keys& names, int level,
                       bool acceleration, Events events_)
    : keys{keys_}, events{std::move(events_)}, overlay{names} {
    helper.level = level;
    helper.mc_accel = acceleration;
    helper.message = [this](const std::string& text, int bars, u32 ms) {
        const auto place = list        ? desktop->Place(list)
                           : have_rect ? std::optional{rect}
                                       : std::nullopt;
        if (place) overlay.Message(text, bars, ms, *place);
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

void MouseInput::Say(const std::string& text, u32 ms) {
    std::scoped_lock lock{mutex};
    say = {text, ms};
}

void MouseInput::Capture(bool on) {
    if (on == active) {
        if (on) desktop->Hold(rect);
        return;
    }
    active = on;
    SetCaptured(on);
    if (on) {
        moved_x = moved_y = 0;
        StopPointer();
        desktop->Hold(rect);
    } else {
        desktop->Hold(std::nullopt);
        StopPointer();
        SetOverride(std::nullopt);
    }
    events.captured(on);
}

void MouseInput::Moved(int dx, int dy) {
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
    in.alt = desktop->Down(Key::Alt);
    in.ctrl = desktop->Down(Key::Ctrl);
    in.shift = desktop->Down(Key::Shift);
    in.pad = pad.pad;
    if (h.keys_are_game) { // the keyboard: one button may have a second key, and Alt+Tab is no Tab
        if (h.second_a && desktop->DownAt(keys.f)) in.pad |= PadA;
        if (in.alt) in.pad = 0;
    } else {
        in.shift |= ShiftOnPad(pad);
    }
    // Y from the left click means A in conversations; Y from a controller stays Y.
    if (desktop->Down(Key::Click)) left_seen = now ? now : 1;
    if (pad.attack && !attack_was) attack_is_click = left_seen && now - left_seen < 150;
    attack_was = pad.attack;
    in.click = pad.attack && attack_is_click;
    in.aim_held = pad.aim;
    in.esc = desktop->Down(Key::Esc);
    in.up = desktop->Down(Key::Up);
    in.right = desktop->Down(Key::Right);
    in.down = desktop->Down(Key::Down);
    in.left = desktop->Down(Key::Left);
    in.enter = desktop->Down(Key::Enter);
    in.speed_key = desktop->Down(Key::Faster);
    in.accel_key = desktop->Down(Key::Slower);
    in.help_key = desktop->DownAt(keys.k);
    in.letters = desktop->DownAt(keys.w) || desktop->DownAt(keys.a) || desktop->DownAt(keys.s) ||
                 desktop->DownAt(keys.d);
    in.pad_used = pad.used;
    in.pad_packet = pad.packet;
    in.keys_are_game = h.keys_are_game;
    in.talk_keys = h.talk_keys;
    return in;
}

/// Who is in front, and where the picture is.
void MouseInput::Look(u32 now) {
    Host h;
    std::optional<std::pair<std::string, u32>> told;
    {
        std::scoped_lock lock{mutex};
        h = host;
        if (feel) {
            helper.level = feel->first;
            helper.mc_accel = feel->second;
            feel.reset();
        }
        told = std::exchange(say, std::nullopt);
    }
    invert = h.invert;
    aim_speed = h.aim_speed;
    // The picture without its black bars.
    const auto picture = [&]() -> std::optional<Rect> {
        const auto r = desktop->Place(h.picture);
        if (!r || r->right - r->left < 64 || r->bottom - r->top < 36) return std::nullopt;
        Rect fit;
        mc_fit_aspect(*r, h.aspect, fit);
        return fit;
    };
    if (told) {
        if (const auto r = picture()) overlay.Message(told->first, -1, told->second, *r);
    }
    const bool focused = desktop->InFront(h.picture);
    if (focused && (h.picture != rect_of || now - rect_time > 200)) {
        const auto r = picture();
        have_rect = r.has_value();
        if (have_rect) {
            rect = *r;
            dpi = desktop->Dpi(h.picture);
        }
        rect_of = h.picture;
        rect_time = now;
    }
    if (!focused) rect_of = 0;
    const auto pt = have_rect ? desktop->Pointer() : std::nullopt;
    const bool over = pt && pt->x >= rect.left && pt->x < rect.right && pt->y >= rect.top &&
                      pt->y < rect.bottom;
    const bool in_menu = focused && desktop->InMenu(h.picture);
    if (toggle.exchange(false)) {
        freed = active;
    } else if (freed && focused && h.allowed && over && desktop->Down(Key::Click) && !in_menu) {
        freed = false; // a click on the picture takes the mouse again
    }
    Capture(capture_step(active, {.focused = focused,
                                  .have_rect = have_rect,
                                  .allowed = h.allowed && !in_menu,
                                  .pointer_in_picture = over,
                                  .freed = freed}));
    list = h.list;
    helper.list_step(desktop->Down(Key::Esc), h.talk_keys && desktop->InFront(h.list), now);
}

void MouseInput::Run() {
    Common::SetCurrentThreadName("EmberMouse");
    Desktop system{[this](int dx, int dy) { Moved(dx, dy); }};
    desktop = &system;
    auto last = std::chrono::steady_clock::now();
    while (!stop) {
        system.Wait(active);
        const u32 now = Milliseconds();
        if (new_game.exchange(false)) {
            helper.NewGame();
            freed = false;
        }
        const auto ctx = ReadCtx();
        helper.ctx_step(ctx ? &*ctx : nullptr, now);
        Look(now);

        const auto at = std::chrono::steady_clock::now();
        const double dt = std::chrono::duration<double>(at - last).count();
        last = at;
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
        if (in.dx != 0 || in.dy != 0 || in.pad_used || in.click || in.letters || in.esc) used = now;
        overlay.Show({.active = true,
                      .help = helper.ui_help,
                      .strip = !helper.ui_played,
                      .picture = rect,
                      .used = used});
    }
    Capture(false);
    helper.zm_tick({.now = Milliseconds()});
    desktop = nullptr;
}

} // namespace Ember
