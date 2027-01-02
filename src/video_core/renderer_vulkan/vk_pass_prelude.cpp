// SPDX-FileCopyrightText: Copyright 2027 Ember Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdlib>

#include "common/logging.h"
#include "video_core/renderer_vulkan/vk_pass_prelude.h"

namespace Vulkan::PassPrelude {

bool Enabled() {
    static const bool enabled = [] {
        const char* const value = std::getenv("FRITCHII_MESH_BATCH");
        const bool on = value != nullptr && value[0] != '\0' && value[0] != '0';
        LOG_INFO(Render_Vulkan, "Mesh emulation: draws of a render pass are {} (FRITCHII_MESH_BATCH)",
                 on ? "grouped before it" : "run one by one");
        return on;
    }();
    return enabled;
}

void RecordBarrier(vk::CommandBuffer cmdbuf, Barrier barrier) {
    VkMemoryBarrier memory{
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .pNext = nullptr,
        .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                         VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
    };
    VkPipelineStageFlags source = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    VkPipelineStageFlags target =
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;
    switch (barrier) {
    case Barrier::Before:
        // The scheduler orders earlier compute writes only before the next render pass
        // (COMPUTE -> ALL_GRAPHICS); this work runs before it, and the programs read what the
        // game's compute passes wrote (foliage instance lists, for one).
        memory.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        memory.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        source = vk::PIPELINE_STAGE_GRAPHICS_COMPUTE_TRANSFER;
        break;
    case Barrier::Between:
        break;
    case Barrier::After:
        // The draws read the triangles and their arguments; the host reads the arena's counter
        // and a list draw's kept words once the submission finishes.
        memory.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT |
                               VK_ACCESS_HOST_READ_BIT;
        target = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT |
                 VK_PIPELINE_STAGE_HOST_BIT;
        break;
    }
    cmdbuf.PipelineBarrier(source, target, 0, memory);
}

} // namespace Vulkan::PassPrelude
