// SPDX-FileCopyrightText: Copyright 2027 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <cstring>
#include <span>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/vk_state_tracker.h"

#include "shader_recompiler/backend/spirv/emit_spirv.h"
#include "tests/video_core/vulkan_test_device.h"
#include "video_core/renderer_vulkan/vk_descriptor_pool.h"
#include "video_core/renderer_vulkan/vk_mesh_list_pass.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/renderer_vulkan/vk_staging_buffer_pool.h"
#include "video_core/vulkan_common/vulkan_memory_allocator.h"

namespace {

using Vulkan::MeshListPass;
namespace SPIRV = Shader::Backend::SPIRV;

struct Harness {
    Harness()
        : allocator(*test.device), scheduler(*test.device, tracker),
          staging(*test.device, allocator, scheduler, 8), descriptors(*test.device, scheduler),
          pass(*test.device, scheduler, descriptors) {}

    VideoCore::Tests::VulkanTestDevice test;
    Vulkan::MemoryAllocator allocator;
    Vulkan::StateTracker tracker;
    Vulkan::Scheduler scheduler;
    Vulkan::StagingBufferPool staging;
    Vulkan::DescriptorPool descriptors;
    MeshListPass pass;
};

/// A buffer of the draw, filled by the host and read by it after the GPU ran.
struct Words {
    Words(Harness& h, std::span<const u32> values)
        : ref{h.staging.Request(values.size_bytes(), Vulkan::MemoryUsage::Download)},
          count{values.size()} {
        std::memcpy(ref.mapped_span.data(), values.data(), values.size_bytes());
    }

    [[nodiscard]] MeshListPass::Range Range() const {
        return {ref.buffer, ref.offset, count * sizeof(u32)};
    }
    [[nodiscard]] std::vector<u32> Read() const {
        std::vector<u32> result(count);
        std::memcpy(result.data(), ref.mapped_span.data(), count * sizeof(u32));
        return result;
    }

    Vulkan::StagingBufferRef ref;
    size_t count;
};

struct Outcome {
    std::vector<u32> args;
    std::vector<u32> offsets;
    std::vector<u32> counter;
    std::vector<u32> keep;
};

struct Case {
    u32 asked{};
    u32 first{};
    bool has_task{};
    u32 max_count{16};
    u32 capacity_words{1000};
    u32 arena_used{};
    std::vector<u32> mesh_groups; ///< what each task asks for
};

Outcome Run(Harness& h, const Case& test) {
    constexpr u32 PayloadWords = 4;
    std::vector<u32> payload(size_t{test.max_count} * PayloadWords, 0xCDCDCDCDU);
    for (size_t task = 0; task < test.mesh_groups.size(); ++task) {
        payload[task * PayloadWords + 1] = test.mesh_groups[task];
    }
    const Words payload_buffer(h, payload);
    const Words offsets(h, std::vector<u32>(test.max_count, 0xCDCDCDCDU));
    const Words args(h, std::vector<u32>(MeshListPass::ARGS_WORDS, 0xCDCDCDCDU));
    const Words counter(h, std::array<u32, MeshListPass::COUNTER_WORDS>{test.arena_used, 3, 5, 0});
    // The two words at the guest's own offset: any multiple of four.
    std::vector<u32> list(64, 0xCDCDCDCDU);
    list[9] = test.asked;
    list[10] = test.first;
    const Words list_buffer(h, list);
    const Words keep(h, std::vector<u32>(64, 0U));

    MeshListPass::Draw draw{};
    draw.buffers[MeshListPass::Arguments] = args.Range();
    draw.buffers[MeshListPass::Counter] = counter.Range();
    if (test.has_task) {
        draw.buffers[MeshListPass::Payload] = payload_buffer.Range();
        draw.buffers[MeshListPass::Offsets] = offsets.Range();
    }
    h.pass.SetWords(draw, list_buffer.ref.buffer, list_buffer.ref.offset + 9 * sizeof(u32));
    h.pass.SetKeep(draw, keep.ref.buffer, keep.ref.offset + 6 * sizeof(u32));
    draw.constants.has_task = test.has_task ? 1 : 0;
    draw.constants.max_count = test.max_count;
    draw.constants.payload_words = PayloadWords;
    draw.constants.capacity_words = test.capacity_words;
    draw.constants.block_words = 10;
    draw.constants.vertices_per_group = 6;
    draw.constants.max_groups = 65535;

    h.scheduler.RequestOutsideRenderPassOperationContext();
    h.scheduler.Record([&pass = h.pass, draw,
                        has_task = test.has_task](Vulkan::vk::CommandBuffer cmdbuf) {
        const VkDescriptorSet set = pass.CommitSet(draw);
        for (u32 step = 0; step < (has_task ? 2U : 1U); ++step) {
            pass.Record(cmdbuf, set, draw, step);
            cmdbuf.PipelineBarrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                       VK_PIPELINE_STAGE_HOST_BIT,
                                   0,
                                   VkMemoryBarrier{
                                       .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                                       .pNext = nullptr,
                                       .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
                                       .dstAccessMask = VK_ACCESS_SHADER_READ_BIT |
                                                        VK_ACCESS_SHADER_WRITE_BIT |
                                                        VK_ACCESS_HOST_READ_BIT,
                                   });
        }
    });
    h.scheduler.Finish();
    const std::vector<u32> kept = keep.Read();
    return {args.Read(), offsets.Read(), counter.Read(), {kept[6], kept[7]}};
}

constexpr u32 TaskDispatch = MeshListPass::ARGS_TASK_DISPATCH_OFFSET / 4;
constexpr u32 DrawArgs = SPIRV::MESH_EMULATION_DRAW_ARGS_OFFSET / 4;

void RequireWords(const std::vector<u32>& words, u32 first, std::vector<u32> expected) {
    const std::vector<u32> found(words.begin() + first, words.begin() + first + expected.size());
    REQUIRE(found == expected);
}

} // Anonymous namespace

TEST_CASE("List draws: the arguments hold the distribution's and the task dispatch's words",
          "[video_core][mesh_fallback]") {
    REQUIRE(TaskDispatch >= SPIRV::MESH_EMULATION_ARGS_WORDS);
    REQUIRE(TaskDispatch + 3 <= MeshListPass::ARGS_WORDS);
}

TEST_CASE("List draws: a count the GPU wrote dispatches and draws a mesh program",
          "[video_core][mesh_fallback][vulkan]") {
    Harness h;
    const Outcome some = Run(h, {.asked = 7, .first = 9});
    RequireWords(some.args, 0, {7, 1, 1, 7});
    RequireWords(some.args, DrawArgs, {42, 1, 0, 0});
    RequireWords(some.args, SPIRV::MESH_EMULATION_ARGS_BASE, {0, 7});
    REQUIRE(some.keep == std::vector<u32>{7, 9});
    REQUIRE(some.counter == std::vector<u32>{0, 3, 7, 0}); // the arena stays as it was

    const Outcome none = Run(h, {.asked = 0});
    RequireWords(none.args, 0, {0, 1, 1});
    RequireWords(none.args, DrawArgs, {0, 1, 0, 0});
    REQUIRE(none.counter == std::vector<u32>{0, 3, 5, 0});
}

TEST_CASE("List draws: a count over the draw's buffers is cut and reported",
          "[video_core][mesh_fallback][vulkan]") {
    Harness h;
    const Outcome mesh = Run(h, {.asked = 0xFFFFFFF0U, .max_count = 16});
    RequireWords(mesh.args, 0, {16, 1, 1, 0xFFFFFFF0U});
    RequireWords(mesh.args, DrawArgs, {96, 1, 0, 0});
    REQUIRE(mesh.counter[2] == 0xFFFFFFF0U);
    REQUIRE(mesh.keep[0] == 0xFFFFFFF0U); // the front sees what the game wrote

    const Outcome task = Run(h, {.asked = 20,
                                .has_task = true,
                                .max_count = 16,
                                .mesh_groups = std::vector<u32>(16, 1)});
    RequireWords(task.args, TaskDispatch, {16, 1, 1});
    RequireWords(task.args, 0, {16, 1, 1, 16});
    REQUIRE(task.counter[1] == 20);
}

TEST_CASE("List draws: tasks counted on the GPU hand out their mesh workgroups",
          "[video_core][mesh_fallback][vulkan]") {
    Harness h;
    const Outcome some =
        Run(h, {.asked = 4, .has_task = true, .arena_used = 50, .mesh_groups = {2, 0, 5, 1}});
    RequireWords(some.args, TaskDispatch, {4, 1, 1});
    RequireWords(some.offsets, 0, {0, 2, 2, 7, 0xCDCDCDCDU});
    RequireWords(some.args, 0, {8, 1, 1, 8});
    RequireWords(some.args, DrawArgs, {48, 1, 0, 0});
    RequireWords(some.args, SPIRV::MESH_EMULATION_ARGS_BASE, {50, 4});
    REQUIRE(some.counter == std::vector<u32>{130, 4, 5, 0});

    const Outcome none = Run(h, {.asked = 0, .has_task = true, .arena_used = 50});
    RequireWords(none.args, TaskDispatch, {0, 1, 1});
    RequireWords(none.args, 0, {0, 1, 1, 0});
    RequireWords(none.args, DrawArgs, {0, 1, 0, 0});
    REQUIRE(none.counter == std::vector<u32>{50, 3, 5, 0});
}

TEST_CASE("List draws: mesh workgroups past the arena's end are not drawn, but counted",
          "[video_core][mesh_fallback][vulkan]") {
    Harness h;
    const Case base{.asked = 3, .has_task = true, .capacity_words = 100, .mesh_groups = {4, 4, 4}};
    Case partly = base;
    partly.arena_used = 45;
    const Outcome cut = Run(h, partly);
    RequireWords(cut.args, 0, {5, 1, 1, 12});
    REQUIRE(cut.counter[0] == 165);

    Case full = base;
    full.arena_used = 200;
    const Outcome nothing = Run(h, full);
    RequireWords(nothing.args, 0, {0, 1, 1, 12});
    REQUIRE(nothing.counter[0] == 320);
}
