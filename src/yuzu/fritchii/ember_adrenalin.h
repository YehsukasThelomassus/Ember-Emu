// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"
#include "yuzu/fritchii/ember_plan.h"

// AMD Software (Adrenalin) and Ember: what its graphics settings mean for a plan, free of Qt and of
// the driver (tests/yuzu/ember_adrenalin.cpp). ember_adrenalin_read.cpp reads them. Ember only reads:
// it never changes a setting of the driver, it says which one, where, and why.
//
// AMD Software has one set of settings for all programs and one for each program in its game list.
// A game's own value wins.
//
// Evidence: AMD's ADLX headers (externals/adlx) for what each setting does and which exclude each
// other; anti-aliasing, anisotropic filtering and tessellation there are for DirectX and OpenGL and
// do nothing to Ember, so they are not looked at. Radeon Boost works in games AMD supports only.
namespace Ember::Adrenalin {

/// One setting: for all programs, and for this one where the game list has it.
struct Value {
    std::optional<s32> everywhere;
    std::optional<s32> own;

    [[nodiscard]] s32 Now(s32 unknown = 0) const {
        return own ? *own : everywhere.value_or(unknown);
    }
    bool operator==(const Value&) const = default;
};

struct State {
    bool read{};      ///< the driver answered
    bool own_entry{}; ///< AMD Software's game list has this program
    Value anti_lag;
    Value chill;
    Value chill_low;          ///< FPS
    Value chill_high;         ///< FPS
    Value enhanced_sync;
    Value vertical_refresh;   ///< ADLX_WAIT_FOR_VERTICAL_REFRESH_MODE: 0 always off ... 3 always on
    Value frame_limit;        ///< FPS, 0 for none
    Value sharpening;
    Value sharpening_percent;
    Value super_resolution;
    Value fluid_motion;
    Value shader_cache;       ///< 0 off, 1 AMD optimized, 2 on; only where it says 0 it matters

    bool operator==(const State&) const = default;
};

/// A value of a game's own entry as the driver stores it, "0x2f00::75;;": the card, then the value.
/// A fraction up to 1 counts as a share of 100 when `percent` is set.
[[nodiscard]] std::optional<s32> OwnValue(std::u16string_view text, bool percent = false);

enum class Weight : u8 {
    Change, ///< holds Ember back or makes it stutter: worth stopping for
    Better, ///< works, but another value suits Ember better
    Fine,   ///< good to know, nothing to do
};

struct Advice {
    Weight weight{};
    const char* setting{}; ///< its name in AMD Software
    const char* want{};    ///< what to choose there; empty for Fine
    const char* why{};     ///< may hold %1, which is `number`
    u32 number{};
};

/// The frame rate a plan aims at, for a screen of this speed.
[[nodiscard]] u32 TargetFps(const Plan& plan, u32 refresh_hz);

/// What to change in AMD Software for this plan, the weightiest first.
[[nodiscard]] std::vector<Advice> Check(const State& state, const Plan& plan, const Facts& facts);

/// Fits the plan to settings that stay as they are: no frames beyond a limit, and only as many as
/// Fluid Motion Frames leaves room for on this screen.
void Fit(Plan& plan, const State& state, const Facts& facts);

/// Names what must change, for "already told": empty when nothing must.
[[nodiscard]] std::string Signature(const std::vector<Advice>& advice);

} // namespace Ember::Adrenalin
