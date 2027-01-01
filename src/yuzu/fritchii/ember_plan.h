// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"
#include "common/settings_enums.h"

// Ember Auto Setup's decisions, free of Qt and of the system (tests/yuzu/ember_plan.cpp): what is
// known about this PC in, Ocarina of Time's settings with a plain reason for each out.
// yuzu/fritchii/ember_setup.cpp collects the facts, asks, and saves.
//
// Order of priorities: the slowest frames first, then the picture. A setting moves away from its
// default only where the tree has evidence for it (named beside each rule in ember_plan.cpp).
// Left at their defaults in every plan, because nothing measured speaks for another value:
//  - use_vsync (Mailbox: the host pacer times presents to the display itself) and
//    async_presentation; both are in the tuned set anyway, as is the memory layout (8 GB, the
//    game's own size).
//  - astc_recompression (BC3; uncompressed takes four times the memory of those textures).
//  - Variable refresh is neither detected nor used: Windows has no dependable query for it, and
//    no rule here would change with it. The L3 size is shown but decides nothing (unmeasured).
namespace Ember {

enum class Vendor : u8 { Unknown, Amd, Nvidia, Intel, Other };

/// What is known about the PC. Zero, empty and Unknown mean "not known".
struct Facts {
    Vendor vendor{Vendor::Unknown};
    std::string gpu_name;       ///< the device's own name, e.g. "AMD Radeon RX 6800"
    bool discrete{};
    bool integrated{};
    bool amd_proprietary{};     ///< AMD's own Windows driver
    bool fsr4_capable{};
    u64 vram_bytes{};           ///< the largest device-local heap
    u32 cores{};                ///< physical processor cores
    u64 l3_bytes{};             ///< the largest L3 cache
    u64 ram_bytes{};
    u32 display_height{};       ///< pixels, not scaled
    u32 refresh_hz{};
};

/// 1 to 4 for a Radeon whose name says so, else 0.
[[nodiscard]] u32 RdnaGeneration(std::string_view gpu_name);

/// Cards slower than the Max Resolution prompt's bar (about an RTX 3070 / RX 6800) that may still
/// have 8 GB. max_resolution.cpp asks here too.
[[nodiscard]] bool BelowMaxResolutionBar(std::string_view gpu_name);

enum class CardClass : u8 {
    Unknown,    ///< no card found, or one whose memory is unknown
    Integrated, ///< graphics in the processor, but for the biggest (Ryzen AI Max)
    Small,      ///< under 6 GB
    Light,      ///< under 8 GB, or below the Max Resolution bar
    Capable,
};
[[nodiscard]] CardClass ClassOf(const Facts& facts);

enum class Profile : u8 { Recommended, BestPicture, HighestFrameRate };

/// One line for the player; `text` may hold %1, which is `number`.
struct Reason {
    const char* text{};
    u32 number{};
};
[[nodiscard]] std::string ReasonText(const Reason& reason);

struct Plan {
    Profile profile{};
    bool max_resolution{};                                             ///< the built-in add-on
    Settings::OotAntiAliasing anti_aliasing{Settings::OotAntiAliasing::Game};
    u32 render_height{};                                               ///< oot_render_height
    u32 output_height{};                                               ///< oot_upscale_output
    bool fps30{};                                                      ///< oot_30fps
    bool high_refresh{};                                               ///< oot_high_refresh
    Settings::OotRefreshCap refresh_cap{Settings::OotRefreshCap::Display};
    Settings::OcclusionSpeedup occlusion{Settings::OcclusionSpeedup::Standard};
    Settings::AnisotropyMode anisotropy{Settings::AnisotropyMode::Automatic};
    std::vector<Reason> reasons;

    [[nodiscard]] bool SameSettings(const Plan& other) const;
};

[[nodiscard]] Plan MakePlan(const Facts& facts, Profile profile);

} // namespace Ember
