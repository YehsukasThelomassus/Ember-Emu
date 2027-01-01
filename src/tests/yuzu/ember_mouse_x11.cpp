// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

// What mouse and keyboard play takes from X11 (yuzu/fritchii/ember_mouse_desktop_x11.cpp), against a
// real server: xvfb-run ember_mouse_x11_tests. The mouse and the keys are the XTEST extension's.

#include <cstdlib>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <xcb/xcb.h>
#include <xcb/xtest.h>

#include "yuzu/fritchii/ember_mouse_desktop.h"
#include "yuzu/fritchii/ember_mouse_layout.h"

using Ember::Desktop;

namespace {

struct Player {
    xcb_connection_t* c = xcb_connect(nullptr, nullptr);
    xcb_screen_t* screen = xcb_setup_roots_iterator(xcb_get_setup(c)).data;

    ~Player() {
        xcb_disconnect(c);
    }
    void Done() const { // everything asked for has happened
        std::free(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
    }
    xcb_window_t Window(xcb_window_t parent, int x, int y, int w, int h) const {
        const xcb_window_t id = xcb_generate_id(c);
        xcb_create_window(c, XCB_COPY_FROM_PARENT, id, parent, static_cast<s16>(x),
                          static_cast<s16>(y), static_cast<u16>(w), static_cast<u16>(h), 0,
                          XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        xcb_map_window(c, id);
        Done();
        return id;
    }
    void Focus(xcb_window_t window) const {
        xcb_set_input_focus(c, XCB_INPUT_FOCUS_PARENT, window, XCB_CURRENT_TIME);
        Done();
    }
    void Fake(int type, int detail, int x = 0, int y = 0) const {
        xcb_test_fake_input(c, static_cast<u8>(type), static_cast<u8>(detail), 0, XCB_NONE,
                            static_cast<s16>(x), static_cast<s16>(y), 0);
        Done();
    }
};

} // Anonymous namespace

TEST_CASE("Mouse play on X11: windows, keys and a held pointer", "[ember][mouse][x11]") {
    if (!std::getenv("DISPLAY")) SKIP("no X server");
    const Player player;
    REQUIRE(xcb_connection_has_error(player.c) == 0);

    // The main window, the picture inside it, and another program.
    const auto main = player.Window(player.screen->root, 100, 50, 640, 400);
    const auto picture = player.Window(main, 20, 30, 600, 340);
    const auto other = player.Window(player.screen->root, 0, 0, 50, 40);

    std::pair<int, int> moved{};
    int reports = 0;
    Desktop desktop{[&](int dx, int dy) {
        moved.first += dx;
        moved.second += dy;
        ++reports;
    }};

    player.Focus(main);
    desktop.Wait(false);
    CHECK(desktop.InFront(main));
    CHECK(desktop.InFront(picture));
    CHECK_FALSE(desktop.InFront(other));
    CHECK_FALSE(desktop.InFront(0));
    const auto place = desktop.Place(picture);
    REQUIRE(place);
    CHECK(place->left == 120);
    CHECK(place->top == 80);
    CHECK(place->right == 720);
    CHECK(place->bottom == 420);

    // Not held: nothing is read.
    player.Fake(XCB_MOTION_NOTIFY, 1, 5, 5);
    desktop.Wait(false);
    CHECK(reports == 0);

    const auto steps = [&](int count) {
        for (int i = 0; i < count; ++i) {
            desktop.Wait(true);
            desktop.Hold(place);
        }
    };
    desktop.Hold(place);
    steps(10);
    const auto middle = [&] {
        const auto p = desktop.Pointer();
        return p && p->x == 420 && p->y == 250;
    };
    CHECK(middle());
    moved = {};
    for (int i = 0; i < 50; ++i) {
        player.Fake(XCB_MOTION_NOTIFY, 1, 7, -3);
        steps(1);
    }
    steps(20);
    CHECK(moved == std::pair{350, -150}); // every count, none of the way back to the middle
    CHECK(middle());

    // The keys, by place.
    CHECK_FALSE(desktop.DownAt(Ember::KeyCodeAt(Ember::PlaceF)));
    player.Fake(XCB_KEY_PRESS, Ember::KeyCodeAt(Ember::PlaceF));
    player.Fake(XCB_KEY_PRESS, Ember::KeyCodeAt(Ember::PlaceShift));
    player.Fake(XCB_BUTTON_PRESS, 1);
    steps(20);
    CHECK(desktop.DownAt(Ember::KeyCodeAt(Ember::PlaceF)));
    CHECK(desktop.Down(Desktop::Key::Shift));
    CHECK(desktop.Down(Desktop::Key::Click));
    CHECK_FALSE(desktop.Down(Desktop::Key::Esc));
    player.Fake(XCB_KEY_RELEASE, Ember::KeyCodeAt(Ember::PlaceF));
    player.Fake(XCB_KEY_RELEASE, Ember::KeyCodeAt(Ember::PlaceShift));
    player.Fake(XCB_BUTTON_RELEASE, 1);
    steps(20);
    CHECK_FALSE(desktop.DownAt(Ember::KeyCodeAt(Ember::PlaceF)));
    CHECK_FALSE(desktop.Down(Desktop::Key::Shift));
    CHECK_FALSE(desktop.Down(Desktop::Key::Click));

    // Another program comes to the front.
    player.Focus(other);
    steps(20);
    CHECK_FALSE(desktop.InFront(picture));
    CHECK(desktop.InFront(other));

    // Given back: the pointer moves again, and nothing is read.
    desktop.Hold(std::nullopt);
    desktop.Wait(false);
    moved = {};
    player.Fake(XCB_MOTION_NOTIFY, 1, 30, 20);
    desktop.Wait(false);
    CHECK(moved == std::pair{0, 0});
    CHECK_FALSE(middle());

    // A window that is gone is no error.
    xcb_destroy_window(player.c, main);
    player.Done();
    desktop.Wait(false);
    CHECK_FALSE(desktop.Place(picture));
    CHECK_FALSE(desktop.InFront(picture));
}

TEST_CASE("Mouse play on X11: what the keys are called", "[ember][mouse][x11]") {
    if (!std::getenv("DISPLAY")) SKIP("no X server");
    CHECK(Ember::CharacterAt(Ember::PlaceW) == 'W');
    CHECK(Ember::CharacterAt(Ember::PlaceK) == 'K');
    CHECK(Ember::CharacterAt(Ember::Place1) == '1');
}
