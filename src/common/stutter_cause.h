// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "common/common_types.h"

// Why a frame was slow, from the times nx2_hitch.h counts anyway (Ember's performance report).
namespace Common {

/// A gap this long between two presents is a stutter; the Hitch line's default threshold.
inline constexpr long long StutterUs = 50'000;

enum class StutterCause : u8 {
    Unknown,
    ShaderBuild, ///< a draw waited for its pipeline
    Loading,     ///< the game read its files
    SaveData,
    NewCode,     ///< the processor emulation compiled game code
    Textures,    ///< images made on the graphics card
    Memory,      ///< guest memory mapped, unmapped or protected
    ReadBack,    ///< the game read what the graphics card wrote
    GpuWait,     ///< everything queued had to finish first
    OtherPrograms, ///< the processor was full, and not only with the game
    Count,
};

/// Nanoseconds spent inside one gap. They can overlap: a wait for the card holds the shader
/// build the card's queue waits for.
struct StutterTimes {
    u64 gap{};
    u64 shader_build{};
    u64 loading{};
    u64 save_data{};
    u64 new_code{}; ///< summed over the game's three processor cores
    u64 textures{};
    u64 memory{};
    u64 read_back{};
    u64 gpu_wait{};
    u64 others{};   ///< processor time of other programs, summed over all processors
    u64 idle{};     ///< processor time nobody used
    u64 capacity{}; ///< the gap times the number of processors, 0 where nothing was measured
};

/// The likely cause: one that fills at least half of the gap, else Unknown. Causes come before
/// the waits they lead to, so a wait is named only when nothing behind it was counted.
[[nodiscard]] constexpr StutterCause LikelyCause(const StutterTimes& times) {
    const auto fills = [&times](u64 ns) { return ns != 0 && ns >= times.gap / 2; };
    if (fills(times.shader_build)) {
        return StutterCause::ShaderBuild;
    }
    if (fills(times.loading)) {
        return StutterCause::Loading;
    }
    if (fills(times.save_data)) {
        return StutterCause::SaveData;
    }
    // A third of the sum: at least one of the three cores was busy that long.
    if (fills(times.new_code / 3)) {
        return StutterCause::NewCode;
    }
    if (fills(times.textures)) {
        return StutterCause::Textures;
    }
    if (fills(times.memory)) {
        return StutterCause::Memory;
    }
    // Full means hardly a processor was free, and a quarter of them worked for somebody else. The
    // system counts in steps of 16 ms, so neither share is exact.
    if (times.capacity != 0 && times.idle <= times.capacity / 8 &&
        times.others >= times.capacity / 4) {
        return StutterCause::OtherPrograms;
    }
    if (fills(times.read_back)) {
        return StutterCause::ReadBack;
    }
    if (fills(times.gpu_wait)) {
        return StutterCause::GpuWait;
    }
    return StutterCause::Unknown;
}

} // namespace Common
