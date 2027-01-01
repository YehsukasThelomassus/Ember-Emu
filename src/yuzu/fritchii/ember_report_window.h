// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include "yuzu/fritchii/ember_play.h"

class QWidget;

// Tools > Performance Report: how the last sessions of Ocarina of Time ran, two side by side, and
// "Copy as Text" (ember_report.h has the words). ember_adaptive.cpp measures.
//
// UISettings ember_report or FRITCHII_EMBER_REPORT=0 turn it off: no session is kept then.
namespace EmberReport {

[[nodiscard]] bool Wanted();

/// After a game: adds its parts to config/ember-sessions.ini, the only place they go.
void Keep(std::vector<Ember::PlayReport> parts);

/// True when the switch in it was changed (the caller saves the settings).
[[nodiscard]] bool ShowWindow(QWidget* parent, bool game_running);

} // namespace EmberReport
