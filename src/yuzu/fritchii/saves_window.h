// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

class QWidget;

namespace FritchiiUi {

/// The Saves window (Fritchii v5.8.3): export the saves to a .zip, import them from one, or copy
/// into Ember from Fritchii, Eden or Lichii 150+ (their folders are only read). Saves that get
/// replaced are backed up first. `emulation_running` blocks it while a game runs.
void ShowSavesWindow(QWidget* parent, const std::function<bool()>& emulation_running);

} // namespace FritchiiUi
