// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"

// Automatic copies of a game's saves, and whether the last game ended properly. Free of Qt and of
// the emulator (tests/yuzu/ember_saves.cpp); ember_saves_window.cpp asks for them.
//
// A save folder is <save folder>/user/save/0000000000000000/<user>/<title>, `saves` below being
// the part up to the zeros. Copies go to <save folder>/user/save-backups/automatic/<title>/<time>.
// Files are only copied and compared byte by byte, never read for what they say.
namespace Ember::SaveCopies {

/// A game with more than this is not copied by itself: its start would wait for it.
inline constexpr u64 MostBytes = 128ULL << 20;
/// The newest copies kept of each game, and one of each of the last days with a copy.
inline constexpr size_t KeptNewest = 10, KeptDays = 14;

enum class Kept {
    New,
    Same,     ///< the newest copy is this already
    NoSave,   ///< nothing there to copy; the older copies stay as they are
    TooLarge,
    Failed,   ///< nothing was left behind
};
/// Copies `title`'s saves of every user unless nothing changed since the newest copy. A copy
/// appears under its name only when it is whole. `game`: its name, for the list.
Kept Keep(const std::filesystem::path& saves, u64 title, std::string_view game, std::time_t now,
          bool before_restore = false);

struct Copy {
    u64 title{};
    std::string folder; ///< "yyyy-MM-dd HHmmss", local time; a number may follow
    std::string game;   ///< may be empty
    bool before_restore{};
};
/// Of every game, newest first.
[[nodiscard]] std::vector<Copy> List(const std::filesystem::path& saves);

/// Puts a copy back in place of what is there now, which is copied first. False: what was there
/// is there still.
[[nodiscard]] bool Restore(const std::filesystem::path& saves, const Copy& copy, std::time_t now);

/// Where the copies of all games are.
[[nodiscard]] std::filesystem::path Store(const std::filesystem::path& saves);

} // namespace Ember::SaveCopies

// Whether the last game ended properly: a small file that exists while a game runs.
namespace Ember::LastGame {

struct Interrupted {
    u64 title{};
    std::string game;
    int in_a_row{}; ///< starts that ended so since the last game that ended properly
};

/// A game starts, in the process with this number. `file` is written at once.
void Started(const std::filesystem::path& file, u64 title, std::string_view game, u64 process);
/// It ended as it should.
void Ended(const std::filesystem::path& file);
/// At the start of the program: what a game left behind that did not end. Each one is counted
/// once. `runs`: whether a process is still there, as another window of Ember can be.
[[nodiscard]] std::optional<Interrupted> Look(const std::filesystem::path& file,
                                              bool (*runs)(u64 process));
/// The player was asked what to do about it: counting starts again.
void Asked(const std::filesystem::path& file);

} // namespace Ember::LastGame
