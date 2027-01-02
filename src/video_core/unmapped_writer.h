// SPDX-FileCopyrightText: Copyright 2027 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <atomic>

#include "common/common_types.h"

namespace VideoCommon {

/// Bumped at the start and at the end of every page table change of any GPU address space.
inline std::atomic<u64> g_gpu_map_changes{};

/// Queued work whose whole target is not mapped writes nothing, unless something gets mapped
/// before it runs. Ocarina of Time sends such a 2D blit every frame, and as a writer of unknown
/// range it ended every snapshot the front had of GPU-written pages. GpuSplit keeps the newest
/// one here: a writer of unknown range again from the first page table change on. Front only.
class UnmappedWriter {
public:
    /// Work at ring position `position`. `changes`: g_gpu_map_changes before its target was looked
    /// up. Returns the position of the one before if that may write after all, else 0.
    [[nodiscard]] u64 Note(u64 position_, u64 changes_) {
        const u64 before = changes == changes_ ? 0 : position;
        position = position_;
        changes = changes_;
        return before;
    }
    /// The newest position whose writes have no known range, `known` being the newest other one.
    [[nodiscard]] u64 Newest(u64 known) const {
        if (position <= known ||
            g_gpu_map_changes.load(std::memory_order_acquire) == changes) [[likely]] {
            return known;
        }
        return position;
    }
    void Reset() {
        position = 0;
    }

private:
    u64 position{};
    u64 changes{};
};

} // namespace VideoCommon
