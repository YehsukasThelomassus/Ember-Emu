// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <string_view>
#include <catch2/catch_test_macros.hpp>
#include "yuzu/fritchii/ember_adrenalin.h"

using namespace Ember;
using namespace Ember::Adrenalin;
using Cap = Settings::OotRefreshCap;

namespace {
constexpr u64 GB = 1ULL << 30;

Facts Pc(u32 hz) {
    return {.vendor = Vendor::Amd, .gpu_name = "AMD Radeon RX 6950 XT", .discrete = true,
            .amd_proprietary = true, .vram_bytes = 16 * GB, .cores = 8, .ram_bytes = 32 * GB,
            .display_height = 1440, .refresh_hz = hz};
}

/// AMD Software as it comes.
State Fresh() {
    State state;
    state.read = true;
    state.anti_lag.everywhere = 0;
    state.chill.everywhere = 0;
    state.chill_low.everywhere = 75;
    state.chill_high.everywhere = 140;
    state.enhanced_sync.everywhere = 0;
    state.vertical_refresh.everywhere = 1;
    state.frame_limit.everywhere = 0;
    state.sharpening.everywhere = 0;
    state.sharpening_percent.everywhere = 80;
    state.super_resolution.everywhere = 0;
    state.fluid_motion.everywhere = 0;
    state.shader_cache.everywhere = 1;
    return state;
}

const Advice* Find(const std::vector<Advice>& list, std::string_view setting) {
    const auto it = std::ranges::find_if(list, [&](const Advice& a) { return a.setting == setting; });
    return it == list.end() ? nullptr : &*it;
}

Plan Fast(Cap cap) {
    Plan plan;
    plan.high_refresh = true;
    plan.refresh_cap = cap;
    return plan;
}
} // namespace

TEST_CASE("Values of a game's own entry are read as the driver writes them", "[ember_adrenalin]") {
    CHECK(OwnValue(u"0x2f00::75;;") == 75);
    CHECK(OwnValue(u"0x2f00::0;;") == 0);
    CHECK(OwnValue(u"1") == 1);
    CHECK(OwnValue(std::u16string_view{u"1\0\0", 3}) == 1);
    CHECK(OwnValue(u"0x2f00::0.8;;", true) == 80);
    CHECK(OwnValue(u"0x2f00::1;;", true) == 100);
    CHECK(OwnValue(u"0x2f00::80;;", true) == 80);
    CHECK(OwnValue(u"0x2f00::60;0x0300::30;;") == 60);
    CHECK_FALSE(OwnValue(u""));
    CHECK_FALSE(OwnValue(u"0x2f00::;;"));
    CHECK_FALSE(OwnValue(u"0x2f00::abc;;"));
    CHECK_FALSE(OwnValue(u"::99999999999999999999;;"));
    CHECK_FALSE(OwnValue(u"::nan;;"));
    CHECK_FALSE(OwnValue(u"::1e999;;"));
}

TEST_CASE("AMD Software as it comes needs no change", "[ember_adrenalin]") {
    for (const u32 hz : {60U, 120U, 165U, 0U}) {
        for (const Profile profile :
             {Profile::Recommended, Profile::BestPicture, Profile::HighestFrameRate}) {
            Plan plan = MakePlan(Pc(hz), profile);
            const Plan before = plan;
            Fit(plan, Fresh(), Pc(hz));
            CHECK(plan.SameSettings(before));
            CHECK(Check(Fresh(), plan, Pc(hz)).empty());
        }
    }
}

TEST_CASE("Nothing is said about settings that could not be read", "[ember_adrenalin]") {
    State state = Fresh();
    state.chill.everywhere = 1;
    state.read = false;
    CHECK(Check(state, Plan{}, Pc(60)).empty());
    Plan plan = Fast(Cap::Hz144);
    Fit(plan, state, Pc(144));
    CHECK(plan.refresh_cap == Cap::Hz144);
    // Read, but this driver knows none of them.
    CHECK(Check(State{.read = true}, Plan{}, Pc(60)).empty());
}

TEST_CASE("A game's own setting wins over the one for all programs", "[ember_adrenalin]") {
    State state = Fresh();
    state.own_entry = true;
    state.chill.everywhere = 1;
    REQUIRE(Find(Check(state, Plan{}, Pc(60)), "Radeon Chill"));
    state.chill.own = 0;
    CHECK(Check(state, Plan{}, Pc(60)).empty());
    state.chill.everywhere = 0;
    state.chill.own = 1;
    CHECK(Find(Check(state, Plan{}, Pc(60)), "Radeon Chill"));
}

TEST_CASE("What holds Ember back must change", "[ember_adrenalin]") {
    State state = Fresh();
    state.shader_cache.own = 0;
    auto list = Check(state, Plan{}, Pc(60));
    REQUIRE(Find(list, "Shader Cache"));
    CHECK(Signature(list) == "Shader Cache");

    state = Fresh();
    state.frame_limit.everywhere = 50;
    list = Check(state, Plan{}, Pc(60));
    REQUIRE(Find(list, "Frame Rate Target Control"));
    CHECK(Find(list, "Frame Rate Target Control")->number == 50);
    CHECK(Find(list, "Frame Rate Target Control")->weight == Weight::Change);
    state.frame_limit.everywhere = 60;
    CHECK(Check(state, Plan{}, Pc(60)).empty());

    state = Fresh();
    state.chill.everywhere = 1;
    state.chill_high.everywhere = 40;
    CHECK(Find(Check(state, Plan{}, Pc(60)), "Radeon Chill")->weight == Weight::Change);
    state.chill_high.everywhere = 140;
    list = Check(state, Plan{}, Pc(60));
    CHECK(Find(list, "Radeon Chill")->weight == Weight::Better);
    CHECK(Signature(list).empty());

    // Two at once: the weightier first, and both named.
    state.shader_cache.everywhere = 0;
    state.chill_high.everywhere = 40;
    state.sharpening.everywhere = 1;
    list = Check(state, Plan{}, Pc(60));
    REQUIRE(list.size() == 3);
    CHECK(list.back().weight == Weight::Fine);
    CHECK(Signature(list) == "Shader Cache, Radeon Chill");
}

TEST_CASE("Fluid Motion Frames depends on the screen and the real frame rate",
          "[ember_adrenalin]") {
    State state = Fresh();
    state.fluid_motion.own = 1;
    const auto weight = [&](const Plan& plan, u32 hz) {
        return Find(Check(state, plan, Pc(hz)), "AMD Fluid Motion Frames")->weight;
    };
    CHECK(weight(Plan{}, 120) == Weight::Fine); // 60 real, 120 shown
    CHECK(weight(Plan{}, 119) == Weight::Fine);
    CHECK(weight(Plan{}, 60) == Weight::Better);
    CHECK(weight(Plan{.fps30 = true}, 120) == Weight::Change);
    CHECK(weight(Fast(Cap::Hz120), 120) == Weight::Better);

    // Kept: the plan leaves room for it.
    Plan plan = Fast(Cap::Hz165);
    Fit(plan, state, Pc(165));
    CHECK_FALSE(plan.high_refresh); // 82 would fit, and 90 is the lowest step
    plan = Fast(Cap::Hz165);
    Fit(plan, state, Pc(240));
    CHECK(plan.high_refresh);
    CHECK(plan.refresh_cap == Cap::Hz120);
    CHECK(weight(plan, 240) == Weight::Fine);
    REQUIRE(plan.reasons.size() == 1);
    CHECK(ReasonText(plan.reasons[0]).find("120") != std::string::npos);
    plan = Plan{};
    Fit(plan, state, Pc(120));
    CHECK(plan.reasons.empty());

    state.frame_limit.everywhere = 200;
    CHECK(Find(Check(state, Plan{}, Pc(120)), "Frame Rate Target Control")->weight ==
          Weight::Better);
}

TEST_CASE("The plan aims no higher than a limit that stays", "[ember_adrenalin]") {
    State state = Fresh();
    state.frame_limit.everywhere = 100;
    Plan plan = Fast(Cap::Hz144);
    Fit(plan, state, Pc(144));
    CHECK(plan.refresh_cap == Cap::Hz90);
    CHECK(plan.high_refresh);
    CHECK(Check(state, plan, Pc(144)).empty());

    state = Fresh();
    state.chill.everywhere = 1;
    state.chill_high.everywhere = 75;
    plan = Fast(Cap::Hz144);
    Fit(plan, state, Pc(144));
    CHECK_FALSE(plan.high_refresh);
    CHECK(TargetFps(plan, 144) == 60);
}

TEST_CASE("Sharpening twice and timing twice are advised against", "[ember_adrenalin]") {
    State state = Fresh();
    state.sharpening.own = 1;
    state.sharpening_percent.own = 100;
    CHECK(Find(Check(state, Plan{}, Pc(60)), "Radeon Image Sharpening")->weight == Weight::Fine);
    Plan fsr;
    fsr.anti_aliasing = Settings::OotAntiAliasing::Fsr3;
    CHECK(Find(Check(state, fsr, Pc(60)), "Radeon Image Sharpening")->weight == Weight::Better);

    state = Fresh();
    state.enhanced_sync.everywhere = 1;
    CHECK(Find(Check(state, Plan{}, Pc(60)), "Radeon Enhanced Sync")->weight == Weight::Better);
    state = Fresh();
    for (const s32 mode : {0, 3}) {
        state.vertical_refresh.everywhere = mode;
        CHECK(Find(Check(state, Plan{}, Pc(60)), "Wait for Vertical Refresh")->weight ==
              Weight::Better);
    }
    state.vertical_refresh.everywhere = 2;
    CHECK(Check(state, Plan{}, Pc(60)).empty());
}
