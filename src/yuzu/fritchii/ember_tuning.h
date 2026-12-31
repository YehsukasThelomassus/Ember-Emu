// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"
#include "common/settings_enums.h"

// Ember Adaptive Tuning's decisions, free of Qt and of the system (tests/yuzu/ember_tuning.cpp).
// The frontend feeds the Collector twice a second with every present's real gap and what went on
// meanwhile. After the game the Collector sums up the clean play in one Session, and Decide says
// whether the last sessions call for one step of the render height. Nothing changes in play.
//
// The thresholds below are choices, not measurements.
namespace Ember {

// ---- The ladder -----------------------------------------------------------------------------

enum class Rung : u8 {
    None,    ///< the player's own mix (or handheld): never touched
    Dynamic, ///< Max Resolution off: the game sizes its picture itself, up to 1080p
    P720,    ///< Max Resolution on, fixed height with an upscaler
    P1080,
    P1440,   ///< Max Resolution on, the game's own 1440p, with or without an upscaler
};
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

// ---- Measuring ------------------------------------------------------------------------------

/// What went on during one tick (about half a second).
struct Tick {
    double seconds{};
    bool paused{};           ///< emulation paused
    bool shaders{};          ///< shaders built, warmed up or prepared during the tick
    bool odd_speed{};        ///< turbo, slow motion or no speed limit
    bool lost{};             ///< samples were lost
    double gpu_busy{-1};     ///< GPU busy share, -1 = not measured in this tick
    double vram_left_gb{-1}; ///< -1 = not measured in this tick
    double vram_total_gb{};  ///< the budget, with vram_left_gb
    double idle_seconds{};   ///< since the player last used a button or a stick (InputWatch)
};

/// Tells play from a game left alone: when a button or stick was last used, never which one.
class InputWatch {
public:
    /// The same input held this long is a stuck button or a drifting stick, not a player.
    static constexpr double StuckSeconds = 60;

    void Start(double now);
    /// `state` stands for everything held right now, 0 = nothing. Only compared, never kept long.
    void Note(double now, u64 state);
    [[nodiscard]] double IdleSeconds(double now) const {
        return now - last_used;
    }

private:
    u64 held{};
    double held_since{};
    double last_used{};
};

struct Session {
    Rung rung{Rung::None};
    std::string key;         ///< the settings played with; only equal keys are compared
    double target_ms{};      ///< 1000/60 or 1000/30
    double wanted_ms{};      ///< the high refresh cap's frame time, else target_ms
    u32 frames{};            ///< clean frames
    double clean_seconds{};
    double played_seconds{}; ///< without pauses
    double shader_seconds{};
    double still_seconds{};  ///< left out: no input for a while (not stored)
    double menu_seconds{};   ///< left out: the card's load says menu (not stored)
    double mean_ms{};
    double p50_ms{};
    double p99_ms{};         ///< 1% low: the slowest 1% of real frames took at least this long
    double p999_ms{};
    double gpu_busy{-1};     ///< 75th percentile of the busy shares, -1 = unknown
    double gpu_busy_high{-1};///< 90th percentile
    double vram_left_gb{-1}; ///< the median, -1 = unknown
    double vram_tight{};     ///< share of readings with under a twentieth of the budget left
};

/// Nearest rank: the smallest sample with at least `share` of all samples at or below it.
/// `sorted` ascending; 0 when empty.
[[nodiscard]] double Percentile(std::span<const u32> sorted, double share);

class Collector {
public:
    /// Clean play starts this long after the first frames (title screen, first load).
    static constexpr double LeadInSeconds = 60;
    /// A present gap this long is a loading screen or a freeze outside the settings' reach.
    static constexpr u32 LoadingGapUs = 250'000;
    /// Ticks left out after a pause, a load or a shader build.
    static constexpr u32 SettleTicks = 4;
    /// Ticks that share GPU readings; blocks far below the usual load count as menus.
    static constexpr u32 BlockTicks = 8;
    static constexpr double MenuShare = 0.4;
    /// Play goes on this long after the last input: a look around, a short line of dialogue.
    static constexpr double StillSeconds = 10;
    /// About five hours at 60 fps; later play is ignored.
    static constexpr size_t MostFrames = 1'100'000;

    void Add(const Tick& tick, std::span<const u32> gaps_us);
    /// The clean play so far. Fills everything but rung, key, target_ms and wanted_ms.
    [[nodiscard]] Session Finish() const;
    /// Seconds with a player at the controls so far: no pause, no loading screen, not left alone.
    /// Menus are only told apart at the end (Finish).
    [[nodiscard]] double ActiveSeconds() const {
        return active;
    }
    void Reset();

private:
    struct Part {
        size_t begin{};
        size_t end{};
        double seconds{};
        double gpu_busy{-1};
        u32 block{};
    };
    std::vector<u32> gaps;
    std::vector<Part> parts;
    std::vector<double> vram_left;
    u32 vram_readings{};
    u32 vram_tight{};
    // The last clean tick waits for the next one: a load or a shader build that shows up right
    // after it takes it along.
    std::vector<u32> held;
    Tick held_tick;
    bool holding{};
    u32 held_block{};
    u32 settle{};
    u32 ticks{};
    double played{};
    double active{};
    double still{};
    double shader_seconds{};
};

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
