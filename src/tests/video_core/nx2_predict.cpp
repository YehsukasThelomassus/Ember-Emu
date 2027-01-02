// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>

#include "common/cityhash.h"
#include "shader_recompiler/program_header.h"
#include "video_core/nx2_predict.h"
#include "video_core/nx2_recipe.h"
#include "video_core/renderer_vulkan/fixed_pipeline_state.h"

namespace {
using namespace VideoCommon::Nx2Predict;
using Shader::Stage;
namespace X = FileSys::Nx2ShaderExtract;

constexpr u32 Version = 54;

/// The numbers the reference values below were made with, by the Python scripts of tools/nx2-precompile.
struct Random {
    u64 x;
    u32 operator()(u32 n) {
        x = x * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<u32>((x >> 33) % n);
    }
};

template <typename T>
void Put(std::vector<u8>& out, const T& value) {
    const auto* const bytes = reinterpret_cast<const u8*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

u64 Hash(const std::vector<u8>& bytes) {
    return Common::CityHash64(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

State RandomState(Random& r) {
    State state{};
    u32 raw1 = 0x2F;
    raw1 |= r(3) << 24;
    raw1 |= r(2) << 8;
    raw1 |= r(2) << 28;
    u32 raw2 = 0x20;
    raw2 |= r(4) << 6;
    raw2 |= r(2) << 4;
    std::memcpy(state.data(), &raw1, 4);
    std::memcpy(state.data() + 4, &raw2, 4);
    state[8] = static_cast<u8>(r(3));
    state[9] = static_cast<u8>(r(2));
    u64 types = 0;
    for (u32 i = 0; i < 6; ++i) {
        types += u64{r(3)} << (2 * i);
    }
    std::memcpy(state.data() + 64, &types, 8);
    for (u32 i = 0; i < 3; ++i) {
        u32 attachment = 15 | r(2) << 30;
        attachment |= r(3) << 4;
        std::memcpy(state.data() + 80 + 4 * i, &attachment, 4);
    }
    return state;
}

ShaderSide Vertex(u32 h, u32 fine) {
    return {h, fmt::format("f{}", h % fine), fmt::format("c{}", h % 2), h * 7 & 63};
}
ShaderSide Pixel(u32 h, u32 fine, u32 kinds) {
    return {100 + h, fmt::format("p{}", h % fine), fmt::format("q{}", h % 3), h % kinds};
}

/// A program of one EXIT instruction; `mark` makes another program of it.
X::Program Program(X::Stage stage, u32 mark, std::string origin) {
    X::Program program{.stage = stage, .fingerprint = mark, .origin = std::move(origin)};
    constexpr std::array<u32, 4> Exit{0x0000794d, 0, 0x03800000, 0};
    program.control.resize(0x80);
    if (stage == X::Stage::Compute) {
        const u32 size = sizeof(Exit), local = mark * 16;
        const std::array<u32, 3> workgroup{8, 4, 1};
        std::memcpy(program.control.data() + 56, &size, 4);
        std::memcpy(program.control.data() + 0x58, workgroup.data(), 12);
        std::memcpy(program.control.data() + 0x68, &local, 4);
    } else {
        Shader::ProgramHeader header{};
        header.common0.sph_type.Assign(stage == X::Stage::Fragment ? 2 : 1);
        header.common0.version.Assign(3);
        header.common0.shader_type.Assign(stage == X::Stage::Fragment ? 5 : 1);
        header.common0.sass_version.Assign(3);
        program.code.resize(0x80);
        std::memcpy(program.code.data(), &header, sizeof(header));
        program.code[0x48] = static_cast<u8>(mark); // pixel: the render targets written
    }
    Put(program.code, Exit);
    return program;
}

Env Recorded(const X::Program& program, const std::vector<u64>& code) {
    Env env{.start = 0, .highest = static_cast<u32>((code.size() - 1) * 8), .viewport = 1};
    env.stage = VideoCommon::Nx2Recipe::StageOf(program.stage);
    env.code = {reinterpret_cast<const u8*>(code.data()), code.size() * 8};
    env.tail.assign(program.code.begin(), program.code.begin() + 0x50);
    return env;
}

std::vector<u8> Cache(const std::vector<std::pair<std::vector<Env>, std::vector<u8>>>& records) {
    std::vector<u8> out;
    for (const char c : std::string_view{"yuzucach"}) {
        out.push_back(static_cast<u8>(c));
    }
    Put(out, Version);
    for (const auto& [envs, key] : records) {
        Put(out, static_cast<u32>(envs.size()));
        for (const Env& env : envs) {
            const auto blob = env.Serialize();
            out.insert(out.end(), blob.begin(), blob.end());
        }
        out.insert(out.end(), key.begin(), key.end());
    }
    return out;
}

std::vector<u8> ReadFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
} // Anonymous namespace

TEST_CASE("Ember's shader list clears what the pipeline cache clears", "[nx2_predict]") {
    Random r{3};
    for (u32 i = 0; i < 200; ++i) {
        State state = RandomState(r);
        const u32 mask = r(64);
        if (i % 2 != 0) {
            state[0] &= ~u8{8}; // extended_dynamic_state_3_blend: blending is part of the key
        }
        Vulkan::FixedPipelineState expected;
        std::memset(&expected, 0, sizeof(expected));
        std::memcpy(static_cast<void*>(&expected), state.data(), state.size());
        REQUIRE(expected.dynamic_vertex_input != 0);
        // With dynamic blending the key ends before the attachments, which nothing reads then.
        REQUIRE(expected.Size() == (i % 2 != 0 ? StateSize : StateSize - 32));
        expected.CanonicalizeNative(mask);
        const State canonical = Canonical(state, mask);
        REQUIRE(std::memcmp(&expected, canonical.data(), expected.Size()) == 0);
    }
}

TEST_CASE("Ember's shader list guesses the states the original scripts guess", "[nx2_predict]") {
    Random r{7};
    StateModel model;
    std::vector<u8> bytes;
    for (u32 i = 0; i < 160; ++i) {
        const auto vertex = Vertex(r(12), 5);
        const auto pixel = Pixel(r(14), 6, 4);
        const State state = Canonical(RandomState(r), vertex.mask);
        Put(bytes, state);
        model.Add(vertex, pixel, state);
    }
    CHECK(Hash(bytes) == 0x465474f4546cd6deULL);
    bytes.clear();
    for (u32 h = 0; h < 20; ++h) {
        for (u32 p = 0; p < 20; ++p) {
            for (const State& state : model.Candidates(Vertex(h, 7), Pixel(p, 8, 5), 6)) {
                Put(bytes, state);
            }
        }
    }
    CHECK(bytes.size() == 2400 * StateSize);
    CHECK(Hash(bytes) == 0xba83616c0ec0e675ULL);

    // The reference goes on with the same numbers: pointer states of compute programs.
    std::map<u32, std::vector<Env>> programs;
    for (u32 p = 0; p < 12; ++p) {
        const u32 count = 1 + r(4);
        for (u32 e = 0; e < count; ++e) {
            Env env{.stage = Stage::Compute};
            std::array<bool, 4> null{};
            for (bool& n : null) {
                n = r(3) == 0;
            }
            std::map<u64, u8> pointers;
            for (u32 i = 0; i < 8; ++i) {
                if ((p * 37 >> i & 1) != 0) {
                    continue;
                }
                const u64 key = u64{1} << 32 | i * 16;
                const bool n = null[i / 2];
                pointers[key] = n ? 0 : 1;
                env.cbuf_values.emplace_back(key, n ? 0 : 5);
                env.cbuf_values.emplace_back(key + 4, n ? 0 : 1);
            }
            for (u32 i = 0; i < 2; ++i) {
                const u64 holder = u64{1} << 32 | i * 16;
                if (const auto it = pointers.find(holder); it != pointers.end()) {
                    pointers[u64{1} << 63 | u64{1} << 40 | holder] = it->second;
                }
            }
            env.pointers.assign(pointers.begin(), pointers.end());
            programs[p].push_back(std::move(env));
        }
    }
    PointerStates states;
    for (const auto& [p, envs] : programs) {
        states.Learn(envs);
    }
    states.Finish();
    bytes.clear();
    u32 count = 0;
    for (const auto& [p, envs] : programs) {
        for (const Env& env : states.StatesOf(envs)) {
            Put(bytes, static_cast<u32>(env.pointers.size()));
            for (const auto& [key, answer] : env.pointers) {
                Put(bytes, key);
                Put(bytes, answer);
            }
            ++count;
        }
    }
    CHECK(count == 35);
    CHECK(Hash(bytes) == 0xd5cf6a284b823259ULL);
}

TEST_CASE("Ember's shader list is made again when enough more was played", "[nx2_predict]") {
    STATIC_REQUIRE_FALSE(WorthLearning(0, 0));
    STATIC_REQUIRE_FALSE(WorthLearning(299, 0));
    STATIC_REQUIRE(WorthLearning(300, 0));
    STATIC_REQUIRE_FALSE(WorthLearning(900, 300));
    STATIC_REQUIRE(WorthLearning(1300, 300));
    STATIC_REQUIRE_FALSE(WorthLearning(9000, 5000));
    STATIC_REQUIRE(WorthLearning(10000, 5000));
}

TEST_CASE("Ember's shader list holds what was drawn and what the game can draw", "[nx2_predict]") {
    X::Result game;
    const std::string archive = "/RomFS/shaders/a.bnsh#BNSH@0";
    game.programs = {
        Program(X::Stage::Vertex, 0, archive + "#var0"),
        Program(X::Stage::Fragment, 0xF, archive + "#var0"),
        Program(X::Stage::Fragment, 0x0, archive + "#var1"),
        Program(X::Stage::Compute, 1, "/RomFS/shaders/c.bnsh#BNSH@0#var0"),
    };
    game.variations = {{archive + "#var0", {0, 1}}, {archive + "#var1", {0, 2}}};

    std::vector<std::vector<u64>> codes;
    std::vector<u64> hashes;
    for (const auto& program : game.programs) {
        std::string error;
        const auto lowered = VideoCommon::Nx2Recipe::Lower(
            VideoCommon::Nx2Recipe::StageOf(program.stage), program.control, program.code, error);
        INFO(error);
        REQUIRE(lowered);
        codes.push_back(lowered->code);
        hashes.push_back(lowered->hash);
    }
    REQUIRE(hashes[1] != hashes[2]);

    Random r{11};
    const State state = Canonical(RandomState(r), 0);
    std::vector<u8> key(GraphicsKeySize);
    std::memcpy(key.data() + 8, &hashes[0], 8);
    std::memcpy(key.data() + 40, &hashes[1], 8);
    std::memcpy(key.data() + 48, state.data(), StateSize);
    auto cache = Cache({{{Recorded(game.programs[0], codes[0]), Recorded(game.programs[1], codes[1])},
                         key}});
    CHECK(CountGraphics(cache, Version) == 1);
    CHECK(CountGraphics(cache, Version + 1) == 0);
    // Half a record at the end (Ember closed while writing it) costs that record only.
    const auto whole = cache.size();
    cache.insert(cache.end(), cache.begin() + 12, cache.begin() + 200);
    REQUIRE(ReadCache(cache, Version).size() == 1);
    CHECK(ReadCache(cache, Version)[0].envs[0].Hash() == hashes[0]);
    CHECK(ReadCache({cache.data(), whole - 1}, Version).empty());

    const auto folder = std::filesystem::temp_directory_path() / "ember_nx2_predict_test";
    std::filesystem::create_directories(folder);
    const auto path = folder / "list.nx2prep";
    Options options{.cache_version = Version, .threads = 2, .running = folder / "running"};
    Report report;
    REQUIRE(Build(game, cache, options, path, report, {}));
    CHECK(report.recorded == 1);
    CHECK(report.predicted == 1); // the other pixel program, in the one known state
    CHECK(report.compute == 1);
    CHECK(report.programs_failed == 0);
    CHECK(report.records == 3);

    const auto list = ReadFile(path);
    CHECK(std::distance(std::filesystem::directory_iterator{folder}, {}) == 1);
    std::filesystem::remove_all(folder);
    REQUIRE(list.size() == report.bytes);
    REQUIRE(std::memcmp(list.data(), "NX2PREP1", 8) == 0);
    u32 env_count{}, record_count{};
    std::memcpy(&env_count, list.data() + 12, 4);
    std::memcpy(&record_count, list.data() + 16, 4);
    REQUIRE(env_count == report.environments);
    REQUIRE(record_count == 3);
    // Every record, as the pipeline cache would store it.
    std::vector<u8> again{cache.begin(), cache.begin() + 12};
    size_t at = 24 + env_count * size_t{16};
    for (u32 i = 0; i < record_count; ++i) {
        const u8 kind = list[at], envs = list[at + 1];
        Put(again, u32{envs});
        for (u32 e = 0; e < envs; ++e) {
            u32 id{};
            std::memcpy(&id, list.data() + at + 4 + e * 4, 4);
            REQUIRE(id < env_count);
            std::array<u64, 2> place{};
            std::memcpy(place.data(), list.data() + 24 + id * size_t{16}, 16);
            REQUIRE(place[0] + place[1] <= list.size());
            again.insert(again.end(), list.begin() + place[0], list.begin() + place[0] + place[1]);
        }
        at += 4 + envs * size_t{4};
        const size_t size = kind == 1 ? ComputeKeySize : GraphicsKeySize;
        again.insert(again.end(), list.begin() + at, list.begin() + at + size);
        at += size;
    }
    const auto records = ReadCache(again, Version);
    REQUIRE(records.size() == 3);
    CHECK(records[0].key == key);
    std::map<Stage, u32> predicted;
    for (const Record& record : records) {
        for (const Env& env : record.envs) {
            const size_t slot = env.stage == Stage::Compute ? 0 : env.stage == Stage::Fragment ? 5 : 1;
            u64 hash{};
            std::memcpy(&hash, record.key.data() + slot * 8, 8);
            CHECK(hash == env.Hash());
            ++predicted[env.stage];
            if (env.stage == Stage::Compute) {
                // Hash, shared memory, workgroup.
                std::array<u32, 4> words{};
                std::memcpy(words.data(), record.key.data() + 8, 16);
                CHECK(words == std::array<u32, 4>{0, 8, 4, 1});
            }
        }
        if (!record.IsCompute()) {
            CHECK(std::memcmp(record.key.data() + 48, state.data(), StateSize) == 0);
        }
    }
    CHECK(predicted == std::map<Stage, u32>{
                           {Stage::VertexB, 2}, {Stage::Fragment, 2}, {Stage::Compute, 1}});
}

TEST_CASE("Ember's shader list starts with the best guess for every pair", "[nx2_predict]") {
    X::Result game;
    const std::string archive = "/RomFS/shaders/a.bnsh#BNSH@0";
    game.programs = {
        Program(X::Stage::Vertex, 0, archive + "#var0"),
        Program(X::Stage::Fragment, 0xF, archive + "#var0"),
        Program(X::Stage::Fragment, 0x0, archive + "#var1"),
        Program(X::Stage::Fragment, 0x3, archive + "#var2"),
    };
    game.variations = {{archive + "#var0", {0, 1}}, {archive + "#var1", {0, 2}},
                       {archive + "#var2", {0, 3}}};
    std::vector<std::vector<u64>> codes;
    std::vector<u64> hashes;
    for (const auto& program : game.programs) {
        std::string error;
        const auto lowered = VideoCommon::Nx2Recipe::Lower(
            VideoCommon::Nx2Recipe::StageOf(program.stage), program.control, program.code, error);
        REQUIRE(lowered);
        codes.push_back(lowered->code);
        hashes.push_back(lowered->hash);
    }
    // One pair drawn in two states: four guesses for each of the other two pairs.
    Random r{11};
    std::vector<std::pair<std::vector<Env>, std::vector<u8>>> drawn;
    for (int i = 0; i < 2; ++i) {
        const State state = Canonical(RandomState(r), 0);
        std::vector<u8> key(GraphicsKeySize);
        std::memcpy(key.data() + 8, &hashes[0], 8);
        std::memcpy(key.data() + 40, &hashes[1], 8);
        std::memcpy(key.data() + 48, state.data(), StateSize);
        drawn.push_back({{Recorded(game.programs[0], codes[0]), Recorded(game.programs[1], codes[1])},
                         key});
    }
    const auto folder = std::filesystem::temp_directory_path() / "ember_nx2_predict_order_test";
    std::filesystem::create_directories(folder);
    const auto path = folder / "list.nx2prep";
    Report report;
    REQUIRE(Build(game, Cache(drawn), {.cache_version = Version, .running = folder / "running"}, path,
                  report, {}));
    const auto list = ReadFile(path);
    std::filesystem::remove_all(folder);
    u32 env_count{}, record_count{};
    std::memcpy(&env_count, list.data() + 12, 4);
    std::memcpy(&record_count, list.data() + 16, 4);
    std::vector<u64> pixels; // the guessed pairs, in the list's order
    size_t at = 24 + env_count * size_t{16};
    for (u32 i = 0; i < record_count; ++i) {
        const size_t key = at + 4 + list[at + 1] * size_t{4};
        u64 pixel{};
        std::memcpy(&pixel, list.data() + key + 40, 8);
        if (pixel != hashes[1]) {
            pixels.push_back(pixel);
        }
        at = key + GraphicsKeySize;
    }
    REQUIRE(pixels.size() == 8);
    for (size_t i = 0; i < pixels.size(); i += 2) {
        CHECK(pixels[i] != pixels[i + 1]);
    }
}

TEST_CASE("The player hears once that the first shader list can be made", "[nx2_predict]") {
    FirstList first;
    constexpr u64 Title = 0x0123;
    first.Recorded();
    CHECK(first.TakeReady() == 0); // nobody waits for it

    first.Wait(Title, 298);
    first.Recorded();
    CHECK(first.TakeReady() == 0);
    first.Recorded();
    CHECK(first.TakeReady() == Title);
    first.Recorded();
    CHECK(first.TakeReady() == 0); // said once

    // Another title that has its list already
    first.Wait(Title, 299);
    first.Recorded();
    first.Cancel();
    first.Recorded();
    CHECK(first.TakeReady() == 0);
    CHECK(WorthLearning(300, 0));
    CHECK_FALSE(WorthLearning(299, 0));
}
