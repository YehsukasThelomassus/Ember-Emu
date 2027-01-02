// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <chrono>
#include <compare>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "common/common_types.h"
#include "video_core/vulkan_common/vulkan_cmd_stats.h"
#include "video_core/vulkan_common/vulkan_wrapper.h"

namespace Vulkan {

class Device;
class MasterSemaphore;

/// FRITCHII_PASS_TIMES (boot, default 0; docs/fritchii/switches.md): which render passes and
/// dispatches the graphics card spends its time on. A timestamp follows each of them in the main
/// queue's command buffers, written once everything before it has finished. What lies between two
/// timestamps is what the later work added, so the times add up to the card's busy time and
/// overlapping work is not counted twice. Read back when a submission is done, never waited for.
/// Everything runs on the Vulkan worker.
class PassTimes final : public vk::PassClock {
public:
    enum class Kind : u8 { Uploads, Between, Pass, Dispatch };

    struct Key {
        Kind kind{};
        u32 width{};
        u32 height{};
        u64 render_pass{};
        u64 vertex{};  ///< passes of one or two draws, and dispatches (their program)
        u64 fragment{};
        const char* label{};
        auto operator<=>(const Key&) const = default;
    };

    struct Mark {
        Key key;
        u32 draws{};
    };

    struct Row {
        u64 ticks{};
        u64 uses{};
        u64 draws{};
    };
    using Table = std::map<Key, Row>;

    /// stamps[0] is the submission's start and stamps[i + 1] the end of marks[i].
    static void Attribute(Table& table, std::span<const u64> stamps, std::span<const Mark> marks,
                          u64 mask);

    ~PassTimes() override;

    [[nodiscard]] static bool Wanted();

    void Begin(const Device& device, vk::CommandBuffer upload_cmdbuf, vk::CommandBuffer cmdbuf,
               MasterSemaphore& master);
    void End(u64 tick);
    /// The clock for CmdStats while a submission is timed, else null.
    [[nodiscard]] vk::PassClock* Clock() noexcept {
        return recording ? this : nullptr;
    }

    void Bound(VkPipelineBindPoint point) noexcept override;
    void Named(VkPipelineBindPoint point, u64 hash_a, u64 hash_b,
               const char* label) noexcept override;
    void PassBegins(VkCommandBuffer cmdbuf, const VkRenderPassBeginInfo& info,
                    u32 draws) noexcept override;
    void PassEnded(VkCommandBuffer cmdbuf, u32 draws) noexcept override;
    void Dispatched(VkCommandBuffer cmdbuf) noexcept override;

private:
    static constexpr u32 Slots = 256;
    static constexpr u32 Stamps = 128; ///< a submission's; what comes past them counts as one
    static constexpr size_t Shown = 32;

    struct Program {
        u64 hash_a{};
        u64 hash_b{};
        const char* label{};
    };
    struct Submission {
        u64 tick{};
        std::vector<Mark> marks;
    };

    bool CreatePool(const Device& device);
    void Stamp(const Key& key, u32 draws, bool last = false) noexcept;
    void Poll(MasterSemaphore& master);
    void Report();

    const Device* device{};
    MasterSemaphore* master_semaphore{};
    vk::QueryPool pool;
    vk::CommandBuffer main;
    double period_ns{};
    u64 mask{};
    bool failed{};
    bool recording{};
    bool in_pass{};
    bool full{}; ///< this submission ran out of stamps
    u32 pass_draws{};
    Key pass;
    Program graphics;
    Program compute;
    u64 next{}; ///< submissions stamped
    u64 read{}; ///< submissions read back
    u64 last_tick{};
    u64 skipped{};
    u64 crowded{}; ///< submissions with more marks than stamps
    std::array<Submission, Slots> ring;
    Table table;
    std::chrono::steady_clock::time_point window_start{};
};

} // namespace Vulkan
