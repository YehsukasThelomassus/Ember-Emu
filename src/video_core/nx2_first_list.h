// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>

#include "common/common_types.h"

// When Ember's own shader list (nx2_predict.h) is made. Apart from the rest because the frontend
// asks too, and Qt's keywords (slots) don't go with that header.
namespace VideoCommon::Nx2Predict {

/// Whether a list learned from `learned` recorded pipelines is worth making again with `recorded`.
[[nodiscard]] constexpr bool WorthLearning(u32 recorded, u32 learned) {
    constexpr u32 First = 300;
    return learned == 0 ? recorded >= First : recorded >= learned * 2 && recorded >= learned + 1000;
}

/// Counts the pipelines a title still has to record before its first list can be made, so that the
/// frontend can say once that the next start will make it.
class FirstList {
public:
    /// A start found too few of them and no list.
    void Wait(u64 title_id, u32 recorded) noexcept {
        title.store(title_id, std::memory_order_relaxed);
        ready.store(false, std::memory_order_relaxed);
        u32 more = 1;
        while (!WorthLearning(recorded + more, 0)) {
            ++more;
        }
        missing.store(more, std::memory_order_release);
    }
    /// This title has a list, or gets none.
    void Cancel() noexcept {
        missing.store(0, std::memory_order_relaxed);
        ready.store(false, std::memory_order_relaxed);
    }
    /// The game recorded one more graphics pipeline.
    void Recorded() noexcept {
        u32 left = missing.load(std::memory_order_acquire);
        while (left != 0 &&
               !missing.compare_exchange_weak(left, left - 1, std::memory_order_acq_rel)) {
        }
        if (left == 1) {
            ready.store(true, std::memory_order_release);
        }
    }
    /// The title whose next start makes its first list; said once, 0 when there is none.
    [[nodiscard]] u64 TakeReady() noexcept {
        return ready.exchange(false, std::memory_order_acq_rel)
                   ? title.load(std::memory_order_relaxed)
                   : 0;
    }

private:
    std::atomic<u64> title{};
    std::atomic<u32> missing{};
    std::atomic<bool> ready{};
};
[[nodiscard]] FirstList& GetFirstList();

} // namespace VideoCommon::Nx2Predict
