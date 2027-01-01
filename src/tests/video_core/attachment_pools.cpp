// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "tests/video_core/vulkan_test_device.h"
#include "video_core/vulkan_common/vulkan_memory_allocator.h"

namespace {

VkImageCreateInfo DepthTarget() {
    return {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_D32_SFLOAT,
        .extent = {256, 256, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = 0,
        .pQueueFamilyIndices = nullptr,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
}

} // Anonymous namespace

// Stopping a game and starting one again makes a new device. Its allocator often gets the address of
// the old one, and then took depth targets from the pool of the device that was gone.
TEST_CASE("Attachment pools go away with their device", "[video_core][vulkan][attachment_pools]") {
    const size_t before = Vulkan::CountAttachmentPools();
    for (int round = 0; round < 3; ++round) {
        {
            VideoCore::Tests::VulkanTestDevice test;
            const Vulkan::MemoryAllocator allocator{*test.device};
            const Vulkan::vk::Image image = allocator.CreateImage(DepthTarget());
            REQUIRE(*image != VK_NULL_HANDLE);
            CHECK(Vulkan::CountAttachmentPools() > before);
        }
        CHECK(Vulkan::CountAttachmentPools() == before);
    }
}
