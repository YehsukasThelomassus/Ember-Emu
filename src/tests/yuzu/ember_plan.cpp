// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "yuzu/fritchii/ember_plan.h"

using namespace Ember;
using AA = Settings::OotAntiAliasing;
using Cap = Settings::OotRefreshCap;
using Occlusion = Settings::OcclusionSpeedup;

namespace {
constexpr u64 GB = 1ULL << 30;

Facts Radeon(const char* name, u64 gb, u32 height = 1440, u32 hz = 60) {
    return {.vendor = Vendor::Amd, .gpu_name = name, .discrete = true, .amd_proprietary = true,
            .vram_bytes = gb * GB - (100ULL << 20), .cores = 8, .l3_bytes = 32ULL << 20,
            .ram_bytes = 32 * GB, .display_height = height, .refresh_hz = hz};
}
constexpr Profile All[]{Profile::Recommended, Profile::BestPicture, Profile::HighestFrameRate};
} // namespace

TEST_CASE("RDNA generation comes from the name, or not at all", "[ember_plan]") {
    CHECK(RdnaGeneration("AMD Radeon RX 9070 XT") == 4);
    CHECK(RdnaGeneration("AMD Radeon RX 9060") == 4);
    CHECK(RdnaGeneration("AMD Radeon RX 7900 XTX") == 3);
    CHECK(RdnaGeneration("AMD Radeon 780M Graphics") == 3);
    CHECK(RdnaGeneration("AMD Radeon RX 6800") == 2);
    CHECK(RdnaGeneration("AMD Radeon RX 6700M") == 2);
    CHECK(RdnaGeneration("AMD Radeon 680M") == 2);
    CHECK(RdnaGeneration("AMD Radeon RX 5700 XT") == 1);
    CHECK(RdnaGeneration("AMD Radeon RX 580 Series") == 0);
    CHECK(RdnaGeneration("AMD Radeon(TM) Graphics") == 0);
    CHECK(RdnaGeneration("NVIDIA GeForce RTX 4080") == 0);
    CHECK(RdnaGeneration("") == 0);
}

TEST_CASE("Cards are sorted by the Max Resolution bar", "[ember_plan]") {
    CHECK(ClassOf(Radeon("AMD Radeon RX 6800", 16)) == CardClass::Capable);
    CHECK(ClassOf(Radeon("AMD Radeon RX 7800 XT", 16)) == CardClass::Capable);
    CHECK(ClassOf(Radeon("AMD Radeon RX 6700 XT", 12)) == CardClass::Light);
    CHECK(ClassOf(Radeon("AMD Radeon RX 7600", 8)) == CardClass::Light);
    CHECK(ClassOf(Radeon("AMD Radeon RX 5600 XT", 6)) == CardClass::Light);
    CHECK(ClassOf(Radeon("AMD Radeon RX 6500 XT", 4)) == CardClass::Small);
    CHECK(ClassOf(Radeon("AMD Radeon RX 6800", 0 + 1)) == CardClass::Small);
    CHECK(ClassOf({}) == CardClass::Unknown);
    CHECK(ClassOf({.integrated = true, .vram_bytes = 16 * GB}) == CardClass::Integrated);
}

TEST_CASE("Every kind of Radeon gets its class", "[ember_plan]") {
    // The name as AMD's Windows driver gives it, the card's memory, and its class.
    struct Card {
        const char* name;
        u64 gb;
        CardClass expected;
        u32 generation;
    };
    using enum CardClass;
    constexpr Card Cards[]{
        {"Radeon RX 580 Series", 8, Light, 0},
        {"Radeon (TM) RX 480 Graphics", 8, Light, 0},
        {"Radeon RX 560X", 4, Small, 0},
        {"Radeon RX Vega", 8, Light, 0},
        {"AMD Radeon VII", 16, Light, 0},
        {"AMD Radeon R9 200 Series", 4, Small, 0},
        {"AMD Radeon RX 5300M", 3, Small, 1},
        {"AMD Radeon RX 5500 XT", 8, Light, 1},
        {"AMD Radeon RX 5600M", 6, Light, 1},
        {"AMD Radeon RX 5700 XT", 8, Light, 1},
        {"AMD Radeon RX 6300", 2, Small, 2},
        {"AMD Radeon RX 6600M", 8, Light, 2},
        {"AMD Radeon RX 6650 XT", 8, Light, 2},
        {"AMD Radeon RX 6700S", 8, Light, 2},
        {"AMD Radeon RX 6750 XT", 12, Light, 2},
        {"AMD Radeon RX 6800M", 12, Light, 2},
        {"AMD Radeon RX 6850M XT", 12, Light, 2},
        {"AMD Radeon RX 6800 XT", 16, Capable, 2},
        {"AMD Radeon RX 6950 XT", 16, Capable, 2},
        {"AMD Radeon RX 7400", 8, Light, 3},
        {"AMD Radeon RX 7600M XT", 8, Light, 3},
        {"AMD Radeon RX 7600 XT", 16, Light, 3},
        {"AMD Radeon RX 7650 GRE", 8, Light, 3},
        {"AMD Radeon RX 7700S", 8, Light, 3},
        {"AMD Radeon RX 7700 XT", 12, Capable, 3},
        {"AMD Radeon RX 7900 GRE", 16, Capable, 3},
        {"AMD Radeon RX 7900M", 16, Capable, 3},
        {"AMD Radeon RX 9060", 8, Light, 4},
        {"AMD Radeon RX 9060 XT", 8, Capable, 4},
        {"AMD Radeon RX 9070 GRE", 12, Capable, 4},
        {"AMD Radeon RX 9070 XT", 16, Capable, 4},
        {"AMD Radeon AI PRO R9700", 32, Capable, 4},
        {"Radeon (TM) Pro WX 7100 Graphics", 8, Light, 0},
        {"AMD Radeon PRO W6600", 8, Light, 2},
        {"AMD Radeon PRO W6800", 32, Capable, 2},
        {"AMD Radeon PRO W7600", 8, Light, 3},
        {"AMD Radeon PRO W7900", 48, Capable, 3},
    };
    for (const Card& card : Cards) {
        INFO(card.name);
        CHECK(ClassOf(Radeon(card.name, card.gb)) == card.expected);
        CHECK(RdnaGeneration(card.name) == card.generation);
    }
    for (const char* name : {"AMD Radeon(TM) Graphics", "AMD Radeon(TM) Vega 8 Graphics",
                             "AMD Radeon 780M Graphics", "AMD Radeon(TM) 890M Graphics"}) {
        INFO(name);
        Facts facts{.vendor = Vendor::Amd, .gpu_name = name, .integrated = true,
                    .amd_proprietary = true, .vram_bytes = 8 * GB, .cores = 8, .refresh_hz = 120};
        CHECK(ClassOf(facts) == CardClass::Integrated);
        // A handheld's graphics do not reach 60 easily: nothing above it is tried.
        CHECK_FALSE(MakePlan(facts, Profile::HighestFrameRate).high_refresh);
    }
    const Facts max{.vendor = Vendor::Amd, .gpu_name = "AMD Radeon(TM) 8060S Graphics",
                    .integrated = true, .amd_proprietary = true, .vram_bytes = 32 * GB,
                    .cores = 16};
    CHECK(ClassOf(max) == CardClass::Light);
    CHECK_FALSE(MakePlan(max, Profile::Recommended).fps30);
    CHECK(MakePlan(max, Profile::Recommended).occlusion == Occlusion::Standard);
}

TEST_CASE("Without GPU information the picture stays at its defaults", "[ember_plan]") {
    for (const Profile profile : All) {
        const Plan plan = MakePlan({}, profile);
        CHECK_FALSE(plan.max_resolution);
        CHECK(plan.anti_aliasing == AA::Game);
        CHECK(plan.render_height == 0);
        CHECK(plan.output_height == 0);
        CHECK_FALSE(plan.fps30);
        CHECK_FALSE(plan.high_refresh);
        CHECK(plan.occlusion == Occlusion::Standard);
        CHECK(plan.anisotropy == Settings::AnisotropyMode::Automatic);
        CHECK_FALSE(plan.reasons.empty());
    }
}

TEST_CASE("Recommended on a capable card", "[ember_plan]") {
    const Plan plan = MakePlan(Radeon("AMD Radeon RX 6800", 16), Profile::Recommended);
    CHECK(plan.max_resolution);
    CHECK(plan.anti_aliasing == AA::Game);
    CHECK_FALSE(plan.fps30);
    CHECK_FALSE(plan.high_refresh);
    CHECK(plan.occlusion == Occlusion::Full);
    CHECK(plan.anisotropy == Settings::AnisotropyMode::X16);
    // A 1080p screen shows no more than the game draws by itself.
    CHECK_FALSE(
        MakePlan(Radeon("AMD Radeon RX 6800", 16, 1080), Profile::Recommended).max_resolution);
}

TEST_CASE("A 4 GB card is never given a bigger picture", "[ember_plan]") {
    const Facts facts = Radeon("AMD Radeon RX 6500 XT", 4, 2160);
    for (const Profile profile : {Profile::Recommended, Profile::BestPicture}) {
        const Plan plan = MakePlan(facts, profile);
        CHECK_FALSE(plan.max_resolution);
        CHECK(plan.output_height == 0);
        CHECK(plan.anisotropy == Settings::AnisotropyMode::Automatic);
    }
    const Plan fast = MakePlan(facts, Profile::HighestFrameRate);
    CHECK(fast.render_height == 720);
    CHECK(fast.output_height == 1080);
}

TEST_CASE("High refresh needs a faster screen, a processor and the player's choice",
          "[ember_plan]") {
    const auto fast = [](u32 hz, u32 cores = 8) {
        Facts facts = Radeon("AMD Radeon RX 7800 XT", 16, 1440, hz);
        facts.cores = cores;
        return MakePlan(facts, Profile::HighestFrameRate);
    };
    CHECK_FALSE(fast(0).high_refresh);
    CHECK_FALSE(fast(59).high_refresh);
    CHECK_FALSE(fast(60).high_refresh);
    CHECK(fast(75).refresh_cap == Cap::Display);
    CHECK(fast(75).high_refresh);
    CHECK(fast(100).refresh_cap == Cap::Hz90);
    CHECK(fast(120).refresh_cap == Cap::Hz120);
    CHECK(fast(143).refresh_cap == Cap::Hz144);
    CHECK(fast(240).refresh_cap == Cap::Hz165);
    CHECK_FALSE(fast(144, 4).high_refresh);
    for (const Profile profile : {Profile::Recommended, Profile::BestPicture}) {
        CHECK_FALSE(MakePlan(Radeon("AMD Radeon RX 7800 XT", 16, 1440, 165), profile).high_refresh);
    }
}

TEST_CASE("Best picture follows the card and the screen", "[ember_plan]") {
    Facts facts = Radeon("AMD Radeon RX 9070 XT", 16, 2160);
    facts.fsr4_capable = true;
    CHECK(MakePlan(facts, Profile::BestPicture).anti_aliasing == AA::Fsr4);
    CHECK(MakePlan(facts, Profile::BestPicture).output_height == 2160);
    facts.gpu_name = "AMD Radeon RX 7900 XT"; // can run FSR 4, at several ms a frame
    facts.display_height = 1440;
    CHECK(MakePlan(facts, Profile::BestPicture).anti_aliasing == AA::Fsr3);
    CHECK(MakePlan(facts, Profile::BestPicture).output_height == 1440);
    const Plan light = MakePlan(Radeon("AMD Radeon RX 7600", 8), Profile::BestPicture);
    CHECK(light.render_height == 1080);
    CHECK(light.output_height == 1440);
}

TEST_CASE("Weak processors and built-in graphics start at 30", "[ember_plan]") {
    Facts facts = Radeon("AMD Radeon RX 6800", 16);
    facts.cores = 4;
    CHECK(MakePlan(facts, Profile::Recommended).fps30);
    facts.cores = 0; // unknown is no reason
    CHECK_FALSE(MakePlan(facts, Profile::Recommended).fps30);
    const Facts built_in{.vendor = Vendor::Amd, .gpu_name = "AMD Radeon 780M Graphics",
                         .integrated = true, .amd_proprietary = true, .cores = 8};
    CHECK(MakePlan(built_in, Profile::Recommended).fps30);
    CHECK(MakePlan(built_in, Profile::Recommended).occlusion == Occlusion::Standard);
}

TEST_CASE("Every plan holds together", "[ember_plan]") {
    std::vector<Facts> pcs{{}};
    for (const char* name : {"AMD Radeon RX 9070 XT", "AMD Radeon RX 7600", "AMD Radeon RX 6500 XT",
                             "NVIDIA GeForce RTX 4080", "Something else", ""}) {
        for (const u64 gb : {1, 4, 6, 8, 16}) {
            for (const u32 height : {0, 720, 1080, 1440, 2160}) {
                for (const u32 hz : {0, 60, 144}) {
                    pcs.push_back(Radeon(name, gb, height, hz));
                    pcs.back().integrated = gb == 1;
                    pcs.back().discrete = gb != 1;
                }
            }
        }
    }
    for (const Facts& facts : pcs) {
        for (const Profile profile : All) {
            const Plan plan = MakePlan(facts, profile);
            const bool upscaler =
                plan.anti_aliasing == AA::Fsr3 || plan.anti_aliasing == AA::Fsr4;
            // A lower height acts only with Max Resolution and an upscaler.
            CHECK((plan.render_height == 0 || (plan.max_resolution && upscaler)));
            CHECK((plan.output_height == 0 || plan.output_height >= plan.render_height));
            CHECK_FALSE((plan.fps30 && plan.high_refresh));
            for (const Reason& reason : plan.reasons) {
                CHECK(ReasonText(reason).find('%') == std::string::npos);
                CHECK(ReasonText(reason).find("Fritchii") == std::string::npos);
            }
        }
    }
}

TEST_CASE("16 GB of memory gets a hint", "[ember_plan]") {
    Facts facts = Radeon("AMD Radeon RX 6800", 16);
    facts.ram_bytes = 16 * GB - (300ULL << 20);
    const Plan plan = MakePlan(facts, Profile::Recommended);
    CHECK(ReasonText(plan.reasons.back()).starts_with("With 16 GB of memory"));
}
