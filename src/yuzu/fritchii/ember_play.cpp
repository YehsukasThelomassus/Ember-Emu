// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_play.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace Ember {
namespace {

constexpr u32 LowBucketUs = 100;
constexpr size_t LowBuckets = Collector::LoadingGapUs / LowBucketUs + 1;

/// Nearest rank on doubles; -1 when empty.
double Rank(std::vector<double> values, double share) {
    if (values.empty()) {
        return -1;
    }
    std::sort(values.begin(), values.end());
    const auto rank = static_cast<size_t>(std::ceil(share * static_cast<double>(values.size())));
    return values[std::clamp<size_t>(rank, 1, values.size()) - 1];
}

double Mean(std::span<const u32> gaps) {
    return gaps.empty() ? 0
                        : static_cast<double>(std::accumulate(gaps.begin(), gaps.end(), u64{})) /
                              static_cast<double>(gaps.size()) / 1000.0;
}

bool Tight(double left_gb, double total_gb) {
    return left_gb >= 0 && left_gb < total_gb * MemoryLeft;
}

} // Anonymous namespace

Limit LimitOf(double gpu, double cpu, bool memory_tight) {
    if (memory_tight) {
        return Limit::Memory;
    }
    if (gpu < 0 || cpu < 0) {
        return Limit::Unclear; // one reading alone names nothing
    }
    if (gpu >= CardFull && cpu < RoomLeft) {
        return Limit::Card;
    }
    return cpu >= ProcessorFull && gpu < RoomLeft ? Limit::Processor : Limit::Unclear;
}

double Percentile(std::span<const u32> sorted, double share) {
    if (sorted.empty()) {
        return 0;
    }
    const auto rank = static_cast<size_t>(std::ceil(share * static_cast<double>(sorted.size())));
    return sorted[std::clamp<size_t>(rank, 1, sorted.size()) - 1];
}

void InputWatch::Start(double now) {
    *this = InputWatch{};
    held_since = last_used = now;
}

void InputWatch::Note(double now, u64 held_now) {
    if (held_now != held) {
        held = held_now;
        held_since = last_used = now; // letting go counts too
    } else if (held_now != 0 && now - held_since < StuckSeconds) {
        last_used = now;
    }
}

/// The GPU's share in each block, and the one below which a block is a menu.
struct Collector::Loads {
    std::vector<std::pair<u32, double>> blocks; ///< ascending
    double menu_below{};                        ///< negative without readings

    [[nodiscard]] bool IsMenu(u32 block) const {
        const auto it = std::ranges::lower_bound(blocks, block, {}, &std::pair<u32, double>::first);
        return it != blocks.end() && it->first == block && it->second < menu_below;
    }
};

void Collector::Reset() {
    *this = Collector{};
}

void Collector::Add(const Tick& tick, std::span<const u32> tick_gaps,
                    std::span<const Common::FrameSamples::Slow> slow) {
    const u32 block = ticks++ / BlockTicks;
    if ((ticks - 1) % BlockTicks == 0) {
        CountForLow();
    }
    const bool resumed = std::exchange(was_paused, tick.paused);
    const bool shaders =
        tick.shaders ||
        std::ranges::any_of(slow, [](const Common::FrameSamples::Slow& frame) {
            return frame.cause == Common::StutterCause::ShaderBuild;
        });
    if (!tick.paused) {
        played += tick.seconds;
        shader_seconds += shaders ? tick.seconds : 0;
    }
    const bool stalled =
        tick_gaps.empty() ||
        std::ranges::any_of(tick_gaps, [](u32 gap) { return gap >= LoadingGapUs; });
    const bool left_alone = tick.idle_seconds > StillSeconds;
    if (!tick.paused) {
        (left_alone ? still : active) += left_alone || !stalled ? tick.seconds : 0;
    }
    const bool playing = played > LeadInSeconds && !left_alone;
    if (playing && tick.gpu_busy >= 0 && !tick.paused && !stalled) {
        block_load = tick.gpu_busy;
        readings.push_back(tick.gpu_busy);
        usual_load = Rank(readings, 0.75);
    }
    const bool menu = block_load >= 0 && readings.size() >= LeastReadings &&
                      block_load < MenuShare * usual_load;
    state = tick.paused               ? Now::Paused
            : left_alone              ? Now::LeftAlone
            : played <= LeadInSeconds ? Now::Starting
            : stalled                 ? Now::Loading
            : menu                    ? Now::Menu
            : shaders                 ? Now::Building
                                      : Now::Play;

    const bool out = tick.paused || tick.odd_speed || tick.lost || stalled;
    if (out || shaders) {
        const Kind kind = out ? Kind::Around : Kind::Building;
        if (held) {
            parts[*held].kind = kind;
            held.reset();
        }
        settle = SettleTicks;
        settle_kind = kind;
        if (!out && playing) {
            Store(tick, tick_gaps, slow, block, kind);
        }
        // The first gap after a pause is the pause.
        if (playing && stalled && !tick.paused && !resumed && !tick.lost) {
            for (const u32 gap : tick_gaps) {
                stops += gap >= LoadingGapUs ? 1 : 0;
                longest_stop_us = gap >= LoadingGapUs ? std::max(longest_stop_us, gap)
                                                      : longest_stop_us;
            }
        }
        return;
    }
    if (settle > 0) {
        --settle;
        if (playing) {
            Store(tick, tick_gaps, slow, block, settle_kind);
        }
        return;
    }
    if (!playing) {
        return;
    }
    if (held) {
        parts[*held].kind = Kind::Clean;
        low_waiting.push_back(*held);
    }
    held = Store(tick, tick_gaps, slow, block, Kind::Around);
}

std::optional<size_t> Collector::Store(const Tick& tick, std::span<const u32> tick_gaps,
                                       std::span<const Common::FrameSamples::Slow> slow, u32 block,
                                       Kind kind) {
    if (gaps.size() + tick_gaps.size() > MostFrames) {
        return std::nullopt;
    }
    const size_t begin = gaps.size();
    for (const auto& frame : slow) {
        if (frame.index < tick_gaps.size()) {
            stutters.emplace_back(begin + frame.index, frame.cause);
        }
    }
    gaps.insert(gaps.end(), tick_gaps.begin(), tick_gaps.end());
    parts.push_back({begin, gaps.size(), tick.seconds, tick.gpu_busy, tick.cpu_busy,
                     tick.vram_left_gb, tick.vram_total_gb, block, kind});
    return parts.size() - 1;
}

void Collector::CountForLow() {
    const bool menu = block_load >= 0 && block_load < MenuShare * usual_load;
    for (const size_t index : low_waiting) {
        if (menu) {
            break;
        }
        low_buckets.resize(LowBuckets);
        for (size_t at = parts[index].begin; at != parts[index].end; ++at) {
            ++low_buckets[std::min<size_t>(gaps[at] / LowBucketUs, LowBuckets - 1)];
            ++low_frames;
        }
    }
    low_waiting.clear();
    block_load = -1;
}

double Collector::LowSoFarMs() const {
    if (low_frames < LeastForLow) {
        return 0;
    }
    // The same frame Percentile(0.99) picks, to a tenth of a millisecond.
    u32 above = low_frames - static_cast<u32>(std::ceil(0.99 * low_frames));
    for (size_t bucket = LowBuckets; bucket-- > 0;) {
        if (low_buckets[bucket] > above) {
            return static_cast<double>(bucket * LowBucketUs + LowBucketUs / 2) / 1000.0;
        }
        above -= low_buckets[bucket];
    }
    return 0;
}

Collector::Loads Collector::BlockLoads() const {
    Loads loads;
    std::vector<double> shares;
    for (size_t i = 0; i < parts.size();) {
        const u32 block = parts[i].block;
        // Clean readings say what is usual; a block without any goes by the others it has.
        std::array<double, 2> sum{};
        std::array<u32, 2> count{};
        for (; i < parts.size() && parts[i].block == block; ++i) {
            if (parts[i].gpu_busy >= 0) {
                const size_t which = parts[i].kind == Kind::Clean ? 0 : 1;
                sum[which] += parts[i].gpu_busy;
                ++count[which];
            }
        }
        if (count[0] != 0) {
            loads.blocks.emplace_back(block, sum[0] / count[0]);
            shares.push_back(sum[0] / count[0]);
        } else if (count[1] != 0) {
            loads.blocks.emplace_back(block, sum[1] / count[1]);
        }
    }
    loads.menu_below = MenuShare * Rank(std::move(shares), 0.75);
    return loads;
}

Session Collector::Finish() const {
    Session session;
    session.played_seconds = played;
    session.shader_seconds = shader_seconds;
    session.still_seconds = still;

    const Loads loads = BlockLoads();
    std::vector<u32> clean;
    clean.reserve(gaps.size());
    std::vector<double> gpu;
    std::vector<double> cpu;
    std::vector<double> vram_left;
    size_t vram_tight = 0;
    for (const Part& part : parts) {
        if (loads.IsMenu(part.block)) {
            session.menu_seconds += part.seconds;
            continue;
        }
        if (part.kind != Kind::Clean) {
            continue;
        }
        clean.insert(clean.end(), gaps.begin() + static_cast<std::ptrdiff_t>(part.begin),
                     gaps.begin() + static_cast<std::ptrdiff_t>(part.end));
        session.clean_seconds += part.seconds;
        if (part.gpu_busy >= 0) {
            gpu.push_back(part.gpu_busy);
        }
        if (part.cpu_busy >= 0) {
            cpu.push_back(part.cpu_busy);
        }
        if (part.vram_left_gb >= 0) {
            vram_left.push_back(part.vram_left_gb);
            vram_tight += Tight(part.vram_left_gb, part.vram_total_gb) ? 1 : 0;
        }
    }
    if (clean.empty()) {
        return session;
    }
    session.gpu_busy = Rank(gpu, 0.75);
    session.gpu_busy_high = Rank(gpu, 0.90);
    session.cpu_busy = Rank(cpu, 0.75);
    session.vram_tight = vram_left.empty() ? 0
                                           : static_cast<double>(vram_tight) /
                                                 static_cast<double>(vram_left.size());
    session.vram_left_gb = Rank(std::move(vram_left), 0.5);

    session.mean_ms = Mean(clean);
    std::ranges::sort(clean);
    session.frames = static_cast<u32>(clean.size());
    session.p50_ms = Percentile(clean, 0.50) / 1000.0;
    session.p99_ms = Percentile(clean, 0.99) / 1000.0;
    session.p999_ms = Percentile(clean, 0.999) / 1000.0;
    return session;
}

PlayReport Collector::Report(double goal_ms) const {
    const Session session = Finish();
    PlayReport report;
    report.goal_ms = goal_ms;
    report.total_seconds = played;
    report.play_seconds = session.clean_seconds;
    report.menu_seconds = session.menu_seconds;
    report.still_seconds = still;
    report.frames = session.frames;
    report.mean_ms = session.mean_ms;
    report.p99_ms = session.p99_ms;
    report.p999_ms = session.p999_ms;
    report.stops = stops;
    report.longest_stop_ms = longest_stop_us / 1000.0;

    const Loads loads = BlockLoads();
    double building_us = 0;
    size_t building_frames = 0;
    double shown_seconds = 0;
    auto stutter = stutters.begin();
    for (const Part& part : parts) {
        const auto begin = stutter;
        stutter = std::find_if(begin, stutters.end(),
                               [&part](const auto& frame) { return frame.first >= part.end; });
        if (loads.IsMenu(part.block)) {
            continue;
        }
        shown_seconds += part.seconds;
        if (part.kind == Kind::Building) {
            report.building_seconds += part.seconds;
            building_frames += part.end - part.begin;
            for (size_t at = part.begin; at != part.end; ++at) {
                building_us += gaps[at];
            }
        }
        Stutters& out = part.kind == Kind::Clean      ? report.play
                        : part.kind == Kind::Building ? report.building
                                                      : report.around_loading;
        for (auto it = begin; it != stutter; ++it) {
            const double ms = gaps[it->first] / 1000.0;
            ++out.over_50ms;
            out.over_100ms += ms >= 100 ? 1 : 0;
            out.longest_ms = std::max(out.longest_ms, ms);
            ++out.causes[std::min(static_cast<size_t>(it->second), out.causes.size() - 1)];
        }
    }
    report.building_mean_ms =
        building_frames == 0 ? 0 : building_us / static_cast<double>(building_frames) / 1000.0;

    // What held each block back: its frame rate, and the readings taken in it.
    for (size_t i = 0; i < parts.size();) {
        const u32 block = parts[i].block;
        double seconds = 0;
        double sum_us = 0;
        size_t frames = 0;
        double gpu = -1;
        double cpu = -1;
        bool tight = false;
        for (; i < parts.size() && parts[i].block == block; ++i) {
            const Part& part = parts[i];
            if (part.kind != Kind::Clean) {
                continue;
            }
            seconds += part.seconds;
            frames += part.end - part.begin;
            for (size_t at = part.begin; at != part.end; ++at) {
                sum_us += gaps[at];
            }
            gpu = std::max(gpu, part.gpu_busy);
            cpu = std::max(cpu, part.cpu_busy);
            tight |= Tight(part.vram_left_gb, part.vram_total_gb);
        }
        if (frames == 0 || loads.IsMenu(block)) {
            continue;
        }
        // Met like in the overlay: at least 97% of the goal.
        const double mean_ms = sum_us / static_cast<double>(frames) / 1000.0;
        const Limit limit =
            mean_ms <= goal_ms / 0.97 ? Limit::Nothing : LimitOf(gpu, cpu, tight);
        report.limits[static_cast<size_t>(limit)] += seconds;
    }

    // The graph: columns of equal playing time.
    struct Column {
        double sum_us{};
        size_t frames{};
        u32 worst_us{};
    };
    std::array<Column, GraphColumns> columns{};
    double at_seconds = 0;
    for (const Part& part : parts) {
        if (loads.IsMenu(part.block)) {
            continue;
        }
        const double place =
            at_seconds / std::max(shown_seconds, 0.001) * static_cast<double>(GraphColumns);
        Column& column = columns[std::min(static_cast<size_t>(place), GraphColumns - 1)];
        at_seconds += part.seconds;
        for (size_t at = part.begin; at != part.end; ++at) {
            column.sum_us += gaps[at];
            column.worst_us = std::max(column.worst_us, gaps[at]);
        }
        column.frames += part.end - part.begin;
    }
    for (const Column& column : columns) {
        if (column.frames != 0) {
            report.graph.emplace_back(
                static_cast<float>(column.sum_us / static_cast<double>(column.frames) / 1000.0),
                static_cast<float>(column.worst_us / 1000.0));
        }
    }
    return report;
}

} // namespace Ember
