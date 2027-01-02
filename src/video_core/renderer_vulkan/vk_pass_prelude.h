// SPDX-FileCopyrightText: Copyright 2027 Ember Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <utility>
#include <vector>

#include "common/common_types.h"
#include "video_core/vulkan_common/vulkan_wrapper.h"

namespace Vulkan {

/// Ember (FRITCHII_MESH_BATCH): compute work of draws inside a render pass, run before that pass.
///
/// A mesh draw without VK_EXT_mesh_shader runs its programs as compute dispatches. They cannot run
/// inside a render pass, so each such draw ended the pass, ran up to four dispatches with a wait
/// after each, and began the pass again. Work that reads nothing the open pass wrote can run
/// before the pass instead, and the work of all its draws together: step by step, with one wait
/// between two steps however many draws there are.
namespace PassPrelude {

/// The steps of a draw's work. Work of one step runs in any order and at the same time; a step
/// sees what earlier steps wrote.
enum Step : u32 {
    Count,      ///< a list draw's workgroup count, from the card
    Programs,   ///< task programs, and mesh programs that no task program precedes
    Distribute, ///< where each task's mesh workgroups go
    Meshes,     ///< mesh programs after a task program
    NumSteps,
};
constexpr u32 Bit(Step step) {
    return 1U << step;
}

enum class Barrier {
    Before,  ///< everything earlier -> the first step
    Between, ///< a step's writes -> the next step's reads, arguments included
    After,   ///< every step's writes -> the draws
};

/// Runs the steps in the mask in order with the barriers they need; nothing at all for none.
template <typename BarrierFunc, typename StepFunc>
void Run(u32 steps, BarrierFunc&& barrier, StepFunc&& run_step) {
    bool first = true;
    for (u32 step = 0; step < NumSteps; ++step) {
        if ((steps & (1U << step)) == 0) {
            continue;
        }
        barrier(std::exchange(first, false) ? Barrier::Before : Barrier::Between);
        run_step(static_cast<Step>(step));
    }
    if (!first) {
        barrier(Barrier::After);
    }
}

void RecordBarrier(vk::CommandBuffer cmdbuf, Barrier barrier);

/// The work in front of one render pass. Filled on the recording thread until the command chunk
/// that holds it goes to the worker, which runs it once.
class Batch {
public:
    using Work = std::function<void(vk::CommandBuffer, Step)>;

    void Add(u32 steps, Work&& work) {
        mask |= steps;
        entries.emplace_back(steps, std::move(work));
    }

    [[nodiscard]] size_t Size() const noexcept {
        return entries.size();
    }

    template <typename BarrierFunc>
    void Run(vk::CommandBuffer cmdbuf, BarrierFunc&& barrier) const {
        PassPrelude::Run(mask, barrier, [&](Step step) {
            for (const auto& [steps, work] : entries) {
                if ((steps & Bit(step)) != 0) {
                    work(cmdbuf, step);
                }
            }
        });
    }

private:
    u32 mask{};
    std::vector<std::pair<u32, Work>> entries;
};

/// FRITCHII_MESH_BATCH (boot).
[[nodiscard]] bool Enabled();

} // namespace PassPrelude

} // namespace Vulkan
