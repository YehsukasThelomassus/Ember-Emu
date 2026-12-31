// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <random>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "yuzu/fritchii/ember_tuning.h"

using namespace Ember;
using AA = Settings::OotAntiAliasing;
using Catch::Approx;

namespace {
constexpr double T60 = 1000.0 / 60;
constexpr Limits Big{.display_height = 1440, .vram_bytes = 16ULL << 30};

void Play(Collector& collector, double seconds, u32 gap_us, Tick tick = {}) {
    tick.seconds = 0.5;
    const std::vector<u32> gaps(500'000 / gap_us, gap_us);
    for (double at = 0; at < seconds; at += 0.5) {
        collector.Add(tick, gaps);
    }
}

Session Played(Rung rung, double p99, double gpu, double p50 = T60) {
    return {.rung = rung, .key = RungName(rung), .target_ms = T60, .wanted_ms = T60,
            .frames = 30'000, .clean_seconds = 500, .played_seconds = 700, .mean_ms = p50,
            .p50_ms = p50, .p99_ms = p99, .p999_ms = p99 * 1.5, .gpu_busy = gpu,
            .gpu_busy_high = gpu, .vram_left_gb = 6};
}

Decision After(std::vector<Session> sessions, const Limits& limits = Big) {
    History history;
    for (Session& session : sessions) {
        history.Add(std::move(session));
    }
    return Decide(history, limits);
}
} // namespace

TEST_CASE("Percentiles are nearest ranks of real samples", "[ember_tuning]") {
    std::vector<u32> samples(1000);
    for (u32 i = 0; i < 1000; ++i) {
        samples[i] = i + 1;
    }
    CHECK(Percentile(samples, 0.99) == 990);
    CHECK(Percentile(samples, 0.5) == 500);
    CHECK(Percentile(samples, 1.0) == 1000);
    CHECK(Percentile(samples, 0.0) == 1);
    CHECK(Percentile({}, 0.99) == 0);
    CHECK(Percentile(std::vector<u32>{7}, 0.99) == 7);
}

TEST_CASE("The 1% low comes from single frames, not from averages", "[ember_tuning]") {
    // Two frames of 40 ms in every 100: each half second averages close to 60 fps.
    Collector collector;
    std::vector<u32> gaps(50, 16'600);
    gaps[10] = 40'000;
    for (int i = 0; i < 1400; ++i) {
        collector.Add({.seconds = 0.5}, gaps);
    }
    const Session session = collector.Finish();
    CHECK(session.p99_ms == Approx(40.0));
    CHECK(session.p50_ms == Approx(16.6));
    CHECK(session.mean_ms < 17.2);
}

TEST_CASE("Loading, pauses, shader builds and odd speeds are left out", "[ember_tuning]") {
    Collector collector;
    Play(collector, 60, 50'000); // the lead-in
    Play(collector, 400, 16'667);
    const auto spoil = [&](Tick tick, u32 gap_us, double seconds) {
        Play(collector, seconds, gap_us, tick);
        Play(collector, 2, 45'000); // still settling
        Play(collector, 20, 16'667);
    };
    spoil({.shaders = true}, 45'000, 30);
    spoil({.paused = true}, 45'000, 100);
    spoil({.odd_speed = true}, 45'000, 10);
    spoil({.lost = true}, 45'000, 1);
    spoil({}, 250'000, 5); // a loading screen
    const Session session = collector.Finish();
    CHECK(session.p999_ms == Approx(16.667));
    CHECK(session.played_seconds == Approx(60 + 400 + 5 * 22 + 30 + 10 + 1 + 5));
    CHECK(session.shader_seconds == Approx(30));
}

TEST_CASE("The tick before a shader build goes with it", "[ember_tuning]") {
    Collector collector;
    Play(collector, 60, 16'667);
    for (int i = 0; i < 40; ++i) {
        Play(collector, 0.5, 90'000); // the counter had not moved yet
        Play(collector, 5, 16'667, {.shaders = true});
        Play(collector, 10, 16'667);
    }
    CHECK(collector.Finish().frames > 5000);
    CHECK(collector.Finish().p999_ms == Approx(16.667));
}

TEST_CASE("Menus are told by the card's light load", "[ember_tuning]") {
    Collector collector;
    Play(collector, 60, 16'667);
    Play(collector, 400, 20'000, {.gpu_busy = 0.95});
    Play(collector, 200, 16'667, {.gpu_busy = 0.2});
    const Session session = collector.Finish();
    CHECK(session.p50_ms == Approx(20.0));
    CHECK(session.gpu_busy == Approx(0.95));
    CHECK(session.clean_seconds < 410);
}

TEST_CASE("A game left alone is not play", "[ember_tuning]") {
    // Standing in the world: the card works as hard as in play, only the input tells.
    Collector collector;
    Play(collector, 60, 16'667);
    Play(collector, 400, 20'000, {.gpu_busy = 0.95});
    Play(collector, 900, 13'900, {.gpu_busy = 0.95, .idle_seconds = 11});
    Play(collector, 100, 20'000, {.gpu_busy = 0.95, .idle_seconds = 9});
    const Session session = collector.Finish();
    CHECK(session.still_seconds == Approx(900));
    CHECK(session.menu_seconds == 0);
    CHECK(session.clean_seconds == Approx(500).margin(1));
    CHECK(session.p50_ms == Approx(20.0));
    CHECK(collector.ActiveSeconds() == Approx(560));
}

TEST_CASE("Active play leaves out pauses, loading and menus are named", "[ember_tuning]") {
    Collector collector;
    Play(collector, 100, 16'667);
    Play(collector, 50, 16'667, {.paused = true});
    Play(collector, 30, 250'000);
    CHECK(collector.ActiveSeconds() == Approx(100));
    Play(collector, 400, 20'000, {.gpu_busy = 0.9});
    Play(collector, 100, 11'111, {.gpu_busy = 0.1});
    CHECK(collector.Finish().menu_seconds == Approx(100).margin(5));
    collector.Reset();
    CHECK(collector.ActiveSeconds() == 0);
}

TEST_CASE("Input is noticed, a stuck button is not", "[ember_tuning]") {
    InputWatch watch;
    watch.Start(100);
    CHECK(watch.IdleSeconds(105) == Approx(5));
    watch.Note(105, 0); // nothing held: still idle
    CHECK(watch.IdleSeconds(105) == Approx(5));
    watch.Note(106, 7);
    CHECK(watch.IdleSeconds(106) == Approx(0));
    watch.Note(150, 7); // walking on
    CHECK(watch.IdleSeconds(150) == Approx(0));
    for (double at = 151; at <= 400; ++at) {
        watch.Note(at, 7); // the same for minutes
    }
    CHECK(watch.IdleSeconds(400) > 230);
    watch.Note(401, 8); // another input
    CHECK(watch.IdleSeconds(401) == Approx(0));
    watch.Note(402, 0); // let go
    CHECK(watch.IdleSeconds(412) == Approx(10));
}

TEST_CASE("A session with little clean play decides nothing", "[ember_tuning]") {
    Collector collector;
    CHECK(Judge(collector.Finish()) == Verdict::TooShort);
    Play(collector, 60 + 200, 30'000, {.gpu_busy = 1.0});
    Session session = collector.Finish();
    session.target_ms = session.wanted_ms = T60;
    session.rung = Rung::P1440;
    CHECK(Judge(session) == Verdict::TooShort);
    CHECK_FALSE(History{}.Add(session));
    CHECK_FALSE(History{}.Add(Played(Rung::None, 25, 0.97)));
    CHECK(History{}.Add(Played(Rung::P1440, 25, 0.97)));
    CHECK(After({session, session, session}).step == Step::None);
}

TEST_CASE("First-time shader building is never blamed on the settings", "[ember_tuning]") {
    // The stutter falls into ticks that build shaders: the rest is smooth.
    Collector some;
    Play(some, 60, 16'667);
    for (int i = 0; i < 20; ++i) {
        Play(some, 40, 16'667, {.gpu_busy = 0.95});
        Play(some, 5, 70'000, {.shaders = true, .gpu_busy = 0.95});
    }
    Session session = some.Finish();
    session.rung = Rung::P1440;
    session.target_ms = session.wanted_ms = T60;
    CHECK(session.p999_ms == Approx(16.667));
    CHECK(Judge(session) == Verdict::Smooth);

    // Mostly building: no verdict, however bad the rest looks.
    Session building = Played(Rung::P1440, 40, 0.99);
    building.shader_seconds = 0.3 * building.played_seconds;
    CHECK(Judge(building) == Verdict::Shaders);
    CHECK(After({building, building, building}).step == Step::None);
}

TEST_CASE("Judging a session", "[ember_tuning]") {
    CHECK(Judge(Played(Rung::P1440, 25, 0.97)) == Verdict::SlowGpu);
    CHECK(Judge(Played(Rung::P1440, 25, 0.60)) == Verdict::SlowCpu);
    CHECK(Judge(Played(Rung::P1440, 25, 0.85)) == Verdict::SlowUnclear);
    CHECK(Judge(Played(Rung::P1440, 25, -1)) == Verdict::SlowUnclear); // no GPU time here
    CHECK(Judge(Played(Rung::P1440, 17, 0.97)) == Verdict::Smooth);
    CHECK(Judge(Played(Rung::P1440, 17, 0.10)) == Verdict::Smooth); // the top
    CHECK(Judge(Played(Rung::P1080, 17, 0.40)) == Verdict::Headroom);
    CHECK(Judge(Played(Rung::P1080, 17, 0.60)) == Verdict::Smooth);
    CHECK(Judge(Played(Rung::P1080, 17, -1)) == Verdict::Smooth);
    CHECK(Judge(Played(Rung::P1080, 19, 0.40)) == Verdict::Smooth); // not steady enough
    Session tight = Played(Rung::P1440, 25, 0.60);
    tight.vram_tight = 0.5;
    CHECK(Judge(tight) == Verdict::SlowMemory);
    Session little = Played(Rung::P1080, 17, 0.30);
    little.vram_left_gb = 0.8;
    CHECK(Judge(little) == Verdict::Smooth);
    // The 30 FPS mode is held to 30, and high refresh to 60 before it counts as slow.
    Session thirty = Played(Rung::P1440, 34, 0.5, 33.33);
    thirty.target_ms = thirty.wanted_ms = 2 * T60;
    CHECK(Judge(thirty) == Verdict::Smooth);
    Session fast = Played(Rung::P1080, 17, 0.40, 10);
    fast.wanted_ms = 1000.0 / 120;
    CHECK(Judge(fast) == Verdict::Smooth);
}

TEST_CASE("One step at a time, after sessions that agree", "[ember_tuning]") {
    const Session slow = Played(Rung::P1440, 25, 0.97);
    const Session cpu = Played(Rung::P1440, 25, 0.50);
    CHECK(After({slow}).step == Step::None);
    CHECK(After({slow, cpu, slow}).step == Step::None);
    const Decision down = After({slow, slow});
    CHECK(down.step == Step::Down);
    CHECK(down.to == Rung::P1080);
    CHECK(After({cpu, cpu, cpu}).step == Step::None); // a smaller picture wouldn't help

    const Session room = Played(Rung::P1080, 17, 0.40);
    CHECK(After({room, room}).step == Step::None);
    CHECK(After({room, room, room}).step == Step::Up);
    CHECK(After({room, room, room}).to == Rung::P1440);
    CHECK(After({room, room, room}, {.display_height = 1080, .vram_bytes = 16ULL << 30}).step ==
          Step::None);
    CHECK(After({room, room, room}, {.display_height = 2160, .vram_bytes = 4ULL << 30}).step ==
          Step::None);
    CHECK(After({room, room, room}, {}).step == Step::None);

    Session other = slow;
    other.key = "other settings";
    CHECK(After({slow, other}).step == Step::None);
    // The game's own size and the lowest one have no step down.
    CHECK(After({Played(Rung::Dynamic, 25, 1), Played(Rung::Dynamic, 25, 1)}).step == Step::None);
    CHECK(After({Played(Rung::P720, 25, 1), Played(Rung::P720, 25, 1)}).step == Step::None);
}

TEST_CASE("30 FPS is offered only far below 60", "[ember_tuning]") {
    const Session far = Played(Rung::P1440, 40, 0.5, 27);
    CHECK(After({far, far}).step == Step::Thirty);
    CHECK(After({far}).step == Step::None);
    Session at30 = far;
    at30.target_ms = at30.wanted_ms = 2 * T60;
    CHECK(After({at30, at30}).step == Step::None);
    // The card is the limit and a smaller picture is left: that first.
    const Session gpu = Played(Rung::P1440, 40, 0.98, 27);
    CHECK(After({gpu, gpu}).step == Step::Down);
}

TEST_CASE("No and undo are remembered until Auto Setup runs", "[ember_tuning]") {
    History history;
    const Session slow = Played(Rung::P1440, 25, 0.97);
    history.Add(slow);
    history.Add(slow);
    const Decision down = Decide(history, Big);
    REQUIRE(down.step == Step::Down);
    history.Block(down);
    CHECK(Decide(history, Big).step == Step::None);
    history.StartOver();
    history.Add(slow);
    history.Add(slow);
    CHECK(Decide(history, Big).step == Step::Down);

    const Picture before{.max_resolution = true};
    const Picture after = MoveTo(before, Rung::P1080, false, 1440);
    history.Took({.when = 1, .decision = down, .before = before, .after = after});
    CHECK(history.sessions.empty());
    REQUIRE(history.Undoable(after) != nullptr);
    CHECK(history.Undoable(after)->before == before);
    CHECK(history.Undoable(before) == nullptr); // the player changed it since
    history.Undone();
    CHECK(history.Undoable(after) == nullptr);
    history.Add(slow);
    history.Add(slow);
    CHECK(Decide(history, Big).step == Step::None);
    history.SetMachine("another card");
    CHECK(history.blocked.empty());
    CHECK(history.sessions.empty());
    CHECK(history.changes.size() == 1);
}

TEST_CASE("A step down is never followed by a step up on the same load", "[ember_tuning]") {
    // Work that is part fixed, part per pixel, over the whole range of loads.
    for (double full = 0.90; full <= 3.0; full += 0.01) {
        for (double fixed = 0; fixed <= 1.0; fixed += 0.05) {
            for (const auto& [high, low] :
                 {std::pair{Rung::P1440, Rung::P1080}, std::pair{Rung::P1080, Rung::P720}}) {
                const auto play = [&](Rung rung, double scale) {
                    const double gpu_ms = full * T60 * (fixed + (1 - fixed) * scale);
                    const double frame = std::max(T60, gpu_ms);
                    return Played(rung, frame * 1.25, gpu_ms / frame, frame);
                };
                Session slow = play(high, 1.0);
                REQUIRE(Judge(slow) == Verdict::SlowGpu);
                Session lower = play(low, 1.0 / PixelRatio(low, high));
                lower.p99_ms = std::min(lower.p99_ms, T60);
                REQUIRE(Judge(lower) != Verdict::Headroom);
            }
        }
    }
}

TEST_CASE("Changing loads can't make the picture go back and forth", "[ember_tuning]") {
    // The worst case: every session looks light on the lower step and heavy on the higher one.
    History history;
    Picture picture{.max_resolution = true, .anti_aliasing = AA::Fsr3, .render_height = 1440,
                    .output_height = 1440};
    int steps = 0;
    for (int i = 0; i < 300; ++i) {
        const Rung rung = RungOf(picture, false, true);
        history.Add(rung == Rung::P1440 ? Played(rung, 25, 0.97) : Played(rung, 17, 0.2));
        const Decision decision = Decide(history, Big);
        if (decision.step == Step::None) {
            continue;
        }
        const Picture after = MoveTo(picture, decision.to, false, 1440);
        CHECK(RungOf(after, false, true) == decision.to);
        history.Took({.when = i, .decision = decision, .before = picture, .after = after});
        picture = after;
        ++steps;
    }
    CHECK(steps == 3); // down, up once more, down for good
    CHECK(picture.render_height == 1080);
}

TEST_CASE("Random sessions stay within the ladder and settle", "[ember_tuning]") {
    std::mt19937 random(7);
    std::uniform_real_distribution<double> busy(0.1, 1.0);
    std::uniform_real_distribution<double> low(15, 40);
    for (int run = 0; run < 200; ++run) {
        History history;
        Picture picture{.max_resolution = run % 2 == 0};
        int steps = 0;
        for (int i = 0; i < 400; ++i) {
            history.Add(Played(RungOf(picture, false, true), low(random), busy(random)));
            const Decision decision = Decide(history, Big);
            if (decision.step == Step::Up || decision.step == Step::Down) {
                const Picture after = MoveTo(picture, decision.to, false, 1440);
                REQUIRE(RungOf(after, false, true) == decision.to);
                history.Took({.when = i, .decision = decision, .before = picture, .after = after});
                picture = after;
                ++steps;
            }
        }
        CHECK(steps <= 8);
    }
}

TEST_CASE("The ladder and the settings", "[ember_tuning]") {
    CHECK(RungOf({}, false, true) == Rung::Dynamic);
    CHECK(RungOf({.max_resolution = true}, false, false) == Rung::None);
    CHECK(RungOf({.max_resolution = true, .render_height = 720}, false, true) == Rung::P1440);
    CHECK(RungOf({.max_resolution = true, .render_height = 720}, true, true) == Rung::P720);
    CHECK(RungOf({.max_resolution = true, .anti_aliasing = AA::Fsr3, .render_height = 900}, false,
                 true) == Rung::None);
    // From the game's own picture: an upscaler, and no more output than before.
    const Picture down = MoveTo({.max_resolution = true}, Rung::P1080, false, 2160);
    CHECK(down.anti_aliasing == AA::Fsr3);
    CHECK(down.output_height == 1440);
    // An upscaler and an output the player picked stay.
    const Picture kept = MoveTo({.max_resolution = true, .anti_aliasing = AA::Fsr4,
                                 .render_height = 1440, .output_height = 2160},
                                Rung::P1080, false, 1440);
    CHECK(kept.anti_aliasing == AA::Fsr4);
    CHECK(kept.output_height == 2160);
    CHECK(MoveTo({.max_resolution = true}, Rung::P1080, true, 1440).anti_aliasing == AA::Game);
    CHECK(PixelRatio(Rung::P1080, Rung::P1440) == Approx(16.0 / 9));
}

TEST_CASE("The record survives a round trip and bad lines", "[ember_tuning]") {
    History history;
    history.SetMachine("AMD Radeon RX 6800|1440\n");
    history.Add(Played(Rung::P1440, 25.125, 0.97));
    history.waiting = Decision{Step::Down, Rung::P1440, Rung::P1080, Verdict::SlowGpu};
    history.changes.push_back({.when = 1'800'000'000, .decision = *history.waiting,
                               .before = {.max_resolution = true},
                               .after = MoveTo({.max_resolution = true}, Rung::P1080, false, 1440),
                               .automatic = true});
    history.Block(Rung::P1080, Rung::P1440);
    const std::string text = Serialize(history);
    const History read = Parse(text);
    CHECK(Serialize(read) == text);
    REQUIRE(read.sessions.size() == 1);
    CHECK(read.sessions[0].p99_ms == Approx(25.125));
    CHECK(read.waiting == history.waiting);
    REQUIRE(read.changes.size() == 1);
    CHECK(read.changes[0].after == history.changes[0].after);
    CHECK(read.blocked == std::vector<std::string>{"1080p>1440p"});

    CHECK(Parse("").sessions.empty());
    CHECK(Parse("version=2\n" + text.substr(text.find("machine"))).machine.empty());
    const History bad = Parse("session=1440p|x|1\nchange=nan|1|1|\nwaiting=9|1440p|1080p|4\n"
                              "session\n=\nblocked=\n" + text);
    CHECK(Serialize(bad) == text);
    for (size_t cut = 0; cut < text.size(); ++cut) {
        CHECK(Parse(text.substr(0, cut)).sessions.size() <= 1); // cut anywhere: no crash
    }
}
