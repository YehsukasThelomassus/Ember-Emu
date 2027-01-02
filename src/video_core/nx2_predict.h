// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

// Ember's own list of pipelines to prepare, made on the player's PC from two things only: the
// player's copy of the game, and the pipelines Ember recorded while that player played. No recipe
// file is read or written.
//
// It is the method of tools/nx2-precompile (zortos293/Lichii #895) inside the emulator: every
// shader program in the game's files is lowered and translated against guessed facts (the oracle),
// the game's own tables say which programs are drawn together, and a model of the recorded render
// states says with which states. PipelineCache::PreparePrecompiled then builds the list. A wrong
// guess never reaches the screen: a draw checks a prepared pipeline against its real facts.
//
// What differs from the tool: the list begins with the programs of the shader archives the player
// has already met, and each pixel program's pipelines stand together. AMD's Windows driver compiles
// a pixel program once per session and takes about 3 ms for every further pipeline with it (RX 6950
// XT, driver 26.12.1, synthetic shaders: 88 to 703 ms for a new one); after a restart only the exact
// pipeline is still known.

#pragma once

#include <array>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <stop_token>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "common/common_types.h"
#include "core/file_sys/nx2_shader_extract.h"
#include "shader_recompiler/host_translate_info.h"
#include "shader_recompiler/stage.h"

namespace VideoCommon::Nx2Predict {

constexpr size_t GraphicsKeySize = 1056;
constexpr size_t ComputeKeySize = 24;
/// The hashed bytes of FixedPipelineState with dynamic vertex input.
constexpr size_t StateSize = 112;
using State = std::array<u8, StateSize>;

/// A GenericEnvironment::Serialize blob, taken apart. The code stays where it was read from (the
/// cache's bytes): thousands of records hold the same programs.
struct Env {
    u32 local_memory{}, texture_bound{}, start{}, lowest{}, highest{}, viewport{};
    Shader::Stage stage{};
    std::span<const u8> code;
    std::vector<std::pair<u32, u32>> texture_types, texture_formats;
    std::vector<std::pair<u64, u32>> cbuf_values;
    std::vector<std::pair<u64, u8>> pointers;
    std::vector<std::pair<u64, u32>> replacements;
    std::vector<u8> tail; ///< workgroup and shared memory, or the program header and what follows

    [[nodiscard]] std::vector<u8> Serialize() const;
    [[nodiscard]] u64 Hash() const;
};

struct Record {
    std::vector<Env> envs;
    std::vector<u8> key;
    [[nodiscard]] bool IsCompute() const {
        return envs.front().stage == Shader::Stage::Compute;
    }
};

/// The records of a pipeline cache file ("yuzucach"); they point into `bytes`. Ends quietly at a
/// damaged record.
[[nodiscard]] std::vector<Record> ReadCache(std::span<const u8> bytes, u32 cache_version);
/// How many graphics records it holds, without copying them.
[[nodiscard]] u32 CountGraphics(std::span<const u8> bytes, u32 cache_version);

/// Counts per value, remembering which value came first (the order among equals).
class Counter {
public:
    void Add(const std::string& value);
    /// Most frequent first; equals in the order they first came.
    [[nodiscard]] const std::vector<std::pair<std::string, u32>>& Sorted() const;
    [[nodiscard]] u32 Total() const {
        return total;
    }

private:
    std::vector<std::pair<std::string, u32>> values;
    std::unordered_map<std::string, size_t> index;
    mutable std::vector<std::pair<std::string, u32>> sorted;
    u32 total{};
};

/// One side of a pair as the model sees it.
struct ShaderSide {
    u64 hash{};
    std::string fine{"?"};   ///< the program set it came from
    std::string coarse{"?"}; ///< the file it came from
    u32 mask{};              ///< vertex: attributes read; pixel: render targets written
};

/// Which render states a pair of programs is likely drawn with (tools/nx2-precompile/py/state_model.py).
class StateModel {
public:
    void Add(const ShaderSide& vertex, const ShaderSide& pixel, const State& state);
    [[nodiscard]] std::vector<State> Candidates(const ShaderSide& vertex, const ShaderSide& pixel,
                                                size_t count) const;
    /// Takes the other model's target history where this one has none (mesh pipelines).
    void BorrowTargets(const StateModel& other);
    [[nodiscard]] bool Empty() const {
        return scene.Total() == 0;
    }

private:
    using Table = std::unordered_map<std::string, Counter>;
    Table topology, targets, attributes, slots;
    Counter scene;
};

/// The state with what cannot change the pipeline cleared (FixedPipelineState::CanonicalizeNative).
[[nodiscard]] State Canonical(const State& state, u32 attribute_mask);
/// Generic attributes a vertex program's header says it reads.
[[nodiscard]] u32 AttributeMask(std::span<const u8> program_header);

/// The environments to prepare for one compute program: the recorded ones, and the states a later
/// area can bring it to when slots that were empty get filled (README.md of the tool, step 3).
class PointerStates {
public:
    /// The recorded environments of one compute program.
    void Learn(std::span<const Env> recorded);
    void Finish();
    [[nodiscard]] std::vector<Env> StatesOf(std::span<const Env> recorded) const;

private:
    [[nodiscard]] u8 Filled(u64 key, u8 value, const std::set<u64>& filled) const;
    std::vector<std::map<u64, u8>> answers;
    std::set<u64> seen_pointer, seen_null, fillable;
    std::map<u64, std::pair<u32, u32>> table_answers; ///< answered no, yes
    std::map<u64, std::set<u64>> groups;              ///< slots the game fills together
};

struct Options {
    u32 cache_version{};
    u32 states{4};      ///< render states a pair
    u32 mesh_states{2}; ///< render states a mesh combination
    unsigned threads{1};
    Shader::HostTranslateInfo host{};
    /// The shader translator and the graphics card: the list records the questions this translator
    /// asks for this card, so for another one it is made again.
    std::string translator;
    /// Asked by each worker before each piece of work, and the place to set its priority: false
    /// while it has to rest (the game runs beside it).
    std::function<bool(unsigned)> may_work;
    std::function<void(size_t, size_t)> on_progress; ///< programs done, of
    std::filesystem::path running;                   ///< what each worker is at (crash guard)
};

struct Report {
    u32 recorded{}, predicted{}, mesh{}, compute{}, environments{}, records{};
    u32 programs{}, programs_failed{}, pairs{}, pairs_left_out{};
    u64 bytes{};
};

/// Writes the list (NX2PREP1, as PreparePrecompiled reads it) to `out`. False when stopped, when
/// nothing recorded allows a prediction, or when it could not be written.
[[nodiscard]] bool Build(FileSys::Nx2ShaderExtract::Result& game, std::span<const u8> cache,
                         const Options& options, const std::filesystem::path& out, Report& report,
                         std::stop_token stop);

/// Whether a list learned from `learned` recorded pipelines is worth making again with `recorded`.
[[nodiscard]] constexpr bool WorthLearning(u32 recorded, u32 learned) {
    constexpr u32 First = 300;
    return learned == 0 ? recorded >= First : recorded >= learned * 2 && recorded >= learned + 1000;
}

/// Counts the pipelines a title still has to record before its first list can be made, so that the
/// frontend can say once that the next start will make it.
class FirstList {
public:
    /// A start found too few of them and no list.
    void Wait(u64 title_id, u32 recorded) noexcept {
        title.store(title_id, std::memory_order_relaxed);
        ready.store(false, std::memory_order_relaxed);
        u32 more = 1;
        while (!WorthLearning(recorded + more, 0)) {
            ++more;
        }
        missing.store(more, std::memory_order_release);
    }
    /// This title has a list, or gets none.
    void Cancel() noexcept {
        missing.store(0, std::memory_order_relaxed);
        ready.store(false, std::memory_order_relaxed);
    }
    /// The game recorded one more graphics pipeline.
    void Recorded() noexcept {
        u32 left = missing.load(std::memory_order_acquire);
        while (left != 0 &&
               !missing.compare_exchange_weak(left, left - 1, std::memory_order_acq_rel)) {
        }
        if (left == 1) {
            ready.store(true, std::memory_order_release);
        }
    }
    /// The title whose next start makes its first list; said once, 0 when there is none.
    [[nodiscard]] u64 TakeReady() noexcept {
        return ready.exchange(false, std::memory_order_acq_rel)
                   ? title.load(std::memory_order_relaxed)
                   : 0;
    }

private:
    std::atomic<u64> title{};
    std::atomic<u32> missing{};
    std::atomic<bool> ready{};
};
[[nodiscard]] FirstList& GetFirstList();

/// The list for this title, made now when there is none yet or much more was recorded since. Empty
/// when there is none. FRITCHII_EMBER_PREDICT: 0 off, 1 (default) on, 2 makes it again now.
[[nodiscard]] std::filesystem::path EnsureList(u64 title_id, const std::filesystem::path& title_dir,
                                               const std::filesystem::path& cache_file,
                                               Options options, std::stop_token stop);

} // namespace VideoCommon::Nx2Predict
