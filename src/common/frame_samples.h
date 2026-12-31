// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <vector>

#include "common/common_types.h"

// Every present's real gap, handed from the present thread to the frontend (Ember Adaptive
// Tuning, yuzu/fritchii/ember_tuning.h). One writer, one reader, no locks. Off (the default): one
// relaxed load a frame. On: two relaxed stores more.
namespace Common::FrameSamples {

/// 17 s at 240 fps; the reader empties it twice a second.
inline constexpr size_t Capacity = 4096;

class Ring {
public:
    void SetWanted(bool on) {
        wanted.store(on, std::memory_order_relaxed);
    }
    [[nodiscard]] bool Wanted() const {
        return wanted.load(std::memory_order_relaxed);
    }

    /// Present thread: the time since the previous present, in microseconds.
    void Note(long long gap_us) {
        if (!Wanted()) {
            return;
        }
        const u64 at = head.load(std::memory_order_relaxed);
        const long long most = 0xffffffffLL;
        ring[at % Capacity].store(
            static_cast<u32>(gap_us < 0 ? 0 : gap_us > most ? most : gap_us),
            std::memory_order_relaxed);
        head.store(at + 1, std::memory_order_release);
    }

    /// Reader: moves the gaps noted since the last call into `out` (cleared first). False when
    /// the reader fell a whole ring behind: those gaps are lost and `out` stays empty.
    bool Drain(std::vector<u32>& out) {
        out.clear();
        const u64 end = head.load(std::memory_order_acquire);
        const u64 begin = tail;
        tail = end;
        if (end - begin > Capacity / 2) {
            return false; // the writer may be overwriting the oldest ones right now
        }
        for (u64 at = begin; at != end; ++at) {
            out.push_back(ring[at % Capacity].load(std::memory_order_relaxed));
        }
        return true;
    }

private:
    std::array<std::atomic<u32>, Capacity> ring{};
    std::atomic<u64> head{};
    std::atomic<bool> wanted{};
    u64 tail{}; ///< the reader's
};

inline Ring g_presents;

} // namespace Common::FrameSamples
