// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_adrenalin.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace Ember::Adrenalin {
namespace {

using Cap = Settings::OotRefreshCap;

constexpr s32 AlwaysOff = 0;
constexpr s32 AlwaysOn = 3;

u32 CapHz(Cap cap, u32 refresh_hz) {
    switch (cap) {
    case Cap::Hz90:
        return 90;
    case Cap::Hz120:
        return 120;
    case Cap::Hz144:
        return 144;
    case Cap::Hz165:
        return 165;
    default:
        return refresh_hz != 0 ? refresh_hz : 60;
    }
}

/// The lowest limit in force, 0 for none.
u32 Limit(const State& state) {
    u32 limit = static_cast<u32>(std::max(0, state.frame_limit.Now()));
    if (state.chill.Now() != 0) {
        if (const s32 high = state.chill_high.Now(); high > 0) {
            limit = limit == 0 ? static_cast<u32>(high)
                               : std::min(limit, static_cast<u32>(high));
        }
    }
    return limit;
}

/// The fastest high refresh setting at or below `fps`; 60 FPS below 90.
void CapTo(Plan& plan, u32 fps) {
    if (fps < 90) {
        plan.high_refresh = false;
        plan.refresh_cap = Cap::Display;
        return;
    }
    plan.refresh_cap = fps >= 165   ? Cap::Hz165
                       : fps >= 144 ? Cap::Hz144
                       : fps >= 120 ? Cap::Hz120
                                    : Cap::Hz90;
}

bool OwnSharpening(const Plan& plan) {
    return plan.anti_aliasing == Settings::OotAntiAliasing::Fsr3 ||
           plan.anti_aliasing == Settings::OotAntiAliasing::Fsr4;
}

} // Anonymous namespace

std::optional<s32> OwnValue(std::u16string_view text, bool percent) {
    std::string plain;
    for (const char16_t c : text) {
        if (c == 0) {
            break;
        }
        plain += c < 128 ? static_cast<char>(c) : '?';
    }
    if (const auto at = plain.find("::"); at != std::string::npos) {
        plain.erase(0, at + 2);
    }
    if (const auto end = plain.find_first_of(";,"); end != std::string::npos) {
        plain.erase(end);
    }
    double number = 0;
    const auto [rest, error] = std::from_chars(plain.data(), plain.data() + plain.size(), number);
    if (error != std::errc{} || rest != plain.data() + plain.size() || !std::isfinite(number) ||
        std::abs(number) > 1'000'000) {
        return std::nullopt;
    }
    if (percent && number <= 1.0) {
        number *= 100;
    }
    return static_cast<s32>(std::lround(number));
}

u32 TargetFps(const Plan& plan, u32 refresh_hz) {
    return plan.fps30 ? 30 : plan.high_refresh ? CapHz(plan.refresh_cap, refresh_hz) : 60;
}

std::vector<Advice> Check(const State& state, const Plan& plan, const Facts& facts) {
    std::vector<Advice> list;
    if (!state.read) {
        return list;
    }
    const auto add = [&list](Weight weight, const char* setting, const char* want, const char* why,
                             u32 number = 0) { list.push_back({weight, setting, want, why, number}); };
    const u32 target = TargetFps(plan, facts.refresh_hz);
    const bool fluid = state.fluid_motion.Now() != 0;

    if (state.shader_cache.Now(1) == 0) {
        add(Weight::Change, "Shader Cache", "AMD Optimized",
            "While it is off, the driver builds shaders again that it had already built, and the "
            "game stutters each time.");
    }
    if (const u32 limit = static_cast<u32>(std::max(0, state.frame_limit.Now())); limit != 0) {
        if (limit < target) {
            add(Weight::Change, "Frame Rate Target Control", "Disabled",
                "It holds the game at %1 FPS, less than this setup aims for.", limit);
        } else if (fluid) {
            add(Weight::Better, "Frame Rate Target Control", "Disabled",
                "AMD says Fluid Motion Frames may not start while it is on.");
        }
    }
    if (state.chill.Now() != 0) {
        const u32 high = static_cast<u32>(std::max(0, state.chill_high.Now()));
        if (high != 0 && high < target) {
            add(Weight::Change, "Radeon Chill", "Disabled",
                "It holds the game at %1 FPS, less than this setup aims for.", high);
        } else {
            add(Weight::Better, "Radeon Chill", "Disabled",
                "It changes the frame rate with how much you move, so the game feels uneven.");
        }
    }
    if (fluid) {
        const bool room = facts.refresh_hz == 0 || target * 2 <= facts.refresh_hz + 5;
        if (plan.fps30) {
            add(Weight::Change, "AMD Fluid Motion Frames", "Disabled",
                "At 30 FPS it has too few real frames to guess from: moving things smear, and "
                "buttons answer later.");
        } else if (!room) {
            add(Weight::Better, "AMD Fluid Motion Frames", "Disabled",
                "Your screen shows %1 pictures a second, and this setup draws enough real ones.",
                facts.refresh_hz);
        } else {
            add(Weight::Fine, "AMD Fluid Motion Frames", "",
                "On: it shows a guessed picture between two real ones. Buttons answer a little "
                "later. Ember's own numbers count real frames only.");
        }
    }
    if (state.vertical_refresh.Now(1) == AlwaysOn) {
        add(Weight::Better, "Wait for Vertical Refresh", "Off, unless application specifies",
            "Ember times its frames to your screen itself. A second wait makes buttons answer "
            "later and turns one late frame into two.");
    } else if (state.vertical_refresh.Now(1) == AlwaysOff) {
        add(Weight::Better, "Wait for Vertical Refresh", "Off, unless application specifies",
            "Always off can tear the picture, also where Ember asks for a whole one.");
    }
    if (state.enhanced_sync.Now() != 0) {
        add(Weight::Better, "Radeon Enhanced Sync", "Disabled",
            "Ember times its frames to your screen itself; a second timing on top makes them "
            "uneven.");
    }
    if (state.super_resolution.Now() != 0) {
        add(Weight::Better, "Radeon Super Resolution", "Disabled",
            "Ember fits the picture to your screen itself. Enlarging it a second time blurs the "
            "text.");
    }
    if (state.sharpening.Now() != 0) {
        const u32 percent = static_cast<u32>(std::max(0, state.sharpening_percent.Now()));
        if (OwnSharpening(plan)) {
            add(Weight::Better, "Radeon Image Sharpening", "Disabled",
                "This setup sharpens the picture with FSR already; twice gives edges a halo.");
        } else if (percent != 0) {
            add(Weight::Fine, "Radeon Image Sharpening", "",
                "On at %1%: a matter of taste, and it costs little.", percent);
        } else {
            add(Weight::Fine, "Radeon Image Sharpening", "",
                "On: a matter of taste, and it costs little.");
        }
    }
    if (state.anti_lag.Now() != 0) {
        add(Weight::Fine, "Radeon Anti-Lag", "",
            plan.high_refresh
                ? "On: it helps when the graphics card is the slower part. High frame rates here "
                  "are mostly limited by the processor; try the game without it too."
                : "On: buttons answer sooner when the graphics card is the slower part.");
    }
    std::ranges::stable_sort(list, {}, &Advice::weight);
    return list;
}

void Fit(Plan& plan, const State& state, const Facts& facts) {
    if (!state.read || !plan.high_refresh) {
        return;
    }
    const u32 target = TargetFps(plan, facts.refresh_hz);
    if (const u32 limit = Limit(state); limit != 0 && limit < target) {
        CapTo(plan, limit);
        plan.reasons.push_back(
            {"AMD Software holds the game at %1 FPS, so Ember aims no higher until you change that.",
             limit});
    }
    if (state.fluid_motion.Now() != 0 && plan.high_refresh && facts.refresh_hz != 0) {
        const u32 room = (facts.refresh_hz + 5) / 2;
        if (TargetFps(plan, facts.refresh_hz) > room) {
            CapTo(plan, room);
            plan.reasons.push_back({"AMD Fluid Motion Frames is on and doubles the pictures, so Ember "
                                    "draws %1 real frames a second for it.",
                                    TargetFps(plan, facts.refresh_hz)});
        }
    }
}

std::string Signature(const std::vector<Advice>& advice) {
    std::string text;
    for (const Advice& one : advice) {
        if (one.weight == Weight::Change) {
            text += (text.empty() ? "" : ", ") + std::string{one.setting};
        }
    }
    return text;
}

} // namespace Ember::Adrenalin
