// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include "common/fs/profile_migration.h"

namespace FrontendCommon {

/// What the player picked in the import dialog: another emulator's data folder and the parts of it
/// to copy into Ember. The folder is only ever read.
struct ProfileImportChoice {
    std::string folder;   ///< The data folder's full path, UTF-8.
    bool settings = true; ///< Settings, controls and input profiles, switches, downloaded runtimes
    bool saves = true;    ///< Saves with their user profiles, play time, amiibo
    bool system = true;   ///< Keys and firmware
    bool updates = true;  ///< Installed updates and DLC, SD card
    bool mods = false;
    bool shaders = false; ///< The shader cache the player's own games built

    [[nodiscard]] bool Any() const;
    [[nodiscard]] std::string Serialize() const;
    [[nodiscard]] static std::optional<ProfileImportChoice> Parse(const std::string& text);
};

/// Where a profile keeps its data. On Windows config and cache are inside user.
struct ProfileFolders {
    std::filesystem::path user;
    std::filesystem::path config;
    std::filesystem::path cache;
};

/// Ember's own folders.
ProfileFolders OwnProfileFolders();

/// The profile in the folder the player picked: the folder itself, the "user" folder of a portable
/// emulator inside it, or the folder above when they picked its config, nand or keys folder.
/// Nullopt when there is no emulator data there.
std::optional<ProfileFolders> FindProfileFolder(const std::filesystem::path& picked);

/// Whether one of the folders is Ember's own, inside it or around it.
bool OverlapsOwnProfile(const ProfileFolders& folders, const ProfileFolders& own);

enum class ImportPart { Settings, Saves, System, Updates, Mods, Shaders };

/// One ticked part the source folder really has something for.
struct ImportPartInfo {
    ImportPart part{};
    std::size_t files{};
    std::uintmax_t bytes{};
    bool own_newer{}; ///< Ember already has a newer file in the folders this part replaces
};

/// The shader cache files an import copies into Ember's. Copied, never moved.
struct ShaderCacheCopy {
    struct File {
        std::filesystem::path source;
        std::filesystem::path destination;
        std::uintmax_t size{};
    };
    std::vector<File> files;
    std::uintmax_t bytes{};
};

/// What `sources` (old shader folders, merged newest-wins per file) hold that `destination`
/// lacks or has an older copy of. This fork's own pipeline caches already in `destination` are
/// never replaced: the old one goes beside it as vulkan-frizti-imported.* and the pipeline cache
/// merges it at the next boot of that game (MergeCompatiblePipelineCaches). Recipes (*.nx2recipe,
/// all rights reserved) and the "precompiled" files assembled from one are always left out.
ShaderCacheCopy PlanShaderCacheCopy(const std::vector<std::filesystem::path>& sources,
                                    const std::filesystem::path& destination);

struct ShaderCacheCopyResult {
    std::size_t files{};
    std::uintmax_t bytes{};
    std::size_t failed{};
    std::string first_error; ///< The first failed file and why, for the log
};

/// Copies the planned files (each through a temporary name, then renamed), adding the bytes of
/// every finished file to `copied`. A file that fails is counted and skipped.
ShaderCacheCopyResult CopyShaderCache(const ShaderCacheCopy& plan,
                                      std::atomic<std::uintmax_t>* copied = nullptr);

/// Everything an import will do, worked out without changing anything.
struct ProfileImportPlan {
    Common::FS::ProfileMigration::Plan plan; ///< The folders, always Strategy::Copy
    std::vector<ImportPartInfo> parts;
    ShaderCacheCopy shaders;
    std::uintmax_t bytes{};
    ProfileFolders from;
    ProfileFolders own;
};

/// Ember's folders of a ticked part are replaced as a whole (kept as backups); the shader cache is
/// merged file by file. A nand, sdmc, save or mod folder the source's settings moved elsewhere is
/// copied from there.
ProfileImportPlan PlanProfileImport(const ProfileFolders& from, const ProfileFolders& own,
                                    const std::filesystem::path& state_dir,
                                    const ProfileImportChoice& choice);

struct SpaceShortage {
    std::filesystem::path folder; ///< On the disk that is too full
    std::uintmax_t needed{};
    std::uintmax_t available{};
};

/// The first disk without room for its share of the import and 1 GiB to spare.
std::optional<SpaceShortage> FindSpaceShortage(const ProfileImportPlan& plan);

/// Runs the import. Throws, with Ember's data as it was, when a folder could not be copied. A
/// shader cache file that fails is only counted.
ShaderCacheCopyResult RunProfileImport(const ProfileImportPlan& plan);

std::filesystem::path ProfileImportStateDirectory();
/// Whether to offer an import: another emulator's folder is there and the player has not decided.
bool NeedsLegacyProfileImport();
/// Help > Import from Another Emulator Folder: asks the next launch to run `choice`, before
/// anything reads the settings.
void RequestProfileImport(const ProfileImportChoice& choice);
/// Forgets the request.
void CancelProfileImportRequest();
/// Takes the request (its file is removed), puts back an interrupted import and clears the
/// done/fresh state, so the import runs. Nullopt without one, or when its folder is gone.
std::optional<ProfileImportChoice> TakeProfileImportRequest();
/// Throws while an interrupted import waits to be put back.
void CheckLegacyProfileBeforeConfig();
std::filesystem::path RemapImportedPath(const std::filesystem::path& value,
                                        const std::filesystem::path& source,
                                        const std::filesystem::path& destination);
void RemapImportedConfig(const std::filesystem::path& config_directory,
                         const std::filesystem::path& source,
                         const std::filesystem::path& destination);
/// Gives the imported settings in `config_directory` the storage folders of the settings in
/// `own_config` (Ember's defaults when it has none), so Ember never writes into a folder that
/// another emulator uses.
void KeepOwnStorageFolders(const std::filesystem::path& config_directory,
                           const std::filesystem::path& own_config);

} // namespace FrontendCommon
