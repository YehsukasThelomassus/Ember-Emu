// SPDX-FileCopyrightText: Copyright 2027 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "video_core/ocarina_known_depths.h"

namespace {
using Known = VideoCommon::OcarinaKnownDepths<u32>;
constexpr int CHANNEL = 0;
constexpr int OTHER = 1;

Known::Entry Depth(u32 image, u32 tic, u64 address, const void* channel = &CHANNEL) {
    return {.channel = channel,
            .address = address,
            .image = image,
            .tic = tic,
            .width = 2560,
            .height = 1440};
}
} // namespace

TEST_CASE("OcarinaKnownDepths finds a depth image again", "[video_core][ocarina]") {
    Known known;
    CHECK_FALSE(known.Find(&CHANNEL, 7, 2560, 1440));
    known.Learn(Depth(7, 30, 0x1000), 7);
    const auto found = known.Find(&CHANNEL, 7, 2560, 1440);
    REQUIRE(found);
    CHECK(found->tic == 30);
    CHECK(found->address == 0x1000);
    // Another image, size or channel, or a frame without a scene, has no answer.
    CHECK_FALSE(known.Find(&CHANNEL, 8, 2560, 1440));
    CHECK_FALSE(known.Find(&CHANNEL, 7, 1280, 720));
    CHECK_FALSE(known.Find(&OTHER, 7, 2560, 1440));
    CHECK_FALSE(known.Find(&CHANNEL, std::nullopt, 2560, 1440));
}

TEST_CASE("OcarinaKnownDepths learns only the scene's own depth", "[video_core][ocarina]") {
    Known known;
    known.Learn(Depth(7, 30, 0x1000), 9); // the program read another image than the scene's
    known.Learn(Depth(7, 30, 0x1000), std::nullopt);
    known.Learn(Depth(7, 30, 0), 7);
    CHECK_FALSE(known.Find(&CHANNEL, 7, 2560, 1440));
    CHECK_FALSE(known.Find(&CHANNEL, 9, 2560, 1440));
}

TEST_CASE("OcarinaKnownDepths forgets what is out of date", "[video_core][ocarina]") {
    Known known;
    known.Learn(Depth(7, 30, 0x1000), 7);
    known.Learn(Depth(8, 31, 0x2000), 8);
    known.Learn(Depth(7, 32, 0x1000), 7); // the image moved to another table place
    CHECK(known.Find(&CHANNEL, 7, 2560, 1440)->tic == 32);
    CHECK(known.Find(&CHANNEL, 8, 2560, 1440)->tic == 31);
    known.Learn(Depth(9, 31, 0x3000), 9); // another image took the place
    CHECK_FALSE(known.Find(&CHANNEL, 8, 2560, 1440));
    CHECK(known.Find(&CHANNEL, 9, 2560, 1440)->address == 0x3000);
    // One entry for an image that matches an old place and an old image at once.
    known.Learn(Depth(7, 31, 0x4000), 7);
    CHECK(known.Find(&CHANNEL, 7, 2560, 1440)->address == 0x4000);
    CHECK_FALSE(known.Find(&CHANNEL, 9, 2560, 1440));
    // Many images: the oldest makes room, the newest are kept.
    for (u32 i = 0; i < 20; ++i) {
        known.Learn(Depth(100 + i, 200 + i, 0x10000 + i), 100 + i);
    }
    for (u32 i = 15; i < 20; ++i) {
        CHECK(known.Find(&CHANNEL, 100 + i, 2560, 1440));
    }
    CHECK_FALSE(known.Find(&CHANNEL, 100, 2560, 1440));
}
