// SPDX-FileCopyrightText: Copyright 2026 Ember Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "common/common_types.h"
#include "core/hle/service/nvdrv/devices/nx2_stub_device.h"

namespace {

constexpr u64 Page = 0x1000;
using Registry = Service::Nvidia::Devices::Nx2GpuMemoryRegistry;

/// Memory 1 to 8, four pages each, next to each other on the GPU from page 16 on.
void MapEight(Registry& registry) {
    for (u32 i = 1; i <= 8; ++i) {
        registry.MapAt(i, 0, (12 + i * 4) * Page, (1000 + i * 4) * Page, 4 * Page);
    }
}

} // namespace

TEST_CASE("Unmapping GPU memory keeps what is outside the range", "[video_core][nx2_mapping]") {
    Registry registry;
    MapEight(registry);

    SECTION("Across several mappings: the end of the first, the start of the last") {
        registry.Unmap(18 * Page, 8 * Page); // memory 1 from page 2 on, 2 whole, 3 to page 2
        CHECK(registry.GpuAddressOf(1, Page) == 17 * Page);
        CHECK_FALSE(registry.GpuAddressOf(1, 2 * Page));
        CHECK_FALSE(registry.GpuAddressOf(2, 0));
        CHECK_FALSE(registry.GpuAddressOf(3, Page));
        CHECK(registry.GpuAddressOf(3, 2 * Page) == 26 * Page);
        CHECK(registry.GpuAddressOf(8, 3 * Page) == 47 * Page);
    }
    SECTION("Inside one mapping: both ends stay") {
        registry.Unmap(21 * Page, 2 * Page);
        CHECK(registry.GpuAddressOf(2, 0) == 20 * Page);
        CHECK_FALSE(registry.GpuAddressOf(2, Page));
        CHECK_FALSE(registry.GpuAddressOf(2, 2 * Page));
        CHECK(registry.GpuAddressOf(2, 3 * Page) == 23 * Page);
        CHECK(registry.GpuAddressOf(1, 0) == 16 * Page);
        CHECK(registry.GpuAddressOf(3, 0) == 24 * Page);
    }
    SECTION("Everything, and nothing") {
        registry.Unmap(100 * Page, 4 * Page);
        CHECK(registry.GpuAddressOf(5, 0) == 32 * Page);
        registry.Unmap(16 * Page, 32 * Page);
        for (u32 i = 1; i <= 8; ++i) {
            CHECK_FALSE(registry.GpuAddressOf(i, 0));
        }
    }
    SECTION("A new mapping over old ones takes their place") {
        registry.MapAt(9, 0, 22 * Page, 2000 * Page, 4 * Page);
        CHECK(registry.GpuAddressOf(9, 0) == 22 * Page);
        CHECK(registry.GpuAddressOf(2, Page) == 21 * Page);
        CHECK_FALSE(registry.GpuAddressOf(2, 2 * Page));
        CHECK(registry.GpuAddressOf(3, 2 * Page) == 26 * Page);
    }
}
