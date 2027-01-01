// SPDX-FileCopyrightText: Copyright 2027 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "core/device_memory.h"

TEST_CASE("The zero-page pass runs while it finds much or RAM is short", "[core]") {
    constexpr u64 MiB = u64{1} << 20;
    constexpr u64 GiB = u64{1} << 30;
    // Nothing known yet (the boot).
    STATIC_REQUIRE(Core::ZeroPassWorthwhile(~u64{0}, 20 * GiB));
    STATIC_REQUIRE(Core::ZeroPassWorthwhile(64 * MiB, 20 * GiB));
    STATIC_REQUIRE_FALSE(Core::ZeroPassWorthwhile(63 * MiB, 20 * GiB));
    STATIC_REQUIRE_FALSE(Core::ZeroPassWorthwhile(0, 4 * GiB));
    STATIC_REQUIRE(Core::ZeroPassWorthwhile(0, 4 * GiB - 1));
    // Windows did not say.
    STATIC_REQUIRE(Core::ZeroPassWorthwhile(0, 0));
}
