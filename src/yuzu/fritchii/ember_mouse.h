// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QString>

class QDialog;
class QMainWindow;
class QWidget;

namespace InputCommon {
class InputSubsystem;
}

// Mouse and keyboard play for Ocarina of Time 2.0.0: the window (Tools > Mouse and Keyboard), Auto
// Setup's question, and what connects the main window with the input thread (ember_mouse_input.h)
// and the decisions (common/mouse_play.h). Off by default, and then nothing of it runs.
//
// Settings (group Controls): mouse_play and mouse_play_*. The old bindings are in
// config/ember-bindings.txt. FRITCHII_EMBER_MOUSE=0 turns all of it off.
// Beside a running ZeldaMouse.exe Ember's own support stays off for that game.
// Windows, and Linux with X11 windows; elsewhere the functions do nothing.
namespace EmberMouse {

struct Hooks {
    std::function<QWidget*()> render; ///< the render window
    std::function<bool()> in_game;    ///< from the start of a game to its end
    std::function<bool()> running;    ///< ... and not paused
    std::function<void(bool ask)> close;
    std::function<void()> save;       ///< write the settings
    InputCommon::InputSubsystem* input{};
};
/// Once, when the main window is built.
void Install(QMainWindow* window, Hooks hooks);
void GameStarting();
void GameStopping();

/// Ctrl+F9: with this feature in use it lets the mouse go and takes it again. False: not in use.
[[nodiscard]] bool ToggleFree();

/// Tools > Mouse and Keyboard.
void ShowWindow(QWidget* parent);
/// One line for the home page's card.
[[nodiscard]] QString StatusText();

/// Auto Setup's answer. Mouse and keyboard takes the recommended layout (the old bindings are
/// kept); back to the controller puts them back if the layout is still in place.
void Choose(bool mouse_and_keyboard);

} // namespace EmberMouse
