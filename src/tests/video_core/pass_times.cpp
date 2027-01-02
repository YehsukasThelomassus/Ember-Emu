// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <limits>

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/vk_pass_times.h"

using Vulkan::PassTimes;

namespace {
constexpr u64 All = std::numeric_limits<u64>::max();
constexpr PassTimes::Key Scene{.kind = PassTimes::Kind::Pass, .width = 2560, .height = 1440};
constexpr PassTimes::Key Light{.kind = PassTimes::Kind::Dispatch, .vertex = 7};
} // namespace

TEST_CASE("Pass times: the parts add up to the whole", "[pass_times]") {
    PassTimes::Table table;
    const std::array<u64, 4> stamps{100, 150, 150, 400};
    const std::array<PassTimes::Mark, 3> marks{{{Scene, 20}, {Light, 0}, {Scene, 30}}};
    PassTimes::Attribute(table, stamps, marks, All);
    REQUIRE(table.size() == 2);
    CHECK(table[Scene].ticks == 300);
    CHECK(table[Scene].uses == 2);
    CHECK(table[Scene].draws == 50);
    // Finished before the pass it ran beside: it added nothing.
    CHECK(table[Light].ticks == 0);
    CHECK(table[Light].uses == 1);
}

TEST_CASE("Pass times: a counter that wraps, and one that is broken", "[pass_times]") {
    constexpr u64 mask = (u64{1} << 36) - 1;
    PassTimes::Table table;
    const std::array<u64, 3> stamps{mask - 9, 20, 10};
    const std::array<PassTimes::Mark, 2> marks{{{Scene, 1}, {Light, 0}}};
    PassTimes::Attribute(table, stamps, marks, mask);
    CHECK(table[Scene].ticks == 30);
    CHECK(table[Light].ticks == 0);
}

TEST_CASE("Pass times: marks without a stamp are left out", "[pass_times]") {
    PassTimes::Table table;
    const std::array<u64, 2> stamps{5, 8};
    const std::array<PassTimes::Mark, 2> marks{{{Scene, 1}, {Light, 0}}};
    PassTimes::Attribute(table, stamps, marks, All);
    REQUIRE(table.size() == 1);
    CHECK(table[Scene].ticks == 3);
    PassTimes::Attribute(table, {}, marks, All);
    CHECK(table.size() == 1);
}
