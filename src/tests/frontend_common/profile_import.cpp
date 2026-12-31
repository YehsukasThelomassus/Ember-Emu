// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#ifndef SI_NO_CONVERSION
#define SI_NO_CONVERSION 1
#endif
#include <SimpleIni.h>
#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "common/fs/profile_migration.h"
#include "frontend_common/profile_import.h"

namespace fs = std::filesystem;
namespace Migration = Common::FS::ProfileMigration;
using namespace FrontendCommon;

namespace {
void SetEnv(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

fs::path UniqueTempPath(const std::string& name) {
    return fs::temp_directory_path() / (name + std::to_string(std::random_device{}()));
}

/// The tests never see this PC's own emulator folders: every data folder the program knows is
/// below a temporary one, from before anything asks for a path.
const fs::path data_root = [] {
    const auto root = UniqueTempPath("ember-import-data-");
    fs::create_directories(root);
    for (const char* name : {"EDEN_NX2_APPDATA_ROOT", "XDG_DATA_HOME", "XDG_CONFIG_HOME",
                             "XDG_CACHE_HOME"}) {
        SetEnv(name, root.string());
    }
    std::atexit([] {
        std::error_code error;
        fs::remove_all(data_root, error);
    });
    return root;
}();

struct Fixture {
    fs::path root = UniqueTempPath("lichii-import-config-");
    Fixture() {
        fs::create_directories(root);
    }
    ~Fixture() {
        std::error_code error;
        fs::remove_all(root, error);
    }
};

void Write(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream{path, std::ios::binary} << text;
}

std::string Read(const fs::path& path) {
    std::ifstream file{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{file}, {}};
}

void SetAge(const fs::path& path, std::chrono::hours age) {
    fs::last_write_time(path, fs::file_time_type::clock::now() - age);
}

std::string Utf8(const fs::path& path) {
    return Common::FS::PathToUTF8String(path);
}

/// Every file below `folder` with its text and time, to show that nothing there changed.
std::map<std::string, std::pair<std::string, fs::file_time_type>> Snapshot(const fs::path& folder) {
    std::map<std::string, std::pair<std::string, fs::file_time_type>> result;
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        const auto name = Utf8(entry.path().lexically_relative(folder));
        result[name] = entry.is_regular_file()
                           ? std::pair{Read(entry.path()), entry.last_write_time()}
                           : std::pair{std::string{"<folder>"}, fs::file_time_type::min()};
    }
    return result;
}

ProfileFolders Folders(const fs::path& user) {
    return {user, user / CONFIG_DIR, user / CACHE_DIR};
}

/// An old emulator's data folder with something for every part, a day old.
ProfileFolders MakeOldProfile(const fs::path& user) {
    Write(user / "config/qt-config.ini", "[UI]\ntheme=old\n");
    Write(user / "config/input/pad.ini", "[Controls]\nbutton_a=1\n");
    Write(user / "config/custom/0400000000000000.ini", "[Core]\nx=1\n");
    Write(user / "nx2_switches.txt", "OLD=1\n");
    Write(user / "nand/user/save/0000000000000000/A/game/save.bin", "old save");
    Write(user / "nand/system/save/8000000000000010/su/avators/profiles.dat", "old users");
    Write(user / "play_time/playtime.bin", "time");
    Write(user / "keys/prod.keys", "not a key");
    Write(user / "nand/system/Contents/registered/firmware.nca", "not firmware");
    Write(user / "nand/user/Contents/registered/update.nca", "an update");
    Write(user / "sdmc/Nintendo/file.bin", "sd card");
    Write(user / "load/0400000000000000/mod/file.bin", "a mod");
    Write(user / "load/0400000000000000/mod/hidden.nx2recipe", "a recipe");
    Write(user / "cache/shader/0400000000000000/vulkan-frizti.fork-v54.bin", "pipelines");
    Write(user / "cache/shader/0400000000000000/game.nx2recipe", "a recipe");
    Write(user / "cache/shader/0400000000000000/GAME.NX2RECIPE.nx2Recipe", "a recipe");
    Write(user / "cache/shader/0400000000000000/precompiled.fork-v54.bin", "from a recipe");
    for (const auto& entry : fs::recursive_directory_iterator(user)) {
        if (entry.is_regular_file()) {
            SetAge(entry.path(), std::chrono::hours{24});
        }
    }
    return Folders(user);
}

ProfileImportChoice Everything() {
    return {.mods = true, .shaders = true};
}

const ImportPartInfo* FindPart(const ProfileImportPlan& plan, ImportPart part) {
    const auto it = std::ranges::find(plan.parts, part, &ImportPartInfo::part);
    return it == plan.parts.end() ? nullptr : &*it;
}

/// The backups an import left beside `folder`.
std::vector<fs::path> Backups(const fs::path& folder) {
    std::vector<fs::path> result;
    for (const auto& entry : fs::directory_iterator(folder.parent_path())) {
        const auto name = Utf8(entry.path().filename());
        if (name.starts_with(Utf8(folder.filename()) + ".lichii-import-") &&
            name.ends_with(".backup")) {
            result.push_back(entry.path());
        }
    }
    return result;
}
} // namespace

TEST_CASE("An import request keeps the folder and the ticked parts", "[import]") {
    Fixture fixture;
    ProfileImportChoice choice = Everything();
    choice.folder = Utf8(fixture.root / Common::FS::ToU8String("Spiele \xC3\xBC = 1"));
    choice.saves = false;
    const auto parsed = ProfileImportChoice::Parse(choice.Serialize());
    REQUIRE(parsed);
    CHECK(parsed->folder == choice.folder);
    CHECK(parsed->settings);
    CHECK_FALSE(parsed->saves);
    CHECK(parsed->system);
    CHECK(parsed->updates);
    CHECK(parsed->mods);
    CHECK(parsed->shaders);
    // A part that isn't named is not copied, and neither is anything without a full path.
    CHECK_FALSE(ProfileImportChoice::Parse(choice.folder + "\nsaves=1\n")->settings);
    CHECK_FALSE(ProfileImportChoice::Parse(choice.folder + "\n"));
    CHECK_FALSE(ProfileImportChoice::Parse("eden\nsaves=1\n"));
    CHECK_FALSE(ProfileImportChoice::Parse("..\\eden\nsaves=1\n"));
    CHECK_FALSE(ProfileImportChoice::Parse(""));
    // The dialog starts without mods and the shader cache.
    CHECK_FALSE(ProfileImportChoice{}.mods);
    CHECK_FALSE(ProfileImportChoice{}.shaders);
}

TEST_CASE("A picked folder leads to the emulator data in it", "[import]") {
    Fixture fixture;
    const auto user = fixture.root / "emulator" / "user";
    MakeOldProfile(user);
    for (const auto& picked : {user, user.parent_path(), user / "config", user / "nand",
                               user / "keys", user / ""}) {
        const auto found = FindProfileFolder(picked);
        REQUIRE(found);
        CHECK(fs::equivalent(found->user, user));
        CHECK(found->config == found->user / "config");
        CHECK(found->cache == found->user / "cache");
    }
    fs::create_directories(fixture.root / "photos");
    CHECK_FALSE(FindProfileFolder(fixture.root / "photos"));
    CHECK_FALSE(FindProfileFolder(fixture.root / "missing"));
    CHECK_FALSE(FindProfileFolder(user / "config/qt-config.ini"));
    CHECK_FALSE(FindProfileFolder("emulator"));
    CHECK_FALSE(FindProfileFolder({}));
}

TEST_CASE("Ember never imports from its own folder", "[import]") {
    Fixture fixture;
    const auto own = Folders(fixture.root / "ember-emu");
    fs::create_directories(own.config);
    CHECK(OverlapsOwnProfile(own, own));
    CHECK(OverlapsOwnProfile(Folders(own.user / "nand"), own));
    CHECK(OverlapsOwnProfile(Folders(fixture.root), own));
    CHECK_FALSE(OverlapsOwnProfile(Folders(fixture.root / "fritchii"), own));
    CHECK_FALSE(OverlapsOwnProfile(Folders(fixture.root / "ember-emu-old"), own));
}

TEST_CASE("An import copies the ticked parts and leaves the source as it was", "[import]") {
    Fixture fixture;
    const auto from = MakeOldProfile(fixture.root / "fritchii");
    const auto own = Folders(fixture.root / "ember-emu");
    const auto before = Snapshot(from.user);
    const auto state = fixture.root / "ember-emu.migration";

    const auto plan = PlanProfileImport(from, own, state, Everything());
    CHECK(plan.parts.size() == 6);
    CHECK_FALSE(fs::exists(own.user)); // planning changes nothing
    for (const auto& root : plan.plan.roots) {
        CHECK(root.strategy.value_or(plan.plan.strategy) == Migration::Strategy::Copy);
    }
    const auto shaders = RunProfileImport(plan);
    CHECK(shaders.files == 1);
    CHECK(shaders.failed == 0);
    CHECK(Snapshot(from.user) == before);
    CHECK(Migration::GetState(state) == Migration::State::Complete);

    for (const char* name :
         {"config/input/pad.ini", "config/custom/0400000000000000.ini",
          "nand/user/save/0000000000000000/A/game/save.bin",
          "nand/system/save/8000000000000010/su/avators/profiles.dat", "play_time/playtime.bin",
          "keys/prod.keys", "nand/system/Contents/registered/firmware.nca",
          "nand/user/Contents/registered/update.nca", "sdmc/Nintendo/file.bin",
          "load/0400000000000000/mod/file.bin",
          "cache/shader/0400000000000000/vulkan-frizti.fork-v54.bin"}) {
        INFO(name);
        CHECK(Read(own.user / name) == Read(from.user / name));
    }
#ifdef _WIN32
    CHECK(Read(own.user / "nx2_switches.txt") == "OLD=1\n");
#endif
    // Recipes and what was made from them stay behind, wherever they were.
    for (const auto& [name, contents] : Snapshot(own.user)) {
        INFO(name);
        CHECK(contents.first != "a recipe");
        CHECK(contents.first != "from a recipe");
    }
}

TEST_CASE("Parts that are not ticked are not copied", "[import]") {
    Fixture fixture;
    const auto from = MakeOldProfile(fixture.root / "fritchii");
    const auto own = Folders(fixture.root / "ember-emu");
    const ProfileImportChoice only_saves{
        .settings = false, .saves = true, .system = false, .updates = false};
    const auto plan = PlanProfileImport(from, own, fixture.root / "state", only_saves);
    REQUIRE(plan.parts.size() == 1);
    CHECK(plan.parts[0].part == ImportPart::Saves);
    CHECK(plan.parts[0].files == 3);
    CHECK(plan.bytes == std::string{"old save"}.size() + std::string{"old users"}.size() +
                            std::string{"time"}.size());
    RunProfileImport(plan);
    CHECK(fs::exists(own.user / "nand/user/save/0000000000000000/A/game/save.bin"));
    for (const char* name : {"config", "keys", "nand/user/Contents", "nand/system/Contents",
                             "sdmc", "load", "cache", "nx2_switches.txt"}) {
        INFO(name);
        CHECK_FALSE(fs::exists(own.user / name));
    }
}

TEST_CASE("Newer Ember data is reported before, and kept as a backup after", "[import]") {
    Fixture fixture;
    const auto from = MakeOldProfile(fixture.root / "fritchii");
    const auto own = Folders(fixture.root / "ember-emu");
    const auto save = own.user / "nand/user/save/0000000000000000/B/game/save.bin";
    Write(save, "new save");
    Write(own.user / "keys/prod.keys", "older");
    SetAge(own.user / "keys/prod.keys", std::chrono::hours{48});
    Write(own.user / "nx2_switches.txt", "MINE=1\n");

    const auto plan = PlanProfileImport(from, own, fixture.root / "state", Everything());
    REQUIRE(FindPart(plan, ImportPart::Saves));
    CHECK(FindPart(plan, ImportPart::Saves)->own_newer);
    CHECK_FALSE(FindPart(plan, ImportPart::System)->own_newer);
    CHECK_FALSE(FindPart(plan, ImportPart::Settings)->own_newer); // Ember has none yet
    RunProfileImport(plan);
    CHECK_FALSE(fs::exists(save));
    const auto backups = Backups(own.user / "nand/user/save");
    REQUIRE(backups.size() == 1);
    CHECK(Read(backups[0] / "0000000000000000/B/game/save.bin") == "new save");
#ifdef _WIN32
    CHECK(Read(own.user / "nx2_switches.txt") == "MINE=1\n");
#endif
}

TEST_CASE("Folders the old settings moved are copied, never shared", "[import]") {
    Fixture fixture;
    const auto from = MakeOldProfile(fixture.root / "fritchii");
    const auto own = Folders(fixture.root / "ember-emu");
    const auto moved = fixture.root / "big disk" / "nand";
    fs::create_directories(moved.parent_path());
    fs::rename(from.user / "nand", moved);
    const auto pictures = fixture.root / "pictures";
    Write(from.config / "qt-config.ini",
          "[Data%20Storage]\nnand_directory=" + moved.generic_string() +
              "\nnand_directory\\default=false\nsave_directory=\nsdmc_directory=" +
              (from.user / "sdmc").generic_string() +
              "\nuse_virtual_sd=true\n[Screenshots]\nscreenshot_path=" +
              pictures.generic_string() + "\n");
    const auto before = Snapshot(moved);
    RunProfileImport(PlanProfileImport(from, own, fixture.root / "state", Everything()));
    CHECK(Snapshot(moved) == before);
    CHECK(Read(own.user / "nand/user/save/0000000000000000/A/game/save.bin") == "old save");
    CHECK(Read(own.user / "nand/system/Contents/registered/firmware.nca") == "not firmware");

    const auto config = Read(own.config / "qt-config.ini");
    CSimpleIniA ini;
    REQUIRE(ini.LoadData(config) >= 0);
    CHECK(ini.GetValue("Data%20Storage", "nand_directory") == nullptr);
    CHECK(ini.GetValue("Data%20Storage", "nand_directory\\default") == nullptr);
    CHECK(ini.GetValue("Data%20Storage", "sdmc_directory") == nullptr);
    CHECK(std::string{ini.GetValue("Data%20Storage", "use_virtual_sd", "")} == "true");
    CHECK(fs::path{ini.GetValue("Screenshots", "screenshot_path", "")} == pictures);
    CHECK(config.find("fritchii") == std::string::npos);
}

TEST_CASE("Ember's own storage folders survive an import of settings", "[import]") {
    Fixture fixture;
    const auto from = MakeOldProfile(fixture.root / "fritchii");
    const auto own = Folders(fixture.root / "ember-emu");
    const auto nand = fixture.root / "ember nand";
    Write(own.config / "qt-config.ini",
          "[Data%20Storage]\nnand_directory=" + nand.generic_string() +
              "\nnand_directory\\default=false\n");
    RunProfileImport(PlanProfileImport(from, own, fixture.root / "state", Everything()));
    CHECK(Read(nand / "user/save/0000000000000000/A/game/save.bin") == "old save");
    CHECK_FALSE(fs::exists(own.user / "nand"));
    CSimpleIniA ini;
    REQUIRE(ini.LoadData(Read(own.config / "qt-config.ini")) >= 0);
    CHECK(fs::path{ini.GetValue("Data%20Storage", "nand_directory", "")} == nand);
    CHECK(std::string{ini.GetValue("UI", "theme", "")} == "old");
}

TEST_CASE("A disk that is too full is named before anything is copied", "[import]") {
    Fixture fixture;
    const auto from = MakeOldProfile(fixture.root / "fritchii");
    auto plan = PlanProfileImport(from, Folders(fixture.root / "ember-emu"),
                                  fixture.root / "state", Everything());
    CHECK(plan.shaders.files.size() == 1);
    plan.shaders.bytes = std::uintmax_t{1} << 60;
    const auto shortage = FindSpaceShortage(plan);
    REQUIRE(shortage);
    CHECK(shortage->needed > shortage->available);
    CHECK(fs::exists(shortage->folder));
}

TEST_CASE("A failed import leaves Ember's data as it was", "[import]") {
    Fixture fixture;
    const auto from = MakeOldProfile(fixture.root / "fritchii");
    const auto own = Folders(fixture.root / "ember-emu");
    Write(own.config / "qt-config.ini", "[UI]\ntheme=mine\n");
    Write(own.user / "keys/prod.keys", "mine");
    const auto plan = PlanProfileImport(from, own, fixture.root / "state", Everything());
    // A source folder that goes away between the plan and the copy.
    const auto before = Snapshot(own.user);
    fs::remove_all(from.user / "sdmc");
    CHECK_THROWS(RunProfileImport(plan));
    CHECK(Snapshot(own.user) == before);
}

TEST_CASE("The offer to import, a request and a decision", "[import]") {
    const auto cwd = fs::current_path();
    Common::FS::SetAppDirectory("");
    if (Common::FS::IsPortableMode()) {
        SKIP("a user folder beside the test program");
    }
    const auto own = OwnProfileFolders();
    CHECK(own.user == data_root / "ember-emu");
    CHECK_FALSE(NeedsLegacyProfileImport());
    MakeOldProfile(data_root / "fritchii");
    CHECK(NeedsLegacyProfileImport());
    CHECK_NOTHROW(CheckLegacyProfileBeforeConfig());
    Migration::MarkFresh(ProfileImportStateDirectory());
    CHECK_FALSE(NeedsLegacyProfileImport());

    CHECK_FALSE(TakeProfileImportRequest());
    ProfileImportChoice choice{.folder = Utf8(data_root / "fritchii")};
    RequestProfileImport(choice);
    const auto taken = TakeProfileImportRequest();
    REQUIRE(taken);
    CHECK(taken->folder == choice.folder);
    CHECK_FALSE(TakeProfileImportRequest()); // only once
    RequestProfileImport(choice);
    CancelProfileImportRequest();
    CHECK_FALSE(TakeProfileImportRequest());
    CHECK(Migration::GetState(ProfileImportStateDirectory()) == Migration::State::Unresolved);
    // Neither a folder without emulator data nor Ember's own one is taken.
    choice.folder = Utf8(data_root);
    RequestProfileImport(choice);
    CHECK_FALSE(TakeProfileImportRequest());
    Write(own.config / "qt-config.ini", "[UI]\n");
    choice.folder = Utf8(own.user);
    RequestProfileImport(choice);
    CHECK_FALSE(TakeProfileImportRequest());

    std::ofstream{ProfileImportStateDirectory() / "pending"} << "1\n";
    CHECK(NeedsLegacyProfileImport());
    CHECK_THROWS(CheckLegacyProfileBeforeConfig());
    for (const auto& entry : fs::directory_iterator(data_root)) {
        fs::remove_all(entry.path());
    }
    fs::current_path(cwd);
}

TEST_CASE("Imported paths are remapped by path component", "[migration]") {
    const auto old_root = fs::absolute("eden");
    const auto new_root = fs::absolute("lichii");
    CHECK(RemapImportedPath(old_root / "custom-nand", old_root, new_root) ==
          new_root / "custom-nand");
    CHECK(RemapImportedPath(old_root, old_root, new_root) == new_root);
    const auto external = old_root.parent_path() / "eden-other" / "save";
    CHECK(RemapImportedPath(external, old_root, new_root) == external);
    const auto escape = old_root / ".." / "external";
    CHECK(RemapImportedPath(escape, old_root, new_root) == escape);
    CHECK(RemapImportedPath({}, old_root, new_root).empty());
    CHECK(RemapImportedPath("relative", old_root, new_root) == "relative");
}

TEST_CASE("Move remaps every raw imported storage path before the source disappears",
          "[migration]") {
    Fixture fixture;
    const auto source = fixture.root / "eden";
    const auto destination = fixture.root / "lichii";
    const auto config = source / "config";
    fs::create_directories(config / "custom");
    constexpr std::array keys{"nand_directory", "save_directory", "sdmc_directory",
                              "load_directory", "tas_directory",  "dump_directory"};
    for (const auto name : {"qt-config.ini", "sdl2-config.ini", "custom/game.ini"}) {
        std::ofstream file{config / name};
        file << "[Data%20Storage]\n";
        for (const auto* key : keys) {
            fs::create_directories(source / key);
            file << key << "=\"" << (source / key).generic_string() << "\"\n";
        }
        fs::create_directories(source / "custom-screenshots");
        file << "[Screenshots]\nscreenshot_path=\""
             << (source / "custom-screenshots").generic_string() << "\"\n";
    }
    const auto state = fixture.root / "lichii.migration";
    Migration::RunImport(
        {{{source, destination}}, Migration::Strategy::Move, state, {}}, [&](const auto& staged) {
            RemapImportedConfig(staged.at(0).destination / "config", source, destination);
        });
    CHECK_FALSE(fs::exists(source));
    for (const auto name : {"qt-config.ini", "sdl2-config.ini", "custom/game.ini"}) {
        std::ifstream file{destination / "config" / name};
        const std::string contents{std::istreambuf_iterator<char>{file}, {}};
        CSimpleIniA ini;
        REQUIRE(ini.LoadData(contents) >= 0);
        for (const auto* key : keys) {
            const fs::path selected{ini.GetValue("Data%20Storage", key, "")};
            CHECK(selected == destination / key);
            CHECK(fs::is_directory(selected));
        }
        const fs::path screenshot{ini.GetValue("Screenshots", "screenshot_path", "")};
        CHECK(screenshot == destination / "custom-screenshots");
        CHECK(fs::is_directory(screenshot));
    }
    CHECK(Migration::GetState(state) == Migration::State::Complete);
}

#if !defined(_WIN32) && !defined(__ANDROID__)
TEST_CASE("The command line starts without a decision and portable user stays untouched", "[migration]") {
    Fixture fixture;
    const auto cwd = fs::current_path();
    const auto read_env = [](const char* name) {
        const auto* value = std::getenv(name);
        return value ? std::optional<std::string>{value} : std::nullopt;
    };
    const auto data_env = read_env("XDG_DATA_HOME");
    const auto config_env = read_env("XDG_CONFIG_HOME");
    const auto cache_env = read_env("XDG_CACHE_HOME");
    struct Restore {
        fs::path cwd;
        std::array<std::optional<std::string>, 3> env;
        ~Restore() {
            fs::current_path(cwd);
            const std::array names{"XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"};
            for (std::size_t i = 0; i < names.size(); ++i) {
                if (env[i]) {
                    setenv(names[i], env[i]->c_str(), 1);
                } else {
                    unsetenv(names[i]);
                }
            }
            Common::FS::SetAppDirectory("");
        }
    } restore{cwd, {data_env, config_env, cache_env}};
    fs::current_path(fixture.root);
    setenv("XDG_DATA_HOME", (fixture.root / "data").c_str(), 1);
    setenv("XDG_CONFIG_HOME", (fixture.root / "config").c_str(), 1);
    setenv("XDG_CACHE_HOME", (fixture.root / "cache").c_str(), 1);
    fs::create_directories(fixture.root / "data/eden");
    fs::create_directories(fixture.root / "config/lichii");
    Common::FS::SetAppDirectory("");
    CHECK(NeedsLegacyProfileImport());
    CHECK_NOTHROW(CheckLegacyProfileBeforeConfig());
    CHECK(fs::is_empty(fixture.root / "config/lichii"));
    Migration::MarkFresh(ProfileImportStateDirectory());
    CHECK_FALSE(NeedsLegacyProfileImport());
    CHECK_NOTHROW(CheckLegacyProfileBeforeConfig());

    fs::create_directories(fixture.root / "user");
    Common::FS::SetAppDirectory("");
    CHECK(Common::FS::IsPortableMode());
    CHECK(Common::FS::GetEdenPath(Common::FS::EdenPath::EdenDir) == fixture.root / "user");
    CHECK(NeedsLegacyProfileImport()); // a portable Ember offers the import too
    Migration::MarkFresh(ProfileImportStateDirectory());
    CHECK_FALSE(NeedsLegacyProfileImport());
    CHECK_NOTHROW(CheckLegacyProfileBeforeConfig());
    CHECK(fs::is_empty(fixture.root / "user"));
}
#endif
