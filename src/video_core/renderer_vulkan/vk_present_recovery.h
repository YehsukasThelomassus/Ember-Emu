// SPDX-FileCopyrightText: Copyright 2027 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "video_core/vulkan_common/vulkan.h"

namespace Vulkan {

/// The window system refused the surface without saying that it is lost. AMD's driver reports a
/// removed screen or a screen mode that doesn't fit as VK_ERROR_UNKNOWN. No swapchain can be made
/// for this frame, but one can be once the screen is back. Only for surface and swapchain calls: a
/// queue submit that returns these is not recoverable. (Lichii #4477, zortos293)
constexpr bool SurfaceRefused(VkResult result) {
    return result == VK_ERROR_UNKNOWN || result == VK_ERROR_INITIALIZATION_FAILED;
}

/// A submit refused for memory queues nothing and leaves its semaphores as they were: it may be
/// tried again once finished work has given memory back. (Lichii #4479, zortos293)
constexpr bool RefusedForMemory(VkResult result) {
    return result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/// Whether an acquire gave an image to draw to (a suboptimal one does).
constexpr bool AcquiredImage(VkResult result) {
    return result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR;
}

} // namespace Vulkan
