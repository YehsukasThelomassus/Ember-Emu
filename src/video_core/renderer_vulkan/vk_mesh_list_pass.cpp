// SPDX-FileCopyrightText: Copyright 2027 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdlib>
#include <tuple>

#include "common/common_types.h"
#include "video_core/host_shaders/vulkan_mesh_list_draw_comp_spv.h"
#include "video_core/renderer_vulkan/vk_mesh_list_pass.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"
#include "video_core/vulkan_common/vulkan_device.h"

namespace Vulkan {

bool MeshListPass::Enabled() {
    static const bool enabled = [] {
        const char* const value = std::getenv("FRITCHII_LIST_DRAW_EMULATED");
        return value == nullptr || value[0] != '0';
    }();
    return enabled;
}

MeshListPass::MeshListPass(const Device& device_, Scheduler& scheduler,
                           DescriptorPool& descriptor_pool)
    : device{device_} {
    std::array<VkDescriptorSetLayoutBinding, NumBindings> bindings{};
    for (u32 binding = 0; binding < NumBindings; ++binding) {
        bindings[binding] = {
            .binding = binding,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
            .pImmutableSamplers = nullptr,
        };
    }
    const vk::Device& logical = device.GetLogical();
    set_layout = logical.CreateDescriptorSetLayout({
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .bindingCount = static_cast<u32>(bindings.size()),
        .pBindings = bindings.data(),
    });
    const VkPushConstantRange range{
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
        .offset = 0,
        .size = sizeof(Constants),
    };
    layout = logical.CreatePipelineLayout({
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .setLayoutCount = 1,
        .pSetLayouts = set_layout.address(),
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &range,
    });
    module = BuildShader(device, VULKAN_MESH_LIST_DRAW_COMP_SPV);
    pipeline = logical.CreateComputePipeline({
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .stage{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .stage = VK_SHADER_STAGE_COMPUTE_BIT,
            .module = *module,
            .pName = "main",
            .pSpecializationInfo = nullptr,
        },
        .layout = *layout,
        .basePipelineHandle = nullptr,
        .basePipelineIndex = 0,
    });
    allocator = descriptor_pool.Allocator(device, scheduler, *set_layout,
                                          DescriptorBankInfo{
                                              .storage_buffers = NumBindings,
                                              .score = NumBindings,
                                          });
}

std::pair<MeshListPass::Range, u32> MeshListPass::Align(VkBuffer buffer,
                                                        VkDeviceSize offset) const {
    const VkDeviceSize alignment = device.GetStorageBufferAlignment();
    const VkDeviceSize rest = alignment != 0 ? offset % alignment : 0;
    return {Range{buffer, offset - rest, rest + 2 * sizeof(u32)},
            static_cast<u32>(rest / sizeof(u32))};
}

void MeshListPass::SetWords(Draw& draw, VkBuffer buffer, VkDeviceSize offset) const {
    std::tie(draw.buffers[Words], draw.constants.word_index) = Align(buffer, offset);
}

void MeshListPass::SetKeep(Draw& draw, VkBuffer buffer, VkDeviceSize offset) const {
    std::tie(draw.buffers[Keep], draw.constants.keep_index) = Align(buffer, offset);
}

VkDescriptorSet MeshListPass::CommitSet(const Draw& draw) {
    const VkDescriptorSet set{allocator.Commit()};
    std::array<VkDescriptorBufferInfo, NumBindings> infos{};
    std::array<VkWriteDescriptorSet, NumBindings> writes{};
    for (u32 binding = 0; binding < NumBindings; ++binding) {
        // A draw without a task program has no payload or offsets, one without a kept copy no
        // Keep: the shader leaves them alone, the set still needs a buffer there.
        const Range& range = draw.buffers[binding].buffer != VK_NULL_HANDLE
                                 ? draw.buffers[binding]
                                 : draw.buffers[Arguments];
        infos[binding] = {
            .buffer = range.buffer,
            .offset = range.offset,
            .range = range.size,
        };
        writes[binding] = {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .pNext = nullptr,
            .dstSet = set,
            .dstBinding = binding,
            .dstArrayElement = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .pImageInfo = nullptr,
            .pBufferInfo = &infos[binding],
            .pTexelBufferView = nullptr,
        };
    }
    device.GetLogical().UpdateDescriptorSets(writes, {});
    return set;
}

void MeshListPass::Record(vk::CommandBuffer cmdbuf, VkDescriptorSet set, const Draw& draw,
                          u32 step) const {
    Constants constants = draw.constants;
    constants.step = step;
    cmdbuf.BindPipeline(VK_PIPELINE_BIND_POINT_COMPUTE, *pipeline);
    vk::NoteBoundPass(VK_PIPELINE_BIND_POINT_COMPUTE, "mesh emulation: list", false);
    cmdbuf.BindDescriptorSets(VK_PIPELINE_BIND_POINT_COMPUTE, *layout, 0, set, nullptr);
    cmdbuf.PushConstants(*layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(constants), &constants);
    cmdbuf.Dispatch(1, 1, 1);
}

} // namespace Vulkan
