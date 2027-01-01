// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <catch2/catch_test_macros.hpp>
#include "yuzu/fritchii/ember_history.h"

using namespace Ember::SettingsHistory;
namespace fs = std::filesystem;

namespace {
constexpr std::time_t Noon = 1'750'000'000;
constexpr const char* Game = "0400486024DEC000.ini";

/// A made-up config folder, gone at the end.
struct Folder {
    fs::path path;

    Folder() {
        std::random_device random;
        path = fs::temp_directory_path() / ("ember-history-" + std::to_string(random()));
        fs::create_directories(path / "custom");
        Put("qt-config.ini", Config());
        Put("frizti.ini", "revision=7\n");
    }
    ~Folder() {
        std::error_code error;
        fs::remove_all(path, error);
    }
    void Put(const fs::path& name, const std::string& text) const {
        fs::create_directories((path / name).parent_path());
        std::ofstream(path / name, std::ios::binary) << text;
    }
    [[nodiscard]] std::string Get(const fs::path& name) const {
        std::ifstream file(path / name, std::ios::binary);
        return {std::istreambuf_iterator<char>(file), {}};
    }
    SaveResult Save(By by = By::Player, std::string_view name = {}, std::time_t at = Noon) const {
        return Ember::SettingsHistory::Save(path, by, name, at);
    }

    static std::string Config(const std::string& renderer = {}, const std::string& more = {}) {
        return "[Renderer]\noot_render_height\\default=true\noot_render_height=0\n" + renderer +
               "[UI]\nconfirmStop\\default=true\nconfirmStop=0\n" + more;
    }
};

std::vector<Change> Diff(const std::string& before, const std::string& after) {
    return Difference({.main = before}, {.main = after});
}
Change Set(const char* label, const char* before, const char* after) {
    return {Kind::Setting, {}, label, before, after};
}
std::string Value(int value) {
    return Folder::Config("max_anisotropy\\default=false\nmax_anisotropy=" +
                          std::to_string(value) + '\n');
}
} // namespace

TEST_CASE("Changed settings are found by name with their values", "[ember_history]") {
    const std::string base = Folder::Config("use_vsync\\default=false\nuse_vsync=1\n");
    CHECK(Diff(base, base).empty());
    CHECK(Diff(base, Folder::Config("use_vsync\\default=false\nuse_vsync=2\n")) ==
          std::vector{Set("use_vsync", "1", "2")});
    // Back to the default: its value is still named.
    CHECK(Diff(base, Folder::Config("use_vsync\\default=true\nuse_vsync=0\n")) ==
          std::vector{Set("use_vsync", "1", "0")});
    // Windows line ends and spaces around "=" mean the same.
    std::string spaced = base;
    for (size_t at = 0; (at = spaced.find('\n', at)) != std::string::npos; at += 2) {
        spaced.insert(at, 1, '\r');
    }
    CHECK(Diff(base, spaced).empty());
}

TEST_CASE("What a newer version adds at its default is no change", "[ember_history]") {
    const std::string newer = Folder::Config("new_thing\\default=true\nnew_thing=3\n");
    CHECK(Diff(Folder::Config(), newer).empty());
    CHECK(Diff(newer, Folder::Config()).empty());
    CHECK(Diff(Folder::Config(), Folder::Config("new_thing\\default=false\nnew_thing=4\n")) ==
          std::vector{Set("new_thing", "", "4")});
}

TEST_CASE("What changes by itself is no change", "[ember_history]") {
    CHECK(Diff(Folder::Config(),
               Folder::Config(
                   "oot_fps_asked=true\nfrizti_settings_revision=9\n",
                   "Paths\\recentFiles=some.nsp\nPaths\\gamedirs\\1\\path=C:/x\n"
                   "Paths\\gamedirs\\size=1\nUILayout\\geometry=xyz\nfritchii_maxres_off=v6\n"
                   "fullscreen=true\nUIGameList\\favorites\\1\\program_id=5\n"
                   "UIGameList\\favorites\\size=1\nember_setup=smooth\n[Audio]\nvolume=30\n"
                   "audio_muted=true\n[SeenAddOns]\n1\\title_id=5\n1\\seen\\1\\s=Mod\n"))
              .empty());
}

TEST_CASE("Controls, shortcuts, folders and accounts are named, never shown", "[ember_history]") {
    const auto changes = Diff(
        Folder::Config(),
        Folder::Config({}, "Shortcuts\\Main%20Window\\Exit\\KeySeq=Ctrl+Q\n"
                           "Paths\\screenshot_path=C:/somewhere\n"
                           "Multiplayer\\nickname=somebody\n"
                           "[Controls]\nplayer_0_button_a=code:65\nplayer_0_button_b=code:66\n"
                           "[WebService]\neden_token=secret\n[System]\ndevice_name=my pc\n"));
    REQUIRE(changes.size() == 5);
    CHECK(changes[0] == Set("device_name", "", ""));
    CHECK(changes[1].kind == Kind::Controls);
    CHECK(changes[2].kind == Kind::Shortcuts);
    CHECK(changes[3].kind == Kind::Folders);
    CHECK(changes[4].kind == Kind::Online);
    for (const Change& change : changes) {
        CHECK(change.before.empty());
        CHECK(change.after.empty());
    }
}

TEST_CASE("Mods are switched on and off by name", "[ember_history]") {
    const std::string off = Folder::Config(
        {}, "[SeenAddOns]\n1\\title_id=99\n[DisabledAddOns]\n1\\title_id=42\n"
            "1\\disabled\\1\\d=Sharp\n1\\disabled\\size=1\nsize=1\n");
    CHECK(Diff(Folder::Config(), off) ==
          std::vector{Change{Kind::Mod, "42", "Sharp", "true", "false"}});
    CHECK(Diff(off, Folder::Config()) ==
          std::vector{Change{Kind::Mod, "42", "Sharp", "false", "true"}});
    // Entries past the size are leftovers, the reader skips them too.
    const std::string leftover = Folder::Config(
        {}, "[DisabledAddOns]\n1\\title_id=42\n1\\disabled\\1\\d=Sharp\n1\\disabled\\size=0\n"
            "2\\title_id=43\n2\\disabled\\1\\d=Other\n2\\disabled\\size=1\nsize=1\n");
    CHECK(Diff(Folder::Config(), leftover).empty());
}

TEST_CASE("A game's own settings count only where they are its own", "[ember_history]") {
    Files before{.main = Folder::Config()};
    Files after = before;
    before.custom[Game] = "[Renderer]\nuse_vsync\\use_global=true\nuse_vsync=1\n";
    after.custom[Game] =
        "[Renderer]\nuse_vsync\\use_global=false\nuse_vsync\\default=true\nuse_vsync=2\n";
    CHECK(Difference(before, after) ==
          std::vector{Change{Kind::Setting, "0400486024DEC000", "use_vsync", "", "2"}});
    after.custom[Game] = "[Renderer]\nuse_vsync\\use_global=true\nuse_vsync=5\n";
    CHECK(Difference(before, after).empty());
}

TEST_CASE("A copy is made only when something changed", "[ember_history]") {
    const Folder folder;
    CHECK(List(folder.path).empty());
    const SaveResult first = folder.Save(By::Start);
    CHECK(first.saved == Saved::New);
    CHECK(folder.Save().saved == Saved::Same);
    CHECK(folder.Save().folder == first.folder);
    folder.Put("qt-config.ini", Folder::Config({}, "[Audio]\nvolume=30\n"));
    folder.Put("frizti.ini", "revision=8\n");
    CHECK(folder.Save().saved == Saved::Same);
    folder.Put("qt-config.ini", Value(3));
    CHECK(folder.Save(By::AutoSetup).saved == Saved::New);
    const auto copies = List(folder.path);
    REQUIRE(copies.size() == 2);
    CHECK(copies[0].by == By::AutoSetup);
    CHECK(copies[0].changes == std::vector{Set("max_anisotropy", "", "3")});
    CHECK(copies[1].by == By::Start);
    CHECK(copies[1].folder == first.folder);
    CHECK(folder.Get(fs::path{"backups"} / copies[0].folder / "qt-config.ini") == Value(3));
    CHECK(folder.Get(fs::path{"backups"} / copies[0].folder / "frizti.ini") == "revision=8\n");
}

TEST_CASE("The same settings are never kept twice, and keep their name", "[ember_history]") {
    const Folder folder;
    folder.Put("qt-config.ini", Value(1));
    CHECK(folder.Save(By::Player, " Good | one ").saved == Saved::New);
    folder.Put("qt-config.ini", Value(2));
    folder.Save();
    folder.Put("qt-config.ini", Value(1));
    CHECK(folder.Save().saved == Saved::New);
    const auto copies = List(folder.path);
    REQUIRE(copies.size() == 2);
    CHECK(copies[0].name == "Good  one");
    // What was changed then is still right although the copy before it moved.
    CHECK(copies[1].changes == std::vector{Set("max_anisotropy", "1", "2")});
    // Naming what is kept already names that copy.
    CHECK(folder.Save(By::Player, "Better").saved == Saved::Same);
    CHECK(List(folder.path)[0].name == "Better");
    CHECK(List(folder.path)[0].changes == copies[0].changes);
}

TEST_CASE("Copies stay in order within a second and with the clock set back", "[ember_history]") {
    const Folder folder;
    for (int i = 0; i < 6; ++i) {
        folder.Put("qt-config.ini", Value(i));
        CHECK(folder.Save(By::Player, std::to_string(i), Noon - i * 86'400).saved == Saved::New);
    }
    const auto copies = List(folder.path);
    REQUIRE(copies.size() == 6);
    for (int i = 0; i < 6; ++i) {
        CHECK(copies[static_cast<size_t>(i)].name == std::to_string(5 - i));
    }
}

TEST_CASE("The newest hundred are kept, automatic ones go first", "[ember_history]") {
    const Folder folder;
    for (int i = 0; i < 105; ++i) {
        folder.Put("qt-config.ini", Value(i));
        folder.Save(By::Player, i < 3 ? "named " + std::to_string(i) : "", Noon + i);
    }
    auto copies = List(folder.path);
    REQUIRE(copies.size() == KeptCopies);
    CHECK(copies[99].name == "named 0");
    CHECK(copies[97].name == "named 2");
    CHECK(copies[96].changes == std::vector{Set("max_anisotropy", "7", "8")});
    CHECK(copies[0].changes == std::vector{Set("max_anisotropy", "103", "104")});
    // Folders of another shape are nobody's business here.
    CHECK(List(folder.path / "backups").empty());
}

TEST_CASE("A copy comes back whole, and what was there is kept first", "[ember_history]") {
    const Folder folder;
    folder.Put(fs::path{"custom"} / Game, "[Renderer]\nuse_vsync=1\n");
    const std::string old = folder.Save().folder;
    folder.Put("qt-config.ini", Value(5));
    folder.Put("frizti.ini", "revision=9\n");
    fs::remove(folder.path / "custom" / Game);
    folder.Put("custom/0100000000000001.ini", "[Renderer]\nuse_vsync=2\n");
    folder.Put("custom/notes.txt", "mine");

    CHECK(Restore(folder.path, old, Noon + 9) == Restored::Done);
    CHECK(folder.Get("qt-config.ini") == Folder::Config());
    CHECK(folder.Get("frizti.ini") == "revision=7\n");
    CHECK(folder.Get(fs::path{"custom"} / Game) == "[Renderer]\nuse_vsync=1\n");
    CHECK_FALSE(fs::exists(folder.path / "custom/0100000000000001.ini"));
    CHECK(folder.Get("custom/notes.txt") == "mine");
    // The settings from before are one more click away.
    const auto copies = List(folder.path);
    REQUIRE(copies.size() == 2);
    CHECK(Restore(folder.path, copies[0].folder, Noon + 20) == Restored::Done);
    CHECK(folder.Get("qt-config.ini") == Value(5));
    CHECK(fs::exists(folder.path / "custom/0100000000000001.ini"));
}

TEST_CASE("Backups from 6.5 are listed and restored", "[ember_history]") {
    const Folder folder;
    folder.Put("backups/2026-11-09 211400/qt-config.ini", Value(4));
    folder.Put("backups/2026-11-08 120000/frizti.ini", "no settings in it");
    folder.Put("backups/mine/qt-config.ini", Value(6));
    folder.Put("backups/2026-11-09_211400/qt-config.ini", Value(7));
    const auto copies = List(folder.path);
    REQUIRE(copies.size() == 1);
    CHECK(copies[0].by == By::Older);
    CHECK(Restore(folder.path, copies[0].folder, Noon) == Restored::Done);
    CHECK(folder.Get("qt-config.ini") == Value(4));
    CHECK(folder.Get("frizti.ini") == "revision=7\n"); // it had none: stays
    CHECK(fs::exists(folder.path / "backups/mine/qt-config.ini"));
    // The same settings as an old backup without a note: still not twice.
    folder.Save(By::Restore);
    CHECK(List(folder.path).size() == 2);
}

TEST_CASE("A restore that can't save first changes nothing", "[ember_history]") {
    const Folder folder;
    const std::string old = folder.Save().folder;
    folder.Put("qt-config.ini", Value(5));
#ifdef _WIN32
    {
        // An open file in the folder the new copy is written in: Windows won't put it in place.
        folder.Put("backups/.new/x/y", "");
        const std::ofstream held(folder.path / "backups/.new/x/y");
        CHECK(Restore(folder.path, old, Noon + 1) == Restored::NotSaved);
        CHECK(folder.Get("qt-config.ini") == Value(5));
        CHECK(List(folder.path).size() == 1);
    }
#endif
    folder.Put("custom/broken.ini/x", ""); // a game's settings that can't be read
    CHECK(Restore(folder.path, old, Noon + 2) == Restored::NotSaved);
    CHECK(folder.Get("qt-config.ini") == Value(5));
    CHECK(Restore(folder.path, "2001-01-01 000000", Noon) == Restored::Unreadable);
    CHECK(Restore(folder.path, "../custom", Noon) == Restored::Unreadable);
    CHECK(Restore(folder.path, "", Noon) == Restored::Unreadable);
}

TEST_CASE("Damaged copies and notes do no harm", "[ember_history]") {
    const Folder folder;
    const std::string good = folder.Save(By::Player, "good").folder;
    folder.Put("backups/2030-01-01 000000/qt-config.ini", "");
    CHECK(Restore(folder.path, "2030-01-01 000000", Noon) == Restored::Unreadable);
    CHECK(folder.Get("qt-config.ini") == Folder::Config());
    // The newest copy is unreadable: a fresh one is made, after it in the list.
    folder.Put("qt-config.ini", Value(1));
    CHECK(folder.Save().saved == Saved::New);
    CHECK(List(folder.path)[0].changes.empty());
    // Settings that are gone or empty are not worth a copy.
    folder.Put("qt-config.ini", "");
    CHECK(folder.Save().saved == Saved::Failed);

    const fs::path note = fs::path{"backups"} / good / "ember-copy.ini";
    const std::string text = folder.Get(note) + "change=setting|a|b|c|d\nchange=what|a|b|c|d\n"
                                                "change=setting|a\nlater=1\n";
    folder.Put(note, text);
    CHECK(List(folder.path).back().changes.size() == 1);
    std::mt19937 random{5};
    for (size_t i = 0; i < text.size(); ++i) {
        std::string broken = text.substr(0, text.size() - random() % 20);
        broken[random() % broken.size()] = static_cast<char>(random());
        folder.Put(note, broken);
        CHECK(List(folder.path).size() == 3);
    }
}
