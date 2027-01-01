// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-FileCopyrightText: Copyright 2026 windows-pointer-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT AND BSD-3-Clause

// Ported from the ZeldaMouse helper (helper/ZeldaMouse.c, helper/mouse_capture.h), see mouse_play.h.

#include "common/mouse_play.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace Common::MousePlay {
namespace {

/// Pointer speed 1..20 -> pixels moved per mouse count (acceleration off).
constexpr double mc_speed_mult[21] = {0,       1.0 / 32, 1.0 / 16, 1.0 / 8, 2.0 / 8, 3.0 / 8, 4.0 / 8,
                                      5.0 / 8, 6.0 / 8,  7.0 / 8,  1.0,     1.25,    1.5,     1.75,
                                      2.0,     2.25,     2.5,      2.75,    3.0,     3.25,    3.5};

constexpr int MC_WRAP_X = 1024; // game pixels; must match WRAP_X / WRAP_Y in the patch (cave.c)
constexpr int MC_WRAP_Y = 576;

/// Windows' stock curve (SmoothMouseXCurve / SmoothMouseYCurve), 16.16 fixed point.
constexpr std::array<s64, 5> CurveX{0, 0x6e15, 0x14000, 0x3dc29, 0x280000};
constexpr std::array<s64, 5> CurveY{0, 0x111fd, 0x42400, 0x12fc00, 0x1bbc000};

} // Anonymous namespace

double STEP(int level) {
    return mc_speed_mult[std::clamp(level, 0, STAGES - 1) + 3] / 1.5;
}

void Ballistics::Build(int speed, int dpi) {
    const s64 dpi_factor = (static_cast<s64>(dpi) << 16) / 120;
    const s64 speed_factor = (static_cast<s64>(speed) << 16) / 10;
    std::array<s64, 5> y{};
    for (size_t i = 0; i < x.size(); ++i) {
        x[i] = (CurveX[i] * 0x38000) >> 16; // x 3.5
        y[i] = (((dpi_factor * CurveY[i]) >> 16) * speed_factor) >> 16;
    }
    for (size_t i = 0; i < slope.size(); ++i) {
        slope[i] = ((y[i + 1] - y[i]) << 16) / (x[i + 1] - x[i]);
        intercept[i] = y[i] - ((slope[i] * x[i]) >> 16);
    }
    built_speed = speed;
    built_dpi = dpi;
}

std::pair<int, int> Ballistics::Apply(int dx, int dy, int speed, int dpi) {
    if (dx == 0 && dy == 0) {
        return {0, 0};
    }
    // One report is at most 16 bits per axis; this keeps the products far from 64.
    dx = std::clamp(dx, -32768, 32767);
    dy = std::clamp(dy, -32768, 32767);
    speed = std::clamp(speed, 1, 200);
    dpi = std::clamp(dpi, 96, 480);
    if (speed != built_speed || dpi != built_dpi) {
        Build(speed, dpi);
    }
    const s64 ax = static_cast<s64>(std::abs(dx)) << 16, ay = static_cast<s64>(std::abs(dy)) << 16;
    const s64 distance = std::max(ax, ay) + (std::min(ax, ay) >> 1);
    size_t segment = 0;
    while (segment < 3 && distance > x[segment + 1]) {
        ++segment;
    }
    const auto gain_of = [&](size_t i) { return slope[i] + (intercept[i] << 16) / distance; };
    s64 gain = gain_of(segment);
    if (previous < segment) { // speeding up: half way for one report
        gain = (gain + gain_of(previous)) >> 1;
    }
    previous = segment;
    rest_x += dx * gain;
    rest_y += dy * gain;
    const std::pair<int, int> out{static_cast<int>(rest_x / 65536), static_cast<int>(rest_y / 65536)};
    rest_x %= 65536;
    rest_y %= 65536;
    return out;
}

int mc_speed_for(long picture_width, double mc_step) {
    const double want = static_cast<double>(picture_width) / 1280.0 * mc_step;
    if (want > mc_speed_mult[20]) {
        return static_cast<int>(std::lround(want * 4)) + 6; // the table's own steps of 1/4
    }
    int best = 10;
    for (int s = 1; s <= 20; s++) {
        if (std::fabs(mc_speed_mult[s] - want) < std::fabs(mc_speed_mult[best] - want)) best = s;
    }
    return best;
}

std::pair<double, double> Mover::Move(int dx, int dy, int level, bool acceleration,
                                      long picture_width, int dpi) {
    if (!acceleration || picture_width <= 0) {
        return {dx * STEP(level), dy * STEP(level)};
    }
    const auto [x, y] = windows.Apply(dx, dy, mc_speed_for(picture_width, STEP(level)), dpi);
    const double k = 1280.0 / static_cast<double>(picture_width);
    return {x * k, y * k};
}

double mc_aspect(int setting) {
    static constexpr double aspects[] = {9.0 / 16.0, 3.0 / 4.0, 9.0 / 21.0, 10.0 / 16.0, 0.0};
    return setting >= 0 && setting <= 4 ? aspects[setting] : 9.0 / 16.0;
}

void mc_fit_aspect(const Rect& r, double aspect, Rect& out) {
    const long w = r.right - r.left, h = r.bottom - r.top;
    long pw = w, ph = h;
    if (aspect > 0) {
        if (static_cast<double>(h) / w > aspect) {
            ph = static_cast<long>(w * aspect + 0.5); // taller than the picture: bars above, below
        } else {
            pw = static_cast<long>(h / aspect + 0.5); // wider: bars left and right
        }
    }
    out.left = r.left + (w - pw) / 2;
    out.top = r.top + (h - ph) / 2;
    out.right = out.left + pw;
    out.bottom = out.top + ph;
}

bool mc_wrap(const Rect& r, Point& p) {
    const long cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    const long wrap_x = static_cast<long>((r.right - r.left) * MC_WRAP_X / 1280.0 + 0.5);
    const long wrap_y = static_cast<long>((r.bottom - r.top) * MC_WRAP_Y / 720.0 + 0.5);
    long dx = p.x - cx, dy = p.y - cy;
    if (wrap_x < 2 || wrap_y < 2) {
        return false;
    }
    while (dx > wrap_x / 2) dx -= wrap_x;
    while (dx < -(wrap_x / 2)) dx += wrap_x;
    while (dy > wrap_y / 2) dy -= wrap_y;
    while (dy < -(wrap_y / 2)) dy += wrap_y;
    if (cx + dx == p.x && cy + dy == p.y) {
        return false;
    }
    p.x = cx + dx;
    p.y = cy + dy;
    return true;
}

void Pointer::Move(double dx, double dy) {
    // At most four samples wait: a picture that stands still must not turn long afterwards.
    owed_x = std::clamp(owed_x + dx, -2.0 * MC_WRAP_X, 2.0 * MC_WRAP_X);
    owed_y = std::clamp(owed_y + dy, -2.0 * MC_WRAP_Y, 2.0 * MC_WRAP_Y);
}

Point Pointer::Sample() {
    const long x = static_cast<long>(std::clamp(std::trunc(owed_x), -MC_WRAP_X / 2.0, MC_WRAP_X / 2.0));
    const long y = static_cast<long>(std::clamp(std::trunc(owed_y), -MC_WRAP_Y / 2.0, MC_WRAP_Y / 2.0));
    owed_x -= x;
    owed_y -= y;
    at.x += x;
    at.y += y;
    mc_wrap({0, 0, 1280, 720}, at);
    return at;
}

void Pointer::Stop() {
    owed_x = owed_y = 0;
}

bool capture_step(bool active, const CaptureInput& in) {
    if (!in.focused || !in.have_rect || !in.allowed || in.freed) {
        return false; // something else in front: leave the pointer alone
    }
    return active || in.pointer_in_picture; // starts over the picture (not the menu or title bar)
}

/// Mouse travel -> stick: the travel is a debt that the stick pays off, so the turn follows the
/// distance moved, not the time spent moving. FULL = game pixels per second for the whole stick.
void Helper::aim(double dx, double dy, double dt) {
    const double FULL = 900, TAU = 0.030, DEAD = 0.12, MAX = FULL * 0.12;
    debt_x += dx;
    debt_y += dy;
    double d = std::sqrt(debt_x * debt_x + debt_y * debt_y), sx = 0, sy = 0;
    if (d > MAX) {
        debt_x *= MAX / d;
        debt_y *= MAX / d;
        d = MAX;
    }
    if (d > 1e-6) {
        double part = d / (FULL * TAU);
        if (part > 1) part = 1;
        if (part < 0.03) part = 0.03;
        double len = DEAD + (1 - DEAD) * part, pay = part * FULL * dt;
        if (pay > d) pay = d;
        sx = debt_x / d * len;
        sy = debt_y / d * len;
        debt_x -= debt_x / d * pay;
        debt_y -= debt_y / d * pay;
    } else {
        debt_x = debt_y = 0;
    }
    stick = static_cast<u32>(std::lround(127 + 127 * sx)) |
            static_cast<u32>(std::lround(127 - 127 * sy)) << 8;
}

/// What Space and left click mean is decided when they go down and kept until they are released.
/// Returns: this press counts as A.
bool Helper::as_a(int which, bool down_now, bool confirm) {
    if (down_now && !a_was[which]) a_a[which] = confirm;
    a_was[which] = down_now;
    return down_now && a_a[which];
}

/// Esc twice where nothing can be lost closes the program. where: 1 the game, 2 the game list.
void Helper::esc_twice(int where, u32 now) {
    constexpr u32 ESC_TWICE = 2500;
    if (first && of == where && now - first < ESC_TWICE) {
        first = 0;
        message(ever_played ? "Ember asks: Enter closes it" : "Closing Ember", -1, 1500);
        close_emulator(ever_played);
        return;
    }
    first = now ? now : 1;
    of = where;
    message("Press Esc again to close Ember", -1, ESC_TWICE - 300);
}

void Helper::list_step(bool esc_down, bool list_in_front, u32 now) {
    const bool tap = esc_down && !list_was;
    list_was = esc_down;
    if (tap && list_in_front) {
        esc_twice(2, now);
    }
}

/// Esc. Tap: while playing + (menu), otherwise B (back). Hold: + in any case.
/// songs: menus, quick select and the ocarina were opened by their own key, there X and Y are
/// needed (ocarina notes!). The ocarina key also works while somebody teaches a song.
void Helper::esc_and_plus(const Input& in) {
    const u32 now = in.now;
    int p = playing;
    const auto passed = [](u32 since, u32 until) { return static_cast<s32>(since - until) >= 0; };
    if (p == 1 && idle) { // back in the game: Esc had an effect
        idle = 0;
        first = 0;
    }
    if (b_until && (!in.active || passed(now, b_until))) {
        b_until = 0;
        back = false;
    }
    if (!in.active) {
        quit_t = 0;
        was = held = false;
        plus_until = 0;
        blocked = true;
        as_a(0, false, false);
        as_a(1, false, false);
        pad_bits = 0;
        return;
    }
    if (blocked && !in.click) blocked = false; // the click that brought the game to the front is not an attack
    const u32 pad = in.pad;
    const bool esc = in.esc && !in.alt && !in.ctrl;
    if (quit_t && now - quit_t > 5000) quit_t = 0;
    if (esc && !was && quit_t && now - quit_t >= 500) { // the confirmation
        quit_t = 0;
        was = held = true;
        message("Closing Ember", -1, 1500);
        close_emulator(false);
    } else if (esc && !was && !quit_t && in.shift) {
        quit_t = now ? now : 1;
        was = held = true;
        message("Quit? Esc = yes, unsaved progress is lost", -1, 4700);
    }
    // A second Esc within half a second is hasty tapping, not an answer: it drops the question and
    // is a normal Esc.
    if (esc && !was) {
        if (quit_t) {
            quit_t = 0;
            message("Not closed", -1, 700);
        }
        const bool start = p != 1 && !ui_played;
        if (start) { // nothing played yet: back, and a second Esc closes
            p = 0;
            esc_twice(1, now);
        } else if (p == 0) {
            // The title screen after playing looks like any menu from here. Back closes a menu, so
            // several Esc that lead nowhere mean the title screen, or a conversation or cutscene:
            // offer to close, but let Ember ask.
            if (now - idle_t > 2500) idle = 0;
            idle_t = now;
            if (++idle >= 3) esc_twice(1, now);
        }
        down = now;
        held = p != 0;
        if (p) {
            plus_until = now + 90;
            songs = true;
            songs_t = now;
        } else {
            back = true;
            b_until = now + 90;
            if (!b_until) b_until = 1;
        }
    }
    if (esc && !held && now - down > 500) {
        held = songs = true;
        songs_t = now;
        plus_until = now + 90;
    }
    was = esc;
    if (plus_until && passed(now, plus_until)) plus_until = 0;
    const bool oc = (pad & PadDLeft) != 0;
    if (oc && !dl && p == 0 && !songs) message("Ocarina: Space and left click play notes", -1, 1800);
    dl = oc;
    if (pad & (PadPlus | PadMinus | PadDLeft | PadL | PadR)) {
        songs = true;
        songs_t = now;
    } else if (songs && p == 1 && now - songs_t > 700) {
        songs = false; // back to playing
    }
    const bool confirm = p == 0 && !songs, x = (pad & PadX) != 0, y = in.click && !blocked;
    const bool xa = as_a(0, x, confirm), ya = as_a(1, y, confirm);
    const bool menu = p != 1 && !in.alt && !in.ctrl; // arrows and Enter: not while playing
    pad_bits = ((pad & PadDUp) || (menu && in.up) ? OutDUp : 0) |
               ((pad & PadDRight) || (menu && in.right) ? OutDRight : 0) |
               ((pad & PadDDown) || (menu && in.down) ? OutDDown : 0) |
               ((pad & PadDLeft) || (menu && in.left) ? OutDLeft : 0) |
               ((pad & PadPlus) || plus_until ? OutPlus : 0) |
               ((pad & PadA) || xa || ya || (menu && in.enter) ? OutA : 0) | (x && !xa ? OutX : 0) |
               (y && !ya ? OutY : 0);
}

/// Speed up key: a tap is one step, holding runs up. Acceleration key: a tap switches, holding
/// runs down.
void Helper::set_level(int to) {
    if (to < 0) to = 0;
    if (to >= STAGES) to = STAGES - 1;
    level = to;
    message("Camera speed " + std::to_string(level + 1) + " of " + std::to_string(STAGES),
            level + 1, 1300);
}

void Helper::speed_keys(bool u, bool d, u32 now) {
    constexpr u32 REPEAT = 110;
    const auto passed = [now](u32 until) { return static_cast<s32>(now - until) >= 0; };
    if (u && !sk_up) {
        set_level(level + 1);
        dirty = true;
        t_up = now + 350;
    } else if (u && passed(t_up)) {
        set_level(level + 1);
        t_up = now + REPEAT;
    }
    if (d && !sk_down) {
        ran = false;
        t_down = now + 350;
    } else if (d && passed(t_down)) {
        set_level(level - 1);
        ran = dirty = true;
        t_down = now + REPEAT;
    }
    if (!d && sk_down && !ran) {
        mc_accel = !mc_accel;
        dirty = true;
        message(mc_accel ? "Mouse acceleration ON" : "Mouse acceleration OFF (1:1)", -1, 1300);
    }
    sk_up = u;
    sk_down = d;
    if (dirty && !u && !d) {
        dirty = false;
        save();
    }
}

void Helper::zm_tick(const Input& in) {
    if (in.talk_keys) {
        esc_and_plus(in);
    } else {
        Input off = in; // lets go of whatever it held
        off.active = false;
        esc_and_plus(off);
    }
    if (!in.active) {
        aiming = false;
        debt_x = debt_y = 0;
        stick = StickCentre;
        return;
    }
    speed_keys(in.speed_key, in.accel_key, in.now);
    const bool k = in.help_key && !in.ctrl && !in.alt;
    if (k && !k0) ui_help = !ui_help;
    k0 = k;
    if (in.aim_held && !in.motion_aim) {
        aim(aiming ? in.dx : 0, aiming ? in.dy : 0, in.dt > 0.05 ? 0.05 : in.dt);
        aiming = true;
    } else if (aiming) {
        aiming = false;
        debt_x = debt_y = 0;
        stick = StickCentre;
    }
    if (in.now - pad_t > 30) {
        pad_t = in.now;
        // WASD arriving as letters: the analog keyboard is still in its typing profile
        // held (walking), or tapped twice (choosing in menus) without the controller moving at all
        const bool letters = in.letters && !in.keys_are_game;
        if (letters && !l0) {
            moved = false;
            pkt = in.pad_packet;
        }
        if (in.pad_packet != pkt || in.pad_used) moved = true;
        if (!letters && l0 && !moved) {
            taps = in.now - tap_t < 4000 ? taps + 1 : 1;
            tap_t = in.now;
        }
        if (moved) taps = 0;
        l0 = letters;
        if (!letters || in.pad_used) {
            typing = 0;
        } else if (!typing) {
            typing = in.now;
        }
        if (((typing && in.now - typing > 400) || taps >= 2) &&
            (!told || in.now - told > 8000)) {
            told = in.now;
            taps = 0;
            message("Keyboard is in typing mode: switch to the game profile", -1, 3000);
        }
        if (!greeted && in.pad_used) {
            greeted = true;
            message("Mouse camera ready  -  speed " + std::to_string(level + 1) +
                        ", acceleration " + (mc_accel ? "on" : "off"),
                    -1, 2500);
        }
    }
}

void Helper::ctx_step(const Ctx* c, u32 now) {
    const bool valid = c && std::memcmp(c->tag, "ZCX1", 4) == 0 && c->ready == 1 &&
                       c->sampling > 0 && !c->zero;
    if (!valid) {
        if (ctx_found) {
            ctx_found = false;
            ui_played = false;
        }
        playing = -1;
        return;
    }
    if (!ctx_found) {
        ctx_found = true;
        ctx_old = c->frames;
        ctx_moved = 0;
    }
    if (c->frames != ctx_old) {
        ctx_old = c->frames;
        ctx_moved = now;
    }
    const bool on = ctx_moved && now - ctx_moved < 200;
    if (on) ui_played = ever_played = true;
    playing = on;
}

void Helper::NewGame() {
    ui_played = ui_help = greeted = ctx_found = false;
    playing = -1;
}

// ---- exchange ----

namespace {
std::atomic<CameraPatch> g_patch{CameraPatch::None};
std::string g_why_not;
std::atomic<bool> g_connected{}, g_captured{}, g_motion_aim{}, g_sensor_on{};
MouseAim::VirtualPad g_aim;
std::atomic<u32> g_moves{};
std::mutex g_mutex;
Pointer g_pointer;
std::optional<Ctx> g_ctx;
std::optional<Override> g_override;
std::chrono::steady_clock::time_point g_override_time;
PadSeen g_pad;
} // Anonymous namespace

CameraPatch DecidePatch(bool applied, bool hook, bool marker) {
    if (applied) {
        return CameraPatch::BuiltIn;
    }
    return hook && marker ? CameraPatch::Mod : CameraPatch::None;
}

void SetPatch(CameraPatch patch, std::string why_not) {
    std::scoped_lock lock{g_mutex};
    g_why_not = std::move(why_not);
    g_patch = patch;
}

std::string WhyNoPatch() {
    std::scoped_lock lock{g_mutex};
    return g_why_not;
}

bool CheatWritesInto(std::span<const u32> opcodes, std::span<const CodeRange> ranges) {
    for (size_t i = 0; i + 1 < opcodes.size(); ++i) {
        // 0TMR00AA AAAAAAAA: type 0, width T, region M (0 = main), offset register R, 40-bit place.
        const u32 word = opcodes[i], width = (word >> 24) & 0xF;
        if ((word >> 28) != 0 || (width != 1 && width != 2 && width != 4 && width != 8) ||
            ((word >> 20) & 0xF) != 0) {
            continue;
        }
        const u64 at = (static_cast<u64>(word & 0xFF) << 32) | opcodes[i + 1];
        for (const CodeRange& range : ranges) {
            if (at < range.offset + range.size && range.offset < at + width) {
                return true;
            }
        }
    }
    return false;
}

CameraPatch GetPatch() {
    return g_patch;
}

void SetConnected(bool connected) {
    if (!connected && g_connected) {
        std::scoped_lock lock{g_mutex};
        g_aim = {};
        g_sensor_on = false;
    }
    g_connected = connected;
}

bool Connected() {
    return g_connected.load(std::memory_order_relaxed);
}

void SetCaptured(bool captured) {
    g_captured = captured;
}

bool Captured() {
    return g_captured.load(std::memory_order_relaxed);
}

void MovePointer(double dx, double dy) {
    g_moves.fetch_add(1, std::memory_order_relaxed);
    std::scoped_lock lock{g_mutex};
    g_pointer.Move(dx, dy);
}

Point SamplePointer() {
    std::scoped_lock lock{g_mutex};
    return g_pointer.Sample();
}

void TurnAim(double right, double down) {
    std::scoped_lock lock{g_mutex};
    g_aim.Turn(right, down);
}

void LevelAim() {
    std::scoped_lock lock{g_mutex};
    g_aim.Level();
}

std::optional<MouseAim::Motion> SampleAim(bool reads) {
    g_sensor_on = reads;
    if (!Connected() || !g_motion_aim) {
        return std::nullopt;
    }
    std::scoped_lock lock{g_mutex};
    return g_aim.Sample();
}

void SetMotionAim(bool on) {
    g_motion_aim = on;
}

bool MotionAim() {
    return g_motion_aim && g_sensor_on;
}

void StopPointer() {
    std::scoped_lock lock{g_mutex};
    g_pointer.Stop();
}

u32 MoveCount() {
    return g_moves.load(std::memory_order_relaxed);
}

void PublishCtx(const Ctx& ctx) {
    std::scoped_lock lock{g_mutex};
    g_ctx = ctx;
}

std::optional<Ctx> ReadCtx() {
    std::scoped_lock lock{g_mutex};
    return g_ctx;
}

void ForgetCtx() {
    std::scoped_lock lock{g_mutex};
    g_ctx.reset();
}

void SetOverride(std::optional<Override> value) {
    std::scoped_lock lock{g_mutex};
    g_override = value;
    g_override_time = std::chrono::steady_clock::now();
}

std::optional<Override> GetOverride() {
    std::scoped_lock lock{g_mutex};
    if (g_override &&
        std::chrono::steady_clock::now() - g_override_time > std::chrono::milliseconds{100}) {
        return std::nullopt;
    }
    return g_override;
}

void PublishPad(PadSeen pad) {
    std::scoped_lock lock{g_mutex};
    pad.packet = g_pad.packet;
    if (pad.pad != g_pad.pad || pad.attack != g_pad.attack || pad.aim != g_pad.aim ||
        pad.used != g_pad.used || pad.walking != g_pad.walking) {
        ++pad.packet;
    }
    g_pad = pad;
}

PadSeen ReadPad() {
    std::scoped_lock lock{g_mutex};
    return g_pad;
}

} // namespace Common::MousePlay
