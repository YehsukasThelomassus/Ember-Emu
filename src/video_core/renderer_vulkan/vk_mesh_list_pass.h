// SPDX-FileCopyrightText: Copyright 2027 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <utility>

#include "common/common_types.h"
#include "video_core/renderer_vulkan/vk_descriptor_pool.h"
#include "video_core/vulkan_common/vulkan_wrapper.h"

namespace Vulkan {

class Device;
class Scheduler;

/// List draws (nx2_list_draw.h) on a device without VK_EXT_mesh_shader.
///
/// Ocarina of Time culls its objects on the GPU and writes each one's task workgroup count into a
/// command list. With native mesh shaders the count goes straight into an indirect draw. The
/// mesh emulation took it from the CPU: the front waited for the GPU to get that far, for every
/// such draw (Radeon cards, where native mesh draws hang the driver: about 22 waits and 1.3 ms a
/// frame on an RX 6950 XT). This pass keeps the count on the card.
class MeshListPass {
public:
    /// FRITCHII_LIST_DRAW_EMULATED (boot, default 1). 0: the front reads the counts back.
    [[nodiscard]] static bool Enabled();

    /// The buffers, in binding order.
    enum Binding : u32 { Payload, Offsets, Arguments, Counter, Words, Keep, NumBindings };

    struct Constants {
        u32 step{}; ///< 0 before the guest's programs, 1 between the task and the mesh program
        u32 has_task{};
        u32 word_index{};           ///< the list's count in Words, its first vertex after it
        u32 keep_index{~0U};        ///< where Keep takes both words, ~0 for nowhere
        u32 max_count{};            ///< workgroups the draw's buffers hold
        u32 payload_words{};        ///< words per task in Payload (its mesh workgroups at word 1)
        u32 capacity_words{};       ///< words of the output arena
        u32 block_words{};          ///< output words per mesh workgroup
        u32 vertices_per_group{};   ///< draw vertices per mesh workgroup
        u32 max_groups{};           ///< the device's maxComputeWorkGroupCount[0]
    };

    /// Words of a list draw's arguments: MESH_EMULATION_ARGS_WORDS, then the first dispatch's.
    static constexpr u32 ARGS_TASK_DISPATCH_OFFSET = 12 * 4;
    static constexpr u32 ARGS_WORDS = 16;
    /// Words of the arena's counter: output words, the most task and the most mesh workgroups a
    /// list draw of the submission asked for.
    static constexpr u32 COUNTER_WORDS = 4;

    struct Range {
        VkBuffer buffer{};
        VkDeviceSize offset{};
        VkDeviceSize size{};
    };

    /// What a draw needs, by value: recorded into the command buffer later.
    struct Draw {
        std::array<Range, NumBindings> buffers{};
        Constants constants{};
    };

    explicit MeshListPass(const Device& device, Scheduler& scheduler,
                          DescriptorPool& descriptor_pool);

    /// The list's two words at `offset` of `buffer`, aligned down to what a binding allows; the
    /// rest goes into word_index.
    void SetWords(Draw& draw, VkBuffer buffer, VkDeviceSize offset) const;
    void SetKeep(Draw& draw, VkBuffer buffer, VkDeviceSize offset) const;

    /// Where the command buffer is recorded: the draw's descriptors, for both steps.
    [[nodiscard]] VkDescriptorSet CommitSet(const Draw& draw);
    /// One step. The caller orders it against what runs before and after.
    void Record(vk::CommandBuffer cmdbuf, VkDescriptorSet set, const Draw& draw, u32 step) const;

private:
    [[nodiscard]] std::pair<Range, u32> Align(VkBuffer buffer, VkDeviceSize offset) const;

    const Device& device;
    vk::DescriptorSetLayout set_layout;
    vk::PipelineLayout layout;
    vk::ShaderModule module;
    vk::Pipeline pipeline;
    DescriptorAllocator allocator;
};

} // namespace Vulkan
