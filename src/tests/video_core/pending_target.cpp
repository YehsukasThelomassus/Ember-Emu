// SPDX-FileCopyrightText: Copyright 2027 Ember Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "video_core/texture_cache/pending_target.h"

using VideoCommon::ClearTargets;
using VideoCommon::ClearWritesTarget;

TEST_CASE("A clear writes one colour target and the depth target", "[video_core][texture_cache]") {
    constexpr size_t Depth = 8;
    const ClearTargets second{.color = true, .depth = false, .color_rt = 1};
    CHECK_FALSE(ClearWritesTarget(second, 0, Depth));
    CHECK(ClearWritesTarget(second, 1, Depth));
    CHECK_FALSE(ClearWritesTarget(second, 2, Depth));
    CHECK_FALSE(ClearWritesTarget(second, Depth, Depth));

    const ClearTargets both{.color = true, .depth = true, .color_rt = 0};
    CHECK(ClearWritesTarget(both, 0, Depth));
    CHECK(ClearWritesTarget(both, Depth, Depth));

    // Without colour channels the target number means nothing.
    const ClearTargets depth_only{.color = false, .depth = true, .color_rt = 0};
    CHECK_FALSE(ClearWritesTarget(depth_only, 0, Depth));
    CHECK(ClearWritesTarget(depth_only, Depth, Depth));
}
