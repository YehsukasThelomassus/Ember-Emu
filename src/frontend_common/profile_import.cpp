// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cwctype>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#ifndef SI_NO_CONVERSION
#define SI_NO_CONVERSION 1
#endif
#include <SimpleIni.h>
#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "common/fs/profile_migration.h"
#include "frontend_common/profile_import.h"

namespace FrontendCommon {
namespace fs = std::filesystem;
namespace Migration = Common::FS::ProfileMigration;

fs::path ProfileImportStateDirectory() {
    const auto& root = Common::FS::GetEdenPath(Common::FS::EdenPath::EdenDir);
    return root.parent_path() / (root.filename().string() + ".migration");
}

namespace {

struct KnownProfile {
    Common::FS::EmuPath user;
    Common::FS::EmuPath config;
    Common::FS::EmuPath cache;
};

constexpr std::array KnownProfiles{
    KnownProfile{Common::FS::FritchiiDir, Common::FS::FritchiiConfigDir,
                 Common::FS::FritchiiCacheDir},
    KnownProfile{Common::FS::LichiiDir, Common::FS::LichiiConfigDir, Common::FS::LichiiCacheDir},
    KnownProfile{Common::FS::LegacyEdenDir, Common::FS::LegacyEdenConfigDir,
                 Common::FS::LegacyEdenCacheDir},
    KnownProfile{Common::FS::CitronDir, Common::FS::CitronConfigDir, Common::FS::CitronCacheDir},
    KnownProfile{Common::FS::SudachiDir, Common::FS::SudachiConfigDir,
                 Common::FS::SudachiCacheDir},
    KnownProfile{Common::FS::SuyuDir, Common::FS::SuyuConfigDir, Common::FS::SuyuCacheDir},
    KnownProfile{Common::FS::YuzuDir, Common::FS::YuzuConfigDir, Common::FS::YuzuCacheDir},
};

/// `path` with links resolved as far as it exists, without a trailing separator.
fs::path Resolved(const fs::path& path) {
    std::error_code ec;
    auto result = fs::weakly_canonical(fs::absolute(path, ec), ec);
    if (ec) {
        result = path.lexically_normal();
    }
    return result.filename().empty() && result != result.root_path() ? result.parent_path()
                                                                     : result;
}

bool LooksLikeProfile(const ProfileFolders& folders) {
    std::error_code ec;
    return fs::is_regular_file(folders.config / "qt-config.ini", ec) ||
           fs::is_directory(folders.user / NAND_DIR / "user", ec) ||
           fs::is_directory(folders.user / NAND_DIR / "system", ec) ||
           fs::is_regular_file(folders.user / KEYS_DIR / "prod.keys", ec);
}

} // namespace

bool ProfileImportChoice::Any() const {
    return settings || saves || system || updates || mods || shaders;
}

std::string ProfileImportChoice::Serialize() const {
    std::string text = folder + '\n';
    const auto add = [&](const char* name, bool on) {
        text += name;
        text += on ? "=1\n" : "=0\n";
    };
    add("settings", settings);
    add("saves", saves);
    add("system", system);
    add("updates", updates);
    add("mods", mods);
    add("shaders", shaders);
    return text;
}

std::optional<ProfileImportChoice> ProfileImportChoice::Parse(const std::string& text) {
    std::istringstream in{text};
    ProfileImportChoice choice{.settings = false,
                               .saves = false,
                               .system = false,
                               .updates = false,
                               .mods = false,
                               .shaders = false};
    if (!std::getline(in, choice.folder) ||
        !fs::path{Common::FS::ToU8String(choice.folder)}.is_absolute()) {
        return std::nullopt;
    }
    const std::array<std::pair<std::string_view, bool*>, 6> parts{{{"settings=1", &choice.settings},
                                                                   {"saves=1", &choice.saves},
                                                                   {"system=1", &choice.system},
                                                                   {"updates=1", &choice.updates},
                                                                   {"mods=1", &choice.mods},
                                                                   {"shaders=1", &choice.shaders}}};
    for (std::string line; std::getline(in, line);) {
        for (const auto& [name, part] : parts) {
            if (line == name) {
                *part = true;
            }
        }
    }
    return choice.Any() ? std::make_optional(choice) : std::nullopt;
}

ProfileFolders OwnProfileFolders() {
    using namespace Common::FS;
    return {GetEdenPath(EdenPath::EdenDir), GetEdenPath(EdenPath::ConfigDir),
            GetEdenPath(EdenPath::CacheDir)};
}

std::optional<ProfileFolders> FindProfileFolder(const fs::path& picked) {
    std::error_code ec;
    if (picked.empty() || !picked.is_absolute() || !fs::is_directory(picked, ec)) {
        return std::nullopt;
    }
    auto folder = picked.lexically_normal();
    if (folder.filename().empty()) {
        folder = folder.parent_path();
    }
    // The known folders keep config and cache elsewhere on Linux.
    for (const auto& known : KnownProfiles) {
        const auto& user = Common::FS::GetLegacyPath(known.user);
        if (fs::equivalent(folder, user, ec) && !ec) {
            return ProfileFolders{user, Common::FS::GetLegacyPath(known.config),
                                  Common::FS::GetLegacyPath(known.cache)};
        }
    }
    std::vector<fs::path> places{folder, folder / PORTABLE_DIR};
    const auto name = folder.filename();
    if (name == CONFIG_DIR || name == NAND_DIR || name == KEYS_DIR) {
        places.push_back(folder.parent_path());
    }
    for (const auto& place : places) {
        ProfileFolders found{place, place / CONFIG_DIR, place / CACHE_DIR};
        if (LooksLikeProfile(found)) {
            return found;
        }
    }
    return std::nullopt;
}

bool OverlapsOwnProfile(const ProfileFolders& folders, const ProfileFolders& own) {
    for (const auto& mine : {own.user, own.config, own.cache}) {
        for (const auto& other : {folders.user, folders.config, folders.cache}) {
            const auto a = Resolved(mine);
            const auto b = Resolved(other);
            // RemapImportedPath only changes a path inside its root.
            const fs::path marker = fs::absolute("ember-overlap-check");
            if (a == b || RemapImportedPath(a, b, marker) != a ||
                RemapImportedPath(b, a, marker) != b) {
                return true;
            }
        }
    }
    return false;
}

bool NeedsLegacyProfileImport() {
#ifdef __ANDROID__
    return false;
#else
    const auto state = Migration::GetState(ProfileImportStateDirectory());
    if (state == Migration::State::Pending) {
        return true;
    }
    return state == Migration::State::Unresolved &&
           std::ranges::any_of(KnownProfiles, [](const KnownProfile& known) {
               std::error_code ec;
               return fs::is_directory(Common::FS::GetLegacyPath(known.user), ec);
           });
#endif
}

void RequestProfileImport(const ProfileImportChoice& choice) {
    const auto state = ProfileImportStateDirectory();
    fs::create_directories(state);
    std::ofstream file{state / "import-request", std::ios::binary | std::ios::trunc};
    file << choice.Serialize();
    file.close();
    if (!file) {
        throw std::runtime_error("Could not write the import request");
    }
}

void CancelProfileImportRequest() {
    std::error_code ec;
    fs::remove(ProfileImportStateDirectory() / "import-request", ec);
}

std::optional<ProfileImportChoice> TakeProfileImportRequest() {
#ifdef __ANDROID__
    return std::nullopt;
#else
    const auto state = ProfileImportStateDirectory();
    const auto request = state / "import-request";
    std::error_code ec;
    if (!fs::exists(request, ec)) {
        return std::nullopt;
    }
    std::string text;
    {
        std::ifstream file{request, std::ios::binary};
        text.assign(std::istreambuf_iterator<char>{file}, {});
    }
    fs::remove(request, ec);
    const auto choice = ProfileImportChoice::Parse(text);
    if (!choice) {
        return std::nullopt;
    }
    const auto folders = FindProfileFolder(fs::path{Common::FS::ToU8String(choice->folder)});
    if (!folders || OverlapsOwnProfile(*folders, OwnProfileFolders())) {
        return std::nullopt;
    }
    // The Ember that asked is closing: let it finish writing its config first.
    std::this_thread::sleep_for(std::chrono::seconds{2});
    if (Migration::GetState(state) == Migration::State::Pending) {
        Migration::Recover(state);
    }
    // Forget the earlier import's outcome (its lock file stays) so RunImport runs again.
    for (const auto& entry : fs::directory_iterator(state, ec)) {
        if (entry.path().filename() != "lock") {
            fs::remove_all(entry.path(), ec);
        }
    }
    return choice;
#endif
}

void CheckLegacyProfileBeforeConfig() {
#ifndef __ANDROID__
    if (Migration::GetState(ProfileImportStateDirectory()) == Migration::State::Pending) {
        throw std::runtime_error("An unfinished import was found. Open the Ember window to put "
                                 "it back. No configuration was created.");
    }
#endif
}

namespace {

/// This fork's own pipeline cache files (vk_pipeline_cache.cpp): never replaced by an old copy.
constexpr std::array<std::string_view, 2> OwnPipelineStems{"vulkan-frizti", "vulkan_used-frizti"};

/// "vulkan-frizti.fork-v54.bin" -> "vulkan-frizti-imported.fork-v54.bin", the name the pipeline
/// cache merges once at boot; empty for any other file.
std::string ImportedPipelineName(const std::string& name) {
    if (!name.ends_with(".bin")) {
        return {};
    }
    for (const auto stem : OwnPipelineStems) {
        if (name.size() > stem.size() && name.starts_with(stem) && name[stem.size()] == '.') {
            return std::string{stem} + "-imported" + name.substr(stem.size());
        }
    }
    return {};
}

/// The pipeline cache's merge log (vulkan-frizti.fork-v54.bin.merged): it belongs to its cache.
bool IsOwnMergeLog(const std::string& name) {
    return name.starts_with("vulkan-frizti.") && name.ends_with(".bin.merged");
}

/// Frizti's recipes are all rights reserved: never copied, wherever they are.
bool IsRecipe(const fs::path& path) {
    auto extension = Common::FS::PathToUTF8String(path.extension());
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return extension == ".nx2recipe";
}

/// The pipelines assembled from a recipe and what was prepared for them.
bool IsMadeFromRecipe(const std::string& name) {
    return name.starts_with("precompiled");
}

struct FolderContents {
    std::size_t files{};
    std::uintmax_t bytes{};
    fs::file_time_type newest{fs::file_time_type::min()};
};

FolderContents Contents(const fs::path& folder) {
    FolderContents result;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(
             folder, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code entry_ec;
        if (!it->is_regular_file(entry_ec) || IsRecipe(it->path())) {
            continue;
        }
        ++result.files;
        const auto size = it->file_size(entry_ec);
        result.bytes += entry_ec ? 0 : size;
        const auto time = it->last_write_time(entry_ec);
        if (!entry_ec) {
            result.newest = (std::max)(result.newest, time);
        }
    }
    return result;
}

constexpr const char* StorageSection = "Data%20Storage";
constexpr std::array StorageKeys{"nand_directory", "save_directory", "sdmc_directory",
                                 "load_directory", "tas_directory",  "dump_directory"};

std::string ReadTextFile(const fs::path& path) {
    std::ifstream input{path, std::ios::binary};
    std::string data{std::istreambuf_iterator<char>{input}, {}};
    if (!input || input.bad()) {
        throw std::runtime_error("Could not read imported configuration");
    }
    return data;
}

void LoadIni(CSimpleIniA& ini, const fs::path& path) {
    ini.SetUnicode();
    if (ini.LoadData(ReadTextFile(path)) < 0) {
        throw std::runtime_error("Could not parse imported configuration");
    }
}

void SaveIni(const CSimpleIniA& ini, const fs::path& path) {
    std::string output;
    if (ini.Save(output) < 0) {
        throw std::runtime_error("Could not serialize imported configuration");
    }
    std::ofstream file{path, std::ios::binary | std::ios::trunc};
    file << output;
    file.close();
    if (!file) {
        throw std::runtime_error("Could not write imported configuration");
    }
}

/// The folders a profile's settings name, else the usual ones in its user folder.
struct StorageFolders {
    fs::path nand;
    fs::path save;
    fs::path sdmc;
    fs::path load;
};

StorageFolders ReadStorageFolders(const ProfileFolders& folders) {
    StorageFolders result{folders.user / NAND_DIR, {}, folders.user / SDMC_DIR,
                          folders.user / LOAD_DIR};
    std::error_code ec;
    const auto file = folders.config / "qt-config.ini";
    if (fs::is_regular_file(file, ec)) {
        CSimpleIniA ini;
        LoadIni(ini, file);
        const auto read = [&](const char* key, fs::path& path) {
            std::string text{ini.GetValue(StorageSection, key, "")};
            std::erase(text, '"');
            const fs::path value{Common::FS::ToU8String(text)};
            if (value.is_absolute()) {
                path = value;
            }
        };
        read("nand_directory", result.nand);
        read("save_directory", result.save);
        read("sdmc_directory", result.sdmc);
        read("load_directory", result.load);
    }
    if (result.save.empty()) {
        result.save = result.nand;
    }
    return result;
}

} // namespace

ShaderCacheCopy PlanShaderCacheCopy(const std::vector<fs::path>& sources,
                                    const fs::path& destination) {
    struct Newest {
        fs::path source;
        fs::file_time_type time;
        std::uintmax_t size{};
    };
    // Newest wins per file across the sources.
    std::map<fs::path, Newest> newest;
    const auto now = fs::file_time_type::clock::now();
    for (const auto& root : sources) {
        std::error_code ec;
        if (!fs::is_directory(root, ec) || fs::is_symlink(root, ec)) {
            continue;
        }
        for (auto it = fs::recursive_directory_iterator(
                 root, fs::directory_options::skip_permission_denied, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            std::error_code entry_ec;
            if (it->is_symlink(entry_ec)) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(entry_ec)) {
                continue;
            }
            const auto name = Common::FS::PathToUTF8String(it->path().filename());
            if (name.ends_with(".fritchii-copy") || name.ends_with(".migrating")) {
                continue; // a copy another program left half done
            }
            if (IsRecipe(it->path()) || IsMadeFromRecipe(name)) {
                continue;
            }
            const auto time = it->last_write_time(entry_ec);
            const auto size = entry_ec ? 0 : it->file_size(entry_ec);
            if (entry_ec) {
                continue;
            }
            // Written in the last seconds: the old emulator may still be writing it.
            const auto age = now - time;
            if (age >= decltype(age)::zero() && age < std::chrono::seconds{10}) {
                continue;
            }
            const auto [entry, added] = newest.try_emplace(it->path().lexically_relative(root),
                                                           Newest{it->path(), time, size});
            if (!added && time > entry->second.time) {
                entry->second = Newest{it->path(), time, size};
            }
        }
    }

    ShaderCacheCopy plan;
    const auto add = [&](const Newest& from, const fs::path& target) {
        plan.files.push_back({from.source, target, from.size});
        plan.bytes += from.size;
    };
    // True when `target` is missing or older than `from` (and not the same file copied before).
    const auto wanted = [](const Newest& from, const fs::path& target) {
        std::error_code ec;
        if (!fs::exists(target, ec)) {
            return !ec;
        }
        const auto time = fs::last_write_time(target, ec);
        return !ec && time < from.time;
    };
    std::vector<fs::path> own_copied; // this fork's caches copied under their own names
    for (const auto& [relative, from] : newest) {
        const auto name = Common::FS::PathToUTF8String(relative.filename());
        if (IsOwnMergeLog(name)) {
            continue;
        }
        const auto target = destination / relative;
        const auto imported = ImportedPipelineName(name);
        std::error_code ec;
        if (!imported.empty() && fs::exists(target, ec)) {
            // Fritchii has its own cache of this game already (played since the import): keep
            // it, and put the old one beside it for the boot to merge.
            const bool same = fs::file_size(target, ec) == from.size && !ec &&
                              fs::last_write_time(target, ec) == from.time && !ec;
            if (!same && wanted(from, target.parent_path() / imported)) {
                add(from, target.parent_path() / imported);
            }
            continue;
        }
        if (wanted(from, target)) {
            add(from, target);
            if (!imported.empty()) {
                own_copied.push_back(relative);
            }
        }
    }
    // A merge log goes with its cache, and only when that cache was copied under its own name.
    for (const auto& [relative, from] : newest) {
        const auto name = Common::FS::PathToUTF8String(relative.filename());
        if (!IsOwnMergeLog(name)) {
            continue;
        }
        auto cache = relative;
        cache.replace_extension(); // drops ".merged"
        if (std::ranges::find(own_copied, cache) != own_copied.end()) {
            add(from, destination / relative);
        }
    }
    return plan;
}

ShaderCacheCopyResult CopyShaderCache(const ShaderCacheCopy& plan,
                                      std::atomic<std::uintmax_t>* copied) {
    ShaderCacheCopyResult result;
    for (const auto& file : plan.files) {
        std::error_code ec;
        auto temporary = file.destination;
        temporary += ".fritchii-copy";
        fs::create_directories(file.destination.parent_path(), ec);
        if (!ec) {
            fs::copy_file(file.source, temporary, fs::copy_options::overwrite_existing, ec);
        }
        if (!ec) {
            // Keep the old file's time, so a later newest-wins pass compares real ages.
            std::error_code time_ec;
            const auto time = fs::last_write_time(file.source, time_ec);
            if (!time_ec) {
                fs::last_write_time(temporary, time, time_ec);
            }
            fs::rename(temporary, file.destination, ec);
        }
        if (ec) {
            std::error_code ignored;
            fs::remove(temporary, ignored);
            if (result.failed++ == 0) {
                result.first_error =
                    Common::FS::PathToUTF8String(file.source) + ": " + ec.message();
            }
        } else {
            ++result.files;
            result.bytes += file.size;
        }
        if (copied) {
            copied->fetch_add(file.size, std::memory_order_relaxed);
        }
    }
    return result;
}

ProfileImportPlan PlanProfileImport(const ProfileFolders& from, const ProfileFolders& own,
                                    const fs::path& state_dir, const ProfileImportChoice& choice) {
    ProfileImportPlan result{.from = from, .own = own};
    result.plan.strategy = Migration::Strategy::Copy;
    result.plan.state_dir = state_dir;
    result.plan.skip = IsRecipe;
    const auto source = ReadStorageFolders(from);
    const auto target = ReadStorageFolders(own);

    using Folders = std::vector<std::pair<fs::path, fs::path>>;
    const auto add = [&](ImportPart part, bool ticked, const Folders& folders) {
        if (!ticked) {
            return;
        }
        ImportPartInfo info{.part = part};
        auto newest = fs::file_time_type::min();
        auto own_newest = fs::file_time_type::min();
        for (const auto& [old_folder, own_folder] : folders) {
            std::error_code ec;
            if (!fs::is_directory(old_folder, ec)) {
                continue;
            }
            const auto contents = Contents(old_folder);
            if (contents.files == 0) {
                continue;
            }
            // A folder may be a link to another emulator's (earlier imports made them): the files
            // it leads to are copied.
            const auto real = fs::canonical(old_folder, ec);
            result.plan.roots.push_back({ec ? old_folder : real, own_folder});
            info.files += contents.files;
            info.bytes += contents.bytes;
            newest = (std::max)(newest, contents.newest);
            own_newest = (std::max)(own_newest, Contents(own_folder).newest);
        }
        if (info.files != 0) {
            info.own_newer = own_newest > newest;
            result.bytes += info.bytes;
            result.parts.push_back(info);
        }
    };
    const auto in_user = [&](std::initializer_list<const char*> names) {
        Folders folders;
        for (const char* name : names) {
            folders.emplace_back(from.user / name, own.user / name);
        }
        return folders;
    };

    auto settings = in_user({TAS_DIR, ICONS_DIR, POST_SHADER_DIR, POST_PRESET_DIR, STREAMLINE_DIR,
                             FIDELITYFX_DIR});
    settings.insert(settings.begin(), {from.config, own.config});
    add(ImportPart::Settings, choice.settings, settings);

    // The user profiles the saves belong to are system saves, always in the nand.
    auto saves = in_user({AMIIBO_DIR, PLAY_TIME_DIR});
    saves.emplace_back(source.save / "user" / "save", target.save / "user" / "save");
    saves.emplace_back(source.save / "user" / "saveMeta", target.save / "user" / "saveMeta");
    saves.emplace_back(source.nand / "system" / "save", target.nand / "system" / "save");
    add(ImportPart::Saves, choice.saves, saves);

    auto system = in_user({KEYS_DIR});
    system.emplace_back(source.nand / "system" / "Contents", target.nand / "system" / "Contents");
    add(ImportPart::System, choice.system, system);

    add(ImportPart::Updates, choice.updates,
        {{source.nand / "user" / "Contents", target.nand / "user" / "Contents"},
         {source.sdmc, target.sdmc}});
    add(ImportPart::Mods, choice.mods, {{source.load, target.load}});

    if (choice.shaders) {
        result.shaders = PlanShaderCacheCopy({from.cache / SHADER_DIR}, own.cache / SHADER_DIR);
        if (!result.shaders.files.empty()) {
            result.bytes += result.shaders.bytes;
            result.parts.push_back({.part = ImportPart::Shaders,
                                    .files = result.shaders.files.size(),
                                    .bytes = result.shaders.bytes});
        }
    }
    return result;
}

std::optional<SpaceShortage> FindSpaceShortage(const ProfileImportPlan& plan) {
    constexpr std::uintmax_t Spare = std::uintmax_t{1} << 30;
    std::map<fs::path, SpaceShortage> disks;
    const auto need = [&](const fs::path& destination, std::uintmax_t bytes) {
        auto& disk = disks[destination.root_name()]; // one entry for everything on Linux
        disk.folder = destination;
        disk.needed += bytes;
    };
    for (const auto& root : plan.plan.roots) {
        need(root.destination, Contents(root.source).bytes);
    }
    if (!plan.shaders.files.empty()) {
        need(plan.own.cache / SHADER_DIR, plan.shaders.bytes);
    }
    for (auto& [name, disk] : disks) {
        std::error_code ec;
        while (!fs::exists(disk.folder, ec) && disk.folder.has_relative_path()) {
            disk.folder = disk.folder.parent_path();
        }
        const auto space = fs::space(disk.folder, ec);
        disk.needed += Spare;
        disk.available = ec ? 0 : space.available;
        if (disk.available < disk.needed) {
            return disk;
        }
    }
    return std::nullopt;
}

ShaderCacheCopyResult RunProfileImport(const ProfileImportPlan& plan) {
    if (!plan.plan.roots.empty()) {
        for (const auto& root : plan.plan.roots) {
            std::error_code ec;
            if (fs::is_directory(root.destination, ec) && fs::is_empty(root.destination, ec)) {
                fs::remove(root.destination, ec); // made before the import, not worth a backup
            }
        }
        Migration::RunImport(plan.plan, [&](const std::vector<Migration::Root>& staged) {
            for (std::size_t i = 0; i < staged.size(); ++i) {
                if (plan.plan.roots[i].destination == plan.own.config) {
                    RemapImportedConfig(staged[i].destination, plan.from.user, plan.own.user);
                    KeepOwnStorageFolders(staged[i].destination, plan.own.config);
                }
            }
        });
#ifdef _WIN32
        // The player's switch file sits beside the other folders. Ember's own one stays.
        if (std::ranges::find(plan.parts, ImportPart::Settings, &ImportPartInfo::part) !=
            plan.parts.end()) {
            std::error_code ec;
            fs::copy_file(plan.from.user / "nx2_switches.txt", plan.own.user / "nx2_switches.txt",
                          fs::copy_options::skip_existing, ec);
        }
#endif
    }
    // Last, once the data is in place: a file that fails is only a cache miss.
    return CopyShaderCache(plan.shaders);
}

fs::path RemapImportedPath(const fs::path& value, const fs::path& source,
                           const fs::path& destination) {
    if (value.empty() || !value.is_absolute()) {
        return value;
    }
    const auto normalized = value.lexically_normal();
    auto root = source.lexically_normal();
    if (root.filename().empty()) {
        root = root.parent_path();
    }
    auto current = normalized.begin();
    for (const auto& component : root) {
        if (current == normalized.end()) {
            return value;
        }
#ifdef _WIN32
        auto left = component.wstring();
        auto right = current->wstring();
        std::transform(left.begin(), left.end(), left.begin(), ::towlower);
        std::transform(right.begin(), right.end(), right.begin(), ::towlower);
        if (left != right) {
            return value;
        }
#else
        if (component != *current) {
            return value;
        }
#endif
        ++current;
    }
    auto mapped = destination;
    for (; current != normalized.end(); ++current) {
        mapped /= *current;
    }
    return mapped.lexically_normal();
}

void RemapImportedConfig(const fs::path& config_directory, const fs::path& source,
                         const fs::path& destination) {
    if (!fs::is_directory(config_directory)) {
        return;
    }
    for (const auto& entry : fs::recursive_directory_iterator(config_directory)) {
        if (entry.path().extension() != ".ini" || !entry.is_regular_file()) {
            continue;
        }
        CSimpleIniA ini;
        LoadIni(ini, entry.path());
        bool changed = false;
        const auto remap = [&](const char* section, const char* key) {
            const auto* value = ini.GetValue(section, key);
            if (!value) {
                return;
            }
            std::string decoded{value};
            std::erase(decoded, '"');
            const auto path = Common::FS::ToU8String(decoded);
            const auto mapped = RemapImportedPath(fs::path{path}, source, destination);
            if (mapped != fs::path{path}) {
                const auto text = Common::FS::PathToUTF8String(mapped);
                if (ini.SetValue(section, key, text.c_str()) < 0) {
                    throw std::runtime_error("Could not remap imported configuration");
                }
                changed = true;
            }
        };
        for (const auto* key : StorageKeys) {
            remap(StorageSection, key);
        }
        remap("Screenshots", "screenshot_path");
        if (changed) {
            SaveIni(ini, entry.path());
        }
    }
}

void KeepOwnStorageFolders(const fs::path& config_directory, const fs::path& own_config) {
    if (!fs::is_directory(config_directory)) {
        return;
    }
    CSimpleIniA own;
    std::error_code ec;
    if (fs::is_regular_file(own_config / "qt-config.ini", ec)) {
        LoadIni(own, own_config / "qt-config.ini");
    }
    for (const auto& entry : fs::recursive_directory_iterator(config_directory)) {
        if (entry.path().extension() != ".ini" || !entry.is_regular_file()) {
            continue;
        }
        CSimpleIniA ini;
        LoadIni(ini, entry.path());
        const bool main_config = entry.path() == config_directory / "qt-config.ini";
        bool changed = false;
        for (const std::string key : StorageKeys) {
            for (const auto& name : {key, key + "\\default"}) {
                const char* const value =
                    main_config ? own.GetValue(StorageSection, name.c_str()) : nullptr;
                if (value != nullptr) {
                    if (ini.SetValue(StorageSection, name.c_str(), value) < 0) {
                        throw std::runtime_error("Could not keep Ember's storage folders");
                    }
                    changed = true;
                } else {
                    changed |= ini.Delete(StorageSection, name.c_str());
                }
            }
        }
        if (changed) {
            SaveIni(ini, entry.path());
        }
    }
}

} // namespace FrontendCommon
