// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <numeric>
#include <random>
#include <string>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "yuzu/fritchii/ember_report.h"

using namespace Ember;
using Catch::Approx;
using Common::StutterCause;
using Slow = Common::FrameSamples::Slow;

namespace {
constexpr double T60 = 1000.0 / 60;

/// Plays like the frontend: readings in the fourth tick of each block.
struct Player {
    Collector collector;
    u32 ticks{};

    void Play(double seconds, u32 gap_us, Tick tick = {}, double gpu = -1, double cpu = -1) {
        tick.seconds = 0.5;
        const std::vector<u32> gaps(500'000 / gap_us, gap_us);
        for (double at = 0; at < seconds; at += 0.5) {
            const bool reads = ticks++ % Collector::BlockTicks == 3;
            tick.gpu_busy = reads ? gpu : -1;
            tick.cpu_busy = reads ? cpu : -1;
            collector.Add(tick, gaps);
        }
    }
    void Stutter(u32 gap_us, StutterCause cause) {
        ++ticks;
        std::vector<u32> gaps(20, 16'667);
        gaps[7] = gap_us;
        const std::vector<Slow> slow{{7, cause}};
        collector.Add({.seconds = 0.5}, gaps, slow);
    }
};

double Share(const PlayReport& report, Limit limit) {
    return report.limits[static_cast<size_t>(limit)] /
           std::accumulate(report.limits.begin(), report.limits.end(), 0.0);
}
u32 Count(const Stutters& stutters, StutterCause cause) {
    return stutters.causes[static_cast<size_t>(cause)];
}

PlayReport Sample(double mean_ms = T60, double low_ms = 20, double minutes = 20) {
    PlayReport report;
    report.when = 1'700'000'000;
    report.goal_ms = T60;
    report.total_seconds = minutes * 60 + 200;
    report.play_seconds = minutes * 60;
    report.building_seconds = 30;
    report.menu_seconds = 60;
    report.still_seconds = 50;
    report.frames = static_cast<u32>(minutes * 60'000 / mean_ms);
    report.mean_ms = mean_ms;
    report.p99_ms = low_ms;
    report.p999_ms = low_ms * 2;
    report.building_mean_ms = 25;
    report.play = {.over_50ms = 7, .over_100ms = 2, .longest_ms = 140.4, .causes = {3, 0, 4}};
    report.building = {.over_50ms = 1, .over_100ms = 0, .longest_ms = 60, .causes = {0, 1}};
    report.stops = 4;
    report.longest_stop_ms = 2500;
    report.limits = {600, 300, 0, 0, 100};
    report.graph = {{16.5f, 20.f}, {17.f, 140.5f}};
    report.settings = {{"Anti-Aliasing", "FSR 4"}, {"60 FPS", "On"}};
    return report;
}

std::string Find(const std::vector<Row>& rows, std::string_view name) {
    const auto it = std::ranges::find(rows, name, &Row::name);
    return it == rows.end() ? std::string{"-"} : it->value;
}
const ComparedRow& Find(const Comparison& comparison, std::string_view name) {
    const auto it = std::ranges::find(comparison.rows, name, &ComparedRow::name);
    REQUIRE(it != comparison.rows.end());
    return *it;
}
bool Notes(const Comparison& comparison, std::string_view words) {
    return std::ranges::any_of(comparison.notes, [words](const std::string& note) {
        return note.find(words) != std::string::npos;
    });
}
} // namespace

TEST_CASE("The report splits a session into play, menus, left alone, building and loading",
          "[ember_report]") {
    Player player;
    player.Play(61, 16'667); // the lead-in, with the tick that ends it
    player.Play(400, 16'667, {}, 0.9);
    player.Play(40, 16'667, {.idle_seconds = 30}, 0.9);
    player.Play(40, 16'667, {}, 0.9);
    player.Play(80, 16'667, {}, 0.1); // a menu
    player.Play(40, 16'667, {}, 0.9);
    player.Play(20, 25'000, {.shaders = true}, 0.9);
    player.Play(100, 16'667, {}, 0.9);
    player.Play(30, 16'667, {.paused = true});
    player.Play(40, 16'667, {}, 0.9);
    const PlayReport report = player.collector.Report(T60);
    CHECK(report.total_seconds == Approx(821));
    CHECK(report.still_seconds == Approx(40));
    CHECK(report.menu_seconds == Approx(80).margin(8));
    CHECK(report.building_seconds == Approx(20 + 2 + 0.5)); // settling, and the tick before
    CHECK(report.building_mean_ms > 20);
    CHECK(report.mean_ms == Approx(16.667));
    CHECK(report.play_seconds == Approx(619).margin(12));
    CHECK(report.graph.size() == GraphColumns);
}

TEST_CASE("Stutters are counted with their causes, and building keeps its own", "[ember_report]") {
    Player player;
    player.Play(61, 16'667);
    player.Stutter(99'999, StutterCause::Loading);
    player.Play(100, 16'667);
    player.Stutter(60'000, StutterCause::Loading);
    player.Play(10, 16'667);
    player.Stutter(120'000, StutterCause::Unknown);
    player.Play(10, 16'667);
    player.Stutter(70'000, StutterCause::ShaderBuild); // building, though nothing else told
    player.Play(10, 16'667);
    const PlayReport report = player.collector.Report(T60);
    CHECK(report.play.over_50ms == 3);
    CHECK(report.play.over_100ms == 1);
    CHECK(report.play.longest_ms == Approx(120));
    CHECK(Count(report.play, StutterCause::Loading) == 2);
    CHECK(Count(report.play, StutterCause::Unknown) == 1);
    CHECK(Count(report.play, StutterCause::ShaderBuild) == 0);
    CHECK(report.building.over_50ms == 1);
    CHECK(Count(report.building, StutterCause::ShaderBuild) == 1);
}

TEST_CASE("Loading screens and freezes are counted apart, a pause is not one", "[ember_report]") {
    Player player;
    player.Play(61, 16'667);
    player.Play(100, 16'667);
    const std::vector<u32> load{16'667, 1'200'000, 16'667};
    player.collector.Add({.seconds = 1.2}, load);
    player.Play(10, 16'667);
    player.Play(5, 16'667, {.paused = true});
    player.collector.Add({.seconds = 0.5}, std::vector<u32>{5'000'000}); // the pause itself
    player.Play(10, 16'667);
    player.collector.Add({.seconds = 0.5, .idle_seconds = 60}, load); // nobody there
    const PlayReport report = player.collector.Report(T60);
    CHECK(report.stops == 1);
    CHECK(report.longest_stop_ms == Approx(1200));
    CHECK(report.play.over_50ms == 0);
}

TEST_CASE("No single cause is named from one reading alone", "[ember_report]") {
    CHECK(LimitOf(0.97, 0.5, false) == Limit::Card);
    CHECK(LimitOf(0.97, 0.9, false) == Limit::Unclear); // both near full
    CHECK(LimitOf(0.97, 0.82, false) == Limit::Unclear);
    CHECK(LimitOf(0.97, -1, false) == Limit::Unclear); // the card alone says nothing
    CHECK(LimitOf(-1, 0.97, false) == Limit::Unclear);
    CHECK(LimitOf(0.5, 0.97, false) == Limit::Processor);
    CHECK(LimitOf(0.85, 0.97, false) == Limit::Unclear);
    CHECK(LimitOf(0.5, 0.5, false) == Limit::Unclear); // something else
    CHECK(LimitOf(0.97, 0.5, true) == Limit::Memory);
}

TEST_CASE("What limited the frame rate is measured block by block", "[ember_report]") {
    Player player;
    player.Play(64, 16'667);
    player.Play(200, 16'667, {}, 0.99, 0.5); // full, but the goal is met
    player.Play(100, 25'000, {}, 0.99, 0.5);
    player.Play(60, 25'000, {}, 0.6, 0.95);
    player.Play(40, 25'000, {}, 0.97, 0.95);
    const PlayReport report = player.collector.Report(T60);
    CHECK(Share(report, Limit::Nothing) == Approx(0.5).margin(0.03));
    CHECK(Share(report, Limit::Card) == Approx(0.25).margin(0.03));
    CHECK(Share(report, Limit::Processor) == Approx(0.15).margin(0.03));
    CHECK(Share(report, Limit::Unclear) == Approx(0.10).margin(0.03));
    CHECK(report.limits[static_cast<size_t>(Limit::Memory)] == 0);
    // Without a goal nothing counts as reached.
    CHECK(player.collector.Report(0).limits[0] == 0);
}

TEST_CASE("Nearly full video memory is named before the card", "[ember_report]") {
    Player player;
    player.Play(64, 16'667);
    player.Play(100, 25'000, {.vram_left_gb = 0.1, .vram_total_gb = 8}, 0.99, 0.5);
    CHECK(Share(player.collector.Report(T60), Limit::Memory) > 0.9);
}

TEST_CASE("The running 1% low agrees with the finished one", "[ember_report]") {
    Player player;
    std::mt19937 random{7};
    std::uniform_int_distribution<u32> gap{9'000, 40'000};
    player.Play(61, 16'667);
    CHECK(player.collector.LowSoFarMs() == 0);
    for (int i = 0; i < 800; ++i) {
        std::vector<u32> gaps(25);
        std::ranges::generate(gaps, [&] { return gap(random); });
        player.collector.Add({.seconds = 0.5, .gpu_busy = i % 8 == 0 ? 0.9 : -1}, gaps);
    }
    CHECK(player.collector.LowSoFarMs() ==
          Approx(player.collector.Finish().p99_ms).margin(0.15));
}

TEST_CASE("The running 1% low leaves menus out, and the state says so", "[ember_report]") {
    Player player;
    CHECK(player.collector.State() == Collector::Now::Starting);
    player.Play(64, 16'667);
    player.Play(200, 16'667, {}, 0.9);
    CHECK(player.collector.State() == Collector::Now::Play);
    const double before = player.collector.LowSoFarMs();
    player.Play(80, 33'333, {}, 0.1);
    CHECK(player.collector.State() == Collector::Now::Menu);
    CHECK(player.collector.LowSoFarMs() == Approx(before));
    player.Play(1, 16'667, {.idle_seconds = 20}, 0.9);
    CHECK(player.collector.State() == Collector::Now::LeftAlone);
    player.Play(1, 16'667, {.paused = true}, 0.9);
    CHECK(player.collector.State() == Collector::Now::Paused);
    player.Play(1, 16'667, {.shaders = true});
    CHECK(player.collector.State() != Collector::Now::Play);
}

TEST_CASE("A session in plain words", "[ember_report]") {
    PlayReport report = Sample();
    auto rows = Describe(report);
    CHECK(Find(rows, "Real play") == "20 min");
    CHECK(Find(rows, "Average") == "60.0 fps");
    CHECK(Find(rows, "1% low") == "50.0 fps");
    CHECK(Find(rows, "0.1% low") == "25.0 fps");
    CHECK(Find(rows, "Not counted") ==
          "menus 1 min, left alone 50 s, starting, loading and short gaps around them 1 min");
    CHECK(Find(rows, "Stutters") == "7 over 50 ms, 2 of them over 100 ms, longest 140 ms");
    CHECK(Find(rows, "Likely causes") == "loading game data: 4, unknown: 3");
    CHECK(Find(rows, "What held it back") ==
          "60 fps reached in 60% of play. Otherwise: mostly the graphics card (30%), not clear (10%)");

    SECTION("advice for a frequent cause the player can change") {
        CHECK(Find(rows, "What helps").find("SSD") != std::string::npos);
        const auto causes = [&report](StutterCause cause) -> u32& {
            return report.play.causes[static_cast<size_t>(cause)];
        };
        causes(StutterCause::Loading) = 2;
        causes(StutterCause::OtherPrograms) = 5;
        const std::string help = Find(Describe(report), "What helps");
        CHECK(help.find("SSD") == std::string::npos); // 2 of 7
        CHECK(help.find("Close browsers") != std::string::npos);
        causes(StutterCause::OtherPrograms) = 0;
        causes(StutterCause::GpuWait) = 5;
        CHECK(Find(Describe(report), "What helps") == "-");
    }
    SECTION("no main cause under half of the time below the goal") {
        report.limits = {600, 150, 130, 0, 120};
        CHECK(Find(Describe(report), "What held it back").find("mostly") == std::string::npos);
        CHECK(Find(Describe(report), "What held it back").find("no single cause") !=
              std::string::npos);
        report.limits = {600, 10, 0, 0, 390};
        CHECK(Find(Describe(report), "What held it back").find("mostly") == std::string::npos);
    }
    SECTION("nothing behind a number: no number") {
        report.frames = 999;
        CHECK(Find(Describe(report), "1% low") == "not enough play");
        report.frames = 9'999;
        CHECK(Find(Describe(report), "1% low") == "50.0 fps");
        CHECK(Find(Describe(report), "0.1% low") == "not enough play");
        const auto empty = Describe(PlayReport{});
        CHECK(Find(empty, "Average") == "not enough play");
        CHECK(Find(empty, "What held it back") == "not enough play");
        CHECK(Find(empty, "Likely causes") == "-");
    }
}

TEST_CASE("Two sessions are only told apart by a clear difference", "[ember_report]") {
    const PlayReport base = Sample(20, 30);
    CHECK(Find(Compare(base, Sample(20 / 1.02, 30)), "Average").difference ==
          "no clear difference");
    CHECK(Find(Compare(base, Sample(20 / 1.05, 30)), "Average").difference == "5% higher");
    CHECK(Find(Compare(base, Sample(20, 30 / 0.9)), "1% low").difference == "10% lower");
    CHECK(Find(Compare(base, Sample(20, 15)), "0.1% low").difference.empty());
    CHECK(Notes(Compare(base, base), "same part of the game"));
    CHECK(Notes(Compare(base, base), "settings were the same"));

    SECTION("too little play") {
        const Comparison comparison = Compare(base, Sample(10, 12, 4));
        CHECK(Find(comparison, "Average").difference == "no clear difference");
        CHECK(Find(comparison, "1% low").difference == "no clear difference");
        CHECK(Notes(comparison, "at least 5 minutes"));
    }
    SECTION("a first visit against a second one") {
        PlayReport cold = Sample(10, 12);
        cold.building_seconds = cold.play_seconds;
        for (const Comparison& comparison : {Compare(base, cold), Compare(cold, base)}) {
            CHECK(Find(comparison, "Average").difference == "no clear difference");
            CHECK(Notes(comparison, "new shaders"));
        }
    }
    SECTION("changed settings are listed, also one only the second has") {
        PlayReport other = base;
        other.settings = {{"Anti-Aliasing", "FSR 3"}, {"60 FPS", "On"}, {"Docked", "Yes"}};
        const Comparison comparison = Compare(base, other);
        CHECK(Find(comparison, "Anti-Aliasing").first == "FSR 4");
        CHECK(Find(comparison, "Anti-Aliasing").second == "FSR 3");
        CHECK(Find(comparison, "Docked").first == "not set");
        CHECK(std::ranges::find(comparison.rows, "60 FPS", &ComparedRow::name) ==
              comparison.rows.end());
        CHECK_FALSE(Notes(comparison, "settings were the same"));
    }
    SECTION("another goal") {
        PlayReport other = base;
        other.goal_ms = 1000.0 / 30;
        CHECK(Notes(Compare(base, other), "different frame rate goals"));
    }
}

TEST_CASE("The copied text holds the window's lines and nothing else", "[ember_report]") {
    const PlayReport report = Sample();
    const std::string text = AsText(report, "1 May, 20:00");
    std::string expected = "Ember performance report, 1 May, 20:00\n\n";
    for (const Row& row : Describe(report)) {
        expected += row.name + ": " + row.value + "\n";
    }
    CHECK(text == expected + "\nPicture settings\nAnti-Aliasing: FSR 4\n60 FPS: On\n");
    const std::string both = AsText(report, "x", Sample(10), "y");
    CHECK(both.find("Average: A 60.0 fps, B 100.0 fps (B: 67% higher)\n") != std::string::npos);
}

TEST_CASE("Sessions survive the file", "[ember_report]") {
    const std::string text = SerializeReports({Sample(), Sample(10, 12)});
    const auto read = ParseReports(text);
    REQUIRE(read.size() == 2);
    CHECK(SerializeReports(read) == text);
    CHECK(read[0].when == 1'700'000'000);
    CHECK(read[0].play.causes == Sample().play.causes);
    CHECK(read[0].limits == Sample().limits);
    CHECK(read[0].settings == Sample().settings);
    CHECK(read[0].graph.size() == 2);
    CHECK(read[1].mean_ms == Approx(10));
    std::string windows = text;
    for (size_t at = 0; (at = windows.find('\n', at)) != std::string::npos; at += 2) {
        windows.insert(at, 1, '\r');
    }
    CHECK(SerializeReports(ParseReports(windows)) == text);
}

TEST_CASE("The list stays short", "[ember_report]") {
    std::vector<PlayReport> reports;
    PlayReport brief = Sample(T60, 20, 0.4);
    CHECK_FALSE(AddReport(reports, brief));
    for (u32 i = 0; i < 3 * KeptReports; ++i) {
        PlayReport report = Sample();
        report.when = i;
        CHECK(AddReport(reports, report));
    }
    REQUIRE(reports.size() == KeptReports);
    CHECK(reports.back().when == 3 * KeptReports - 1);
}

TEST_CASE("Older, newer and damaged files", "[ember_report]") {
    const std::string one = SerializeReports({Sample()});
    CHECK(ParseReports("").empty());
    CHECK(ParseReports("version=2\n[session]\n").empty());
    CHECK(ParseReports(std::string(4, '\0') + "garbage").empty());
    // Newer lines and causes are skipped or "unknown".
    const auto newer = ParseReports(one + "weather=rain\ncause=play|ghosts|9\nlimit=moon|3\n"
                                          "stutters=later|1|2|3\n");
    REQUIRE(newer.size() == 1);
    CHECK(Count(newer[0].play, StutterCause::Unknown) == 12);
    // Older ones without the lines added later.
    CHECK(ParseReports("version=1\n[session]\nwhen=5\ntimes=16.6|900|800|0|0|0|17|20|30|0|0\n")
              .size() == 1);
    for (const char* bad : {"counts=1\n", "times=a\n", "times=nan|1|1|1|1|1|1|1|1|1|1\n",
                            "times=-1|1|1|1|1|1|1|1|1|1|1\n", "limit=card|-4\n", "graph=5|3\n",
                            "graph=5\n", "when=\n", "stutters=play|1\n"}) {
        CAPTURE(bad);
        CHECK(ParseReports(one + bad).empty());
        CHECK(ParseReports(one + bad + one).size() == 1); // the next one is fine
    }
    // Cut off anywhere, or with any one byte wrong: no crash, never more than was there.
    std::mt19937 random{11};
    for (size_t end = 0; end < one.size(); ++end) {
        CHECK(ParseReports(std::string_view{one}.substr(0, end)).size() <= 1);
        std::string broken = one;
        broken[end] = static_cast<char>(random());
        CHECK(ParseReports(broken).size() <= 1);
    }
}
