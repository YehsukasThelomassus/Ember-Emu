// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <utility>
#include <vector>

#include <QString>

// Settings in the words of the settings window (qt_common/config/shared_translation.cpp), for the
// performance report and the settings history.
namespace EmberSettings {

/// What the player calls the setting saved as `label`; the label in plain words when no text
/// exists for it.
[[nodiscard]] QString NameOf(const std::string& label);
/// A saved value as the settings window shows it. Free text (folders, names) is never shown:
/// empty then.
[[nodiscard]] QString ValueOf(const std::string& label, const std::string& value);

/// The settings Ocarina of Time's picture depends on, as they are now: name and value.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> Picture();

} // namespace EmberSettings
