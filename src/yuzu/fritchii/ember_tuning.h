// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"
#include "common/settings_enums.h"
#include "yuzu/fritchii/ember_play.h"

// Ember Adaptive Tuning's decisions, free of Qt and of the system (tests/yuzu/ember_tuning.cpp).
// After the game the Collector (ember_play.h) sums up the clean play in one Session, and Decide
// says whether the last sessions call for one step of the render height. Nothing changes in play.
//
// The thresholds below are choices, not measurements.
namespace Ember {

// ---- The ladder -----------------------------------------------------------------------------

[[nodiscard]] const char* RungName(Rung rung);
[[nodiscard]] Rung RungFromName(std::string_view name);

/// The settings a step changes.
struct Picture {
    bool max_resolution{};
    Settings::OotAntiAliasing anti_aliasing{Settings::OotAntiAliasing::Game};
    u32 render_height{}; ///< oot_render_height, 0 = the game's 1440p
    u32 output_height{}; ///< oot_upscale_output, 0 = Auto
    bool fps30{};

    bool operator==(const Picture&) const = default;
};

/// `dlss`: NVIDIA DLSS is on and runs here (an upscaler too).
[[nodiscard]] Rung RungOf(const Picture& picture, bool dlss, bool docked);
/// `from` moved to a rung: only what the step needs changes.
[[nodiscard]] Picture MoveTo(const Picture& from, Rung to, bool dlss, u32 display_height);
/// Pixels of `to` over those of `from`. Dynamic counts as 720p: its real size is unknown.
[[nodiscard]] double PixelRatio(Rung from, Rung to);

// ---- Deciding -------------------------------------------------------------------------------

enum class Verdict : u8 {
    TooShort,   ///< not enough clean play
    Shaders,    ///< too much of the play built shaders
    Smooth,     ///< on target, no clear headroom
    Headroom,   ///< on target; the next step up fits by its pixel count
    SlowGpu,
    SlowMemory, ///< video memory ran out
    SlowCpu,
    SlowUnclear,
};
[[nodiscard]] const char* VerdictName(Verdict verdict);
[[nodiscard]] Verdict Judge(const Session& session);

enum class Step : u8 { None, Down, Up, Thirty };

struct Decision {
    Step step{Step::None};
    Rung from{Rung::None};
    Rung to{Rung::None};
    Verdict why{Verdict::TooShort};
    bool operator==(const Decision&) const = default;
};

/// What a step up may use, beyond the measurements.
struct Limits {
    u32 display_height{}; ///< 0 = unknown
    u64 vram_bytes{};     ///< 0 = unknown
};

struct Change {
    s64 when{};       ///< seconds since 1970
    Decision decision;
    Picture before;
    Picture after;
    bool automatic{};
    bool shown{};     ///< the player saw it
    bool undone{};
};

/// config/ember-tuning.ini: stays on this PC.
struct History {
    std::string machine;                ///< the card and the screen; another one starts over
    std::vector<Session> sessions;      ///< newest last
    std::vector<Change> changes;        ///< newest last
    std::vector<std::string> blocked;   ///< steps not suggested again, "1440p>1080p"
    std::optional<Decision> waiting;    ///< a suggestion the player has not seen yet

    static constexpr size_t MostSessions = 12;
    static constexpr size_t MostChanges = 20;

    /// Another card or screen: sessions, blocked steps and a waiting suggestion no longer count.
    void SetMachine(std::string_view name);
    /// False when the session says nothing about its settings (TooShort, Shaders, Rung::None).
    bool Add(Session session);
    void Block(Rung from, Rung to);
    void Block(const Decision& decision);
    [[nodiscard]] bool Blocked(const Decision& decision) const;
    /// Records a step that was taken. A step down that undoes an earlier step up blocks that step
    /// up, so the picture can't go back and forth.
    void Took(const Change& change);
    /// The last change, if it can still be taken back: not undone and the settings are still what
    /// it left. Null otherwise.
    [[nodiscard]] const Change* Undoable(const Picture& now) const;
    /// Marks that change undone and blocks its step.
    void Undone();
    /// Auto Setup ran: measure anew and allow every step again. The changes stay listed.
    void StartOver();
};

inline constexpr size_t SessionsForDown = 2;
inline constexpr size_t SessionsForUp = 3;

/// The step the newest sessions with the newest one's key call for. SessionsForDown (or
/// SessionsForUp) of them in a row must agree.
[[nodiscard]] Decision Decide(const History& history, const Limits& limits);

[[nodiscard]] std::string Serialize(const History& history);
/// Lines it can't read are left out.
[[nodiscard]] History Parse(std::string_view text);

} // namespace Ember
