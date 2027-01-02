// SPDX-FileCopyrightText: Copyright 2027 Ember Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/fragment_barrier_state.h"

using Vulkan::FragmentBarrierState;

namespace {
constexpr auto samples = [] { return true; };
constexpr auto samples_nothing = [] { return false; };
} // namespace

TEST_CASE("Fragment barrier: a pass stays open only for draws that need no barrier",
          "[video_core][fragment_barrier]") {
    FragmentBarrierState barrier;
    // Without a barrier nothing ends the pass here.
    REQUIRE_FALSE(barrier.EndsPass(true, true, samples));

    barrier.Defer(true);
    REQUIRE(barrier.Pending());
    REQUIRE_FALSE(barrier.EndsPass(false, false, samples_nothing));
    REQUIRE(barrier.EndsPass(false, false, samples));         // reads an attachment
    REQUIRE(barrier.EndsPass(true, false, samples_nothing));  // may read an earlier store
    REQUIRE(barrier.EndsPass(false, true, samples_nothing));  // may overwrite an earlier read

    barrier.Reset();
    REQUIRE_FALSE(barrier.EndsPass(true, true, samples));
}

TEST_CASE("Fragment barrier: nothing is deferred outside a render pass",
          "[video_core][fragment_barrier]") {
    FragmentBarrierState barrier;
    barrier.Defer(false);
    REQUIRE_FALSE(barrier.Pending());
    REQUIRE_FALSE(barrier.EndsPass(true, true, samples));
}

TEST_CASE("Fragment barrier: the sampled images are only looked at when they decide",
          "[video_core][fragment_barrier]") {
    FragmentBarrierState barrier;
    int asked = 0;
    const auto count = [&] {
        ++asked;
        return false;
    };
    REQUIRE_FALSE(barrier.EndsPass(false, false, count));
    REQUIRE(asked == 0);
    barrier.Defer(true);
    REQUIRE(barrier.EndsPass(true, false, count));
    REQUIRE(barrier.EndsPass(false, true, count));
    REQUIRE(asked == 0);
    REQUIRE_FALSE(barrier.EndsPass(false, false, count));
    REQUIRE(asked == 1);
}
