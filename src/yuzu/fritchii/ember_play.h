// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "common/common_types.h"
#include "common/frame_samples.h"
#include "common/stutter_cause.h"

// What one session of Ocarina of Time was like, free of Qt and of the emulator
// (tests/yuzu/ember_tuning.cpp, ember_report.cpp). The frontend (ember_adaptive.cpp) feeds the
// Collector twice a second with every present's real gap and what went on meanwhile. Ember
// Adaptive Tuning and the performance report read their numbers from it.
//
// The thresholds below are choices, not measurements.
namespace Ember {

enum class Rung : u8 {
    None,    ///< the player's own mix (or handheld): never touched
    Dynamic, ///< Max Resolution off: the game sizes its picture itself, up to 1080p
    P720,    ///< Max Resolution on, fixed height with an upscaler
    P1080,
    P1440,   ///< Max Resolution on, the game's own 1440p, with or without an upscaler
};

/// Enough normal play to judge a session by.
inline constexpr double LeastSeconds = 300;
inline constexpr u32 LeastFrames = 9000;
/// A session with more shader building than this says little about its settings.
inline constexpr double MostShaderShare = 0.25;

/// The graphics card's busy share. Alone it names nothing: a card can be near full while the
/// processor is too.
inline constexpr double CardFull = 0.90;
/// The busiest emulation thread's share of one processor core (the overlay's LimitShare).
inline constexpr double ProcessorFull = 0.85;
/// Under it, either one has clear room left.
inline constexpr double RoomLeft = 0.80;
/// Less video memory left than this share of the budget is "nearly full".
inline constexpr double MemoryLeft = 0.05;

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
    double cpu_busy{-1};     ///< the busiest emulation thread's share, measured with gpu_busy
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
    double cpu_busy{-1};     ///< 75th percentile of the busiest thread's shares, -1 = unknown
};

/// Frames of StutterUs or more.
struct Stutters {
    u32 over_50ms{};
    u32 over_100ms{}; ///< among over_50ms
    double longest_ms{};
    std::array<u32, static_cast<size_t>(Common::StutterCause::Count)> causes{};
};

/// What held the frame rate back, block by block.
enum class Limit : u8 {
    Nothing,   ///< the frame rate goal was met
    Card,      ///< the card was full and the processor had room
    Processor, ///< one emulation thread was full and the card had room
    Memory,    ///< the card's memory was nearly full
    Unclear,   ///< both near full, neither, or not measured
    Count,
};
/// `gpu`, `cpu`: busy shares, -1 = not measured. For a stretch that missed the goal.
[[nodiscard]] Limit LimitOf(double gpu, double cpu, bool memory_tight);

/// One session for the player (ember_report.h). Play means normal play: no menus, no loading, not
/// left alone and no shaders being built; building has its own numbers.
struct PlayReport {
    s64 when{};                ///< the start, seconds since 1970
    double goal_ms{};          ///< the frame rate goal as a frame time, 0 = no cap
    double total_seconds{};    ///< without pauses
    double play_seconds{};
    double building_seconds{}; ///< played while new shaders were built
    double menu_seconds{};
    double still_seconds{};
    u32 frames{};              ///< in play_seconds
    double mean_ms{};
    double p99_ms{};
    double p999_ms{};
    double building_mean_ms{};
    Stutters play;
    Stutters building;
    Stutters around_loading;   ///< within two seconds of a loading screen or a pause
    u32 stops{};               ///< gaps of LoadingGapUs or more: loading screens and freezes
    double longest_stop_ms{};
    std::array<double, static_cast<size_t>(Limit::Count)> limits{}; ///< seconds of play
    /// Frame times over the session, without what does not count as played: average and worst.
    std::vector<std::pair<float, float>> graph;
    /// The picture settings as the player knows them: name, value.
    std::vector<std::pair<std::string, std::string>> settings;
};
inline constexpr size_t GraphColumns = 120;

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
    /// While the game runs: readings before a menu is told from play (a minute).
    static constexpr size_t LeastReadings = 15;
    /// Frames before LowSoFarMs speaks: ten of them make the 1%.
    static constexpr u32 LeastForLow = 1000;

    /// `slow`: the gaps of StutterUs or more among `gaps_us`, with their causes.
    void Add(const Tick& tick, std::span<const u32> gaps_us,
             std::span<const Common::FrameSamples::Slow> slow = {});
    /// The clean play so far. Fills everything but rung, key, target_ms and wanted_ms.
    [[nodiscard]] Session Finish() const;
    /// The same play for the performance report. Fills everything but `when` and `settings`.
    [[nodiscard]] PlayReport Report(double goal_ms) const;
    /// Seconds with a player at the controls so far: no pause, no loading screen, not left alone.
    /// Menus are only told apart at the end (Finish).
    [[nodiscard]] double ActiveSeconds() const {
        return active;
    }
    void Reset();

    enum class Now : u8 { Play, Starting, Building, Loading, Menu, LeftAlone, Paused };
    /// What the last tick was.
    [[nodiscard]] Now State() const {
        return state;
    }
    /// The 1% low of the play so far, 0 before LeastForLow frames. Menus are told by the load so
    /// far, so the finished report can differ a little.
    [[nodiscard]] double LowSoFarMs() const;

private:
    enum class Kind : u8 { Clean, Building, Around };
    struct Part {
        size_t begin{};
        size_t end{};
        double seconds{};
        double gpu_busy{-1};
        double cpu_busy{-1};
        double vram_left_gb{-1};
        double vram_total_gb{};
        u32 block{};
        Kind kind{};
    };
    struct Loads;

    std::optional<size_t> Store(const Tick& tick, std::span<const u32> tick_gaps,
                                std::span<const Common::FrameSamples::Slow> slow, u32 block,
                                Kind kind);
    void CountForLow();
    [[nodiscard]] Loads BlockLoads() const;

    std::vector<u32> gaps;
    std::vector<std::pair<size_t, Common::StutterCause>> stutters; ///< index into gaps, ascending
    std::vector<Part> parts;
    // The last clean tick waits for the next one: a load or a shader build that shows up right
    // after it takes it along.
    std::optional<size_t> held; ///< index into parts
    u32 settle{};
    Kind settle_kind{};
    u32 ticks{};
    bool was_paused{};
    double played{};
    double active{};
    double still{};
    double shader_seconds{};
    u32 stops{};
    u32 longest_stop_us{};
    Now state{Now::Starting};

    // For LowSoFarMs: clean frames by tenths of a millisecond, block by block.
    std::vector<u32> low_buckets;
    u32 low_frames{};
    std::vector<size_t> low_waiting; ///< parts whose block is not over
    std::vector<double> readings;
    double usual_load{-1};
    double block_load{-1};
};

} // namespace Ember
