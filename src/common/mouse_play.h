// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-FileCopyrightText: Copyright 2026 windows-pointer-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT AND BSD-3-Clause

#pragma once

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "common/common_types.h"
#include "common/mouse_aim.h"

// Mouse and keyboard for Ocarina of Time: the decisions of the ZeldaMouse helper, ported from
// helper/ZeldaMouse.c and helper/mouse_capture.h of
// https://github.com/YehsukasThelomassus/oot-fritchii-mouse-camera, which builds on
// https://github.com/exgde/oot-lichii-keyboard-mouse (both MIT: LICENSES/MIT-MouseCamera.txt).
// The functions keep their names, constants and timing. What differs, and why, is said at each one.
//
// Free of Qt and of Windows (tests/yuzu/ember_mouse.cpp). The thread that feeds it is
// yuzu/fritchii/ember_mouse_input.cpp; the emulated controller and mouse read what it decided
// through the exchange at the end of this file.
namespace Common::MousePlay {

/// 14 speeds: the Windows pointer speeds 3..16 on a 1920-wide picture, in game pixels per mouse
/// count (1/12 .. 5/3). The camera patch turns one game pixel into 0.15 degrees (0.13 up/down).
constexpr int STAGES = 14;
[[nodiscard]] double STEP(int level);

/// Windows' "Enhance pointer precision", computed here so that Windows' own setting is never touched.
/// The stock curve and the whole-number arithmetic of win32kbase.sys (Windows 11 24H2 and 26H1) as
/// recorded by https://github.com/junaga/windows-pointer-linux (docs/research/windows-11.md,
/// BSD-3-Clause: LICENSES/BSD-3-Clause-WindowsPointer.txt). Same counts in, same pixels out.
class Ballistics {
public:
    /// One mouse report at Windows pointer speed `speed` (1..20; more goes on in the same steps) on
    /// a display with `dpi` -> whole screen pixels, with the rest kept for the next report.
    std::pair<int, int> Apply(int dx, int dy, int speed, int dpi);

private:
    void Build(int speed, int dpi);

    int built_speed{}, built_dpi{};
    std::array<s64, 5> x{};
    std::array<s64, 4> slope{}, intercept{};
    s64 rest_x{}, rest_y{};
    size_t previous{};
};

/// The Windows pointer speed closest to mc_step game pixels per count on a picture this wide. The
/// helper stopped at Windows' 20; this goes on, so that no step is lost on a large picture.
[[nodiscard]] int mc_speed_for(long picture_width, double mc_step);

/// Mouse counts -> game pixels. Acceleration off: exactly STEP(level) for every count, at every
/// window size. On: what Windows would do with the pointer speed the helper set.
class Mover {
public:
    std::pair<double, double> Move(int dx, int dy, int level, bool acceleration, long picture_width,
                                   int dpi);

private:
    Ballistics windows;
};

struct Rect {
    long left, top, right, bottom;
};
struct Point {
    long x, y;
};
/// The picture inside the render area, like framebuffer_layout.cpp. aspect: height / width, 0 =
/// Stretch.
void mc_fit_aspect(const Rect& r, double aspect, Rect& out);
/// aspect_ratio setting -> aspect: 0 16:9, 1 4:3, 2 21:9, 3 16:10, 4 Stretch.
[[nodiscard]] double mc_aspect(int setting);
/// Clock hand: a pointer more than half a period (512 x 288 game pixels) from the middle of r goes
/// back by whole periods. The camera patch undoes jumps of exactly one period.
bool mc_wrap(const Rect& r, Point& p);

/// The mouse the game sees: whole game pixels, with the rest kept for the next sample.
/// The helper moved the real pointer; this one exists only here, so Windows' pointer can rest.
class Pointer {
public:
    void Move(double dx, double dy);
    /// One HID sample (every 8 ms). A sample carries at most half a period, or the patch would read
    /// it as a jump back; the rest waits for the next one.
    Point Sample();
    void Stop();

private:
    double owed_x{}, owed_y{};
    Point at{640, 360};
};

/// Whether the mouse belongs to the game: mc_run's rules. It starts once the game is in front and
/// the pointer is over the picture, and ends with anything else in front.
/// Added for a program that also has menus: `allowed` (no dialog, menu or pause) and `freed`
/// (the player let the mouse go with Ctrl+F9, until they click the picture).
struct CaptureInput {
    bool focused, have_rect, allowed, pointer_in_picture, freed;
};
[[nodiscard]] bool capture_step(bool active, const CaptureInput& in);

/// Buttons held, by what they do in the game (the XInput bits the helper read them from).
enum Pad : u32 {
    PadDUp = 0x0001,
    PadDDown = 0x0002,
    PadDLeft = 0x0004, ///< ocarina
    PadDRight = 0x0008,
    PadPlus = 0x0010,   ///< menu
    PadL = 0x0100,      ///< quick select
    PadR = 0x0200,
    PadA = 0x1000,
    PadMinus = 0x2000,  ///< map
    PadX = 0x4000,
};
/// Buttons sent to the game in place of the player's own (the helper's network controller).
enum Out : u32 {
    OutPlus = 0x8,
    OutDUp = 0x10,
    OutDRight = 0x20,
    OutDDown = 0x40,
    OutDLeft = 0x80,
    OutX = 0x1000,
    OutA = 0x2000,
    OutY = 0x8000,
};
constexpr u32 StickCentre = 127 | (127 << 8);

/// What the helper asked Windows for at each step.
struct Input {
    bool active{};
    double dx{}, dy{}; ///< game pixels since the last step
    double dt{};       ///< seconds
    u32 now{};         ///< milliseconds
    u32 pad{};
    bool click{};      ///< the attack button (left click)
    bool aim_held{};   ///< "use item" (ZR; the helper: the right mouse button)
    bool esc{}, alt{}, ctrl{}, shift{};
    bool up{}, right{}, down{}, left{}, enter{}; ///< the keys: d-pad and A while not playing
    bool speed_key{}, accel_key{}, help_key{};
    bool letters{};    ///< W, A, S or D as letters
    bool pad_used{};   ///< a button or the left stick
    u32 pad_packet{};  ///< grows with every change of the controller
    bool keys_are_game{}; ///< the keyboard is bound as the controller: letters are fine
    bool motion_aim{};    ///< the game aims with the motion sensor: no stick (not in the helper)
    bool talk_keys{true}; ///< Esc, and Space and click in conversations; off: buttons pass as they are
};

/// The camera patch's 24-byte block in the game's own memory.
struct Ctx {
    s64 sampling;
    s32 ready;
    u32 frames;
    char tag[4];
    u32 zero;
};
static_assert(sizeof(Ctx) == 24);

class Helper {
public:
    std::function<void(const std::string& text, int bars, u32 ms)> message = [](auto&&...) {};
    std::function<void()> save = [] {};
    /// Esc twice: close Ember; `ask` when something was played since it started. Shift+Esc, then
    /// Esc: the player has answered already.
    std::function<void(bool ask)> close_emulator = [](bool) {};

    void zm_tick(const Input& in);
    /// Whether the player controls Link: the patch counts frames while the player camera runs.
    void ctx_step(const Ctx* c, u32 now);
    /// Esc in the game list (the helper's list_thread).
    void list_step(bool esc_down, bool list_in_front, u32 now);
    /// A new game started or stopped.
    void NewGame();

    void aim(double dx, double dy, double dt);
    void set_level(int to);
    void speed_keys(bool u, bool d, u32 now);

    int level = 7;
    bool mc_accel = true;
    u32 stick = StickCentre; ///< x | y << 8, 0..255, 127 = centre
    u32 pad_bits = 0;
    bool back = false;       ///< Esc in a menu: B (the helper pressed the forward side button)
    int playing = -1;        ///< 1 playing, 0 menu/conversation/cutscene, -1 unknown
    bool ui_played = false;  ///< Link was controlled in this game
    bool ever_played = false;
    bool ui_help = false;

private:
    bool as_a(int which, bool down, bool confirm);
    void esc_twice(int where, u32 now);
    void esc_and_plus(const Input& in);

    double debt_x{}, debt_y{};
    bool aiming{};
    // as_a
    bool a_was[2]{}, a_a[2]{};
    // esc_twice
    u32 first{};
    int of{};
    // esc_and_plus
    u32 down{}, plus_until{}, b_until{}, songs_t{}, idle_t{}, quit_t{};
    bool was{}, held{}, songs{}, dl{}, blocked{true};
    int idle{};
    // speed_keys
    bool sk_up{}, sk_down{}, ran{}, dirty{};
    u32 t_up{}, t_down{};
    // the rest of zm_tick
    bool k0{}, greeted{}, list_was{}, l0{}, moved{};
    u32 typing{}, told{}, pad_t{}, pkt{}, taps{}, tap_t{};
    // ctx_step
    bool ctx_found{};
    u32 ctx_old{}, ctx_moved{};
};

// ---- The exchange between the input thread, the emulated HID devices and the loader. ----

/// What gave the running game its mouse camera.
enum class CameraPatch : u8 {
    None,
    BuiltIn,
    Mod, ///< the same patch from the player's load folder, which wins
};
/// From the loaded module: whether the built-in patch was written, and whether its call and its
/// marker are there without that.
[[nodiscard]] CameraPatch DecidePatch(bool applied, bool hook, bool marker);
/// why_not: why there is none, in a few words for the player.
void SetPatch(CameraPatch patch, std::string why_not = {});
[[nodiscard]] CameraPatch GetPatch();
[[nodiscard]] std::string WhyNoPatch();

/// Code of the module a cheat must not write to while the patch is there.
struct CodeRange {
    u64 offset, size;
};
/// Whether a cheat's list of codes has a store to a fixed place of main (0TMR00AA AAAAAAAA ...)
/// inside one of the ranges. Stores through a register cannot be seen here.
[[nodiscard]] bool CheatWritesInto(std::span<const u32> opcodes, std::span<const CodeRange> ranges);

/// A game with the patch runs and Ember's mouse is on: the emulated mouse is plugged in.
void SetConnected(bool connected);
[[nodiscard]] bool Connected();

/// The mouse belongs to the game right now: clicks are buttons only, and Esc and Tab are keys.
void SetCaptured(bool captured);
[[nodiscard]] bool Captured();

/// Input thread: mouse movement in game pixels. HID: the position for this sample.
void MovePointer(double dx, double dy);
[[nodiscard]] Point SamplePointer();
void StopPointer();
/// Grows with every movement, so that play with the mouse alone is seen as play.
[[nodiscard]] u32 MoveCount();

/// Input thread: the same movement in degrees for the virtual motion sensor, and the start of an aim.
void TurnAim(double right, double down);
void LevelAim();
/// HID, one sensor sample. `reads`: the game has switched player 1's sensor on. Nothing while
/// Ember's mouse is off or not meant to aim this way.
[[nodiscard]] std::optional<MouseAim::Motion> SampleAim(bool reads);
void SetMotionAim(bool on);
/// Both: the setting is on and the game reads the sensor.
[[nodiscard]] bool MotionAim();

/// HID reads the patch's block with each sample; nothing else of the game is read. (Never logged.)
void PublishCtx(const Ctx& ctx);
[[nodiscard]] std::optional<Ctx> ReadCtx();
void ForgetCtx();
/// The block's place in the game's main module.
constexpr u64 CtxOffset = 0x4E9EFB0;

/// What the game's first controller gets instead of the player's own buttons.
struct Override {
    u32 stick{StickCentre};
    u32 buttons{};
    bool back{};
    bool replace{}; ///< A, X, Y and + come from `buttons`; else the player's own stay
    bool let_go{};  ///< ZR is up: a click shot (common/mouse_aim.h)
    bool no_attack{}; ///< the click was a shot, not Y
};
void SetOverride(std::optional<Override> value);
/// Nothing when the input thread has not said anything for a tenth of a second: a stuck thread
/// must not hold a button down.
[[nodiscard]] std::optional<Override> GetOverride();

/// The player's own buttons, before the override.
struct PadSeen {
    u32 pad{};         ///< Pad bits
    bool attack{};     ///< Y
    bool aim{};        ///< ZR
    bool used{};       ///< any button, or the left stick past half way
    bool walking{};    ///< the left stick past half way
    u32 packet{};      ///< grows with every change
};
void PublishPad(PadSeen pad);
[[nodiscard]] PadSeen ReadPad();
/// An analog keyboard in its game profile sends Shift only as the gamepad's A. Not while walking:
/// there Shift sprints, and Esc means the menu, not "quit".
[[nodiscard]] constexpr bool ShiftOnPad(const PadSeen& pad) {
    return (pad.pad & PadA) && !pad.walking;
}

} // namespace Common::MousePlay
