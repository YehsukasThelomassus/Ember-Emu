// SPDX-FileCopyrightText: Copyright 2027 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/vk_present_recovery.h"

TEST_CASE("Refused surfaces and submits are told apart from lost ones", "[present_recovery]") {
    using namespace Vulkan;
    // AMD's driver without a monitor
    CHECK(SurfaceRefused(VK_ERROR_UNKNOWN));
    CHECK(SurfaceRefused(VK_ERROR_INITIALIZATION_FAILED));
    CHECK_FALSE(SurfaceRefused(VK_ERROR_DEVICE_LOST));
    CHECK_FALSE(SurfaceRefused(VK_ERROR_SURFACE_LOST_KHR)); // needs a new surface

    CHECK(RefusedForMemory(VK_ERROR_OUT_OF_HOST_MEMORY));
    CHECK(RefusedForMemory(VK_ERROR_OUT_OF_DEVICE_MEMORY));
    CHECK_FALSE(RefusedForMemory(VK_ERROR_DEVICE_LOST));
    CHECK_FALSE(RefusedForMemory(VK_SUCCESS));

    CHECK(AcquiredImage(VK_SUCCESS));
    CHECK(AcquiredImage(VK_SUBOPTIMAL_KHR));
    for (const VkResult none : {VK_ERROR_UNKNOWN, VK_NOT_READY, VK_TIMEOUT,
                                VK_ERROR_OUT_OF_DATE_KHR, VK_ERROR_OUT_OF_HOST_MEMORY,
                                VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT}) {
        CHECK_FALSE(AcquiredImage(none));
    }
}
