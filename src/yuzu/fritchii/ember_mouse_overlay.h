// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "common/mouse_play.h"

// What mouse and keyboard play shows over the game: a short message, a strip of keys until Link is
// first controlled, and a panel with every key. Ported from the ZeldaMouse helper (helper/overlay.h
// and the message window of helper/ZeldaMouse.c, MIT: LICENSES/MIT-MouseCamera.txt): the same
// texts, sizes, colours and times. Small click-through windows of their own, so they neither need
// the renderer nor take focus or clicks; drawn by their own thread, so they never delay the mouse.
// Left out: the frames-per-second window (Ember has its own).
// Two versions: Windows (ember_mouse_overlay.cpp) and X11 (ember_mouse_overlay_x11.cpp).
namespace Ember {

class MouseOverlay {
public:
    using Rect = Common::MousePlay::Rect;
    /// The keys' names on this keyboard, for the texts (the letters move with the layout).
    struct Keys {
        std::wstring move = L"[W][A][S][D]", talk = L"[F]", quick = L"[Q][E]", map = L"[C]",
                     hide = L"[H]", help = L"[K]";
    };
    struct State {
        bool active{};  ///< the game is in front and has the mouse
        bool help{};    ///< the panel
        bool strip{};   ///< nothing played yet
        Rect picture{};
        u32 used{};     ///< when the player last did something (Milliseconds)
    };

    explicit MouseOverlay(const Keys& keys);
    ~MouseOverlay();

    /// bars: -1 none, else how many of the 14 are lit.
    void Message(const std::string& text, int bars, u32 ms, const Rect& picture);
    void Show(const State& state);

#ifdef _WIN32
    /// The drawing alone: kind 1 the strip, 2 the panel, 0 the message.
    void Draw(HDC dc, const RECT& area, int kind);

private:
    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT OnMessage(HWND window, UINT message, WPARAM w, LPARAM l);
    void Run(HANDLE ready);
    void Tick();
    void PlaceMessage();
    void Place(int kind, bool show, BYTE alpha);

    HWND windows[3]{}; ///< 0 the message, 1 the strip, 2 the panel
    RECT placed[3]{};
    DWORD until{};
#else
private:
    void Run();

    std::condition_variable wake;
    bool stop{}, new_text{};
    u32 until{};
#endif
    void FillTexts(const Keys& keys);

    std::wstring strip;
    std::vector<std::pair<std::wstring, std::wstring>> rows;
    std::wstring title;

    std::mutex mutex;
    State state;
    std::wstring text;
    int bars{-1};
    Rect text_picture{};
    std::thread thread;
};

} // namespace Ember
