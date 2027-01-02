// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video_core/nx2_predict.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <unordered_set>

#include <fmt/format.h>

#include "common/cityhash.h"
#include "common/logging.h"
#include "common/memory_detect.h"
#include "shader_recompiler/environment.h"
#include "shader_recompiler/frontend/ampere/program_address_map.h"
#include "shader_recompiler/frontend/maxwell/control_flow.h"
#include "shader_recompiler/frontend/maxwell/translate_program.h"
#include "shader_recompiler/object_pool.h"
#include "video_core/nx2_precompile.h"
#include "video_core/nx2_recipe.h"

namespace VideoCommon::Nx2Predict {
namespace {

using Shader::Stage;
namespace X = FileSys::Nx2ShaderExtract;
using Bytes = std::span<const u8>;

constexpr size_t HeaderSize = 76;
constexpr size_t SphSize = sizeof(Shader::ProgramHeader);
constexpr u64 Indirect = u64{1} << 63;
constexpr u64 HolderMask = (u64{1} << 40) - 1;
/// A value no translation reads: the host properties an environment was made with.
constexpr u64 ReadPropertiesKey = u64{0xFFFFFFFF} << 32;
constexpr u32 TransformFeedbackBit = 1U << 6;
constexpr u32 ListFormat = 2; ///< raise it when the same input gives another list

template <typename T>
T Load(Bytes bytes, size_t offset) {
    if (offset > bytes.size() || sizeof(T) > bytes.size() - offset) {
        throw std::runtime_error("truncated");
    }
    T value;
    std::memcpy(&value, bytes.data() + offset, sizeof(T));
    return value;
}

template <typename T>
void Put(std::vector<u8>& out, const T& value) {
    const auto* const bytes = reinterpret_cast<const u8*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

template <typename T>
void Put(std::string& out, const T& value) {
    out.append(reinterpret_cast<const char*>(&value), sizeof(T));
}

template <typename T>
T Take(std::string_view& text) {
    T value;
    std::memcpy(&value, text.data(), sizeof(T));
    text.remove_prefix(sizeof(T));
    return value;
}

struct Counts {
    u64 code, types, formats, cbufs, pointers, replacements;
};

/// The size of the environment at `offset`, checked against the file.
size_t EnvEnd(Bytes bytes, size_t offset, Stage& stage) {
    const auto n = Load<Counts>(bytes, offset);
    const u32 stage_word = Load<u32>(bytes, offset + 72);
    constexpr u64 Limit = 1'000'000;
    if (stage_word > static_cast<u32>(Stage::Mesh) || n.code > (u64{64} << 20) || n.code % 8 != 0 ||
        std::max({n.types, n.formats, n.cbufs, n.pointers, n.replacements}) > Limit) {
        throw std::runtime_error("bad environment");
    }
    stage = static_cast<Stage>(stage_word);
    u64 tail = stage == Stage::Compute ? 16 : SphSize;
    if (stage == Stage::Geometry) {
        tail += 32;
    } else if (stage == Stage::Task || stage == Stage::Mesh) {
        tail += 12 + SphSize;
    }
    const u64 size = HeaderSize + n.code + (n.types + n.formats) * 8 +
                     (n.cbufs + n.replacements) * 12 + n.pointers * 9 + tail;
    if (size > bytes.size() - offset) {
        throw std::runtime_error("truncated");
    }
    return offset + static_cast<size_t>(size);
}

Env ParseEnv(Bytes bytes, size_t offset, size_t end) {
    const auto n = Load<Counts>(bytes, offset);
    Env env;
    env.local_memory = Load<u32>(bytes, offset + 48);
    env.texture_bound = Load<u32>(bytes, offset + 52);
    env.start = Load<u32>(bytes, offset + 56);
    env.lowest = Load<u32>(bytes, offset + 60);
    env.highest = Load<u32>(bytes, offset + 64);
    env.viewport = Load<u32>(bytes, offset + 68);
    env.stage = static_cast<Stage>(Load<u32>(bytes, offset + 72));
    size_t at = offset + HeaderSize;
    env.code = bytes.subspan(at, n.code);
    at += n.code;
    const auto table = [&]<typename K, typename V>(std::vector<std::pair<K, V>>& out, u64 count) {
        out.reserve(count);
        for (u64 i = 0; i < count; ++i, at += sizeof(K) + sizeof(V)) {
            out.emplace_back(Load<K>(bytes, at), Load<V>(bytes, at + sizeof(K)));
        }
    };
    table(env.texture_types, n.types);
    table(env.texture_formats, n.formats);
    table(env.cbuf_values, n.cbufs);
    table(env.pointers, n.pointers);
    table(env.replacements, n.replacements);
    env.tail.assign(bytes.begin() + at, bytes.begin() + end);
    return env;
}

/// Calls `each` with every record's first stage, environments [begin, end) and key.
template <typename F>
void WalkCache(Bytes bytes, u32 cache_version, F&& each) {
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "yuzucach", 8) != 0 ||
        Load<u32>(bytes, 8) != cache_version) {
        return;
    }
    size_t at = 12;
    std::vector<std::pair<size_t, size_t>> envs;
    while (at < bytes.size()) {
        try {
            const u32 count = Load<u32>(bytes, at);
            at += 4;
            if (count == 0 || count > 6) {
                return;
            }
            envs.clear();
            Stage first{};
            for (u32 i = 0; i < count; ++i) {
                Stage stage{};
                const size_t end = EnvEnd(bytes, at, stage);
                first = i == 0 ? stage : first;
                envs.emplace_back(at, end);
                at = end;
            }
            const size_t key = first == Stage::Compute ? ComputeKeySize : GraphicsKeySize;
            if (key > bytes.size() - at) {
                return;
            }
            each(first, envs, bytes.subspan(at, key));
            at += key;
        } catch (const std::runtime_error&) {
            return;
        }
    }
}

u32 Word(const State& state, size_t offset) {
    u32 value;
    std::memcpy(&value, state.data() + offset, sizeof(value));
    return value;
}

/// The state's parts (tools/nx2-precompile/py/statefields.py): vertex, attribute types, targets,
/// scene. Join puts them together again.
struct Parts {
    std::string topology, attributes, targets, scene;
};

Parts Split(const State& state) {
    const auto bytes = [&](size_t begin, size_t end) {
        return std::string{reinterpret_cast<const char*>(state.data()) + begin, end - begin};
    };
    const u32 raw1 = Word(state, 0), raw2 = Word(state, 4);
    Parts parts;
    Put(parts.topology, raw1 & 0x0F0FFFC0);
    Put(parts.topology, Word(state, 28));
    parts.attributes = bytes(64, 72);
    Put(parts.targets, raw1 & 0xF0200000);
    Put(parts.targets, raw2 & 0x000187FE);
    Put(parts.targets, Word(state, 24));
    parts.targets += bytes(8, 16) + bytes(80, 112);
    Put(parts.scene, raw1 & 0x0010003F);
    Put(parts.scene, raw2 & 0xFFFE7801);
    parts.scene += bytes(16, 24) + bytes(32, 64) + bytes(72, 80);
    return parts;
}

State Join(std::string_view topology, std::string_view attributes, std::string_view targets,
           std::string_view scene) {
    State state{};
    const auto put = [&state](size_t offset, const auto& value) {
        std::memcpy(state.data() + offset, &value, sizeof(value));
    };
    const auto copy = [&state](size_t offset, std::string_view& from, size_t size) {
        std::memcpy(state.data() + offset, from.data(), size);
        from.remove_prefix(size);
    };
    u32 raw1 = Take<u32>(topology);
    put(28, Take<u32>(topology));
    raw1 |= Take<u32>(targets);
    u32 raw2 = Take<u32>(targets);
    put(24, Take<u32>(targets));
    copy(8, targets, 8);
    copy(80, targets, 32);
    raw1 |= Take<u32>(scene);
    raw2 |= Take<u32>(scene);
    copy(16, scene, 8);
    copy(32, scene, 32);
    copy(72, scene, 8);
    copy(64, attributes, 8);
    put(0, raw1);
    put(4, raw2);
    return state;
}

std::string HashText(u64 hash) {
    std::string text;
    Put(text, hash);
    return text;
}

/// Storage pointer answers that hold for most recorded programs, where they are "no pointer".
class PointerPriors {
public:
    void Learn(const Env& env, u64 hash) {
        for (const auto& [key, answer] : env.pointers) {
            if (seen.emplace(static_cast<u32>(env.stage), hash, key).second) {
                auto& [no, yes, first] = votes[{static_cast<u32>(env.stage), key}];
                if (no + yes == 0) {
                    first = answer;
                }
                ++(answer ? yes : no);
            }
        }
    }
    [[nodiscard]] bool Answer(Stage stage, u64 key) const {
        const auto it = votes.find({static_cast<u32>(stage), key});
        if (it == votes.end()) {
            return true;
        }
        const auto& [no, yes, first] = it->second;
        return no == yes ? first != 0 : yes > no;
    }

private:
    std::set<std::tuple<u32, u64, u64>> seen;
    std::map<std::pair<u32, u64>, std::tuple<u32, u32, u8>> votes;
};

struct MeshState {
    std::array<u32, 3> registers{};
    std::array<u8, SphSize> header{};
};

/// Answers every question the translator asks from the program alone, and writes the answers down
/// as GenericEnvironment does (OracleEnvironment of tools/nx2-precompile/main.cpp).
class Oracle final : public Shader::Environment {
public:
    Oracle(const X::Program& program_, const Nx2Recipe::Lowered& lowered,
           const PointerPriors& priors_, const MeshState* mesh)
        : program{program_}, priors{priors_}, code{lowered.code} {
        stage = Nx2Recipe::StageOf(program.stage);
        is_proprietary_driver = true;
        high = static_cast<u32>((code.size() - 1) * sizeof(u64));
        const Bytes control{program.control};
        if (stage == Stage::Compute) {
            start_address = SphSize;
            if (control.size() >= 0x68) {
                workgroup = {Load<u32>(control, 0x58), Load<u32>(control, 0x5c),
                             Load<u32>(control, 0x60)};
                shared_memory = (Load<u32>(control, 0x64) + 255) / 256 * 256;
            }
            local_memory = control.size() >= 0x6c ? Load<u32>(control, 0x68) : 0;
        } else {
            start_address = 0;
            std::memcpy(&sph, program.code.data(), SphSize);
            local_memory = static_cast<u32>(sph.LocalMemorySize() +
                                            sph.common3.shader_local_memory_crs_size);
        }
        texture_bound = lowered.texture_bound != ~0U ? lowered.texture_bound : 2;
        if (control.size() >= 0x48) {
            const u32 begin = Load<u32>(control, 0x40), end = Load<u32>(control, 0x44);
            if (begin <= end && end <= program.code.size()) {
                constants = Bytes{program.code}.subspan(begin, end - begin);
            }
        }
        if (mesh) {
            // A task environment records the registers and no geometry header.
            mesh_registers = mesh->registers;
            if (stage == Stage::Mesh) {
                std::memcpy(&mesh_primitive_header, mesh->header.data(), SphSize);
            }
        }
    }

    u64 ReadInstruction(u32 address) override {
        if (address > high || address % 8 != 0) {
            throw std::runtime_error("instruction outside the program");
        }
        return code[address / 8];
    }
    u32 TranslateProgramAddress(u32 address) const override {
        if (const auto result = Shader::Ampere::NativeProgramAddress(code, address)) {
            return *result;
        }
        throw std::runtime_error("bad indirect branch target");
    }
    bool IsNativeProgram() const override {
        return true;
    }
    bool HasNativeInstructions() const override {
        return true;
    }
    bool IsCbufStorageBufferPointer(u32 bank, u32 offset) override {
        const u64 key = (u64{bank} << 32) | offset;
        if (const auto it = pointers.find(key); it != pointers.end()) {
            return it->second != 0;
        }
        static_cast<void>(ReadCbufValue(bank, offset));
        static_cast<void>(ReadCbufValue(bank, offset + 4));
        return pointers.emplace(key, priors.Answer(stage, key) ? u8{1} : u8{0}).first->second != 0;
    }
    bool IsCbufIndirectStorageBufferPointer(u32 bank, u32 offset, u32 indirect) override {
        const u64 key = Indirect | (u64{indirect & 0x3fffff} << 40) | (u64{bank} << 32) | offset;
        if (const auto it = pointers.find(key); it != pointers.end()) {
            return it->second != 0;
        }
        const bool answer =
            IsCbufStorageBufferPointer(bank, offset) && priors.Answer(stage, key);
        return pointers.emplace(key, answer ? u8{1} : u8{0}).first->second != 0;
    }
    u32 ReadCbufValue(u32 bank, u32 offset) override {
        const u64 key = (u64{bank} << 32) | offset;
        if (const auto it = cbuf_values.find(key); it != cbuf_values.end()) {
            return it->second;
        }
        u32 value = 0;
        if (bank == 1) {
            // The program's own constants.
            if (offset % 4 == 0 && offset + u64{4} <= constants.size()) {
                value = Load<u32>(constants, offset);
            }
        } else {
            // Another number for each word: handles and addresses whose value no translation uses.
            value = next_token++ & 0xfffff;
            token_slot.emplace(value, key);
        }
        cbuf_values.emplace(key, value);
        return value;
    }
    Shader::TextureType ReadTextureType(u32 handle) override {
        if (const auto it = texture_types.find(handle); it != texture_types.end()) {
            return it->second;
        }
        auto type = Shader::TextureType::Color2D;
        if (const auto slot = token_slot.find(handle & 0xfffff); slot != token_slot.end()) {
            if (const auto it = slot_types.find(slot->second); it != slot_types.end()) {
                type = it->second;
            }
        }
        texture_types.emplace(handle, type);
        return type;
    }
    Shader::TexturePixelFormat ReadTexturePixelFormat(u32 handle) override {
        return texture_formats.try_emplace(handle, Shader::TexturePixelFormat::A8B8G8R8_UNORM)
            .first->second;
    }
    bool IsTexturePixelFormatInteger(u32 handle) override {
        static_cast<void>(ReadTexturePixelFormat(handle));
        return false;
    }
    u32 ReadViewportTransformState() override {
        return 1;
    }
    u32 TextureBoundBuffer() const override {
        return texture_bound;
    }
    u32 LocalMemorySize() const override {
        return local_memory;
    }
    u32 SharedMemorySize() const override {
        return shared_memory;
    }
    std::array<u32, 3> WorkgroupSize() const override {
        return workgroup;
    }
    bool HasHLEMacroState() const override {
        return false;
    }
    std::optional<Shader::ReplaceConstant> GetReplaceConstBuffer(u32, u32) override {
        return std::nullopt;
    }
    void Dump(u64, u64) override {}

    [[nodiscard]] std::vector<u8> Serialize() const {
        Env env;
        env.local_memory = local_memory;
        env.texture_bound = texture_bound;
        env.start = start_address;
        env.highest = high;
        env.viewport = 1;
        env.stage = stage;
        env.code = Bytes{reinterpret_cast<const u8*>(code.data()), code.size() * sizeof(u64)};
        for (const auto& [handle, type] : texture_types) {
            env.texture_types.emplace_back(handle, static_cast<u32>(type));
        }
        for (const auto& [handle, format] : texture_formats) {
            env.texture_formats.emplace_back(handle, static_cast<u32>(format));
        }
        env.cbuf_values.assign(cbuf_values.begin(), cbuf_values.end());
        env.pointers.assign(pointers.begin(), pointers.end());
        if (stage == Stage::Compute) {
            Put(env.tail, workgroup);
            Put(env.tail, shared_memory);
        } else {
            Put(env.tail, sph);
            if (stage == Stage::Task || stage == Stage::Mesh) {
                Put(env.tail, mesh_registers);
                Put(env.tail, mesh_primitive_header);
            }
        }
        return env.Serialize();
    }

    /// Texture types the program's own instructions give a slot.
    std::map<u64, Shader::TextureType> slot_types;

private:
    const X::Program& program;
    const PointerPriors& priors;
    const std::vector<u64>& code;
    Bytes constants;
    std::map<u32, Shader::TextureType> texture_types;
    std::map<u32, Shader::TexturePixelFormat> texture_formats;
    std::map<u64, u32> cbuf_values;
    std::map<u64, u8> pointers;
    std::unordered_map<u32, u64> token_slot;
    u32 high{}, local_memory{}, shared_memory{}, texture_bound{2}, next_token{1};
    std::array<u32, 3> workgroup{1, 1, 1};
};

std::map<u64, Shader::TextureType> Translate(Oracle& env, const Shader::HostTranslateInfo& host) {
    Shader::ObjectPool<Shader::Maxwell::Flow::Block> flow_pool;
    Shader::ObjectPool<Shader::IR::Inst> inst_pool;
    Shader::ObjectPool<Shader::IR::Block> block_pool;
    const u32 entry = env.ShaderStage() == Stage::Compute
                          ? env.StartAddress()
                          : static_cast<u32>(env.StartAddress() + SphSize);
    Shader::Maxwell::Flow::CFG cfg{env, flow_pool, Shader::Maxwell::Location{entry}, false};
    const auto program = Shader::Maxwell::TranslateProgram(inst_pool, block_pool, env, cfg, host);
    std::map<u64, Shader::TextureType> types;
    for (const auto& desc : program.info.texture_descriptors) {
        if (desc.type != Shader::TextureType::Color2D && desc.handle_program == ~0U) {
            types.emplace((u64{desc.cbuf_index} << 32) | desc.cbuf_offset, desc.type);
        }
    }
    return types;
}

/// The oracle environment of a program. The second translation answers size queries on a slot with
/// the type the program samples it with.
std::vector<u8> OracleEnvironment(const X::Program& program, const Nx2Recipe::Lowered& lowered,
                                  const PointerPriors& priors,
                                  const Shader::HostTranslateInfo& host,
                                  const MeshState* mesh = nullptr) {
    Oracle first{program, lowered, priors, mesh};
    auto types = Translate(first, host);
    if (types.empty()) {
        return first.Serialize();
    }
    Oracle second{program, lowered, priors, mesh};
    second.slot_types = std::move(types);
    static_cast<void>(Translate(second, host));
    return second.Serialize();
}

/// The mesh state of a draw with this program (DeriveMeshState of the tool's main.cpp).
MeshState MeshStateOf(const X::Program& mesh, u32 lines) {
    MeshState state;
    const Bytes control{mesh.control};
    const u32 threads = Load<u16>(control, 0x58);
    const u32 vertices = Load<u16>(control, 0x60), primitives = Load<u16>(control, 0x62);
    state.registers = {4U | (vertices << 4) | (primitives << 13), threads << 20,
                       0x20U | (lines << 12) | (lines << 22)};
    if (control.size() > 0x68 && (control[0x68] & 0x80) != 0) {
        const u32 at = Load<u32>(control, 0x64);
        if (at + u64{SphSize} <= mesh.code.size()) {
            std::memcpy(state.header.data(), mesh.code.data() + at, SphSize);
        }
    }
    return state;
}

u64 MeshStateHash(const MeshState& state) {
    std::array<u32, 3 + SphSize / 4> words{state.registers[0], state.registers[1],
                                           state.registers[2]};
    std::memcpy(words.data() + 3, state.header.data(), SphSize);
    return Common::CityHash64(reinterpret_cast<const char*>(words.data()), sizeof(words)) | 1;
}

/// What each worker is translating, in a file that outlives a crash: a program that ends Ember is
/// left out the next time.
class RunningNote {
public:
    RunningNote(const std::filesystem::path& path_, unsigned slots) : path{path_} {
        if (!path.empty()) {
            file.open(path, std::ios::binary | std::ios::trunc);
            const std::vector<u64> empty(slots);
            file.write(reinterpret_cast<const char*>(empty.data()),
                       static_cast<std::streamsize>(slots * sizeof(u64)));
            file.flush();
        }
    }
    ~RunningNote() {
        if (!path.empty()) {
            file.close();
            std::error_code error;
            std::filesystem::remove(path, error);
        }
    }
    void Set(unsigned slot, u64 fingerprint) {
        if (!path.empty()) {
            std::scoped_lock lock{mutex};
            file.seekp(static_cast<std::streamoff>(slot * sizeof(u64)));
            file.write(reinterpret_cast<const char*>(&fingerprint), sizeof(fingerprint));
            file.flush();
        }
    }

private:
    std::filesystem::path path;
    std::mutex mutex;
    std::ofstream file;
};

/// Environments go to a file of their own while the list is made (Ocarina of Time: over 1 GB).
class ListWriter {
public:
    explicit ListWriter(const std::filesystem::path& out) : path{out} {
        environments_path = path;
        environments_path += ".env.tmp";
        environments.open(environments_path, std::ios::binary | std::ios::trunc);
    }
    ~ListWriter() {
        environments.close();
        std::error_code error;
        std::filesystem::remove(environments_path, error);
    }

    u32 Environment(Bytes blob) {
        const auto digest = Digest(blob);
        std::scoped_lock lock{mutex};
        const auto [it, added] = ids.try_emplace(digest, static_cast<u32>(places.size()));
        if (added) {
            places.emplace_back(size, blob.size());
            environments.write(reinterpret_cast<const char*>(blob.data()),
                               static_cast<std::streamsize>(blob.size()));
            size += blob.size();
        }
        return it->second;
    }

    /// False for a key the list has (graphics), or a key with this environment (compute).
    bool Add(u8 kind, std::span<const u32> env_ids, Bytes key) {
        std::vector<u8> name{key.begin(), key.end()};
        if (kind == 1) {
            Put(name, env_ids.front());
        }
        if (!keys.insert(Digest(name)).second) {
            return false;
        }
        records.push_back(kind);
        records.push_back(static_cast<u8>(env_ids.size()));
        Put(records, u16{0});
        for (const u32 id : env_ids) {
            Put(records, id);
        }
        records.insert(records.end(), key.begin(), key.end());
        ++record_count;
        return true;
    }

    bool Finish(u32 cache_version, Report& report) {
        environments.close();
        if (!environments || record_count == 0) {
            return false;
        }
        std::vector<u8> head;
        for (const char c : std::string_view{"NX2PREP1"}) {
            head.push_back(static_cast<u8>(c));
        }
        Put(head, cache_version);
        Put(head, static_cast<u32>(places.size()));
        Put(head, record_count);
        Put(head, u32{0});
        const u64 begin = head.size() + places.size() * 16 + records.size();
        for (const auto& [offset, length] : places) {
            Put(head, begin + offset);
            Put(head, length);
        }
        auto temporary = path;
        temporary += ".tmp";
        std::error_code error;
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            file.write(reinterpret_cast<const char*>(head.data()),
                       static_cast<std::streamsize>(head.size()));
            file.write(reinterpret_cast<const char*>(records.data()),
                       static_cast<std::streamsize>(records.size()));
            std::ifstream from(environments_path, std::ios::binary);
            file << from.rdbuf();
            file.close();
            if (!file || std::filesystem::file_size(temporary, error) != begin + size) {
                std::filesystem::remove(temporary, error);
                return false;
            }
        }
        std::filesystem::rename(temporary, path, error);
        if (error) {
            std::filesystem::remove(temporary, error);
            return false;
        }
        report.environments = static_cast<u32>(places.size());
        report.records = record_count;
        report.bytes = begin + size;
        return true;
    }

private:
    struct DigestHash {
        size_t operator()(const std::pair<u64, u64>& value) const noexcept {
            return static_cast<size_t>(value.first);
        }
    };
    static std::pair<u64, u64> Digest(Bytes bytes) {
        const auto hash =
            Common::CityHash128(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return {hash[0], hash[1]};
    }

    std::filesystem::path path, environments_path;
    std::ofstream environments;
    std::mutex mutex;
    std::unordered_map<std::pair<u64, u64>, u32, DigestHash> ids;
    std::unordered_set<std::pair<u64, u64>, DigestHash> keys;
    std::vector<std::pair<u64, u64>> places;
    std::vector<u8> records;
    u64 size{};
    u32 record_count{};
};

/// Runs body(worker, index) for every index; stops early on request.
template <typename F>
void Parallel(size_t count, const Options& options, std::stop_token stop, F&& body) {
    std::atomic<size_t> next{0};
    std::vector<std::jthread> pool;
    for (unsigned worker = 0; worker < std::max(1U, options.threads); ++worker) {
        pool.emplace_back([&, worker] {
            while (!stop.stop_requested() && next.load() < count) {
                if (options.may_work && !options.may_work(worker)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds{100});
                    continue;
                }
                if (const size_t i = next.fetch_add(1); i < count) {
                    body(worker, i);
                }
            }
        });
    }
}

std::string WithoutVariation(const std::string& origin) {
    return origin.substr(0, origin.find("#var"));
}
std::string FileOf(const std::string& origin) {
    return origin.substr(0, origin.find('#'));
}

/// A path with each run of digits as '#', and the digits' values.
std::pair<std::string, std::vector<u64>> Unnumbered(const std::string& path) {
    std::pair<std::string, std::vector<u64>> result;
    bool digits = false;
    for (const char c : path) {
        if (c >= '0' && c <= '9') {
            if (!digits) {
                result.first += '#';
                result.second.push_back(0);
            }
            result.second.back() = result.second.back() * 10 + static_cast<u64>(c - '0');
            digits = true;
        } else {
            result.first += c;
            digits = false;
        }
    }
    return result;
}

struct Scanned {
    u64 hash{};
    bool translated{};
    u32 environment{};
    std::array<u8, SphSize> header{}; ///< graphics: the program header
    std::array<u8, 16> compute{};     ///< compute: workgroup, shared memory
};

/// Older versions of a shader archive that the game ships and does not load: none of the programs
/// only they hold was drawn while another version's were; with nothing drawn, all but the newest.
std::unordered_set<std::string> UnusedArchives(const X::Result& game,
                                               const std::vector<Scanned>& scanned,
                                               const std::unordered_set<u64>& drawn) {
    std::map<std::string, std::set<u64>> files;
    for (const auto& variation : game.variations) {
        const std::string file = FileOf(variation.label);
        if (file.find(".bfsha") != std::string::npos) {
            for (const u32 program : variation.programs) {
                files[file].insert(scanned[program].hash);
            }
        }
    }
    std::map<std::string, std::vector<std::string>> groups;
    for (const auto& [file, hashes] : files) {
        groups[Unnumbered(file).first].push_back(file);
    }
    std::unordered_set<std::string> unused;
    for (const auto& [name, group] : groups) {
        if (group.size() < 2) {
            continue;
        }
        std::vector<std::string> undrawn;
        for (const auto& file : group) {
            const bool any = std::ranges::any_of(files[file], [&](u64 hash) {
                return drawn.contains(hash) && std::ranges::none_of(group, [&](const auto& other) {
                           return other != file && files[other].contains(hash);
                       });
            });
            if (!any) {
                undrawn.push_back(file);
            }
        }
        if (undrawn.size() == group.size()) {
            const auto newest = std::ranges::max_element(group, {}, [](const std::string& file) {
                return Unnumbered(file).second;
            });
            std::erase(undrawn, *newest);
        }
        unused.insert(undrawn.begin(), undrawn.end());
    }
    return unused;
}

std::optional<std::vector<u8>> ReadWhole(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return std::nullopt;
    }
    std::vector<u8> bytes(static_cast<size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file ? std::optional{std::move(bytes)} : std::nullopt;
}

/// Programs a run was at when Ember ended without stopping it.
std::vector<u64> ReadPrograms(const std::filesystem::path& path) {
    std::vector<u64> programs;
    if (const auto bytes = ReadWhole(path)) {
        programs.resize(bytes->size() / sizeof(u64));
        std::memcpy(programs.data(), bytes->data(), programs.size() * sizeof(u64));
        std::erase(programs, u64{0});
    }
    return programs;
}

} // Anonymous namespace

std::vector<u8> Env::Serialize() const {
    std::vector<u8> out;
    out.reserve(HeaderSize + code.size() + (texture_types.size() + texture_formats.size()) * 8 +
                (cbuf_values.size() + replacements.size()) * 12 + pointers.size() * 9 +
                tail.size());
    Put(out, Counts{code.size(), texture_types.size(), texture_formats.size(), cbuf_values.size(),
                    pointers.size(), replacements.size()});
    for (const u32 word : {local_memory, texture_bound, start, lowest, highest, viewport,
                           static_cast<u32>(stage)}) {
        Put(out, word);
    }
    out.insert(out.end(), code.begin(), code.end());
    const auto table = [&out](const auto& entries) {
        for (const auto& [key, value] : entries) {
            Put(out, key);
            Put(out, value);
        }
    };
    table(texture_types);
    table(texture_formats);
    table(cbuf_values);
    table(pointers);
    table(replacements);
    out.insert(out.end(), tail.begin(), tail.end());
    return out;
}

u64 Env::Hash() const {
    std::vector<u64> words(code.size() / sizeof(u64));
    std::memcpy(words.data(), code.data(), words.size() * sizeof(u64));
    return Nx2Recipe::NativeShaderHash(words);
}

std::vector<Record> ReadCache(std::span<const u8> bytes, u32 cache_version) {
    std::vector<Record> records;
    WalkCache(bytes, cache_version, [&](Stage, const auto& envs, Bytes key) {
        Record record;
        for (const auto& [begin, end] : envs) {
            record.envs.push_back(ParseEnv(bytes, begin, end));
            std::erase_if(record.envs.back().cbuf_values,
                          [](const auto& entry) { return entry.first == ReadPropertiesKey; });
        }
        record.key.assign(key.begin(), key.end());
        records.push_back(std::move(record));
    });
    return records;
}

u32 CountGraphics(std::span<const u8> bytes, u32 cache_version) {
    u32 count = 0;
    WalkCache(bytes, cache_version,
              [&count](Stage first, const auto&, Bytes) { count += first != Stage::Compute; });
    return count;
}

void Counter::Add(const std::string& value) {
    const auto [it, added] = index.try_emplace(value, values.size());
    if (added) {
        values.emplace_back(value, 0);
    }
    ++values[it->second].second;
    ++total;
    sorted.clear();
}

const std::vector<std::pair<std::string, u32>>& Counter::Sorted() const {
    if (sorted.empty()) {
        sorted = values;
        std::ranges::stable_sort(sorted, std::ranges::greater{}, [](const auto& e) { return e.second; });
    }
    return sorted;
}

u32 AttributeMask(std::span<const u8> header) {
    u32 mask = 0;
    for (u32 i = 0; i < 32; ++i) {
        if (((header[0x18 + i / 2] >> (4 * (i % 2))) & 0xF) != 0) {
            mask |= 1U << i;
        }
    }
    return mask;
}

State Canonical(const State& state, u32 attribute_mask) {
    State out = state;
    u64 types;
    std::memcpy(&types, out.data() + 64, sizeof(types));
    size_t used = 0;
    for (u32 i = 0; i < 32; ++i) {
        if ((attribute_mask >> i & 1) == 0) {
            types &= ~(u64{3} << (2 * i));
        }
    }
    std::memcpy(out.data() + 64, &types, sizeof(types));
    for (size_t i = 0; i < 8; ++i) {
        used = out[8 + i] != 0 ? i + 1 : used;
    }
    for (size_t i = 0; i < 8; ++i) {
        u32 attachment = Word(out, 80 + 4 * i);
        if (i >= used) {
            attachment = 0;
        } else if ((attachment >> 30 & 1) == 0) {
            attachment &= 0xF; // blending off: the write mask only
        }
        std::memcpy(out.data() + 80 + 4 * i, &attachment, sizeof(attachment));
    }
    return out;
}

namespace {
std::string LevelKey(char level, std::string_view name) {
    return std::string{level}.append(name);
}
std::string SlotKey(std::string_view container, u32 slot) {
    return std::string{static_cast<char>('0' + slot)}.append(container);
}
std::string MaskText(u32 mask) {
    std::string text;
    Put(text, mask);
    return text;
}
using Levels = std::vector<std::pair<char, std::string>>;
Levels VertexLevels(const ShaderSide& side) {
    return {{'o', HashText(side.hash)}, {'f', side.fine}, {'c', side.coarse}, {'g', {}}};
}
Levels PixelLevels(const ShaderSide& side) {
    return {{'o', HashText(side.hash)}, {'f', side.fine}, {'c', side.coarse},
            {'m', MaskText(side.mask)}, {'g', {}}};
}
double Weight(char level) {
    return level == 'o' ? 1.0 : level == 'f' ? 0.6 : level == 'g' ? 0.04 : 0.25;
}
using Scored = std::vector<std::pair<std::string, double>>;

Scored Blend(const std::unordered_map<std::string, Counter>& table, const Levels& levels,
             size_t limit) {
    Scored out;
    for (const auto& [level, name] : levels) {
        const auto it = table.find(LevelKey(level, name));
        if (it == table.end()) {
            continue;
        }
        const auto& sorted = it->second.Sorted();
        for (size_t i = 0; i < std::min(limit, sorted.size()); ++i) {
            const double score = Weight(level) * sorted[i].second / it->second.Total();
            const auto known = std::ranges::find(out, sorted[i].first, &Scored::value_type::first);
            if (known == out.end()) {
                out.emplace_back(sorted[i].first, score);
            } else {
                known->second += score;
            }
        }
        if (level == 'o') {
            break; // its own history is enough
        }
    }
    double total = 0;
    for (const auto& entry : out) {
        total += entry.second;
    }
    std::ranges::stable_sort(out, std::ranges::greater{}, &Scored::value_type::second);
    out.resize(std::min(out.size(), limit));
    for (auto& entry : out) {
        entry.second /= total;
    }
    return out;
}
} // Anonymous namespace

void StateModel::Add(const ShaderSide& vertex, const ShaderSide& pixel, const State& state) {
    const Parts parts = Split(state);
    for (const auto& [level, name] : VertexLevels(vertex)) {
        topology[LevelKey(level, name)].Add(parts.topology);
    }
    for (const auto& [level, name] : PixelLevels(pixel)) {
        targets[LevelKey(level, name)].Add(parts.targets);
    }
    scene.Add(parts.scene);
    attributes[HashText(vertex.hash)].Add(parts.attributes);
    u64 types;
    std::memcpy(&types, parts.attributes.data(), sizeof(types));
    for (u32 slot = 0; slot < 32; ++slot) {
        if (vertex.mask >> slot & 1) {
            const std::string type(1, static_cast<char>(types >> (2 * slot) & 3));
            for (const auto& container : {vertex.fine, vertex.coarse, std::string{}}) {
                slots[SlotKey(container, slot)].Add(type);
            }
        }
    }
}

void StateModel::BorrowTargets(const StateModel& other) {
    for (const auto& [key, counter] : other.targets) {
        targets.try_emplace(key, counter);
    }
}

std::vector<State> StateModel::Candidates(const ShaderSide& vertex, const ShaderSide& pixel,
                                          size_t count) const {
    const Scored t = Blend(topology, VertexLevels(vertex), 4);
    const Scored f = Blend(targets, PixelLevels(pixel), 10);
    Scored a;
    if (const auto own = attributes.find(HashText(vertex.hash)); own != attributes.end()) {
        const auto& sorted = own->second.Sorted();
        for (size_t i = 0; i < std::min<size_t>(3, sorted.size()); ++i) {
            a.emplace_back(sorted[i].first,
                           static_cast<double>(sorted[i].second) / own->second.Total());
        }
    } else {
        u64 best = 0, floats = 0;
        for (u32 slot = 0; slot < 32; ++slot) {
            if ((vertex.mask >> slot & 1) == 0) {
                continue;
            }
            floats |= u64{1} << (2 * slot);
            u64 type = 1;
            for (const auto& container : {vertex.fine, vertex.coarse, std::string{}}) {
                if (const auto it = slots.find(SlotKey(container, slot)); it != slots.end()) {
                    type = static_cast<u64>(it->second.Sorted().front().first.front());
                    break;
                }
            }
            best |= type << (2 * slot);
        }
        a.emplace_back(HashText(best), 0.8);
        if (floats != best) {
            a.emplace_back(HashText(floats), 0.2);
        }
    }
    std::vector<std::pair<double, State>> scored;
    const auto& scenes = scene.Sorted();
    for (const auto& [topology_part, pt] : t) {
        for (const auto& [attribute_part, pa] : a) {
            for (const auto& [target_part, pf] : f) {
                for (size_t i = 0; i < std::min<size_t>(2, scenes.size()); ++i) {
                    const double ps = static_cast<double>(scenes[i].second) / scene.Total();
                    scored.emplace_back(pt * pa * pf * ps, Join(topology_part, attribute_part,
                                                                target_part, scenes[i].first));
                }
            }
        }
    }
    std::ranges::stable_sort(scored, std::ranges::greater{}, [](const auto& e) { return e.first; });
    std::vector<State> states;
    for (size_t i = 0; i < std::min(count, scored.size()); ++i) {
        states.push_back(scored[i].second);
    }
    return states;
}

namespace {
/// Direct slots answered "no pointer" because they held 0.
std::set<u64> NullSlots(const Env& env) {
    const std::map<u64, u32> values{env.cbuf_values.begin(), env.cbuf_values.end()};
    const auto zero = [&values](u64 key, bool missing) {
        const auto it = values.find(key);
        return it == values.end() ? missing : it->second == 0;
    };
    std::set<u64> slots;
    for (const auto& [key, answer] : env.pointers) {
        if ((key & Indirect) == 0 && answer == 0 && zero(key, false) && zero(key + 4, true)) {
            slots.insert(key);
        }
    }
    return slots;
}
} // Anonymous namespace

void PointerStates::Learn(std::span<const Env> recorded) {
    for (const Env& env : recorded) {
        auto& known = answers.emplace_back(env.pointers.begin(), env.pointers.end());
        for (const auto& [key, answer] : known) {
            if ((key & Indirect) == 0) {
                if (answer != 0) {
                    seen_pointer.insert(key);
                }
            } else if (const auto holder = known.find(key & HolderMask);
                       holder != known.end() && holder->second != 0) {
                auto& [no, yes] = table_answers[key];
                ++(answer != 0 ? yes : no);
            }
        }
        seen_null.merge(NullSlots(env));
    }
}

void PointerStates::Finish() {
    std::ranges::set_intersection(seen_pointer, seen_null, std::inserter(fillable, fillable.end()));
    std::set<std::pair<u64, u64>> apart, both;
    for (const auto& known : answers) {
        std::vector<std::pair<u64, u8>> asked;
        std::ranges::copy_if(known, std::back_inserter(asked), [this](const auto& entry) {
            return fillable.contains(entry.first);
        });
        for (const auto& [a, answer_a] : asked) {
            for (const auto& [b, answer_b] : asked) {
                if (a != b && answer_a != answer_b) {
                    apart.emplace(a, b);
                } else if (a != b && answer_a != 0) {
                    both.emplace(a, b);
                }
            }
        }
    }
    for (const u64 a : fillable) {
        if (groups.contains(a)) {
            continue;
        }
        std::set<u64> group{a};
        for (const u64 b : fillable) {
            if (both.contains({a, b}) && !apart.contains({a, b})) {
                group.insert(b);
            }
        }
        for (const u64 b : group) {
            groups.try_emplace(b, group);
        }
    }
}

u8 PointerStates::Filled(u64 key, u8 value, const std::set<u64>& filled) const {
    if (filled.contains(key)) {
        return 1;
    }
    if ((key & Indirect) != 0 && filled.contains(key & HolderMask)) {
        const auto it = table_answers.find(key);
        return it != table_answers.end() && it->second.second > it->second.first ? 1 : 0;
    }
    return value;
}

std::vector<Env> PointerStates::StatesOf(std::span<const Env> recorded) const {
    constexpr size_t MaxGroups = 4;
    constexpr size_t MaxStates = 32;
    // The environment asking most (the last one of them): another build may ask other questions.
    const Env* base = &recorded.back();
    for (size_t i = recorded.size(); i-- > 0;) {
        if (recorded[i].pointers.size() > base->pointers.size()) {
            base = &recorded[i];
        }
    }
    using Answers = std::map<u64, u8>;
    const auto state_of = [&](const Answers& known) {
        std::vector<u8> state;
        for (const auto& [key, unused] : base->pointers) {
            const auto it = known.find(key);
            state.push_back(it == known.end() ? u8{0} : it->second);
        }
        return state;
    };
    std::vector<std::vector<u8>> states;
    std::vector<Env> out;
    std::set<Answers> seen;
    const auto add = [&states](std::vector<u8> state) {
        if (std::ranges::find(states, state) != states.end()) {
            return false;
        }
        states.push_back(std::move(state));
        return true;
    };
    for (const Env& env : recorded) {
        const Answers known{env.pointers.begin(), env.pointers.end()};
        if (seen.insert(known).second) {
            out.push_back(env);
            add(state_of(known));
        }
    }
    const size_t recorded_states = states.size();
    for (const Env& env : recorded) {
        const auto nulls = NullSlots(env);
        std::set<std::set<u64>> fill; // ordered by their first slots, as groups do not overlap
        for (const u64 slot : nulls) {
            if (const auto it = groups.find(slot);
                it != groups.end() && std::ranges::includes(nulls, it->second)) {
                fill.insert(it->second);
            }
        }
        if (fill.size() > MaxGroups) {
            std::set<u64> all;
            for (const auto& group : fill) {
                all.insert(group.begin(), group.end());
            }
            fill = {std::move(all)};
        }
        for (u32 mask = 1; mask < 1U << fill.size(); ++mask) {
            std::set<u64> filled;
            u32 bit = 0;
            for (const auto& group : fill) {
                if (mask >> bit++ & 1) {
                    filled.insert(group.begin(), group.end());
                }
            }
            Answers known;
            for (const auto& [key, answer] : env.pointers) {
                known[key] = Filled(key, answer, filled);
            }
            add(state_of(known));
        }
    }
    for (bool grown = true; grown && states.size() < MaxStates;) {
        grown = false;
        const auto before = states;
        for (const auto& a : before) {
            for (const auto& b : before) {
                std::vector<u8> both(a.size());
                std::ranges::transform(a, b, both.begin(),
                                       [](u8 x, u8 y) { return std::max(x, y); });
                grown |= states.size() < MaxStates && add(std::move(both));
            }
        }
    }
    for (size_t i = recorded_states; i < states.size(); ++i) {
        Env env = *base;
        for (size_t slot = 0; slot < env.pointers.size(); ++slot) {
            env.pointers[slot].second = states[i][slot];
        }
        out.push_back(std::move(env));
    }
    return out;
}

bool Build(X::Result& game, std::span<const u8> cache, const Options& options,
           const std::filesystem::path& out, Report& report, std::stop_token stop) {
    auto recorded = ReadCache(cache, options.cache_version);
    PointerPriors priors;
    std::unordered_set<u64> drawn;
    for (const Record& record : recorded) {
        for (const Env& env : record.envs) {
            const u64 hash = env.Hash();
            priors.Learn(env, hash);
            drawn.insert(hash);
        }
    }

    // Every program of the game: lowered, and translated against the oracle.
    const size_t count = game.programs.size();
    std::vector<Scanned> scanned(count);
    std::vector<std::optional<Nx2Recipe::Lowered>> mesh_programs(count);
    ListWriter writer{out};
    std::atomic<size_t> done{0};
    std::atomic<u32> failed{0};
    {
        RunningNote note{options.running, std::max(1U, options.threads)};
        Parallel(count, options, stop, [&](unsigned worker, size_t i) {
            auto& program = game.programs[i];
            auto& result = scanned[i];
            const Stage stage = Nx2Recipe::StageOf(program.stage);
            const bool mesh = stage == Stage::Mesh || stage == Stage::Task;
            note.Set(worker, program.fingerprint);
            try {
                std::string error;
                auto lowered = Nx2Recipe::Lower(stage, program.control, program.code, error);
                if (lowered) {
                    result.hash = lowered->hash;
                    if (mesh) {
                        mesh_programs[i] = std::move(lowered);
                    } else {
                        const auto blob = OracleEnvironment(program, *lowered, priors, options.host);
                        result.environment = writer.Environment(blob);
                        std::memcpy(result.compute.data(), blob.data() + blob.size() - 16, 16);
                        std::memcpy(result.header.data(), blob.data() + HeaderSize, SphSize);
                        result.translated = true;
                    }
                }
            } catch (const std::exception&) {
                // Programs the translator refuses are built when drawn, as without the list.
            }
            if (!mesh) {
                failed += result.translated ? 0 : 1;
                program.code = {}; // over 1 GB for all of them
            }
            const size_t now = done.fetch_add(1) + 1;
            if (options.on_progress && (now % 64 == 0 || now == count)) {
                options.on_progress(now, count);
            }
        });
    }
    if (stop.stop_requested()) {
        return false;
    }
    report.programs = static_cast<u32>(count);
    report.programs_failed = failed;

    std::unordered_map<u64, size_t> by_hash, translated; ///< the first program of each hash
    for (size_t i = 0; i < count; ++i) {
        if (scanned[i].hash != 0) {
            by_hash.try_emplace(scanned[i].hash, i);
            if (scanned[i].translated) {
                translated.try_emplace(scanned[i].hash, i);
            }
        }
    }
    const auto side = [&](u64 hash, u32 mask) {
        ShaderSide result{.hash = hash, .mask = mask};
        if (const auto it = by_hash.find(hash); it != by_hash.end()) {
            result.fine = WithoutVariation(game.programs[it->second].origin);
            result.coarse = FileOf(result.fine);
        }
        return result;
    };
    const auto pixel_mask = [](Bytes header) { return Load<u32>(header, 0x48); };

    // What was played: into the list as it was, and into the model.
    StateModel model, mesh_model;
    PointerStates pointer_states;
    std::set<std::pair<u64, u64>> pairs; ///< (pixel, vertex): a pixel program's stand together
    std::unordered_set<std::string> met;  ///< program sets and files play has drawn from
    std::map<std::vector<u8>, std::vector<Env>> compute;
    for (Record& record : recorded) {
        if (record.IsCompute()) {
            compute[record.key].push_back(std::move(record.envs.front()));
            continue;
        }
        const Env& first = record.envs.front();
        const Env& last = record.envs.back();
        const auto mesh = std::ranges::find(record.envs, Stage::Mesh, &Env::stage);
        const bool is_mesh = mesh != record.envs.end();
        if (is_mesh && (Load<u32>(mesh->tail, SphSize) & 0xF) != 4) {
            continue; // not triangles
        }
        const u32 mask = is_mesh || first.stage == Stage::Task ? 0
                         : first.stage == Stage::VertexB       ? AttributeMask(first.tail)
                                                               : ~0U;
        State state;
        std::memcpy(state.data(), record.key.data() + 48, StateSize);
        state = Canonical(state, mask);
        std::vector<u8> key(GraphicsKeySize);
        std::memcpy(key.data(), record.key.data(), 48);
        std::memcpy(key.data() + 48, state.data(), StateSize);
        std::vector<u32> ids;
        for (const Env& env : record.envs) {
            ids.push_back(writer.Environment(env.Serialize()));
        }
        report.recorded += writer.Add(0, ids, key);
        if (last.stage != Stage::Fragment) {
            continue;
        }
        const auto pixel = side(last.Hash(), pixel_mask(last.tail));
        if (first.stage == Stage::VertexB && record.envs.size() == 2) {
            const auto vertex = side(first.Hash(), mask);
            model.Add(vertex, pixel, state);
            pairs.emplace(pixel.hash, vertex.hash);
            met.insert({vertex.fine, vertex.coarse});
        } else if (is_mesh) {
            mesh_model.Add(side(mesh->Hash(), 0), pixel, state);
        }
        met.insert({pixel.fine, pixel.coarse});
    }
    if (model.Empty()) {
        return false;
    }

    // What the game draws together.
    const auto unused = UnusedArchives(game, scanned, drawn);
    std::set<std::tuple<u64, u64, u64>> combinations; ///< (pixel, mesh, task or 0)
    std::unordered_set<size_t> used_programs, unused_programs;
    for (const auto& variation : game.variations) {
        if (unused.contains(FileOf(variation.label))) {
            unused_programs.insert(variation.programs.begin(), variation.programs.end());
            continue;
        }
        used_programs.insert(variation.programs.begin(), variation.programs.end());
        std::map<X::Stage, std::vector<u64>> stages;
        bool whole = true; // a program that was not lowered leaves its variation out
        for (const u32 program : variation.programs) {
            stages[game.programs[program].stage].push_back(scanned[program].hash);
            whole &= scanned[program].hash != 0;
        }
        if (!whole) {
            continue;
        }
        for (const u64 pixel : stages[X::Stage::Fragment]) {
            for (const u64 vertex : stages[X::Stage::Vertex]) {
                pairs.emplace(pixel, vertex);
            }
            for (const u64 mesh : stages[X::Stage::Mesh]) {
                if (stages[X::Stage::Task].empty()) {
                    combinations.emplace(pixel, mesh, 0);
                }
                for (const u64 task : stages[X::Stage::Task]) {
                    combinations.emplace(pixel, mesh, task);
                }
            }
        }
    }

    // Compute: what was recorded with the states it can reach, and every other program once.
    for (const auto& [key, envs] : compute) {
        pointer_states.Learn(envs);
    }
    pointer_states.Finish();
    const auto add_compute = [&](Bytes key, u32 environment) {
        report.compute += writer.Add(1, std::array{environment}, key);
    };
    for (const auto& [key, envs] : compute) {
        for (const Env& env : pointer_states.StatesOf(envs)) {
            add_compute(key, writer.Environment(env.Serialize()));
        }
    }
    for (size_t i = 0; i < count; ++i) {
        const Scanned& program = scanned[i];
        if (!program.translated || game.programs[i].stage != X::Stage::Compute ||
            (unused_programs.contains(i) && !used_programs.contains(i))) {
            continue;
        }
        std::vector<u8> key;
        Put(key, program.hash);
        key.insert(key.end(), program.compute.begin() + 12, program.compute.end());
        key.insert(key.end(), program.compute.begin(), program.compute.begin() + 12);
        if (!compute.contains(key)) {
            add_compute(key, program.environment);
        }
    }

    // The pairs, those of program sets play has met first, then those of files it has met.
    struct Pair {
        int distance;
        ShaderSide pixel, vertex;
        size_t pixel_program, vertex_program;
    };
    std::vector<Pair> ordered;
    for (const auto& [pixel_hash, vertex_hash] : pairs) {
        const auto p = translated.find(pixel_hash), v = translated.find(vertex_hash);
        if (p == translated.end() || v == translated.end()) {
            ++report.pairs_left_out;
            continue;
        }
        Pair pair{0, side(pixel_hash, pixel_mask(scanned[p->second].header)),
                  side(vertex_hash, AttributeMask(scanned[v->second].header)), p->second,
                  v->second};
        pair.distance = met.contains(pair.pixel.fine)     ? 0
                        : met.contains(pair.pixel.coarse) ? 1
                                                          : 2;
        ordered.push_back(std::move(pair));
    }
    report.pairs = static_cast<u32>(ordered.size());
    std::ranges::stable_sort(ordered, {}, &Pair::distance);
    // The best state of every pair, then the mesh programs, then every pair's second best and so
    // on: the preparation goes by this order and rarely gets to the end.
    std::vector<std::vector<State>> states_of(ordered.size());
    std::vector<size_t> next_state(ordered.size());
    const auto add_round = [&](bool first) {
        for (size_t i = 0; i < ordered.size() && !stop.stop_requested(); ++i) {
            const Pair& pair = ordered[i];
            if (first) {
                states_of[i] = model.Candidates(pair.vertex, pair.pixel, options.states + 2);
            }
            for (bool added = false; !added && next_state[i] < states_of[i].size();) {
                const State& state = states_of[i][next_state[i]++];
                if ((Word(state, 0) & TransformFeedbackBit) != 0) {
                    continue;
                }
                std::vector<u8> key(GraphicsKeySize);
                std::memcpy(key.data() + 8, &pair.vertex.hash, 8);
                std::memcpy(key.data() + 40, &pair.pixel.hash, 8);
                std::memcpy(key.data() + 48, state.data(), StateSize);
                added = writer.Add(0,
                                   std::array{scanned[pair.vertex_program].environment,
                                              scanned[pair.pixel_program].environment},
                                   key);
                report.predicted += added;
            }
        }
        return !stop.stop_requested();
    };
    if (options.states > 0 && !add_round(true)) {
        return false;
    }

    // Mesh programs, with the output state their control section gives.
    mesh_model.BorrowTargets(model);
    struct MeshDraw {
        u64 state{};
        u32 mesh{};
        std::optional<u32> task;
    };
    std::map<std::pair<u64, u64>, std::vector<MeshDraw>> draws; ///< by (mesh, task)
    for (const auto& [pixel, mesh, task] : combinations) {
        draws.try_emplace({mesh, task});
    }
    std::vector<std::pair<std::pair<u64, u64>, std::vector<MeshDraw>*>> jobs;
    if (!mesh_model.Empty()) {
        for (auto& [programs, list] : draws) {
            jobs.emplace_back(programs, &list);
        }
    }
    Parallel(jobs.size(), options, stop, [&](unsigned, size_t i) {
        const auto& [programs, list] = jobs[i];
        const auto mesh = by_hash.find(programs.first), task = by_hash.find(programs.second);
        try {
            if (mesh == by_hash.end() || !mesh_programs[mesh->second] ||
                (programs.second != 0 &&
                 (task == by_hash.end() || !mesh_programs[task->second]))) {
                return;
            }
            const auto& program = game.programs[mesh->second];
            // The draw's line count is the task's payload in 128 byte units; without a task it is
            // what the last one left: 25, 2 and 9 in every recorded draw.
            std::vector<u32> lines{25, 2, 9};
            if (programs.second != 0) {
                lines = {std::max(1U, Load<u16>(program.control, 0x5A) / 128U)};
            }
            for (const u32 line : lines) {
                const MeshState state = MeshStateOf(program, line);
                MeshDraw draw{.state = MeshStateHash(state)};
                draw.mesh = writer.Environment(OracleEnvironment(
                    program, *mesh_programs[mesh->second], priors, options.host, &state));
                if (programs.second != 0) {
                    draw.task = writer.Environment(
                        OracleEnvironment(game.programs[task->second],
                                          *mesh_programs[task->second], priors, options.host,
                                          &state));
                }
                list->push_back(draw);
            }
        } catch (const std::exception&) {
            list->clear();
        }
    });
    if (!mesh_model.Empty()) {
        for (const auto& [pixel_hash, mesh_hash, task_hash] : combinations) {
            const auto pixel = translated.find(pixel_hash);
            if (pixel == translated.end()) {
                continue;
            }
            const auto states = mesh_model.Candidates(
                side(mesh_hash, 0), side(pixel_hash, pixel_mask(scanned[pixel->second].header)),
                options.mesh_states);
            for (const MeshDraw& draw : draws[{mesh_hash, task_hash}]) {
                std::array<u64, 6> hashes{};
                hashes[5] = pixel_hash;
                std::vector<u32> ids;
                if (draw.task) {
                    hashes[1] = task_hash ^ draw.state;
                    hashes[3] = mesh_hash ^ draw.state;
                    ids.push_back(*draw.task);
                } else {
                    hashes[1] = mesh_hash ^ draw.state;
                }
                ids.push_back(draw.mesh);
                ids.push_back(scanned[pixel->second].environment);
                for (const State& state : states) {
                    const State canonical = Canonical(state, 0);
                    std::vector<u8> key(GraphicsKeySize);
                    std::memcpy(key.data(), hashes.data(), sizeof(hashes));
                    std::memcpy(key.data() + 48, canonical.data(), StateSize);
                    report.mesh += writer.Add(0, ids, key);
                }
            }
        }
    }
    for (u32 round = 1; round < options.states; ++round) {
        if (!add_round(false)) {
            return false;
        }
    }
    return !stop.stop_requested() && writer.Finish(options.cache_version, report);
}

FirstList& GetFirstList() {
    static FirstList first;
    return first;
}

std::filesystem::path EnsureList(u64 title_id, const std::filesystem::path& title_dir,
                                 const std::filesystem::path& cache_file, Options options,
                                 std::stop_token stop) {
    const char* const value = std::getenv("FRITCHII_EMBER_PREDICT");
    const int mode = value != nullptr && *value != '\0' ? std::atoi(value) : 1;
    if (mode <= 0) {
        return {};
    }
    const auto named = [&](std::string_view what) {
        return title_dir / fmt::format("ember_prepare.fork-v{}.{}", options.cache_version, what);
    };
    const auto list = named("nx2prep"), note = named("txt"), skipped = named("skipped");
    options.running = named("running");
    std::error_code error;
    const bool have_list = std::filesystem::exists(list, error);
    const u64 translator =
        Common::CityHash64(options.translator.data(), options.translator.size());
    u32 format{}, learned{};
    u64 made_by{};
    if (have_list) {
        std::ifstream{note} >> format >> learned >> made_by;
    }
    if (format != ListFormat || made_by != translator) {
        learned = 0;
    }
    const auto current = [&] { return have_list ? list : std::filesystem::path{}; };
    const auto cache = ReadWhole(cache_file);
    const u32 recorded = cache ? CountGraphics(*cache, options.cache_version) : 0;
    if (mode != 2 && !WorthLearning(recorded, learned)) {
        LOG_INFO(Render_Vulkan, "Ember's shader list: {} pipelines recorded, {}", recorded,
                 have_list ? fmt::format("the list learned from {} stays", learned)
                           : std::string{"too few to make one yet"});
        if (!have_list) {
            GetFirstList().Wait(title_id, recorded);
        }
        return current();
    }
    constexpr u64 SpaceNeeded = u64{6} << 30; // twice the list, and what its preparation keeps
    if (const auto space = std::filesystem::space(title_dir, error);
        !error && space.available < SpaceNeeded) {
        LOG_WARNING(Render_Vulkan, "Ember's shader list: {} MiB free, {} needed, not made",
                    space.available >> 20, SpaceNeeded >> 20);
        return current();
    }
    // All programs of the game at once, and the recorded ones: about 2 GiB for Ocarina of Time.
    constexpr u64 MemoryNeeded = u64{4} << 30;
    if (const auto room = Common::GetSystemCommitRoom(); room && *room < MemoryNeeded) {
        LOG_WARNING(Render_Vulkan, "Ember's shader list: {} MiB of memory left, {} needed, not made",
                    *room >> 20, MemoryNeeded >> 20);
        return current();
    }
    const auto begin = std::chrono::steady_clock::now();
    const auto seconds = [&begin] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    };
    // Programs an earlier run ended Ember with (or was at when it was killed) are left out.
    if (const auto at = ReadPrograms(options.running); !at.empty()) {
        std::ofstream file(skipped, std::ios::binary | std::ios::app);
        file.write(reinterpret_cast<const char*>(at.data()),
                   static_cast<std::streamsize>(at.size() * sizeof(u64)));
        LOG_WARNING(Render_Vulkan, "Ember's shader list: the last run did not end, {} programs it "
                                   "was at are left out from now on", at.size());
    }
    Report report;
    bool made = false;
    try {
        const auto roots = Nx2Precompile::OpenGameFiles(title_id);
        if (roots.empty()) {
            return current();
        }
        LOG_INFO(Render_Vulkan, "Ember's shader list: made from this copy of the game and {} "
                                "recorded pipelines, on {} threads", recorded, options.threads);
        auto game = X::Extract(roots, options.threads, nullptr, stop);
        const auto skip = ReadPrograms(skipped);
        for (auto& program : game.programs) {
            if (std::ranges::find(skip, program.fingerprint) != skip.end()) {
                program.code = {}; // does not lower: left out everywhere
                program.control = {};
            }
        }
        made = !stop.stop_requested() && Build(game, *cache, options, list, report, stop);
    } catch (const std::exception& e) {
        LOG_ERROR(Render_Vulkan, "Ember's shader list: {}", e.what());
    }
    if (!made) {
        LOG_INFO(Render_Vulkan, "Ember's shader list: not made ({:.0f} s)", seconds());
        return stop.stop_requested() ? std::filesystem::path{} : current();
    }
    std::ofstream{note, std::ios::trunc} << ListFormat << ' ' << recorded << ' ' << translator
                                        << '\n';
    LOG_INFO(Render_Vulkan,
             "Ember's shader list: made in {:.0f} s, {} MiB: {} pipelines ({} recorded, {} "
             "predicted for {} program pairs, {} with mesh programs, {} compute), {} "
             "environments; {} of {} programs not translated, {} pairs left out",
             seconds(), report.bytes >> 20, report.records, report.recorded, report.predicted,
             report.pairs, report.mesh, report.compute, report.environments,
             report.programs_failed, report.programs, report.pairs_left_out);
    return list;
}

} // namespace VideoCommon::Nx2Predict
