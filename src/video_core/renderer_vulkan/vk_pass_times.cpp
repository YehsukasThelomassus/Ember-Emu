// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cstdlib>

#include <fmt/format.h>

#include "common/logging.h"
#include "video_core/renderer_vulkan/vk_master_semaphore.h"
#include "video_core/renderer_vulkan/vk_pass_times.h"
#include "video_core/vulkan_common/vulkan_device.h"

namespace Vulkan {

bool PassTimes::Wanted() {
    static const bool wanted = [] {
        const char* const text = std::getenv("FRITCHII_PASS_TIMES");
        return text != nullptr && std::atoi(text) > 0;
    }();
    return wanted;
}

void PassTimes::Attribute(Table& table, std::span<const u64> stamps, std::span<const Mark> marks,
                          u64 mask) {
    for (size_t i = 0; i < marks.size() && i + 1 < stamps.size(); ++i) {
        const u64 ticks = (stamps[i + 1] - stamps[i]) & mask;
        Row& row = table[marks[i].key];
        // Stamps never run backwards on one queue; half the range is a broken value.
        row.ticks += ticks <= mask / 2 ? ticks : 0;
        row.draws += marks[i].draws;
        ++row.uses;
    }
}

PassTimes::~PassTimes() {
    if (master_semaphore == nullptr || last_tick == 0) {
        return;
    }
    try {
        // Only what reached the queue: a tick never submitted would never signal.
        if (const u64 tick = (std::min)(last_tick, master_semaphore->QueueSubmittedTick());
            tick != 0) {
            master_semaphore->Wait(tick);
        }
    } catch (...) {
        // A lost device writes nothing more.
    }
}

bool PassTimes::CreatePool(const Device& device_) {
    device = &device_;
    const auto physical = device_.GetPhysical();
    const u32 bits =
        physical.GetQueueFamilyProperties()[device_.GetGraphicsFamily()].timestampValidBits;
    period_ns = physical.GetProperties().limits.timestampPeriod;
    if (bits == 0 || bits > 64 || period_ns <= 0) {
        LOG_INFO(Render_Vulkan, "FRITCHII_PASS_TIMES: the graphics queue has no timestamps");
        return false;
    }
    mask = bits == 64 ? ~u64{0} : (u64{1} << bits) - 1;
    try {
        pool = device_.GetLogical().CreateQueryPool({
            .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .queryType = VK_QUERY_TYPE_TIMESTAMP,
            .queryCount = Slots * Stamps,
            .pipelineStatistics = 0,
        });
    } catch (const vk::Exception& error) {
        LOG_WARNING(Render_Vulkan, "FRITCHII_PASS_TIMES unavailable: {}", error.what());
        return false;
    }
    LOG_INFO(Render_Vulkan, "FRITCHII_PASS_TIMES: a GPU timestamp after every render pass and "
                            "dispatch; a table every 10 s. Costs some speed");
    window_start = std::chrono::steady_clock::now();
    return true;
}

void PassTimes::Begin(const Device& device_, vk::CommandBuffer upload_cmdbuf,
                      vk::CommandBuffer cmdbuf, MasterSemaphore& master) {
    recording = false;
    if (failed) {
        return;
    }
    if (!pool && !CreatePool(device_)) {
        failed = true;
        return;
    }
    master_semaphore = &master;
    Poll(master);
    if (std::chrono::steady_clock::now() - window_start >= std::chrono::seconds{10}) {
        Report();
    }
    if (next - read >= Slots) {
        ++skipped;
        return;
    }
    const u32 first = static_cast<u32>(next % Slots) * Stamps;
    ring[next % Slots].marks.clear();
    upload_cmdbuf.ResetQueryPool(*pool, first, Stamps);
    upload_cmdbuf.WriteTimestamp(VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, *pool, first);
    main = cmdbuf;
    graphics = {};
    compute = {};
    in_pass = false;
    full = false;
    recording = true;
    // The upload command buffer runs before the main one: the main one's start ends it.
    Stamp({.kind = Kind::Uploads}, 0);
}

void PassTimes::End(u64 tick) {
    if (!recording) {
        return;
    }
    Stamp({.kind = Kind::Between}, 0, true);
    recording = false;
    crowded += full ? 1 : 0;
    ring[next % Slots].tick = tick;
    last_tick = tick;
    ++next;
}

void PassTimes::Stamp(const Key& key, u32 draws, bool last) noexcept {
    const u32 slot = static_cast<u32>(next % Slots);
    auto& marks = ring[slot].marks;
    // The last stamp is kept for the submission's end.
    if (!last && marks.size() + 2 >= Stamps) {
        full = true;
        return;
    }
    marks.push_back({key, draws});
    main.WriteTimestamp(VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, *pool,
                        slot * Stamps + static_cast<u32>(marks.size()));
}

void PassTimes::Bound(VkPipelineBindPoint point) noexcept {
    (point == VK_PIPELINE_BIND_POINT_COMPUTE ? compute : graphics) = {};
}

void PassTimes::Named(VkPipelineBindPoint point, u64 hash_a, u64 hash_b,
                      const char* label) noexcept {
    (point == VK_PIPELINE_BIND_POINT_COMPUTE ? compute : graphics) = {hash_a, hash_b, label};
}

void PassTimes::PassBegins(VkCommandBuffer cmdbuf, const VkRenderPassBeginInfo& info,
                           u32 draws) noexcept {
    if (cmdbuf != *main) {
        return;
    }
    // Copies, clears and barriers since the last pass or dispatch.
    Stamp({.kind = Kind::Between}, 0);
    pass = {.kind = Kind::Pass,
            .width = info.renderArea.extent.width,
            .height = info.renderArea.extent.height,
            .render_pass = reinterpret_cast<u64>(info.renderPass)};
    pass_draws = draws;
    in_pass = true;
}

void PassTimes::PassEnded(VkCommandBuffer cmdbuf, u32 draws) noexcept {
    if (cmdbuf != *main || !in_pass) {
        return;
    }
    in_pass = false;
    const u32 count = draws - pass_draws;
    if (count != 0 && count <= 2) {
        // A full-screen step: its program tells it from others of the same size.
        pass.vertex = graphics.hash_a;
        pass.fragment = graphics.hash_b;
        pass.label = graphics.label;
    }
    Stamp(pass, count);
}

void PassTimes::Dispatched(VkCommandBuffer cmdbuf) noexcept {
    if (cmdbuf != *main) {
        return;
    }
    Stamp({.kind = Kind::Dispatch, .vertex = compute.hash_a, .label = compute.label}, 0);
}

void PassTimes::Poll(MasterSemaphore& master) {
    if (read == next) {
        return;
    }
    if (!master.IsFree(ring[read % Slots].tick)) {
        master.Refresh();
    }
    struct Result {
        u64 value;
        u64 available;
    };
    std::array<Result, Stamps> results;
    std::array<u64, Stamps> stamps;
    for (; read != next && master.IsFree(ring[read % Slots].tick); ++read) {
        const u32 slot = static_cast<u32>(read % Slots);
        const auto& marks = ring[slot].marks;
        const u32 count = static_cast<u32>(marks.size()) + 1;
        const VkResult result = device->GetLogical().GetQueryResults(
            *pool, slot * Stamps, count, count * sizeof(Result), results.data(), sizeof(Result),
            VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
        if (result != VK_SUCCESS && result != VK_NOT_READY) {
            LOG_WARNING(Render_Vulkan, "FRITCHII_PASS_TIMES: off (query result {})",
                        static_cast<int>(result));
            failed = true;
            return;
        }
        for (u32 i = 0; i < count; ++i) {
            if (results[i].available == 0) {
                return; // done on the timeline, not visible yet: the next poll reads it
            }
            stamps[i] = results[i].value & mask;
        }
        Attribute(table, std::span{stamps}.first(count), marks, mask);
    }
}

void PassTimes::Report() {
    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(now - window_start).count();
    window_start = now;
    std::vector<std::pair<Key, Row>> rows{table.begin(), table.end()};
    table.clear();
    std::ranges::sort(rows, [](const auto& a, const auto& b) { return a.second.ticks > b.second.ticks; });
    const auto ms = [&](u64 ticks) { return static_cast<double>(ticks) * period_ns / 1e6 / seconds; };
    u64 total = 0;
    for (const auto& [key, row] : rows) {
        total += row.ticks;
    }
    LOG_INFO(Render_Vulkan,
             "Pass times {:.0f} s: the card was busy {:.0f} ms/s in {} kinds of work ({} "
             "submissions not timed, {} with more steps than stamps)",
             seconds, ms(total), rows.size(), skipped, crowded);
    skipped = 0;
    crowded = 0;
    u64 rest = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& [key, row] = rows[i];
        if (i >= Shown) {
            rest += row.ticks;
            continue;
        }
        std::string name;
        switch (key.kind) {
        case Kind::Uploads:
            name = "uploads";
            break;
        case Kind::Between:
            name = "between (copies, clears, barriers)";
            break;
        case Kind::Pass:
            name = fmt::format("pass {}x{} #{:x}", key.width, key.height, key.render_pass & 0xffffff);
            break;
        case Kind::Dispatch:
            name = "dispatch";
            break;
        }
        if (key.label != nullptr) {
            name += fmt::format(" {}", key.label);
        } else if (key.kind == Kind::Dispatch) {
            name += fmt::format(" cs {:016x}", key.vertex);
        } else if (key.vertex != 0 || key.fragment != 0) {
            name += fmt::format(" vs {:016x} fs {:016x}", key.vertex, key.fragment);
        }
        LOG_INFO(Render_Vulkan, "Pass times: {:6.1f} ms/s {:4.1f} % {:6.0f}/s {:7.1f} us each {:5.1f} draws: {}",
                 ms(row.ticks), total != 0 ? 100.0 * static_cast<double>(row.ticks) / static_cast<double>(total) : 0.0,
                 static_cast<double>(row.uses) / seconds,
                 static_cast<double>(row.ticks) * period_ns / 1e3 / static_cast<double>(row.uses),
                 static_cast<double>(row.draws) / static_cast<double>(row.uses), name);
    }
    if (rest != 0) {
        LOG_INFO(Render_Vulkan, "Pass times: {:6.1f} ms/s in the other {} kinds", ms(rest),
                 rows.size() - Shown);
    }
}

} // namespace Vulkan
