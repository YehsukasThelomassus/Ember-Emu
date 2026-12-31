// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_tuning.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <numeric>
#include <utility>

namespace Ember {
namespace {

using AA = Settings::OotAntiAliasing;

// Judge's thresholds.
constexpr double LeastSeconds = 300;
constexpr u32 LeastFrames = 9000;
constexpr double MostShaderShare = 0.25;
constexpr double SlowFactor = 1.2;      ///< 1% low under 50 fps at 60, under 25 at 30
constexpr double SmoothFactor = 1.1;    ///< 1% low of at least 54.5 fps at 60
constexpr double GpuLimited = 0.90;     ///< busy share from which the card sets the pace
constexpr double GpuNotLimited = 0.80;  ///< under it, something else does
constexpr double FillAfterUp = 0.85;    ///< most of the frame time a step up may be expected to use
constexpr double TightShare = 0.25;
constexpr double LeftForUpGb = 1.5;
constexpr double ThirtyMedianMs = 1000.0 / 45;
constexpr u64 MiB = 1ULL << 20;

constexpr std::array<std::pair<Rung, const char*>, 5> RungNames{{
    {Rung::None, "own"},
    {Rung::Dynamic, "game"},
    {Rung::P720, "720p"},
    {Rung::P1080, "1080p"},
    {Rung::P1440, "1440p"},
}};
constexpr std::array<const char*, 4> StepNames{"none", "down", "up", "30fps"};
constexpr std::array<const char*, 8> VerdictNames{"too short", "shaders",  "smooth",   "headroom",
                                                  "slow gpu",  "slow vram", "slow cpu", "slow"};

Rung NextUp(Rung rung) {
    switch (rung) {
    case Rung::Dynamic:
    case Rung::P720:
        return Rung::P1080;
    case Rung::P1080:
        return Rung::P1440;
    default:
        return Rung::None;
    }
}

Rung NextDown(Rung rung) {
    // Not from Dynamic: there the game already lowers its own picture.
    return rung == Rung::P1440 ? Rung::P1080 : rung == Rung::P1080 ? Rung::P720 : Rung::None;
}

bool Upscales(AA mode) {
    return mode == AA::Fsr3 || mode == AA::Fsr4;
}

double Lines(Rung rung) {
    switch (rung) {
    case Rung::Dynamic:
    case Rung::P720:
        return 720;
    case Rung::P1080:
        return 1080;
    case Rung::P1440:
        return 1440;
    default:
        return 0;
    }
}

bool Slow(Verdict verdict) {
    return verdict == Verdict::SlowGpu || verdict == Verdict::SlowMemory ||
           verdict == Verdict::SlowCpu || verdict == Verdict::SlowUnclear;
}

bool Contains(const std::vector<std::string>& names, std::string_view name) {
    return std::ranges::find(names, name) != names.end();
}

std::string BlockName(Rung from, Rung to) {
    return std::string{RungName(from)} + '>' + RungName(to);
}
std::string BlockName(const Decision& decision) {
    return decision.step == Step::Thirty ? std::string{"30fps"}
                                         : BlockName(decision.from, decision.to);
}

/// Nearest rank on doubles; -1 when empty.
double Rank(std::vector<double> values, double share) {
    if (values.empty()) {
        return -1;
    }
    std::sort(values.begin(), values.end());
    const auto rank = static_cast<size_t>(std::ceil(share * static_cast<double>(values.size())));
    return values[std::clamp<size_t>(rank, 1, values.size()) - 1];
}

// ---- Text (no locale: a comma as the decimal mark must not end up in the file) ----

std::string Clean(std::string_view text) {
    std::string out{text};
    std::erase_if(out, [](char c) { return c == '|' || c == '\n' || c == '\r'; });
    return out;
}

void Put(std::string& out, std::string_view text) {
    out += '|';
    out += Clean(text);
}
void Put(std::string& out, double value) {
    char buffer[64];
    const auto end = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, 4);
    Put(out, end.ec == std::errc{} ? std::string_view{buffer, end.ptr} : std::string_view{"0"});
}
template <typename T>
    requires std::is_integral_v<T>
void Put(std::string& out, T value) {
    Put(out, std::string_view{std::to_string(static_cast<s64>(value))});
}

/// The fields of one line, read in the order they were put.
class Fields {
public:
    explicit Fields(std::string_view line) : rest{line} {}

    std::string_view Text() {
        if (done) {
            ok = false;
            return {};
        }
        const size_t end = rest.find('|');
        const std::string_view field = rest.substr(0, end);
        done = end == std::string_view::npos;
        rest = done ? std::string_view{} : rest.substr(end + 1);
        return field;
    }
    template <typename T>
    T Number() {
        const std::string_view text = Text();
        T value{};
        const auto end = std::from_chars(text.data(), text.data() + text.size(), value);
        ok = ok && end.ec == std::errc{} && end.ptr == text.data() + text.size();
        if constexpr (std::is_floating_point_v<T>) {
            ok = ok && std::isfinite(value);
        }
        return value;
    }
    template <typename E>
    E Enum(u32 count) {
        const u32 value = Number<u32>();
        ok = ok && value < count;
        return ok ? static_cast<E>(value) : E{};
    }
    bool Flag() {
        return Number<u32>() != 0;
    }
    /// Every field was there and valid, and none is left.
    [[nodiscard]] bool Whole() const {
        return ok && done;
    }

private:
    std::string_view rest;
    bool ok = true;
    bool done = false;
};

void PutPicture(std::string& out, const Picture& picture) {
    Put(out, u32{picture.max_resolution});
    Put(out, static_cast<u32>(picture.anti_aliasing));
    Put(out, picture.render_height);
    Put(out, picture.output_height);
    Put(out, u32{picture.fps30});
}
Picture GetPicture(Fields& in) {
    Picture picture;
    picture.max_resolution = in.Flag();
    picture.anti_aliasing = in.Enum<AA>(4);
    picture.render_height = in.Number<u32>();
    picture.output_height = in.Number<u32>();
    picture.fps30 = in.Flag();
    return picture;
}

void PutDecision(std::string& out, const Decision& decision) {
    Put(out, static_cast<u32>(decision.step));
    Put(out, std::string_view{RungName(decision.from)});
    Put(out, std::string_view{RungName(decision.to)});
    Put(out, static_cast<u32>(decision.why));
}
Decision GetDecision(Fields& in) {
    Decision decision;
    decision.step = in.Enum<Step>(static_cast<u32>(StepNames.size()));
    decision.from = RungFromName(in.Text());
    decision.to = RungFromName(in.Text());
    decision.why = in.Enum<Verdict>(static_cast<u32>(VerdictNames.size()));
    return decision;
}

} // Anonymous namespace

const char* RungName(Rung rung) {
    return RungNames[static_cast<size_t>(rung)].second;
}

Rung RungFromName(std::string_view name) {
    for (const auto& [rung, text] : RungNames) {
        if (name == text) {
            return rung;
        }
    }
    return Rung::None;
}

const char* VerdictName(Verdict verdict) {
    return VerdictNames[static_cast<size_t>(verdict)];
}

Rung RungOf(const Picture& picture, bool dlss, bool docked) {
    if (!docked) {
        return Rung::None;
    }
    if (!picture.max_resolution) {
        return Rung::Dynamic;
    }
    if (!dlss && !Upscales(picture.anti_aliasing)) {
        return Rung::P1440; // a lower height does nothing without an upscaler
    }
    switch (picture.render_height) {
    case 0:
    case 1440:
        return Rung::P1440;
    case 1080:
        return Rung::P1080;
    case 720:
        return Rung::P720;
    default:
        return Rung::None;
    }
}

Picture MoveTo(const Picture& from, Rung to, bool dlss, u32 display_height) {
    Picture picture = from;
    if (to == Rung::None) {
        return picture;
    }
    if (to == Rung::Dynamic) {
        picture.max_resolution = false;
        picture.render_height = 0;
        return picture;
    }
    // Before: the game's own picture, at most 1440p. A new upscaler makes no more than that, so a
    // step down stays one.
    const bool upscaled = from.max_resolution && (dlss || Upscales(from.anti_aliasing));
    if (!dlss && !Upscales(from.anti_aliasing)) {
        picture.anti_aliasing = AA::Fsr3; // built in, runs on every card
    }
    if (!upscaled) {
        picture.output_height = display_height != 0 && display_height <= 1080 ? 1080 : 1440;
    }
    picture.max_resolution = true;
    picture.render_height = static_cast<u32>(Lines(to));
    if (picture.output_height != 0 && picture.output_height < picture.render_height) {
        picture.output_height = picture.render_height;
    }
    return picture;
}

double PixelRatio(Rung from, Rung to) {
    const double a = Lines(from);
    const double b = Lines(to);
    return a == 0 || b == 0 ? 0 : (b * b) / (a * a);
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

void InputWatch::Note(double now, u64 state) {
    if (state != held) {
        held = state;
        held_since = last_used = now; // letting go counts too
    } else if (state != 0 && now - held_since < StuckSeconds) {
        last_used = now;
    }
}

void Collector::Reset() {
    *this = Collector{};
}

void Collector::Add(const Tick& tick, std::span<const u32> tick_gaps) {
    const u32 block = ticks++ / BlockTicks;
    if (!tick.paused) {
        played += tick.seconds;
        shader_seconds += tick.shaders ? tick.seconds : 0;
    }
    const bool stalled =
        tick_gaps.empty() ||
        std::ranges::any_of(tick_gaps, [](u32 gap) { return gap >= LoadingGapUs; });
    const bool left_alone = tick.idle_seconds > StillSeconds;
    if (!tick.paused) {
        (left_alone ? still : active) += left_alone || !stalled ? tick.seconds : 0;
    }
    if (tick.paused || tick.shaders || tick.odd_speed || tick.lost || stalled) {
        holding = false;
        settle = SettleTicks;
        return;
    }
    if (settle > 0) {
        --settle;
        return;
    }
    if (played <= LeadInSeconds || left_alone) {
        return;
    }
    if (holding && gaps.size() + held.size() <= MostFrames) {
        const size_t begin = gaps.size();
        gaps.insert(gaps.end(), held.begin(), held.end());
        parts.push_back({begin, gaps.size(), held_tick.seconds, held_tick.gpu_busy, held_block});
        if (held_tick.vram_left_gb >= 0) {
            vram_left.push_back(held_tick.vram_left_gb);
            ++vram_readings;
            vram_tight += held_tick.vram_left_gb < held_tick.vram_total_gb / 20 ? 1 : 0;
        }
    }
    held.assign(tick_gaps.begin(), tick_gaps.end());
    held_tick = tick;
    held_block = block;
    holding = true;
}

Session Collector::Finish() const {
    Session session;
    session.played_seconds = played;
    session.shader_seconds = shader_seconds;
    session.still_seconds = still;

    // The busy share of each block, and the usual load.
    std::vector<std::pair<u32, double>> blocks;
    for (size_t i = 0; i < parts.size();) {
        const u32 block = parts[i].block;
        double sum = 0;
        u32 readings = 0;
        for (; i < parts.size() && parts[i].block == block; ++i) {
            if (parts[i].gpu_busy >= 0) {
                sum += parts[i].gpu_busy;
                ++readings;
            }
        }
        if (readings != 0) {
            blocks.emplace_back(block, sum / readings);
        }
    }
    std::vector<double> shares;
    for (const auto& [block, share] : blocks) {
        shares.push_back(share);
    }
    const double menu_below = MenuShare * Rank(shares, 0.75); // negative without readings
    const auto is_menu = [&](u32 block) {
        const auto it = std::ranges::lower_bound(blocks, block, {}, &std::pair<u32, double>::first);
        return it != blocks.end() && it->first == block && it->second < menu_below;
    };

    std::vector<u32> clean;
    clean.reserve(gaps.size());
    for (const Part& part : parts) {
        if (is_menu(part.block)) {
            session.menu_seconds += part.seconds;
            continue;
        }
        clean.insert(clean.end(), gaps.begin() + static_cast<std::ptrdiff_t>(part.begin),
                     gaps.begin() + static_cast<std::ptrdiff_t>(part.end));
        session.clean_seconds += part.seconds;
    }
    if (clean.empty()) {
        return session;
    }
    std::erase_if(shares, [menu_below](double share) { return share < menu_below; });
    session.gpu_busy = Rank(shares, 0.75);
    session.gpu_busy_high = Rank(shares, 0.90);
    session.vram_left_gb = Rank(vram_left, 0.5);
    session.vram_tight =
        vram_readings == 0 ? 0 : static_cast<double>(vram_tight) / static_cast<double>(vram_readings);

    std::ranges::sort(clean);
    session.frames = static_cast<u32>(clean.size());
    session.mean_ms = static_cast<double>(std::accumulate(clean.begin(), clean.end(), u64{})) /
                      static_cast<double>(clean.size()) / 1000.0;
    session.p50_ms = Percentile(clean, 0.50) / 1000.0;
    session.p99_ms = Percentile(clean, 0.99) / 1000.0;
    session.p999_ms = Percentile(clean, 0.999) / 1000.0;
    return session;
}

Verdict Judge(const Session& session) {
    if (session.shader_seconds > MostShaderShare * session.played_seconds) {
        return Verdict::Shaders;
    }
    if (session.frames < LeastFrames || session.clean_seconds < LeastSeconds ||
        session.target_ms <= 0) {
        return Verdict::TooShort;
    }
    if (session.p99_ms > SlowFactor * session.target_ms) {
        if (session.vram_tight >= TightShare) {
            return Verdict::SlowMemory;
        }
        if (session.gpu_busy >= GpuLimited) {
            return Verdict::SlowGpu;
        }
        return session.gpu_busy >= 0 && session.gpu_busy < GpuNotLimited ? Verdict::SlowCpu
                                                                         : Verdict::SlowUnclear;
    }
    const Rung up = NextUp(session.rung);
    if (up == Rung::None || session.wanted_ms <= 0 ||
        session.p99_ms > SmoothFactor * session.wanted_ms || session.gpu_busy_high < 0 ||
        session.vram_tight > 0 ||
        (session.vram_left_gb >= 0 && session.vram_left_gb < LeftForUpGb)) {
        return Verdict::Smooth;
    }
    // As if all of the card's work grew with the pixels. It doesn't, so this errs towards
    // staying. It is also why a step down can't be followed by a step up on the same load: at
    // 90% busy or more, the way back is always expected to fill more than FillAfterUp.
    const double expected =
        session.gpu_busy_high * session.mean_ms * PixelRatio(session.rung, up);
    return expected <= FillAfterUp * session.wanted_ms ? Verdict::Headroom : Verdict::Smooth;
}

void History::SetMachine(std::string_view name) {
    const std::string clean = Clean(name);
    if (machine != clean) {
        StartOver();
        machine = clean;
    }
}

bool History::Add(Session session) {
    const Verdict verdict = Judge(session);
    if (verdict == Verdict::TooShort || verdict == Verdict::Shaders ||
        session.rung == Rung::None) {
        return false;
    }
    session.key = Clean(session.key);
    sessions.push_back(std::move(session));
    if (sessions.size() > MostSessions) {
        sessions.erase(sessions.begin());
    }
    return true;
}

void History::Block(Rung from, Rung to) {
    if (std::string name = BlockName(from, to); !Contains(blocked, name)) {
        blocked.push_back(std::move(name));
    }
}

void History::Block(const Decision& decision) {
    if (std::string name = BlockName(decision); !Contains(blocked, name)) {
        blocked.push_back(std::move(name));
    }
}

bool History::Blocked(const Decision& decision) const {
    return Contains(blocked, BlockName(decision));
}

void History::Took(const Change& change) {
    const Decision& took = change.decision;
    if (took.step == Step::Down &&
        std::ranges::any_of(changes, [&took](const Change& earlier) {
            return !earlier.undone && earlier.decision.step == Step::Up &&
                   earlier.decision.to == took.from;
        })) {
        for (const Rung below : {Rung::Dynamic, Rung::P720, Rung::P1080}) {
            if (NextUp(below) == took.from) {
                Block(below, took.from);
            }
        }
    }
    changes.push_back(change);
    if (changes.size() > MostChanges) {
        changes.erase(changes.begin());
    }
    sessions.clear();
    waiting.reset();
}

const Change* History::Undoable(const Picture& now) const {
    return !changes.empty() && !changes.back().undone && changes.back().after == now
               ? &changes.back()
               : nullptr;
}

void History::Undone() {
    if (changes.empty()) {
        return;
    }
    changes.back().undone = true;
    changes.back().shown = true;
    Block(changes.back().decision);
    sessions.clear();
    waiting.reset();
}

void History::StartOver() {
    sessions.clear();
    blocked.clear();
    waiting.reset();
}

Decision Decide(const History& history, const Limits& limits) {
    Decision decision;
    if (history.sessions.empty()) {
        return decision;
    }
    const Session& newest = history.sessions.back();
    decision.from = newest.rung;
    decision.to = newest.rung;
    decision.why = Judge(newest);

    // How many of the newest sessions in a row, with the same settings, agree.
    const auto in_a_row = [&](const auto& agrees) {
        size_t count = 0;
        for (auto it = history.sessions.rbegin();
             it != history.sessions.rend() && it->key == newest.key && agrees(*it); ++it) {
            ++count;
        }
        return count;
    };
    const auto offer = [&](Step step, Rung to) {
        Decision wanted = decision;
        wanted.step = step;
        wanted.to = to;
        if (history.Blocked(wanted)) {
            return false;
        }
        decision = wanted;
        return true;
    };

    if (const Rung down = NextDown(newest.rung); down != Rung::None) {
        const size_t agree = in_a_row([](const Session& session) {
            const Verdict verdict = Judge(session);
            return verdict == Verdict::SlowGpu || verdict == Verdict::SlowMemory;
        });
        if (agree >= SessionsForDown && offer(Step::Down, down)) {
            return decision;
        }
        if (agree > 0) {
            return decision; // one more like it, or the player said no
        }
    }
    // Nothing smaller helps, and most frames miss 60 by far.
    if (newest.target_ms < 20 &&
        in_a_row([](const Session& session) {
            return Slow(Judge(session)) && session.p50_ms > ThirtyMedianMs;
        }) >= SessionsForDown &&
        offer(Step::Thirty, newest.rung)) {
        return decision;
    }
    if (const Rung up = NextUp(newest.rung); up != Rung::None) {
        // The Max Resolution prompt's bar for 1440p; under 6 GB a fixed 1080p is no gain either.
        const u64 needs = up == Rung::P1440 ? 7680 * MiB : 5632 * MiB;
        const bool shows = newest.rung == Rung::P720 || limits.display_height > 1080;
        const bool fits = limits.vram_bytes == 0 ? newest.rung == Rung::P720
                                                 : limits.vram_bytes >= needs ||
                                                       newest.rung == Rung::P720;
        if (shows && fits &&
            in_a_row([](const Session& session) {
                return Judge(session) == Verdict::Headroom;
            }) >= SessionsForUp &&
            offer(Step::Up, up)) {
            return decision;
        }
    }
    return decision;
}

std::string Serialize(const History& history) {
    std::string out = "# Ember Adaptive Tuning. Stays on this PC.\nversion=1\n";
    out += "machine=" + Clean(history.machine) + '\n';
    for (const std::string& name : history.blocked) {
        out += "blocked=" + Clean(name) + '\n';
    }
    if (history.waiting) {
        std::string line;
        PutDecision(line, *history.waiting);
        out += "waiting=" + line.substr(1) + '\n';
    }
    for (const Session& session : history.sessions) {
        std::string line;
        Put(line, std::string_view{RungName(session.rung)});
        Put(line, std::string_view{session.key});
        Put(line, session.frames);
        for (const double value :
             {session.target_ms, session.wanted_ms, session.clean_seconds, session.played_seconds,
              session.shader_seconds, session.mean_ms, session.p50_ms, session.p99_ms,
              session.p999_ms, session.gpu_busy, session.gpu_busy_high, session.vram_left_gb,
              session.vram_tight}) {
            Put(line, value);
        }
        out += "session=" + line.substr(1) + '\n';
    }
    for (const Change& change : history.changes) {
        std::string line;
        Put(line, change.when);
        PutDecision(line, change.decision);
        PutPicture(line, change.before);
        PutPicture(line, change.after);
        Put(line, u32{change.automatic});
        Put(line, u32{change.shown});
        Put(line, u32{change.undone});
        out += "change=" + line.substr(1) + '\n';
    }
    return out;
}

History Parse(std::string_view text) {
    History history;
    while (!text.empty()) {
        const size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        const size_t equals = line.find('=');
        if (line.starts_with('#') || equals == std::string_view::npos) {
            continue;
        }
        const std::string_view name = line.substr(0, equals);
        const std::string_view value = line.substr(equals + 1);
        Fields in{value};
        if (name == "version") {
            if (value != "1") {
                return {}; // another format: start over
            }
        } else if (name == "machine") {
            history.machine = value;
        } else if (name == "blocked") {
            if (!value.empty() && !Contains(history.blocked, value)) {
                history.blocked.emplace_back(value);
            }
        } else if (name == "waiting") {
            const Decision decision = GetDecision(in);
            if (in.Whole() && decision.step != Step::None) {
                history.waiting = decision;
            }
        } else if (name == "session") {
            Session session;
            session.rung = RungFromName(in.Text());
            session.key = in.Text();
            session.frames = in.Number<u32>();
            for (double* field :
                 {&session.target_ms, &session.wanted_ms, &session.clean_seconds,
                  &session.played_seconds, &session.shader_seconds, &session.mean_ms,
                  &session.p50_ms, &session.p99_ms, &session.p999_ms, &session.gpu_busy,
                  &session.gpu_busy_high, &session.vram_left_gb, &session.vram_tight}) {
                *field = in.Number<double>();
            }
            if (in.Whole()) {
                history.Add(std::move(session));
            }
        } else if (name == "change") {
            Change change;
            change.when = in.Number<s64>();
            change.decision = GetDecision(in);
            change.before = GetPicture(in);
            change.after = GetPicture(in);
            change.automatic = in.Flag();
            change.shown = in.Flag();
            change.undone = in.Flag();
            if (in.Whole() && change.decision.step != Step::None &&
                history.changes.size() < History::MostChanges) {
                history.changes.push_back(change);
            }
        }
    }
    return history;
}

} // namespace Ember
