// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "common/mouse_play.h"
#include "yuzu/fritchii/ember_mouse_desktop.h"
#include "yuzu/fritchii/ember_mouse_overlay.h"

// The mouse while Ocarina of Time is played with mouse and keyboard: between the system
// (ember_mouse_desktop.h) and common/mouse_play.h. Ported from mc_run() of the ZeldaMouse helper (helper/mouse_capture.h, MIT:
// LICENSES/MIT-MouseCamera.txt). Inside the emulator it needs no window search, no injected input
// and no change of the system's pointer settings: it reads the mouse's own counts while the game's
// window is in front, and holds the resting pointer in the middle of the picture.
//
// The keys looked at are the few below, only while the game has the mouse, and are never kept.
namespace Ember {

class MouseInput {
public:
    /// The letters of the layout as the system's key codes (KeyCodeAt).
    struct Keys {
        int w, a, s, d, f, k;
    };
    /// What the window side knows.
    struct Host {
        WindowId picture{};  ///< the render window
        WindowId list{};     ///< the main window while no game runs, else empty
        double aspect{};     ///< height / width, 0 = Stretch
        bool allowed{};      ///< the game runs with the mouse camera; no pause, menu or dialog
        bool second_a{};     ///< F is a second key for A (the recommended layout)
        bool keys_are_game{};///< the keyboard itself is the controller
        bool talk_keys{true};///< Esc, and Space and click in conversations
        bool invert{};       ///< up and down
        double aim_speed{1}; ///< of the camera's degrees
        bool click_shoots{}; ///< left click while "use item" is held
    };
    struct Events { ///< called from the input thread
        std::function<void(bool captured)> captured;
        std::function<void(int level, bool acceleration)> changed;
        std::function<void(bool ask)> close;
    };

    MouseInput(Keys keys, const MouseOverlay::Keys& names, int level, bool acceleration,
               Events events);
    ~MouseInput(); ///< gives the pointer back

    void SetHost(const Host& host);
    /// From the settings window. level 0..13.
    void SetFeel(int level, bool acceleration);
    /// Ctrl+F9: lets the mouse go until the picture is clicked, or takes it again.
    void ToggleFree();
    void NewGame();
    /// One line near the top of the picture.
    void Say(const std::string& text, u32 ms);

private:
    void Run();
    void Look(u32 now);
    void Capture(bool on);
    void Moved(int dx, int dy);
    [[nodiscard]] Common::MousePlay::Input ReadKeys(const Host& now_host, u32 now);

    const Keys keys;
    const Events events;
    Common::MousePlay::Helper helper;
    Common::MousePlay::Mover mover;
    MouseOverlay overlay;

    std::mutex mutex;
    Host host;
    std::optional<std::pair<int, bool>> feel;
    std::optional<std::pair<std::string, u32>> say;
    std::atomic<bool> stop{}, toggle{}, new_game{};

    // The input thread's own.
    Desktop* desktop{};
    bool active{}, freed{}, have_rect{};
    Common::MousePlay::Rect rect{};
    WindowId rect_of{}, list{};
    u32 rect_time{};
    int dpi{96};
    double moved_x{}, moved_y{}; ///< game pixels since the last step
    bool invert{}, attack_was{}, attack_is_click{}, aim_was{};
    double aim_speed{1};
    Common::MouseAim::Trigger trigger;
    u32 left_seen{}, used{};
    std::thread thread;
};

} // namespace Ember
