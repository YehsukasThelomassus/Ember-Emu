// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <ctime>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"

// Dated copies of the settings, free of Qt and of the emulator (tests/yuzu/ember_history.cpp).
// They are 6.5's settings backups grown: the same folders, config/backups/<yyyy-MM-dd HHmmss>
// with qt-config.ini, frizti.ini and custom/*.ini, so each version can list and restore the
// other's. A small ember-copy.ini beside them says who changed what; older copies have none.
//
// Only these settings files are read or written here: no saves, no keys, no games.
// ember_history_window.h takes the copies and shows them.
namespace Ember::SettingsHistory {

/// The newest copies kept. Automatic ones go before named ones, the one just made never.
inline constexpr size_t KeptCopies = 100;

/// Who made the settings what they are in a copy.
enum class By : u8 {
    Older,          ///< a backup without that note
    Player,
    Start,          ///< found so when Ember started: an update, another build, a hand edit
    AutoSetup,
    AdaptiveTuning,
    Reset,
    Restore,
    Count,
};

enum class Kind : u8 {
    Setting,
    Mod,       ///< `label` switched on or off
    Controls,  ///< these are named, never listed one by one
    Shortcuts,
    Folders,
    Online,
    Count,
};
struct Change {
    Kind kind{};
    std::string game;   ///< a title id where only that game's own settings changed
    std::string label;
    std::string before; ///< a number, true or false; empty when it was not there or is text
    std::string after;

    bool operator==(const Change&) const = default;
};

/// The settings files' contents.
struct Files {
    std::string main;
    std::optional<std::string> tuned;          ///< frizti.ini
    std::map<std::string, std::string> custom; ///< file name, contents
};
/// Empty when qt-config.ini is missing, unreadable or holds no settings.
[[nodiscard]] std::optional<Files> Read(const std::filesystem::path& folder);

/// What the player would notice, in a fixed order. Left out is what changes by itself or is kept
/// by a restore anyway: recent files, window layout, volume, notes of questions already asked,
/// the game folders and favourites.
[[nodiscard]] std::vector<Change> Difference(const Files& before, const Files& after);

struct Copy {
    std::string folder; ///< its name, the time it was made
    By by{By::Older};
    std::string name;            ///< the player's own, often empty
    std::vector<Change> changes; ///< against the settings before it
    u64 content{};               ///< equal for equal settings
};
/// Newest first. `config`: the folder with qt-config.ini, here and below.
[[nodiscard]] std::vector<Copy> List(const std::filesystem::path& config);

enum class Saved : u8 { New, Same, Failed };
struct SaveResult {
    Saved saved{Saved::Failed};
    std::string folder; ///< the copy that holds the current settings
};
/// Copies the current settings unless the newest copy has them already (then only `name` is
/// noted). The same settings in an older copy move to the new one, with their name.
SaveResult Save(const std::filesystem::path& config, By by, std::string_view name,
                std::time_t now);

enum class Restored : u8 {
    Done,
    NotSaved,   ///< the current settings could not be copied first: nothing was changed
    Unreadable, ///< the copy is damaged or gone: nothing was changed
    Failed,     ///< a file could not be written; the settings were put back
};
[[nodiscard]] Restored Restore(const std::filesystem::path& config, std::string_view folder,
                               std::time_t now);

} // namespace Ember::SettingsHistory
