// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_plan.h"

#include <regex>

namespace Ember {
namespace {

constexpr u64 MiB = 1ULL << 20;
// A little under the round sizes: cards report slightly less than what is printed on the box.
constexpr u64 Vram8 = 7680 * MiB; // max_resolution.cpp's EnoughVram
constexpr u64 Vram6 = 5632 * MiB;
constexpr u64 Ram16 = 17ULL * 1024 * MiB;
/// "60 FPS needs a fast, recent CPU" (the old frame rate question). Fewer real cores than this
/// is taken as "not one": a judgement, not a measurement.
constexpr u32 CoresFor60 = 6;

bool Matches(std::string_view text, const char* pattern) {
    const std::regex regex(pattern, std::regex::ECMAScript | std::regex::icase);
    return std::regex_search(text.begin(), text.end(), regex);
}

Settings::OotRefreshCap CapFor(u32 refresh_hz) {
    // A fixed cap where one fits: with Windows' dynamic refresh rate, "Display" can read 60 on a
    // faster screen.
    using Cap = Settings::OotRefreshCap;
    return refresh_hz >= 164   ? Cap::Hz165
           : refresh_hz >= 143 ? Cap::Hz144
           : refresh_hz >= 119 ? Cap::Hz120
           : refresh_hz >= 89  ? Cap::Hz90
                               : Cap::Display;
}

} // Anonymous namespace

u32 RdnaGeneration(std::string_view name) {
    if (!Matches(name, R"(\bRadeon\b|\bRX\s*\d)")) {
        return 0;
    }
    if (Matches(name, R"(\bRX\s*90[0-9]0M?\b|\bR9[0-9]00\b)")) {
        return 4;
    }
    if (Matches(name, R"(\bRX\s*7[0-9]{3}[MS]?\b|\bW7[0-9]00\b|)"
                      R"(\b(740|760|780|840|860|880|890)M\b|\b80[4-6]0S\b)")) {
        return 3;
    }
    if (Matches(name, R"(\bRX\s*6[0-9]{3}[MS]?\b|\bW6[0-9]00M?\b|\b(610|660|680)M\b)")) {
        return 2;
    }
    if (Matches(name, R"(\bRX\s*5[3-7]00M?\b|\bW5[57]00M?\b)")) {
        return 1;
    }
    return 0;
}

bool BelowMaxResolutionBar(std::string_view name) {
    return Matches(name,
                   R"(\b(GTX|MX)\s*\d|\bRTX\s*([2-5]050|2060|3060)\b|)"
                   R"(\bRTX\s*20[78]0\b(?!\s*Ti)|\bRTX\s*4060\b(?!\s*Ti)|\bRX\s*[45]\d\dX?\b|)"
                   // Radeon RX 5000 to 9000: the M and S ones are for laptops, where a number means a
                   // smaller chip than on the desktop (6800M: the 6700 XT's).
                   R"(\bRX\s*(5[3-7]00M?|6[3-7]\d\d[MS]?|6800[MS]|6850M|7[3-6]\d\d[MS]?|7700S|90[3-5]0M?)\b|)"
                   R"(\bRX\s*9060M?\b(?!\s*XT)|)"
                   // Radeon Pro, and the last cards before RX 5000.
                   R"(\bWX\s*\d|\bW(5[57]00|6[3-6]00|7[56]00)M?\b|\bRadeon VII\b|)"
                   R"(\bVega\b|\bR[579]\s|\bArc\s*(A[357]\d\d|B5\d\d))");
}

CardClass ClassOf(const Facts& facts) {
    if (facts.integrated) {
        // Ryzen AI Max: as many units as a graphics card of this class, and memory to match.
        return Matches(facts.gpu_name, R"(\b80[56]0S\b)") ? CardClass::Light : CardClass::Integrated;
    }
    if (!facts.discrete || facts.vram_bytes == 0) {
        return CardClass::Unknown;
    }
    if (facts.vram_bytes < Vram6) {
        return CardClass::Small;
    }
    if (facts.vram_bytes < Vram8 || BelowMaxResolutionBar(facts.gpu_name)) {
        return CardClass::Light;
    }
    return CardClass::Capable;
}

std::string ReasonText(const Reason& reason) {
    std::string text{reason.text};
    if (const auto at = text.find("%1"); at != std::string::npos) {
        text.replace(at, 2, std::to_string(reason.number));
    }
    return text;
}

bool Plan::SameSettings(const Plan& other) const {
    return max_resolution == other.max_resolution && anti_aliasing == other.anti_aliasing &&
           render_height == other.render_height && output_height == other.output_height &&
           fps30 == other.fps30 && high_refresh == other.high_refresh &&
           refresh_cap == other.refresh_cap && occlusion == other.occlusion &&
           anisotropy == other.anisotropy;
}

Plan MakePlan(const Facts& facts, Profile profile) {
    using AA = Settings::OotAntiAliasing;
    const CardClass card = ClassOf(facts);
    const bool tall_screen = facts.display_height > 1080;
    const bool big_screen = facts.display_height > 1440;
    Plan plan;
    plan.profile = profile;
    const auto because = [&plan](const char* text, u32 number = 0) {
        plan.reasons.push_back({text, number});
    };

    // The picture. Evidence: Max Resolution (a fixed 1440p picture) wants about an RTX 3070 / RX
    // 6800 with 8 GB (max_resolution.h). A lower render height acts only with Max Resolution and
    // an upscaler, and then lowers every pass; with the upscaler off part of the drawing stays at
    // full size (known_issues.cpp). FSR 3.1 needs no download and runs on every card. An output
    // taller than the screen is scaled back down, so it follows the screen (ocarina_upscale.h).
    switch (profile) {
    case Profile::Recommended:
        if (card == CardClass::Capable && (tall_screen || facts.display_height == 0)) {
            plan.max_resolution = true;
            because("Sharper picture: your graphics card can draw the game at 1440p.");
        } else if (card == CardClass::Capable) {
            because("Your screen shows %1 lines, so the game draws no more than it needs.",
                    facts.display_height);
        } else if (card == CardClass::Unknown) {
            because("Your graphics card could not be identified, so the safe picture settings "
                    "stay.");
        } else {
            because("The game adjusts its own sharpness, which suits your graphics best.");
        }
        if (card == CardClass::Capable) {
            // "Safe to set at 16x on most GPUs" (the setting's own help).
            plan.anisotropy = Settings::AnisotropyMode::X16;
            because("Ground and walls stay sharp into the distance.");
        }
        break;
    case Profile::BestPicture:
        if (card == CardClass::Capable) {
            plan.max_resolution = true;
            // FSR 4 is meant for RX 9000 cards; on RX 7000 it costs several ms a frame
            // (ocarina_upscale.h). Without AMD's runtime the game falls back to FSR 3.1.
            const bool fsr4 = facts.fsr4_capable && RdnaGeneration(facts.gpu_name) == 4;
            plan.anti_aliasing = fsr4 ? AA::Fsr4 : AA::Fsr3;
            plan.render_height = 1440;
            plan.output_height = big_screen ? 2160 : 1440;
            because(big_screen ? "The sharpest picture: drawn at 1440p and refined to 4K."
                               : "The sharpest picture: drawn at 1440p with smoother edges.");
        } else if (card == CardClass::Light && tall_screen) {
            plan.max_resolution = true;
            plan.anti_aliasing = AA::Fsr3;
            plan.render_height = 1080;
            plan.output_height = 1440;
            because("Drawn at 1080p and refined to 1440p, which your graphics card handles "
                    "better than a full 1440p.");
        } else {
            because("The game adjusts its own sharpness: more would not run well on this PC.");
        }
        if (card == CardClass::Capable || card == CardClass::Light) {
            plan.anisotropy = Settings::AnisotropyMode::X16;
            because("Ground and walls stay sharp into the distance.");
        }
        break;
    case Profile::HighestFrameRate:
        if (card == CardClass::Unknown) {
            because("Your graphics card could not be identified, so the safe picture settings "
                    "stay.");
            break;
        }
        plan.max_resolution = true;
        plan.anti_aliasing = AA::Fsr3;
        plan.render_height = card == CardClass::Capable ? 1080 : 720;
        plan.output_height =
            tall_screen && card != CardClass::Integrated && card != CardClass::Small ? 1440 : 1080;
        because("Less work for the graphics card: drawn at %1p, then refined.",
                plan.render_height);
        break;
    }

    // The frame rate. 60 is the default; 30 "is for lower-end PCs" (the old question).
    const bool few_cores = facts.cores != 0 && facts.cores < CoresFor60;
    if (profile == Profile::HighestFrameRate) {
        // High refresh is experimental and mostly limited by the processor, so only the profile
        // that is about frame rate turns it on, and says so.
        if (facts.refresh_hz >= 70 && !few_cores && card != CardClass::Integrated) {
            plan.high_refresh = true;
            plan.refresh_cap = CapFor(facts.refresh_hz);
            because("Above 60 FPS for your %1 Hz screen. This is experimental: some scenes may "
                    "behave oddly. Ctrl+U turns it off while you play.",
                    facts.refresh_hz);
        } else {
            because("60 FPS.");
        }
    } else if (card == CardClass::Integrated || few_cores) {
        plan.fps30 = true;
        because("A steady 30 FPS: 60 needs a faster PC. The button at the bottom of the window "
                "switches any time.");
    } else {
        because("60 FPS.");
    }

    // Full skips more GPU checks. Measured on AMD's Windows driver with a discrete card only
    // (MainWindow::ApplyHardwareDefaults), where it is already the recommended default.
    if (facts.vendor == Vendor::Amd && facts.amd_proprietary && facts.discrete) {
        plan.occlusion = Settings::OcclusionSpeedup::Full;
        because("The faster mode for AMD graphics cards is on.");
    }

    // Known issue: when memory runs out, the game freezes for seconds.
    if (facts.ram_bytes != 0 && facts.ram_bytes < Ram16) {
        because("With %1 GB of memory, close your browser and other programs while you play.",
                static_cast<u32>((facts.ram_bytes + 1024 * MiB - 1) / (1024 * MiB)));
    }
    return plan;
}

} // namespace Ember
