// SPDX-FileCopyrightText: Copyright 2027 Ember Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>

#include "common/common_types.h"

namespace VideoCommon {

/// What a guest clear writes, from its clear_surface register.
struct ClearTargets {
    bool color{};   ///< any colour channel
    bool depth{};   ///< depth or stencil
    u32 color_rt{}; ///< the colour target its colour channels go to
};

/// Whether the clear writes the bound target `index` (`depth_index`: the depth target). A clear
/// writes one colour target and the depth target at most; the others are only bound.
///
/// A bound target the clear does not write, and that was made for this clear, is not uploaded
/// from guest memory yet (ImageBase::target_pending): games clear their targets one after the
/// other, so the next clear nearly always overwrites it whole. Ocarina of Time lost 1.3 to 6 ms on
/// the GPU thread each time it made a set of targets, uploading the second and third one's old
/// memory right before clearing them. Its first use that is not such a clear uploads it as before.
[[nodiscard]] constexpr bool ClearWritesTarget(const ClearTargets& clear, size_t index,
                                               size_t depth_index) noexcept {
    return index == depth_index ? clear.depth : clear.color && clear.color_rt == index;
}

} // namespace VideoCommon
