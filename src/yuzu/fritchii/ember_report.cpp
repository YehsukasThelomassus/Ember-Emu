// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_report.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <optional>
#include <utility>

#include "yuzu/fritchii/ember_text.h"

namespace Ember {
namespace {

using namespace Text;
using Common::StutterCause;

constexpr const char* NoDifference = "no clear difference";
constexpr const char* NotEnough = "not enough play";

struct CauseText {
    const char* file;
    const char* shown;
};
constexpr std::array<CauseText, static_cast<size_t>(StutterCause::Count)> Causes{{
    {"unknown", "unknown"},
    {"shaders", "new shaders"},
    {"loading", "loading game data"},
    {"saving", "saving the game"},
    {"new-code", "new game code"},
    {"textures", "new textures"},
    {"memory", "the game's memory being rearranged"},
    {"read-back", "the game waiting for a picture from the graphics card"},
    {"gpu-wait", "waiting for the graphics card to finish"},
    {"other-programs", "other programs using the processor"},
}};
constexpr std::array<CauseText, static_cast<size_t>(Limit::Count)> Limits{{
    {"none", ""},
    {"card", "the graphics card"},
    {"processor", "the processor"},
    {"memory", "graphics card memory"},
    {"unclear", "not clear"},
}};
constexpr std::array<const char*, 3> StutterNames{"play", "building", "around"};

/// Strings and lists the file may hold, so that a damaged one can't grow without bound.
constexpr size_t MostText = 120;
constexpr size_t MostSettings = 40;

template <size_t N>
std::optional<size_t> Named(const std::array<CauseText, N>& names, std::string_view name) {
    for (size_t i = 0; i < N; ++i) {
        if (name == names[i].file) {
            return i;
        }
    }
    return std::nullopt;
}

std::string Number(double value, int decimals) {
    char buffer[64];
    const auto end =
        std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, decimals);
    return end.ec == std::errc{} ? std::string{buffer, end.ptr} : std::string{};
}

std::string Time(double seconds) {
    const auto whole = static_cast<s64>(std::llround(std::max(seconds, 0.0)));
    if (whole < 60) {
        return std::to_string(whole) + " s";
    }
    const s64 minutes = (whole + 30) / 60;
    return minutes < 60 ? std::to_string(minutes) + " min"
                        : std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) +
                              " min";
}

std::string Fps(double frame_ms) {
    return frame_ms > 0 ? Number(1000.0 / frame_ms, 1) + " fps" : NotEnough;
}

/// Shares as whole percent; a small one does not become nothing.
std::string Percent(double share) {
    return share > 0 && share < 0.01 ? "under 1%" : Number(share * 100, 0) + "%";
}

std::string Joined(const std::vector<std::string>& parts) {
    std::string out;
    for (const std::string& part : parts) {
        out += (out.empty() ? "" : ", ") + part;
    }
    return out;
}

std::string StutterText(const Stutters& stutters) {
    if (stutters.over_50ms == 0) {
        return "none over 50 ms";
    }
    std::string text = std::to_string(stutters.over_50ms) + " over 50 ms, ";
    text += stutters.over_100ms == 0
                ? "none"
                : std::to_string(stutters.over_100ms) + " of them";
    return text + " over 100 ms, longest " + Number(stutters.longest_ms, 0) + " ms";
}

std::string CauseList(const Stutters& stutters) {
    std::vector<std::pair<u32, size_t>> sorted;
    for (size_t i = 1; i < stutters.causes.size(); ++i) {
        if (stutters.causes[i] != 0) {
            sorted.emplace_back(stutters.causes[i], i);
        }
    }
    std::ranges::stable_sort(sorted, std::greater{}, &std::pair<u32, size_t>::first);
    if (stutters.causes[0] != 0) {
        sorted.emplace_back(stutters.causes[0], 0);
    }
    std::vector<std::string> parts;
    for (const auto& [count, cause] : sorted) {
        parts.push_back(std::string{Causes[cause].shown} + ": " + std::to_string(count));
    }
    return Joined(parts);
}

/// What the player can do about the cause of at least a third of the stutters, most frequent first.
/// Empty when that is nothing: most waits are Ember's business.
std::string WhatHelps(const PlayReport& report) {
    const auto count = [&report](StutterCause cause) {
        const auto index = static_cast<size_t>(cause);
        return report.play.causes[index] + report.building.causes[index];
    };
    struct Help {
        StutterCause cause;
        const char* text;
    };
    static constexpr std::array helps{
        Help{StutterCause::ShaderBuild,
             "At the next start, let \"Preparing shaders\" finish: Ember then knows more of this "
             "game's shaders. New ones get fewer as you play."},
        Help{StutterCause::Loading,
             "Keep the game on an internal SSD, and pause downloads and backups while you play."},
        Help{StutterCause::OtherPrograms,
             "Something else kept the processor busy. Close browsers with video, recorders, "
             "downloads and virus scans before you play."},
        Help{StutterCause::Textures,
             "Lower the render height by one step if this keeps happening in places you know."},
    };
    const u32 all = report.play.over_50ms + report.building.over_50ms;
    std::vector<std::pair<u32, const char*>> useful;
    for (const Help& help : helps) {
        if (const u32 times = count(help.cause); times >= 2 && times * 3 >= all) {
            useful.emplace_back(times, help.text);
        }
    }
    std::ranges::stable_sort(useful, std::greater{}, &std::pair<u32, const char*>::first);
    std::string text;
    for (const auto& [times, help] : useful) {
        text += (text.empty() ? "" : " ") + std::string{help};
    }
    return text;
}

std::string LimitText(const PlayReport& report) {
    const double total = std::accumulate(report.limits.begin(), report.limits.end(), 0.0);
    if (total <= 0) {
        return NotEnough;
    }
    const auto share = [&](Limit limit) {
        return report.limits[static_cast<size_t>(limit)] / total;
    };
    const double missed = 1 - share(Limit::Nothing);
    std::string text;
    if (report.goal_ms > 0) {
        text = Number(1000.0 / report.goal_ms, 0) + " fps reached in " +
               Percent(share(Limit::Nothing)) + " of play.";
        if (missed < 0.01) {
            return text;
        }
        text += " Otherwise: ";
    }
    // One main cause only where it holds for most of the time below the goal.
    std::vector<std::pair<double, size_t>> sorted;
    for (size_t i = 1; i < report.limits.size(); ++i) {
        if (report.limits[i] > 0) {
            sorted.emplace_back(report.limits[i] / total, i);
        }
    }
    std::ranges::stable_sort(sorted, std::greater{}, &std::pair<double, size_t>::first);
    constexpr auto Unclear = static_cast<size_t>(Limit::Unclear);
    const bool mainly = sorted.front().second != Unclear && sorted.front().first >= missed / 2;
    text += mainly ? "mostly " : sorted.size() > 1 ? "no single cause. " : "";
    std::vector<std::string> parts;
    for (const auto& [part, limit] : sorted) {
        parts.push_back(std::string{Limits[limit].shown} + " (" + Percent(part) + ")");
    }
    return text + Joined(parts);
}

std::string NotCounted(const PlayReport& report) {
    std::vector<std::string> parts;
    const auto add = [&parts](const char* name, double seconds) {
        if (seconds >= 1) {
            parts.push_back(std::string{name} + " " + Time(seconds));
        }
    };
    const double rest = report.total_seconds - report.play_seconds - report.building_seconds -
                        report.menu_seconds - report.still_seconds;
    add("menus", report.menu_seconds);
    add("left alone", report.still_seconds);
    add("starting, loading and short gaps around them", rest);
    return parts.empty() ? "nothing" : Joined(parts);
}

double Low(const PlayReport& report) {
    return report.frames >= Collector::LeastForLow ? report.p99_ms : 0;
}
double Lowest(const PlayReport& report) {
    return report.frames >= LeastForLowest ? report.p999_ms : 0;
}

bool EnoughPlay(const PlayReport& report) {
    return report.play_seconds >= LeastSeconds && report.frames >= LeastFrames;
}
bool MostlyBuilding(const PlayReport& report) {
    return report.building_seconds >
           MostShaderShare * (report.play_seconds + report.building_seconds);
}

/// In frames per second, from first to second.
std::string Difference(double first_ms, double second_ms, bool judged) {
    if (first_ms <= 0 || second_ms <= 0) {
        return NotEnough;
    }
    const double change = first_ms / second_ms - 1;
    if (!judged || std::abs(change) < ClearDifference) {
        return NoDifference;
    }
    return Number(std::abs(change) * 100, 0) + (change > 0 ? "% higher" : "% lower");
}

std::string PerTenMinutes(const PlayReport& report) {
    return report.play_seconds < 60
               ? NotEnough
               : Number(report.play.over_50ms * 600.0 / report.play_seconds, 1);
}

std::string Value(const PlayReport& report, std::string_view name) {
    const auto it = std::ranges::find(report.settings, name,
                                      &std::pair<std::string, std::string>::first);
    return it == report.settings.end() ? std::string{"not set"} : it->second;
}

std::string Lines(const std::vector<Row>& rows) {
    std::string out;
    for (const Row& row : rows) {
        out += row.name + ": " + row.value + '\n';
    }
    return out;
}

} // Anonymous namespace

std::vector<Row> Describe(const PlayReport& report) {
    std::vector<Row> rows;
    rows.push_back({"Real play", Time(report.play_seconds) +
                                     (EnoughPlay(report) ? "" : " (short: only a rough idea)")});
    rows.push_back({"Not counted", NotCounted(report)});
    rows.push_back({"Average", Fps(report.frames == 0 ? 0 : report.mean_ms)});
    rows.push_back({"1% low", Fps(Low(report))});
    rows.push_back({"0.1% low", Fps(Lowest(report))});
    rows.push_back({"What held it back", LimitText(report)});
    rows.push_back({"Stutters", StutterText(report.play)});
    if (report.play.over_50ms != 0) {
        rows.push_back({"Likely causes", CauseList(report.play)});
    }
    if (const std::string help = WhatHelps(report); !help.empty()) {
        rows.push_back({"What helps", help});
    }
    if (report.building_seconds >= 1) {
        rows.push_back({"While new shaders were built",
                        Time(report.building_seconds) + ", " + Fps(report.building_mean_ms) +
                            " on average, stutters: " + StutterText(report.building)});
    }
    if (report.around_loading.over_50ms != 0) {
        rows.push_back({"Right around loading or a pause", StutterText(report.around_loading)});
    }
    if (report.stops != 0) {
        rows.push_back({"Loading screens and freezes",
                        std::to_string(report.stops) + " over a quarter second, longest " +
                            Number(report.longest_stop_ms / 1000, 1) + " s"});
    }
    return rows;
}

Comparison Compare(const PlayReport& first, const PlayReport& second) {
    Comparison out;
    const bool enough = EnoughPlay(first) && EnoughPlay(second);
    const bool built = MostlyBuilding(first) || MostlyBuilding(second);
    const bool judged = enough && !built;
    if (!enough) {
        out.notes.push_back("Too little real play to compare. Both need at least " +
                            Number(LeastSeconds / 60, 0) + " minutes.");
    }
    if (built) {
        out.notes.emplace_back("One of them spent much of its time building new shaders, which "
                               "happens on a first visit. Play the same part once more to compare.");
    }
    if (first.goal_ms != second.goal_ms) {
        out.notes.emplace_back("They were played with different frame rate goals.");
    }
    if (judged) {
        out.notes.emplace_back("Fair only if you played the same part of the game both times.");
    }

    const auto times = [&out, judged](const char* name, double a, double b) {
        out.rows.push_back({name, Fps(a), Fps(b), Difference(a, b, judged)});
    };
    times("Average", first.frames == 0 ? 0 : first.mean_ms,
          second.frames == 0 ? 0 : second.mean_ms);
    times("1% low", Low(first), Low(second));
    // Shown, not judged: too few frames stand behind them.
    out.rows.push_back({"0.1% low", Fps(Lowest(first)), Fps(Lowest(second)), {}});
    out.rows.push_back(
        {"Stutters in 10 minutes", PerTenMinutes(first), PerTenMinutes(second), {}});
    out.rows.push_back({"Real play", Time(first.play_seconds), Time(second.play_seconds), {}});
    out.rows.push_back({"While new shaders were built", Time(first.building_seconds),
                        Time(second.building_seconds), {}});

    bool same = true;
    const auto setting = [&](const std::string& name) {
        const std::string a = Value(first, name);
        const std::string b = Value(second, name);
        if (a != b) {
            out.rows.push_back({name, a, b, "changed"});
            same = false;
        }
    };
    for (const auto& [name, value] : first.settings) {
        setting(name);
    }
    for (const auto& [name, value] : second.settings) {
        if (Value(first, name) == "not set") {
            setting(name);
        }
    }
    if (same) {
        out.notes.emplace_back("The picture settings were the same.");
    }
    return out;
}

std::string AsText(const PlayReport& report, std::string_view when) {
    std::string out = "Ember performance report, " + std::string{when} + "\n\n";
    out += Lines(Describe(report));
    if (!report.settings.empty()) {
        out += "\nPicture settings\n";
        for (const auto& [name, value] : report.settings) {
            out += name + ": " + value + '\n';
        }
    }
    return out;
}

std::string AsText(const PlayReport& first, std::string_view first_when,
                   const PlayReport& second, std::string_view second_when) {
    const Comparison comparison = Compare(first, second);
    std::string out = "Ember performance report\nA: " + std::string{first_when} +
                      "\nB: " + std::string{second_when} + "\n\n";
    for (const ComparedRow& row : comparison.rows) {
        out += row.name + ": A " + row.first + ", B " + row.second;
        out += row.difference.empty() ? "\n" : " (B: " + row.difference + ")\n";
    }
    for (const std::string& note : comparison.notes) {
        out += '\n' + note;
    }
    return out + '\n';
}

bool AddReport(std::vector<PlayReport>& reports, PlayReport report) {
    if (report.play_seconds + report.building_seconds < ShortestReport) {
        return false;
    }
    reports.push_back(std::move(report));
    if (reports.size() > KeptReports) {
        reports.erase(reports.begin(),
                      reports.end() - static_cast<std::ptrdiff_t>(KeptReports));
    }
    return true;
}

// ---- The file -------------------------------------------------------------------------------

namespace {

std::array<double*, 11> Times(PlayReport& report) {
    return {&report.goal_ms,          &report.total_seconds, &report.play_seconds,
            &report.building_seconds, &report.menu_seconds,  &report.still_seconds,
            &report.mean_ms,          &report.p99_ms,        &report.p999_ms,
            &report.building_mean_ms, &report.longest_stop_ms};
}

std::array<Stutters*, 3> Parts(PlayReport& report) {
    return {&report.play, &report.building, &report.around_loading};
}

/// One line of a session into `report`. False when it can't be read.
bool ReadLine(PlayReport& report, std::string_view name, std::string_view value) {
    Fields in{value};
    if (name == "when") {
        report.when = in.Number<s64>();
    } else if (name == "times") {
        for (double* const time : Times(report)) {
            *time = in.Number<double>();
            if (*time < 0) {
                return false;
            }
        }
    } else if (name == "counts") {
        report.frames = in.Number<u32>();
        report.stops = in.Number<u32>();
    } else if (name == "stutters" || name == "cause") {
        const auto which = std::ranges::find(StutterNames, in.Text());
        if (which == StutterNames.end()) {
            return true; // a kind this version does not know
        }
        Stutters& stutters = *Parts(report)[static_cast<size_t>(which - StutterNames.begin())];
        if (name == "stutters") {
            stutters.over_50ms = in.Number<u32>();
            stutters.over_100ms = in.Number<u32>();
            stutters.longest_ms = in.Number<double>();
        } else {
            const size_t cause = Named(Causes, in.Text()).value_or(0);
            stutters.causes[cause] += in.Number<u32>();
        }
    } else if (name == "limit") {
        const size_t limit =
            Named(Limits, in.Text()).value_or(static_cast<size_t>(Limit::Unclear));
        const double seconds = in.Number<double>();
        if (seconds < 0) {
            return false;
        }
        report.limits[limit] += seconds;
    } else if (name == "setting") {
        const std::string_view setting = in.Text();
        const std::string_view setting_value = in.Text();
        if (report.settings.size() < MostSettings) {
            report.settings.emplace_back(setting.substr(0, MostText),
                                         setting_value.substr(0, MostText));
        }
    } else if (name == "graph") {
        report.graph.clear();
        while (!in.Whole() && report.graph.size() < GraphColumns) {
            const float average = in.Number<float>();
            const float worst = in.Number<float>();
            if (!(average >= 0 && worst >= average)) {
                return false;
            }
            report.graph.emplace_back(average, worst);
            if (!in.Good()) {
                return false;
            }
        }
    } else {
        return true;
    }
    return in.Whole();
}

} // Anonymous namespace

std::string SerializeReports(const std::vector<PlayReport>& reports) {
    std::string out = "# Ember performance reports. Stays on this PC.\nversion=1\n";
    const auto add = [&out](const char* name, const std::string& line) {
        out += std::string{name} + '=' + line.substr(1) + '\n';
    };
    for (PlayReport report : reports) {
        out += "[session]\n";
        std::string line;
        Put(line, report.when);
        add("when", line);
        line.clear();
        for (const double* const time : Times(report)) {
            Put(line, *time);
        }
        add("times", line);
        line.clear();
        Put(line, report.frames);
        Put(line, report.stops);
        add("counts", line);
        for (size_t part = 0; part < StutterNames.size(); ++part) {
            const Stutters& stutters = *Parts(report)[part];
            if (stutters.over_50ms == 0) {
                continue;
            }
            line.clear();
            Put(line, std::string_view{StutterNames[part]});
            Put(line, stutters.over_50ms);
            Put(line, stutters.over_100ms);
            Put(line, stutters.longest_ms);
            add("stutters", line);
            for (size_t cause = 0; cause < stutters.causes.size(); ++cause) {
                if (stutters.causes[cause] != 0) {
                    line.clear();
                    Put(line, std::string_view{StutterNames[part]});
                    Put(line, std::string_view{Causes[cause].file});
                    Put(line, stutters.causes[cause]);
                    add("cause", line);
                }
            }
        }
        for (size_t limit = 0; limit < report.limits.size(); ++limit) {
            if (report.limits[limit] > 0) {
                line.clear();
                Put(line, std::string_view{Limits[limit].file});
                Put(line, report.limits[limit]);
                add("limit", line);
            }
        }
        for (const auto& [name, value] : report.settings) {
            line.clear();
            Put(line, std::string_view{name});
            Put(line, std::string_view{value});
            add("setting", line);
        }
        if (!report.graph.empty()) {
            line.clear();
            for (const auto& [average, worst] : report.graph) {
                line += '|' + Number(average, 1) + '|' + Number(std::max(average, worst), 1);
            }
            add("graph", line);
        }
    }
    return out;
}

std::vector<PlayReport> ParseReports(std::string_view text) {
    std::vector<PlayReport> reports;
    std::optional<PlayReport> report;
    bool good = true;
    const auto finish = [&] {
        if (report && good) {
            AddReport(reports, std::move(*report)); // one cut off before its times is too short
        }
        report.reset();
        good = true;
    };
    while (!text.empty()) {
        const size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        const size_t equals = line.find('=');
        if (line == "[session]") {
            finish();
            report.emplace();
        } else if (!line.starts_with('#') && equals != std::string_view::npos) {
            const std::string_view name = line.substr(0, equals);
            const std::string_view value = line.substr(equals + 1);
            if (report) {
                good = ReadLine(*report, name, value) && good;
            } else if (name == "version" && value != "1") {
                return {}; // another format: start over
            }
        }
    }
    finish();
    return reports;
}

} // namespace Ember
