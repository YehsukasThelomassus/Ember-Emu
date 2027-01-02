// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

// Automatic copies of saves, and the note of a game that did not end (yuzu/fritchii/ember_saves.h).
// Every file here is made up.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "yuzu/fritchii/ember_saves.h"

namespace fs = std::filesystem;
using namespace Ember;
using SaveCopies::Kept;

namespace {

constexpr u64 Game = 0x0100000000001000, Other = 0x0100000000002000;
const std::string User(32, 'A'), Second(32, '1');
constexpr std::time_t Noon = 1'800'000'000; // some day in 2027

struct Folder {
    fs::path root = fs::temp_directory_path() /
                    ("ember-saves-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::path saves = root / "user" / "save" / "0000000000000000";

    Folder() {
        fs::create_directories(saves);
    }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
    fs::path Place(const std::string& user, const char* title, const std::string& file) const {
        return saves / user / title / file;
    }
    static void Write(const fs::path& path, const std::string& text) {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    }
    static std::string Read(const fs::path& path) {
        std::ifstream file(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(file), {}};
    }
};
constexpr const char* GameFolder = "0100000000001000";
constexpr const char* OtherFolder = "0100000000002000";

} // Anonymous namespace

TEST_CASE("Saves: a copy only when something changed", "[ember][saves]") {
    const Folder f;
    CHECK(SaveCopies::Keep(f.saves, Game, "A game", Noon) == Kept::NoSave);
    CHECK(SaveCopies::List(f.saves).empty());

    f.Write(f.Place(User, GameFolder, "slot0.bin"), "one");
    f.Write(f.Place(User, GameFolder, "more/slot1.bin"), "two");
    fs::create_directories(f.Place(User, GameFolder, "empty"));
    f.Write(f.Place(Second, GameFolder, "slot0.bin"), "three");
    f.Write(f.Place(User, OtherFolder, "x"), "not this one");
    CHECK(SaveCopies::Keep(f.saves, Game, "A\ngame", Noon) == Kept::New);
    CHECK(SaveCopies::Keep(f.saves, Game, "A game", Noon + 1) == Kept::Same);

    // The same length, another byte; then a file less; then an empty folder more.
    f.Write(f.Place(User, GameFolder, "slot0.bin"), "onE");
    CHECK(SaveCopies::Keep(f.saves, Game, "A game", Noon + 2) == Kept::New);
    fs::remove(f.Place(User, GameFolder, "more/slot1.bin"));
    CHECK(SaveCopies::Keep(f.saves, Game, "A game", Noon + 3) == Kept::New);
    fs::create_directories(f.Place(User, GameFolder, "empty2"));
    CHECK(SaveCopies::Keep(f.saves, Game, "A game", Noon + 3) == Kept::New); // the same second
    CHECK(SaveCopies::Keep(f.saves, Game, "A game", Noon + 4) == Kept::Same);

    const auto copies = SaveCopies::List(f.saves);
    REQUIRE(copies.size() == 4);
    CHECK(copies.back().game == "A game");
    CHECK(copies.back().title == Game);
    const fs::path first = SaveCopies::Store(f.saves) / GameFolder / copies.back().folder;
    CHECK(f.Read(first / User / GameFolder / "slot0.bin") == "one");
    CHECK(f.Read(first / Second / GameFolder / "slot0.bin") == "three");
    CHECK_FALSE(fs::exists(first / User / OtherFolder));

    // The save is gone: no empty copy, and the old ones stay.
    fs::remove_all(f.saves / User / GameFolder);
    fs::remove_all(f.saves / Second / GameFolder);
    CHECK(SaveCopies::Keep(f.saves, Game, "A game", Noon + 9) == Kept::NoSave);
    CHECK(SaveCopies::List(f.saves).size() == 4);
}

TEST_CASE("Saves: a copy comes back, and what it replaced is kept", "[ember][saves]") {
    const Folder f;
    f.Write(f.Place(User, GameFolder, "slot"), "good");
    f.Write(f.Place(User, GameFolder, "deep/er"), "good too");
    f.Write(f.Place(User, OtherFolder, "slot"), "another game");
    REQUIRE(SaveCopies::Keep(f.saves, Game, "A game", Noon) == Kept::New);
    const auto good = SaveCopies::List(f.saves).front();

    f.Write(f.Place(User, GameFolder, "slot"), "broken");
    f.Write(f.Place(User, GameFolder, "new"), "new");
    f.Write(f.Place(Second, GameFolder, "slot"), "another player's");
    REQUIRE(SaveCopies::Restore(f.saves, good, Noon + 60));
    CHECK(f.Read(f.Place(User, GameFolder, "slot")) == "good");
    CHECK(f.Read(f.Place(User, GameFolder, "deep/er")) == "good too");
    CHECK_FALSE(fs::exists(f.Place(User, GameFolder, "new")));
    CHECK(f.Read(f.Place(User, OtherFolder, "slot")) == "another game");
    CHECK(f.Read(f.Place(Second, GameFolder, "slot")) == "another player's");
    CHECK(std::distance(fs::directory_iterator(f.saves / User), {}) == 2); // nothing left beside

    auto copies = SaveCopies::List(f.saves);
    REQUIRE(copies.size() == 2);
    CHECK(copies.front().before_restore);
    REQUIRE(SaveCopies::Restore(f.saves, copies.front(), Noon + 120)); // and back again
    CHECK(f.Read(f.Place(User, GameFolder, "slot")) == "broken");
    CHECK(f.Read(f.Place(User, GameFolder, "new")) == "new");

    // Into an empty place, and from a copy that does not exist.
    fs::remove_all(f.saves / User / GameFolder);
    REQUIRE(SaveCopies::Restore(f.saves, good, Noon + 180));
    CHECK(f.Read(f.Place(User, GameFolder, "slot")) == "good");
    CHECK_FALSE(SaveCopies::Restore(f.saves, {.title = Other, .folder = "2027-01-01 000000"}, Noon));
    CHECK_FALSE(SaveCopies::Restore(f.saves, {.title = Game, .folder = "../.."}, Noon));
    CHECK(f.Read(f.Place(User, GameFolder, "slot")) == "good");
    CHECK(f.Read(f.Place(User, OtherFolder, "slot")) == "another game");
}

TEST_CASE("Saves: old copies go, one of each day stays", "[ember][saves]") {
    const Folder f;
    constexpr int Days = 20, EachDay = 4;
    for (int day = 0; day < Days; ++day) {
        for (int n = 0; n < EachDay; ++n) {
            f.Write(f.Place(User, GameFolder, "slot"), std::to_string(day * 100 + n));
            REQUIRE(SaveCopies::Keep(f.saves, Game, "", Noon + day * 86400 + n * 60) == Kept::New);
        }
    }
    const auto copies = SaveCopies::List(f.saves);
    // The newest ten are of three days; eleven more days have one each.
    CHECK(copies.size() == SaveCopies::KeptNewest + SaveCopies::KeptDays - 3);
    const fs::path newest = SaveCopies::Store(f.saves) / GameFolder / copies.front().folder;
    CHECK(f.Read(newest / User / GameFolder / "slot") == "1903");
}

TEST_CASE("Saves: restoring the oldest copy does not lose it on the way", "[ember][saves]") {
    const Folder f;
    for (int n = 0; n < static_cast<int>(SaveCopies::KeptNewest); ++n) {
        f.Write(f.Place(User, GameFolder, "slot"), std::to_string(n));
        REQUIRE(SaveCopies::Keep(f.saves, Game, "", Noon + n) == Kept::New);
    }
    f.Write(f.Place(User, GameFolder, "slot"), "now");
    const auto oldest = SaveCopies::List(f.saves).back();
    REQUIRE(SaveCopies::Restore(f.saves, oldest, Noon + 1000));
    CHECK(f.Read(f.Place(User, GameFolder, "slot")) == "0");
}

TEST_CASE("Last game: only one that did not end is noticed", "[ember][saves]") {
    const Folder f;
    const fs::path file = f.root / "ember-running.txt";
    const auto gone = [](u64) { return false; };
    const auto there = [](u64 process) { return process == 7; };

    CHECK_FALSE(LastGame::Look(file, gone));
    LastGame::Started(file, Game, "A game", 7);
    CHECK_FALSE(LastGame::Look(file, there)); // another window of Ember plays it
    LastGame::Ended(file);
    CHECK_FALSE(LastGame::Look(file, gone));

    LastGame::Started(file, Game, "A game", 7);
    const auto once = LastGame::Look(file, gone);
    REQUIRE(once);
    CHECK(once->title == Game);
    CHECK(once->game == "A game");
    CHECK(once->in_a_row == 1);
    CHECK_FALSE(LastGame::Look(file, gone)); // told once

    LastGame::Started(file, Game, "A game", 8);
    const auto twice = LastGame::Look(file, gone);
    REQUIRE(twice);
    CHECK(twice->in_a_row == 2);
    LastGame::Asked(file);
    LastGame::Started(file, Game, "A game", 9);
    const auto again = LastGame::Look(file, gone);
    REQUIRE(again);
    CHECK(again->in_a_row == 1);

    // A game that ends properly ends the count too.
    LastGame::Started(file, Game, "A game", 9);
    LastGame::Ended(file);
    LastGame::Started(file, Game, "A game", 9);
    CHECK(LastGame::Look(file, gone)->in_a_row == 1);

    Folder::Write(file, "state=running\nprocess=abc\nin_a_row=99999999999999\ntitle=zz\n");
    const auto odd = LastGame::Look(file, gone);
    REQUIRE(odd);
    CHECK(odd->in_a_row == 1);
}
