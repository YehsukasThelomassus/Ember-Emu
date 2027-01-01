// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

// Mouse and keyboard play (common/mouse_play.h) and its layout (yuzu/fritchii/ember_mouse_layout.h).

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/mouse_play.h"
#include "yuzu/fritchii/ember_mouse_layout.h"

using namespace Common::MousePlay;

namespace {

struct Run {
    Helper h;
    std::vector<std::string> said;
    int closes{}, asks{}, saves{};
    u32 now{100000};
    Input in;

    Run() {
        h.message = [this](const std::string& text, int, u32) { said.push_back(text); };
        h.close_emulator = [this](bool ask) {
            ++closes;
            asks += ask;
        };
        h.save = [this] { ++saves; };
        in.active = true;
    }
    void For(int ms, int step = 1) {
        for (int i = 0; i < ms; i += step) {
            now += static_cast<u32>(step);
            in.now = now;
            in.dt = step / 1000.0;
            h.zm_tick(in);
        }
    }
    void Tap(bool Input::*key, int ms = 40) {
        in.*key = true;
        For(ms);
        in.*key = false;
        For(ms);
    }
    [[nodiscard]] bool Said(const std::string& text) const {
        return std::ranges::find(said, text) != said.end();
    }
};

int StickX(const Helper& h) {
    return static_cast<int>(h.stick & 0xFF) - 127;
}
int StickY(const Helper& h) {
    return static_cast<int>(h.stick >> 8) - 127;
}

} // Anonymous namespace

TEST_CASE("Mouse: without acceleration every count is the same step", "[ember_mouse]") {
    std::mt19937 rng{1};
    for (int level = 0; level < STAGES; ++level) {
        for (const long width : {320L, 1280L, 1920L, 3840L}) {
            Mover mover;
            Pointer pointer;
            long long counts_x = 0, counts_y = 0;
            long long px = 0, py = 0;
            Point last = pointer.Sample();
            const auto sample = [&] {
                const Point at = pointer.Sample();
                // What the camera patch does: a jump of more than half a period was a wrap.
                long dx = at.x - last.x, dy = at.y - last.y;
                dx += dx > 512 ? -1024 : dx < -512 ? 1024 : 0;
                dy += dy > 288 ? -576 : dy < -288 ? 576 : 0;
                px += dx;
                py += dy;
                last = at;
            };
            for (int i = 0; i < 20000; ++i) {
                const int dx = static_cast<int>(rng() % 9) - 4 + (i % 100 == 0 ? 150 : 0);
                const int dy = static_cast<int>(rng() % 7) - 3;
                counts_x += dx;
                counts_y += dy;
                const auto [x, y] = mover.Move(dx, dy, level, false, width, 96);
                pointer.Move(x, y);
                if (i % 8 == 0) sample();
            }
            for (int i = 0; i < 4; ++i) sample();
            // 20,000 packets, and never more than the pixel under way is missing.
            CHECK(std::abs(static_cast<double>(px) - static_cast<double>(counts_x) * STEP(level)) < 1.001);
            CHECK(std::abs(static_cast<double>(py) - static_cast<double>(counts_y) * STEP(level)) < 1.001);
        }
    }
    CHECK(STEP(0) == Catch::Approx(1.0 / 12));
    CHECK(STEP(7) == Catch::Approx(1.0 / 1.5));
    CHECK(STEP(13) == Catch::Approx(5.0 / 3));
}

TEST_CASE("Mouse: acceleration gives the pixels Windows gives", "[ember_mouse]") {
    // The known sequence of windows-pointer-linux (tests/engine_test.cpp): speed 10 of 20, 96 DPI.
    constexpr std::array<std::pair<int, int>, 10> counts{
        {{1, 0}, {1, 0}, {2, 1}, {5, 2}, {12, 5}, {30, 12}, {-1, 0}, {-4, -2}, {-20, -7}, {3, -9}}};
    constexpr std::array<std::pair<int, int>, 10> pixels{
        {{0, 0}, {1, 0}, {1, 0}, {4, 2}, {14, 6}, {63, 25}, {0, 0}, {-2, 0}, {-30, -11}, {2, -10}}};
    Ballistics windows;
    for (size_t i = 0; i < counts.size(); ++i) {
        INFO(i);
        CHECK(windows.Apply(counts[i].first, counts[i].second, 10, 96) == pixels[i]);
        CHECK(windows.Apply(0, 0, 10, 96) == std::pair{0, 0}); // a report without movement is nothing
    }

    SECTION("a slow hand is precise, a fast one turns further, and never backwards") {
        const auto gain = [](int n) {
            Ballistics b;
            int sum = 0;
            for (int i = 0; i < 1000; ++i) sum += b.Apply(n, 0, 10, 96).first;
            return sum / 1000.0 / n;
        };
        double before = 0;
        for (const int n : {1, 2, 4, 8, 16, 32, 64, 128}) {
            CHECK(gain(n) >= before);
            before = gain(n);
        }
        CHECK(gain(1) < 0.8);
        CHECK(gain(64) > 2);
    }
    SECTION("the steps go on where Windows' 20 speeds end, so a large picture loses none") {
        for (int level = 1; level < STAGES; ++level) {
            CHECK(mc_speed_for(1920, STEP(level)) == level + 3);
            CHECK(mc_speed_for(3840, STEP(level)) > mc_speed_for(3840, STEP(level - 1)));
        }
    }
    SECTION("no count is too large") {
        Ballistics b;
        const auto [x, y] = b.Apply(INT32_MAX, INT32_MIN, 1000, 10000);
        CHECK(x > 0);
        CHECK(y < 0);
    }
}

TEST_CASE("Mouse: aiming turns by the distance moved", "[ember_mouse]") {
    Run r;
    r.in.dx = 50;
    r.For(5);
    CHECK(r.h.stick == StickCentre); // not aiming: the right stick is the player's own

    r.in.aim_held = true;
    r.For(1); // the movement from before the button does not count
    CHECK(r.h.stick == StickCentre);
    r.in.dx = 3;
    r.in.dy = 0;
    r.For(20);
    CHECK(StickX(r.h) > 60);
    CHECK(StickY(r.h) == 0);
    r.in.dx = 0;
    r.in.dy = 2;
    r.For(150);
    CHECK(StickY(r.h) < 0); // mouse down, stick down
    r.in.dy = 0;
    r.For(400); // the debt is paid
    CHECK(r.h.stick == StickCentre);

    r.in.dx = 2;
    r.For(10);
    r.in.aim_held = false;
    r.For(1);
    CHECK(r.h.stick == StickCentre);
    r.in.aim_held = true;
    r.For(10);
    r.in.active = false; // Alt+Tab while aiming
    r.For(1);
    CHECK(r.h.stick == StickCentre);
}

TEST_CASE("Mouse: aiming feels like the helper's", "[ember_mouse]") {
    // The stick (0..255) after so many ms, with 2 right and 1 up in each of the first 60. Recorded
    // from the port after it had matched the helper step by step.
    struct Look {
        int ms, x, y;
    };
    constexpr std::array<Look, 13> looks{
        {{2, 157, 142}, {5, 179, 153}, {10, 212, 170}, {20, 241, 184}, {60, 241, 184},
          {120, 241, 184}, {160, 173, 150}, {200, 149, 138}, {240, 144, 135}, {280, 127, 127},
          {320, 127, 127}, {360, 127, 127}, {400, 127, 127}}};
    Run r;
    r.in.aim_held = true;
    r.For(1);
    for (int ms = 1, i = 0; ms <= 400; ++ms) {
        r.in.dx = ms <= 60 ? 2 : 0;
        r.in.dy = ms <= 60 ? -1 : 0;
        r.For(1);
        if (ms == looks[i].ms) {
            INFO(ms);
            CHECK(static_cast<int>(r.h.stick & 0xFF) == looks[i].x);
            CHECK(static_cast<int>(r.h.stick >> 8) == looks[i].y);
            i = std::min(i + 1, static_cast<int>(looks.size()) - 1);
        }
    }
}

TEST_CASE("Mouse: speed and acceleration keys", "[ember_mouse]") {
    Run r;
    CHECK(r.h.level == 7);
    r.Tap(&Input::speed_key);
    CHECK(r.h.level == 8);
    CHECK(r.Said("Camera speed 9 of 14"));
    CHECK(r.saves == 1);
    r.Tap(&Input::speed_key, 2000); // held: runs up and stops at the end
    CHECK(r.h.level == STAGES - 1);
    r.Tap(&Input::accel_key);
    CHECK_FALSE(r.h.mc_accel);
    CHECK(r.Said("Mouse acceleration OFF (1:1)"));
    CHECK(r.h.level == STAGES - 1);
    r.Tap(&Input::accel_key, 3000); // held: runs down, and does not switch
    CHECK(r.h.level == 0);
    CHECK_FALSE(r.h.mc_accel);
}

TEST_CASE("Mouse: the game has it only while it should", "[ember_mouse]") {
    const CaptureInput all{.focused = true, .have_rect = true, .allowed = true, .pointer_in_picture = true};
    CHECK(capture_step(false, all));
    auto in = all;
    in.pointer_in_picture = false;
    CHECK_FALSE(capture_step(false, in)); // starts over the picture only
    CHECK(capture_step(true, in));
    for (bool CaptureInput::*gone : {&CaptureInput::focused, &CaptureInput::have_rect, &CaptureInput::allowed}) {
        in = all;
        in.*gone = false; // Alt+Tab, no picture, pause or a dialog
        CHECK_FALSE(capture_step(true, in));
    }
    in = all;
    in.freed = true; // Ctrl+F9
    CHECK_FALSE(capture_step(true, in));
}

TEST_CASE("Mouse: what Space, click, Esc and the arrows mean follows the game", "[ember_mouse]") {
    Run r;
    r.h.playing = 1;
    r.h.ui_played = r.h.ever_played = true;
    r.For(5);
    r.in.pad = PadX;
    r.For(5);
    CHECK(r.h.pad_bits == OutX); // playing: jump
    r.h.playing = 0;
    r.For(5);
    CHECK(r.h.pad_bits == OutX); // kept until it is released
    r.in.pad = 0;
    r.For(5);
    r.in.pad = PadX;
    r.For(5);
    CHECK(r.h.pad_bits == OutA); // a conversation: confirm
    r.in.pad = 0;
    r.in.click = true;
    r.For(5);
    CHECK(r.h.pad_bits == OutA);
    r.in.click = false;
    r.For(5);

    SECTION("arrows and Enter, but not while playing") {
        r.in.up = r.in.enter = true;
        r.For(2);
        CHECK(r.h.pad_bits == (OutDUp | OutA));
        r.h.playing = 1;
        r.For(2);
        CHECK(r.h.pad_bits == 0);
    }
    SECTION("the ocarina needs its notes") {
        r.in.pad = PadDLeft;
        r.For(5);
        CHECK(r.Said("Ocarina: Space and left click play notes"));
        r.in.pad = PadX;
        r.For(5);
        CHECK(r.h.pad_bits == OutX);
    }
    SECTION("Esc goes back; held, it is the menu button") {
        r.in.esc = true;
        r.For(5);
        CHECK(r.h.back);
        r.For(200);
        CHECK_FALSE(r.h.back);
        CHECK(r.h.pad_bits == 0);
        r.For(320);
        CHECK(r.h.pad_bits == OutPlus);
    }
    SECTION("Esc opens the menu while playing") {
        r.h.playing = 1;
        r.Tap(&Input::esc, 20);
        CHECK(r.h.pad_bits == OutPlus);
        CHECK_FALSE(r.h.back);
    }
    SECTION("Alt+Tab and the click that comes back are nothing") {
        r.in.active = false;
        r.For(5);
        CHECK(r.h.pad_bits == 0);
        r.in.active = true;
        r.in.click = true;
        r.For(50);
        CHECK(r.h.pad_bits == 0);
    }
    SECTION("switched off, nothing is changed") {
        r.in.talk_keys = false;
        r.in.click = r.in.esc = true;
        r.in.pad = PadX;
        r.For(700);
        CHECK(r.h.pad_bits == 0);
        CHECK_FALSE(r.h.back);
    }
}

TEST_CASE("Mouse: closing Ember with Esc never loses progress by accident", "[ember_mouse]") {
    Run r;
    SECTION("nothing played yet: twice") {
        r.h.playing = 0;
        r.Tap(&Input::esc);
        CHECK(r.closes == 0);
        r.Tap(&Input::esc);
        CHECK((r.closes == 1 && r.asks == 0));
    }
    SECTION("after playing: the third says how, the fourth asks") {
        r.h.playing = 0;
        r.h.ui_played = r.h.ever_played = true;
        for (int i = 0; i < 3; ++i) r.Tap(&Input::esc);
        CHECK(r.closes == 0);
        CHECK(r.Said("Press Esc again to close Ember"));
        r.Tap(&Input::esc);
        CHECK((r.closes == 1 && r.asks == 1));
    }
    SECTION("while playing: Shift+Esc, then Esc") {
        r.h.playing = 1;
        r.h.ui_played = r.h.ever_played = true;
        r.in.shift = true;
        r.Tap(&Input::esc);
        r.in.shift = false;
        CHECK(r.h.pad_bits == 0);
        SECTION("confirmed") {
            r.For(600);
            r.Tap(&Input::esc);
            CHECK((r.closes == 1 && r.asks == 0));
        }
        SECTION("hasty tapping is no answer") {
            r.For(50);
            r.Tap(&Input::esc);
            CHECK(r.closes == 0);
            CHECK(r.Said("Not closed"));
        }
        SECTION("forgotten") {
            r.For(5200);
            r.Tap(&Input::esc);
            CHECK(r.closes == 0);
        }
    }
    SECTION("the game list: twice, and only in front") {
        r.h.list_step(true, false, 1000);
        r.h.list_step(false, false, 1050);
        r.h.list_step(true, true, 1100);
        r.h.list_step(false, true, 1150);
        CHECK(r.closes == 0);
        r.h.list_step(true, true, 1200);
        CHECK(r.closes == 1);
    }
}

TEST_CASE("Mouse: an analog keyboard that types letters is told so", "[ember_mouse]") {
    const std::string text = "Keyboard is in typing mode: switch to the game profile";
    Run r;
    r.in.letters = true;
    SECTION("held") {
        r.For(600);
        CHECK(r.Said(text));
    }
    SECTION("tapped twice") {
        r.in.letters = false;
        r.For(100);
        r.Tap(&Input::letters, 80);
        CHECK_FALSE(r.Said(text));
        r.Tap(&Input::letters, 80);
        CHECK(r.Said(text));
    }
    SECTION("not when the keyboard itself is the controller") {
        r.in.keys_are_game = true;
        r.For(600);
        CHECK_FALSE(r.Said(text));
    }
    SECTION("not when the controller moves with it") {
        r.in.pad_used = true;
        r.For(600);
        CHECK_FALSE(r.Said(text));
    }
}

TEST_CASE("Mouse: playing or not comes from the patch's frame count", "[ember_mouse]") {
    Helper h;
    Ctx c{.sampling = 5, .ready = 1, .frames = 10, .tag = {'Z', 'C', 'X', '1'}, .zero = 0};
    h.ctx_step(&c, 1000);
    CHECK(h.playing == 0);
    ++c.frames;
    h.ctx_step(&c, 1010);
    CHECK(h.playing == 1);
    h.ctx_step(&c, 1100);
    CHECK(h.playing == 1);
    h.ctx_step(&c, 1300);
    CHECK(h.playing == 0);
    CHECK(h.ui_played);
    auto bad = c;
    bad.tag[0] = 'Y';
    h.ctx_step(&bad, 1310);
    CHECK(h.playing == -1);
    CHECK_FALSE(h.ui_played);
    CHECK(h.ever_played);
    h.ctx_step(nullptr, 1320);
    CHECK(h.playing == -1);
}

TEST_CASE("Mouse: which camera patch the game has", "[ember_mouse]") {
    CHECK(DecidePatch(true, true, true) == CameraPatch::BuiltIn);
    CHECK(DecidePatch(false, true, true) == CameraPatch::Mod);
    CHECK(DecidePatch(false, true, false) == CameraPatch::None); // another mod's code at that place
    CHECK(DecidePatch(false, false, true) == CameraPatch::None);

    constexpr std::array<CodeRange, 2> code{{{0x3C46280, 284}, {0x625370, 4}}};
    const auto hit = [&](std::vector<u32> words) { return CheatWritesInto(words, code); };
    CHECK(hit({0x04000000, 0x03C46280, 0xD503201F}));
    CHECK(hit({0x04000000, 0x00000010, 1, 0x08000000, 0x03C46398, 1, 2})); // the second code
    CHECK(hit({0x08000000, 0x0062536C, 1, 2}));                            // reaches into it
    CHECK_FALSE(hit({0x04000000, 0x0062536C, 1}));
    CHECK_FALSE(hit({0x04000000, 0x03C4639C, 1})); // right behind
    CHECK_FALSE(hit({0x04100000, 0x03C46280, 1})); // the heap, not main
    CHECK_FALSE(hit({0x580F0000, 0x03C46280}));    // a load
    CHECK_FALSE(hit({0x04000000}));
    CHECK_FALSE(hit({}));
}

TEST_CASE("Mouse: a stuck input thread holds nothing down", "[ember_mouse]") {
    SetOverride(Override{.buttons = OutA});
    REQUIRE(GetOverride());
    CHECK(GetOverride()->buttons == OutA);
    std::this_thread::sleep_for(std::chrono::milliseconds{160});
    CHECK_FALSE(GetOverride());
    SetOverride(std::nullopt);

    PublishPad({.pad = PadA});
    const u32 packet = ReadPad().packet;
    PublishPad({.pad = PadA});
    CHECK(ReadPad().packet == packet);
    PublishPad({});
    CHECK(ShiftOnPad({.pad = PadA}));
    CHECK_FALSE(ShiftOnPad({.pad = PadA, .walking = true})); // sprinting: Esc is the menu
    CHECK_FALSE(ShiftOnPad({.pad = PadX}));
    CHECK(ReadPad().packet == packet + 1);
}

namespace {

int UsKey(int place) { // Qt::Key
    switch (place) {
    case Ember::PlaceShift:
        return 0x01000020;
    case Ember::PlaceTab:
        return 0x01000001;
    case Ember::PlaceSpace:
        return ' ';
    default: {
        static const std::array<std::pair<int, char>, 14> keys{{{0x02, '1'}, {0x03, '2'}, {0x04, '3'},
            {0x05, '4'}, {0x10, 'Q'}, {0x11, 'W'}, {0x12, 'E'}, {0x1E, 'A'}, {0x1F, 'S'}, {0x20, 'D'},
            {0x21, 'F'}, {0x23, 'H'}, {0x25, 'K'}, {0x2E, 'C'}}};
        return std::ranges::find(keys, place, &std::pair<int, char>::first)->second;
    }
    }
}

Ember::Bindings Controller(const std::string& guid) {
    Ember::Bindings b;
    for (size_t i = 0; i < b.buttons.size(); ++i) {
        b.buttons[i] = "engine:sdl,guid:" + guid + ",port:0,button:" + std::to_string(i);
    }
    b.sticks = {"engine:sdl,guid:" + guid + ",axis_x:0,axis_y:1", "engine:sdl,guid:" + guid + ",axis_x:2,axis_y:3"};
    return b;
}

struct Folder {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("ember-mouse-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Folder() {
        std::filesystem::create_directories(path);
    }
    ~Folder() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

} // Anonymous namespace

TEST_CASE("Mouse: the recommended layout", "[ember_mouse]") {
    using namespace Settings::NativeButton;
    const auto layout = Ember::RecommendedLayout(&UsKey);
    CHECK(layout.buttons[A] == "engine:keyboard,code:16777248,toggle:0");
    CHECK(layout.buttons[X] == "engine:keyboard,code:32,toggle:0");
    CHECK(layout.buttons[Y] == "engine:mouse,button:0,toggle:0");
    CHECK(layout.buttons[ZR] == "engine:mouse,button:1,toggle:0");
    CHECK(layout.buttons[DUp] == "engine:keyboard,code:49,toggle:0");
    CHECK(layout.buttons[DLeft] == "engine:keyboard,code:50,toggle:0");
    CHECK(layout.sticks[1] == "[empty]");
    CHECK(layout.sticks[0].starts_with("engine:analog_from_button,up:engine$0keyboard$1code$087$1toggle$00,down:"));
    // Every button has a key of its own, and none of them walks.
    std::vector<std::string> all{layout.buttons.begin(), layout.buttons.end()};
    std::ranges::sort(all);
    CHECK(std::ranges::adjacent_find(all) == all.end());
    CHECK(Ember::UsesKeyboard(layout));
    CHECK_FALSE(Ember::UsesKeyboard(Controller("aa")));

    SECTION("only the mouse buttons: keys and sticks stay") {
        const auto own = Controller("aa");
        const auto mixed = Ember::MouseButtonsOnly(own, std::nullopt, layout);
        CHECK(mixed.sticks == own.sticks);
        CHECK(mixed.buttons[A] == own.buttons[A]);
        CHECK(mixed.buttons[L] == own.buttons[L]);
        CHECK(mixed.buttons[Y] == layout.buttons[Y]);
        CHECK(mixed.buttons[B] == layout.buttons[B]);
    }
    SECTION("buttons of the helper program come back") {
        const std::string helper = "engine:cemuhookudp,guid:0000000000000000000000007f000001,port:26760,pad:0,button:8192";
        auto own = Controller("aa");
        own.buttons[A] = own.buttons[X] = own.buttons[Plus] = own.sticks[1] = helper;
        own.buttons[DUp] = own.buttons[DLeft] = helper;
        CHECK(Ember::PointsAtHelper(helper));
        CHECK_FALSE(Ember::PointsAtHelper(own.buttons[L]));
        CHECK(Ember::HelperServes("fritchii.exe"));
        CHECK(Ember::HelperServes("Eden.exe"));
        CHECK_FALSE(Ember::HelperServes("ember.exe"));
        CHECK_FALSE(Ember::HelperServes(""));
        CHECK_FALSE(Ember::PointsAtHelper("engine:cemuhookudp,guid:0000000000000000000000007f000001,port:26761"));
        const auto pad = Ember::MouseButtonsOnly(own, Ember::PadButtons{"pad a", "pad x", "pad +", "pad up"}, layout);
        CHECK(pad.buttons[A] == "pad a");
        CHECK(pad.buttons[X] == "pad x");
        CHECK(pad.buttons[Plus] == "pad +");
        CHECK(pad.buttons[DUp] == "pad up");
        CHECK(pad.buttons[DLeft] == layout.buttons[DLeft]); // unknown on the gamepad
        CHECK(pad.buttons[DDown] == own.buttons[DDown]);
        CHECK(pad.sticks[1] == "[empty]");
        CHECK(Ember::MouseButtonsOnly(own, std::nullopt, layout).buttons[A] == layout.buttons[A]);
    }
    SECTION("the order of a binding's parts does not matter") {
        auto other = layout;
        other.buttons[A] = "toggle:0,code:16777248,engine:keyboard";
        CHECK(Ember::SameButtons(layout, other));
        other.buttons[A] = "toggle:0,code:70,engine:keyboard";
        CHECK_FALSE(Ember::SameButtons(layout, other));
    }
}

TEST_CASE("Mouse: the old bindings are never lost", "[ember_mouse]") {
    const Folder folder;
    const Ember::BindingsBackup backup{folder.path};
    const auto layout = Ember::RecommendedLayout(&UsKey);
    const auto first = Controller("aa"), second = Controller("bb");
    const auto older = [&] {
        std::ifstream in{folder.path / "ember-bindings-older.txt", std::ios::binary};
        return Ember::ReadBindings(std::string{std::istreambuf_iterator<char>{in}, {}});
    };
    CHECK_FALSE(backup.Load());
    REQUIRE(backup.Keep(layout, layout)); // in use already: that is nobody's old binding
    CHECK_FALSE(backup.Load());
    REQUIRE(backup.Keep(first, layout));
    CHECK(backup.Load() == first);
    REQUIRE(backup.Keep(layout, layout)); // the button pressed again: the layout is no old binding
    CHECK(backup.Load() == first);

    SECTION("a few keys changed since: restoring still means the controller") {
        auto edited = layout;
        edited.buttons[3] = "engine:keyboard,code:70,toggle:0";
        REQUIRE(backup.Keep(edited, layout));
        CHECK(backup.Load() == first);
        CHECK(older() == edited);
    }
    SECTION("another controller bound since: that one is the one to restore") {
        REQUIRE(backup.Keep(second, layout));
        CHECK(backup.Load() == second);
        CHECK(older() == first);
    }
    SECTION("restored: the backup is used up, but not gone") {
        backup.Done();
        CHECK_FALSE(backup.Load());
        CHECK(older() == first);
    }
    SECTION("a damaged file is no backup") {
        std::ofstream{folder.path / "ember-bindings.txt"} << "Ember";
        CHECK_FALSE(backup.Load());
        auto text = Ember::WriteBindings(first);
        CHECK(Ember::ReadBindings(text) == first);
        text.resize(text.size() - 5);
        CHECK_FALSE(Ember::ReadBindings(text));
    }
    SECTION("where nothing can be written, nothing may be replaced") {
        CHECK_FALSE(Ember::BindingsBackup{folder.path / "missing" / "folder"}.Keep(first, layout));
    }
}
