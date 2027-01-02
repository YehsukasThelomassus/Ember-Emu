// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

class QWidget;

// Earlier saves: Ember copies a game's saves when it starts and when it ends, if they changed
// (ember_saves.h has the copies). Nothing leaves the PC. And what to do about a game that keeps
// ending by itself.
//
// UISettings ember_save_copies or FRITCHII_EMBER_SAVE_COPIES=0 turn the copies off. The one
// before an earlier save is put back is always made.
namespace EmberSaves {

/// The loaded game is about to run / has ended.
void GameStarting();
void GameStopped();
/// The player asked for the end: what happens from here on is no crash of the game.
void GameStopping();

struct Ways {
    std::function<void()> settings_history;
    std::function<void()> export_log;
};
/// At a start without a game. Asks when a game ended by itself twice in a row; true if it did.
bool AfterCrash(QWidget* parent, const Ways& ways);

void ShowWindow(QWidget* parent, const std::function<bool()>& emulation_running);

} // namespace EmberSaves
