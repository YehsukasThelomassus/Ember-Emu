// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "common/common_types.h"
#include "common/mouse_play.h"

// What mouse and keyboard play needs from the system, and nothing else: the mouse's own counts, a
// few keys, which window is in front, and a pointer that rests in the middle of the picture.
// Two versions: Windows (ember_mouse_desktop_win.cpp) and X11 (ember_mouse_desktop_x11.cpp), which
// also covers XWayland and Steam's gaming mode. Nothing here is installed in the system or outlives
// the program: no hooks, no driver, no service, and no setting of the system is changed.
namespace Ember {

/// A window's number: HWND on Windows, the window's ID on X11. 0: none.
using WindowId = std::uintptr_t;

class Desktop {
public:
    using Rect = Common::MousePlay::Rect;
    using Point = Common::MousePlay::Point;
    enum class Key { Alt, Ctrl, Shift, Esc, Up, Right, Down, Left, Enter, Faster, Slower, Click };

    /// `moved` gets the mouse's counts, only from Wait and only while the pointer is held.
    /// Made, used and destroyed by one thread.
    explicit Desktop(std::function<void(int dx, int dy)> moved);
    ~Desktop();

    /// Sleeps until the next step is due, at the latest when the mouse moves while it is held.
    void Wait(bool held);
    [[nodiscard]] bool Down(Key key);
    /// A key by the code KeyCodeAt gave.
    [[nodiscard]] bool DownAt(int code);

    /// The window's place on the screen, in the screen's own pixels.
    [[nodiscard]] std::optional<Rect> Place(WindowId window);
    /// Whether the window, or the one it is a part of, is the one that gets the keys.
    [[nodiscard]] bool InFront(WindowId window);
    /// A menu of the window is open, or it is being moved or resized by its frame.
    [[nodiscard]] bool InMenu(WindowId window);
    [[nodiscard]] int Dpi(WindowId window);
    [[nodiscard]] std::optional<Point> Pointer();

    /// Holds the pointer in the middle of the picture and reads the mouse, or gives it back.
    /// To be called again at each step: other programs can end the hold.
    void Hold(const std::optional<Rect>& picture);

private:
    struct Own;
    std::unique_ptr<Own> own;
};

/// The code of the key at a place on the keyboard (ember_mouse_layout.h), and the character it
/// writes with the keyboard's language: 'A'..'Z', '0'..'9' or another sign.
[[nodiscard]] int KeyCodeAt(int place);
[[nodiscard]] int CharacterAt(int place);
/// The system's clock in milliseconds; it may overflow.
[[nodiscard]] u32 Milliseconds();

} // namespace Ember
