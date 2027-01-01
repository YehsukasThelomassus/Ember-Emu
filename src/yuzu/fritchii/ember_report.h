// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"
#include "yuzu/fritchii/ember_play.h"

// The performance report in words: one session, two compared, and the file they are kept in
// (config/ember-sessions.ini). Free of Qt and of the emulator (tests/yuzu/ember_report.cpp).
// ember_report_window.h shows the same lines "Copy as text" gives.
namespace Ember {

/// The sessions kept, oldest first. Shorter ones are not worth a line.
inline constexpr size_t KeptReports = 20;
inline constexpr double ShortestReport = 60;
/// Ten frames make the 1% low, and ten the 0.1% low; with fewer there is no number.
inline constexpr u32 LeastForLowest = 10 * Collector::LeastForLow;
/// Two sessions of the same settings easily differ by this much (frame_budget_view.h takes a
/// frame rate 3% under its goal for reached, too).
inline constexpr double ClearDifference = 0.03;

struct Row {
    std::string name;
    std::string value;
};

/// What the player sees for one session.
[[nodiscard]] std::vector<Row> Describe(const PlayReport& report);

struct ComparedRow {
    std::string name;
    std::string first;
    std::string second;
    std::string difference; ///< from first to second; empty where none is judged
};
struct Comparison {
    std::vector<ComparedRow> rows;
    /// What to know before trusting it: too little play, new shaders, other settings.
    std::vector<std::string> notes;
};
[[nodiscard]] Comparison Compare(const PlayReport& first, const PlayReport& second);

/// For the clipboard: nothing but the lines above. `when`: the dates as shown.
[[nodiscard]] std::string AsText(const PlayReport& report, std::string_view when);
[[nodiscard]] std::string AsText(const PlayReport& first, std::string_view first_when,
                                 const PlayReport& second, std::string_view second_when);

/// Adds a session, or nothing when it was too short, and drops the oldest over KeptReports.
bool AddReport(std::vector<PlayReport>& reports, PlayReport report);

[[nodiscard]] std::string SerializeReports(const std::vector<PlayReport>& reports);
/// A session with a line that can't be read is left out; lines it does not know are skipped.
[[nodiscard]] std::vector<PlayReport> ParseReports(std::string_view text);

} // namespace Ember
