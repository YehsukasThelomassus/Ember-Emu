// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <vector>

#include "common/common_types.h"
#include "common/stutter_cause.h"

// Every present's real gap, handed from the present thread to the frontend (Ember Adaptive
// Tuning and performance report, yuzu/fritchii/ember_tuning.h). One writer, one reader, no locks.
// Off (the default): one relaxed load a frame. On: two plain stores more. A slow frame brings its
// likely cause along (stutter_cause.h).
namespace Common::FrameSamples {

/// 17 s at 240 fps; the reader empties it twice a second.
inline constexpr size_t Capacity = 4096;

/// A slow frame among the gaps of one Drain.
struct Slow {
    size_t index{}; ///< in the gaps
    StutterCause cause{};
    bool operator==(const Slow&) const = default;
};

class Ring {
public:
    void SetWanted(bool on) {
        wanted.store(on, std::memory_order_relaxed);
    }
    [[nodiscard]] bool Wanted() const {
        return wanted.load(std::memory_order_relaxed);
    }

    /// Present thread: the time since the previous present, in microseconds.
    void Note(long long gap_us, StutterCause cause = StutterCause::Unknown) {
        if (!Wanted()) {
            return;
        }
        const u64 at = head.load(std::memory_order_relaxed);
        const long long most = 0xffffffffLL;
        ring[at % Capacity].store(
            static_cast<u64>(gap_us < 0 ? 0 : gap_us > most ? most : gap_us) |
                static_cast<u64>(cause) << 32,
            std::memory_order_relaxed);
        head.store(at + 1, std::memory_order_release);
    }

    /// Reader: moves the gaps noted since the last call into `out` (cleared first). False when
    /// the reader fell a whole ring behind: those gaps are lost and `out` stays empty. `slow`: the
    /// gaps of StutterUs or more among them, with their causes.
    bool Drain(std::vector<u32>& out, std::vector<Slow>* slow = nullptr) {
        out.clear();
        if (slow != nullptr) {
            slow->clear();
        }
        const u64 end = head.load(std::memory_order_acquire);
        const u64 begin = tail;
        tail = end;
        if (end - begin > Capacity / 2) {
            return false; // the writer may be overwriting the oldest ones right now
        }
        for (u64 at = begin; at != end; ++at) {
            const u64 entry = ring[at % Capacity].load(std::memory_order_relaxed);
            const u32 gap = static_cast<u32>(entry);
            if (slow != nullptr && gap >= StutterUs) {
                slow->push_back({out.size(), static_cast<StutterCause>(entry >> 32)});
            }
            out.push_back(gap);
        }
        return true;
    }

private:
    std::array<std::atomic<u64>, Capacity> ring{}; ///< the gap, above it the cause
    std::atomic<u64> head{};
    std::atomic<bool> wanted{};
    u64 tail{}; ///< the reader's
};

inline Ring g_presents;

} // namespace Common::FrameSamples
