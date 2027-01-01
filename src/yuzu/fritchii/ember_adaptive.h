// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include <QString>

class QWidget;

namespace VkDeviceInfo {
class Record;
}

// Ember Adaptive Tuning: measures Ocarina of Time while it is played (docked) and, after the
// game, may suggest one step of the picture size (ember_tuning.h decides). Nothing changes in
// play; a step takes effect when the game starts next.
//
// UISettings ember_tuning: empty suggests (the default), "auto" takes the steps by itself (each
// is shown and can be undone; 30 FPS is always asked), "off" measures nothing.
// The results are in config/ember-tuning.ini and go nowhere else.
// FRITCHII_EMBER_TUNING=0 turns all of it off.
namespace EmberAdaptive {

/// From the status bar's timer while OoT runs. `shaders_building` as shown there.
void Tick(const std::vector<VkDeviceInfo::Record>& records, int shaders_building);

/// FRITCHII_EMBER_PLAYTEST=<minutes>: "Playtest: 3:20 of 6:00 played" for the status bar, counting
/// only time with a player at the controls. A sound tells when it is reached. Else empty.
[[nodiscard]] QString PlaytestText();

/// The game has stopped: sums the session up and decides. True when a step was taken (automatic
/// only; the caller saves the settings).
[[nodiscard]] bool GameStopped(const QWidget* window,
                               const std::vector<VkDeviceInfo::Record>& records);

/// A calm moment: shows an automatic step not seen yet, or the waiting suggestion. True when the
/// settings changed (the caller saves them).
[[nodiscard]] bool OfferOnce(QWidget* parent, const std::vector<VkDeviceInfo::Record>& records);

/// Tools > Ember Adaptive Tuning: the mode, the last results, and Undo. True as above.
[[nodiscard]] bool ShowWindow(QWidget* parent, bool game_running);

/// One line for the home page: the last result, or what there is to expect.
[[nodiscard]] QString StatusText();

/// Auto Setup ran: measure anew.
void StartOver();

} // namespace EmberAdaptive
