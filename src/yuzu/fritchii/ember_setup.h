// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "yuzu/fritchii/ember_plan.h"

class QWidget;

namespace VkDeviceInfo {
class Record;
}

// Ember Auto Setup: one window on the first plain launch, and later from Tools. It shows the PC it
// found and three choices with their reasons (ember_plan.h). It takes the place of the questions
// about the recommended settings, Max Resolution, the faster mode for AMD and 60 or 30 FPS: its
// answer answers them. A player from an earlier version sees it once too; until they choose,
// their settings stay as they are, and they are backed up before a choice replaces them.
//
// On AMD's Windows driver it also reads AMD Software's graphics settings (ember_adrenalin.h), fits the
// plan to them, and shows what should change there and how. It looks again when the player is back.
//
// UISettings ember_setup: empty until answered, then the choice.
// FRITCHII_EMBER_SETUP: 0 brings the separate questions back; "ask" asks at every plain launch.
namespace EmberSetup {

/// Not switched off (FRITCHII_EMBER_SETUP=0).
[[nodiscard]] bool Enabled();

/// Whether this plain launch asks.
[[nodiscard]] bool Due();

/// A new version recommends other settings: ask again at the next plain launch.
void AskAgain();

/// This PC, for the card a game would run on.
[[nodiscard]] Ember::Facts ReadFacts(const QWidget* window,
                                     const std::vector<VkDeviceInfo::Record>& records);

struct Answer {
    std::optional<Ember::Plan> plan; ///< empty: the settings stay
    bool choose_myself{};            ///< open the settings now
    bool mouse_and_keyboard{};       ///< how they play; counts with a plan only
};
/// Shows the window. Closing it leaves the settings alone.
[[nodiscard]] Answer Ask(QWidget* parent, const std::vector<VkDeviceInfo::Record>& records);

/// A later plain launch: says it once when AMD Software has a setting that holds Ember back, for the
/// settings Ember has now. Asks the driver in the background, then shows a window over `parent`.
/// `may_ask` says whether a window fits now (no game); `run_setup` opens Auto Setup; `save` saves the
/// configuration.
void WatchDriver(QWidget* parent, const std::vector<VkDeviceInfo::Record>& records,
                 std::function<bool()> may_ask, std::function<void()> run_setup,
                 std::function<void()> save);

/// Puts the plan into the settings (the caller saves them).
void Apply(const Ember::Plan& plan);

/// Records the answer, for this question and the ones it replaces (the caller saves).
void MarkAnswered(const Answer& answer);

} // namespace EmberSetup
