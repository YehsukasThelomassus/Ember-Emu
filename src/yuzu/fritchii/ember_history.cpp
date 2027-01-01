// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_history.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>
#include <tuple>
#include <utility>

#include "common/fs/atomic_file.h"
#include "yuzu/fritchii/ember_text.h"

namespace Ember::SettingsHistory {
namespace {

namespace fs = std::filesystem;
using namespace Text;

constexpr const char* MainFile = "qt-config.ini";
constexpr const char* TunedFile = "frizti.ini";
constexpr const char* NoteFile = "ember-copy.ini";
constexpr const char* NewFolder = ".new";
/// Settings files are far smaller; anything else in their place is not read.
constexpr std::uintmax_t MostBytes = 8 << 20;
constexpr size_t MostChanges = 60;
constexpr size_t MostName = 60;

constexpr std::array<const char*, static_cast<size_t>(By::Count)> ByNames{
    "older", "player", "start", "auto-setup", "adaptive-tuning", "reset", "restore"};
constexpr std::array<const char*, static_cast<size_t>(Kind::Count)> KindNames{
    "setting", "mod", "controls", "shortcuts", "folders", "online"};

/// Settings that change without the player changing a setting, by the last part of their key.
constexpr std::array<std::string_view, 18> Ignored{
    "recentFiles",       "romsPath",
    "calloutFlags",      "firstStart",
    "fullscreen",        "filter_text",
    "volume",            "audio_muted",
    "ember_setup",       "skipped_update_tag",
    "update_remind_at",  "oot_fps_asked",
    "show_fw_warning",   "frizti_settings_revision",
    "size",              "favorites_expanded",
    "shaderWarmCacheTipShown", "gui_hide_backend_warning"};
/// Whole groups of them.
constexpr std::array<std::string_view, 5> IgnoredGroups{
    "UI/UILayout\\", "UI/Paths\\gamedirs\\", "UI/UIGameList\\favorites\\",
    "UI/UIGameList\\ryujinx_linked\\", "SeenAddOns/"};

std::optional<std::string> ReadFile(const fs::path& path) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > MostBytes || !fs::is_regular_file(path, error)) {
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    std::string text(static_cast<size_t>(size), '\0');
    if (!file.read(text.data(), static_cast<std::streamsize>(text.size()))) {
        return std::nullopt;
    }
    return text;
}

/// The .ini files directly in `folder`, or its folders.
std::vector<fs::path> Inside(const fs::path& folder, bool folders) {
    std::vector<fs::path> found;
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (folders ? it->is_directory(ignored) : it->path().extension() == ".ini") {
            found.push_back(it->path());
        }
    }
    return found;
}

std::string NameOf(const fs::path& path) {
    const std::u8string name = path.filename().u8string();
    return {name.begin(), name.end()};
}
fs::path PathOf(std::string_view name) {
    return std::u8string{name.begin(), name.end()};
}

// ---- The ini files --------------------------------------------------------------------------

struct Entry {
    std::string value;
    bool is_default{};
};
/// By "Section/key", without what the reader skips too: array entries past their size, and a
/// game's settings that follow the main ones.
using Entries = std::map<std::string, Entry>;

std::string_view Trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return text;
}

std::string_view LastPart(std::string_view key) {
    return key.substr(key.find_last_of("\\/") + 1);
}

bool IsNumber(std::string_view text) {
    return !text.empty() && text.size() < 9 &&
           std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}

/// Whether an array the key stands in was made shorter since.
bool PastTheEnd(const std::map<std::string, std::string>& raw, const std::string& key) {
    for (size_t at = key.find('/') + 1; at < key.size();) {
        const size_t end = key.find('\\', at);
        if (end == std::string::npos) {
            return false;
        }
        const std::string part = key.substr(at, end - at);
        if (IsNumber(part)) {
            const auto size = raw.find(key.substr(0, at) + "size");
            if (size != raw.end() && IsNumber(size->second) &&
                std::stoul(part) > std::stoul(size->second)) {
                return true;
            }
        }
        at = end + 1;
    }
    return false;
}

Entries Parse(std::string_view text) {
    std::map<std::string, std::string> raw;
    std::string section;
    while (!text.empty()) {
        const size_t end = text.find('\n');
        const std::string_view line = Trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        const size_t equals = line.find('=');
        if (line.starts_with('[') && line.ends_with(']')) {
            section = line.substr(1, line.size() - 2);
        } else if (!line.starts_with(';') && !line.starts_with('#') &&
                   equals != std::string_view::npos && equals != 0) {
            raw[section + '/' + std::string{Trim(line.substr(0, equals))}] =
                Trim(line.substr(equals + 1));
        }
    }
    const auto is = [&raw](const std::string& key, std::string_view value) {
        const auto it = raw.find(key);
        return it != raw.end() && it->second == value;
    };
    Entries entries;
    for (const auto& [key, value] : raw) {
        if (key.ends_with("\\default") || key.ends_with("\\use_global") ||
            key.ends_with("\\global") || std::ranges::find(Ignored, LastPart(key)) != Ignored.end() ||
            LastPart(key).starts_with("fritchii_") ||
            std::ranges::any_of(IgnoredGroups,
                                [&key](std::string_view group) { return key.starts_with(group); }) ||
            is(key + "\\use_global", "true") || PastTheEnd(raw, key)) {
            continue;
        }
        entries[key] = {value, is(key + "\\default", "true")};
    }
    return entries;
}

// ---- What changed ---------------------------------------------------------------------------

Kind KindOf(std::string_view key) {
    const auto in = [key](std::string_view group) { return key.starts_with(group); };
    if (in("DisabledAddOns/")) {
        return Kind::Mod;
    }
    if (in("Controls/")) {
        return Kind::Controls;
    }
    if (in("UI/Shortcuts\\")) {
        return Kind::Shortcuts;
    }
    if (in("UI/Paths\\") || in("Data%20Storage/")) {
        return Kind::Folders;
    }
    if (in("WebService/") || in("Services/") || in("UI/Multiplayer\\")) {
        return Kind::Online;
    }
    return Kind::Setting;
}

/// Names, folders and codes stay out of the note and off the screen.
std::string Plain(const std::string& value) {
    const bool plain = value == "true" || value == "false" ||
                       (!value.empty() && value.size() < 24 &&
                        value.find_first_not_of("0123456789.-") == std::string::npos);
    return plain ? value : std::string{};
}

/// The switched off add-ons: the game's entry number leads to its title id.
std::set<std::pair<std::string, std::string>> DisabledMods(const Entries& entries) {
    std::set<std::pair<std::string, std::string>> mods;
    for (const auto& [key, entry] : entries) {
        constexpr std::string_view Group = "DisabledAddOns/";
        if (!key.starts_with(Group) || !key.ends_with("\\d") || entry.value.empty()) {
            continue;
        }
        const auto id = entries.find(key.substr(0, key.find('\\')) + "\\title_id");
        mods.emplace(id == entries.end() ? std::string{} : id->second.value, entry.value);
    }
    return mods;
}

void Compare(const std::string& game, const std::string& before_text,
             const std::string& after_text, std::vector<Change>& out) {
    const Entries before = Parse(before_text);
    const Entries after = Parse(after_text);
    std::set<std::string> keys;
    for (const Entries* const entries : {&before, &after}) {
        for (const auto& [key, entry] : *entries) {
            keys.insert(key);
        }
    }
    std::set<Kind> groups;
    for (const std::string& key : keys) {
        const Kind kind = KindOf(key);
        if (kind == Kind::Mod) {
            continue;
        }
        const auto get = [&key](const Entries& entries) {
            const auto it = entries.find(key);
            return it == entries.end() ? nullptr : &it->second;
        };
        const Entry* const a = get(before);
        const Entry* const b = get(after);
        // A setting a newer version added, still at its default, was not changed by anyone.
        const bool a_default = a == nullptr ? game.empty() : a->is_default;
        const bool b_default = b == nullptr ? game.empty() : b->is_default;
        if ((a_default && b_default) || (a != nullptr && b != nullptr && a->value == b->value)) {
            continue;
        }
        if (kind != Kind::Setting) {
            groups.insert(kind);
            continue;
        }
        out.push_back({kind, game, std::string{LastPart(key)},
                       a == nullptr ? std::string{} : Plain(a->value),
                       b == nullptr ? std::string{} : Plain(b->value)});
    }
    const auto off_before = DisabledMods(before);
    const auto off_after = DisabledMods(after);
    for (const auto& mod : off_before) {
        if (!off_after.contains(mod)) {
            out.push_back({Kind::Mod, mod.first, mod.second, "false", "true"});
        }
    }
    for (const auto& mod : off_after) {
        if (!off_before.contains(mod)) {
            out.push_back({Kind::Mod, mod.first, mod.second, "true", "false"});
        }
    }
    for (const Kind kind : groups) {
        out.push_back({kind, game, {}, {}, {}});
    }
}

/// FNV-1a over everything Difference looks at and that is not at its default.
u64 ContentOf(const Files& files) {
    u64 hash = 0xcbf29ce484222325ULL;
    const auto add = [&hash](std::string_view text) {
        for (const char c : text) {
            hash = (hash ^ static_cast<u8>(c)) * 0x100000001b3ULL;
        }
        hash = (hash ^ 0xff) * 0x100000001b3ULL;
    };
    const auto add_file = [&add](const std::string& name, const std::string& text) {
        const Entries entries = Parse(text);
        for (const auto& [key, entry] : entries) {
            if (KindOf(key) != Kind::Mod && (!entry.is_default || !name.empty())) {
                add(name);
                add(key);
                add(entry.value);
            }
        }
        for (const auto& [game, mod] : DisabledMods(entries)) {
            add(game);
            add(mod);
        }
    };
    add_file({}, files.main);
    for (const auto& [name, text] : files.custom) {
        add_file(name, text);
    }
    return hash;
}

// ---- The copies -----------------------------------------------------------------------------

/// "yyyy-MM-dd HHmmss", the only folders looked at.
bool IsCopyName(std::string_view name) {
    constexpr std::string_view Shape = "0000-00-00 000000";
    return name.size() == Shape.size() &&
           std::ranges::equal(name, Shape, [](char c, char shape) {
               return shape == '0' ? c >= '0' && c <= '9' : c == shape;
           });
}

/// After `newest`, also when two are made in one second or the clock was set back.
std::string FolderName(std::time_t when);
std::string NextFolder(std::time_t now, const std::string& newest) {
    if (!newest.empty() && FolderName(now) <= newest) {
        std::tm last{};
        const auto part = [&newest](size_t at, size_t size) {
            return std::stoi(newest.substr(at, size));
        };
        last.tm_year = part(0, 4) - 1900;
        last.tm_mon = part(5, 2) - 1;
        last.tm_mday = part(8, 2);
        last.tm_hour = part(11, 2);
        last.tm_min = part(13, 2);
        last.tm_sec = part(15, 2);
        last.tm_isdst = -1;
        now = std::mktime(&last);
        // Over the hour that comes twice in autumn, at most.
        for (int i = 0; i < 7300 && FolderName(now) <= newest; ++i) {
            ++now;
        }
    }
    return FolderName(now);
}

std::string FolderName(std::time_t when) {
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &when);
#else
    localtime_r(&when, &local);
#endif
    char text[32];
    return std::string{text, std::strftime(text, sizeof(text), "%Y-%m-%d %H%M%S", &local)};
}

fs::path Root(const fs::path& config) {
    return config / "backups";
}

/// Cut between two characters, not inside one (UTF-8).
std::string_view Short(std::string_view name) {
    size_t size = std::min(name.size(), MostName);
    while (size != 0 && size != name.size() && (name[size] & 0xc0) == 0x80) {
        --size;
    }
    return name.substr(0, size);
}

std::string WriteNote(const Copy& copy) {
    std::string out = "# Ember settings history.\nversion=1\n";
    out += std::string{"by="} + ByNames[static_cast<size_t>(copy.by)] + '\n';
    if (!copy.name.empty()) {
        out += "name=" + Clean(copy.name) + '\n';
    }
    out += "content=" + std::to_string(copy.content) + '\n';
    for (const Change& change : copy.changes) {
        std::string line;
        Put(line, std::string_view{KindNames[static_cast<size_t>(change.kind)]});
        for (const std::string* const text :
             {&change.game, &change.label, &change.before, &change.after}) {
            Put(line, std::string_view{*text});
        }
        out += "change=" + line.substr(1) + '\n';
    }
    return out;
}

void ReadNote(Copy& copy, std::string_view text) {
    while (!text.empty()) {
        const size_t end = text.find('\n');
        const std::string_view line = Trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        const size_t equals = line.find('=');
        if (line.starts_with('#') || equals == std::string_view::npos) {
            continue;
        }
        const std::string_view key = line.substr(0, equals);
        const std::string_view value = line.substr(equals + 1);
        Fields in{value};
        if (key == "by") {
            const auto it = std::ranges::find(ByNames, value);
            copy.by = it == ByNames.end() ? By::Older : static_cast<By>(it - ByNames.begin());
        } else if (key == "name") {
            copy.name = Short(value);
        } else if (key == "content") {
            const u64 content = in.Number<u64>();
            copy.content = in.Whole() ? content : 0;
        } else if (key == "change" && copy.changes.size() < MostChanges) {
            const auto it = std::ranges::find(KindNames, in.Text());
            Change change;
            for (std::string* const field :
                 {&change.game, &change.label, &change.before, &change.after}) {
                *field = in.Text();
            }
            if (it != KindNames.end() && in.Whole()) {
                change.kind = static_cast<Kind>(it - KindNames.begin());
                copy.changes.push_back(std::move(change));
            }
        }
    }
}

/// Every file whole or as before, qt-config.ini last; then a game's settings `files` lacks go.
bool Write(const fs::path& folder, const Files& files) {
    std::error_code error;
    fs::create_directories(folder / "custom", error);
    for (const auto& [name, text] : files.custom) {
        if (!Common::FS::ReplaceFileContents(folder / "custom" / PathOf(name), text)) {
            return false;
        }
    }
    if (files.tuned && !Common::FS::ReplaceFileContents(folder / TunedFile, *files.tuned)) {
        return false;
    }
    if (!Common::FS::ReplaceFileContents(folder / MainFile, files.main)) {
        return false;
    }
    bool ok = true;
    for (const fs::path& path : Inside(folder / "custom", false)) {
        if (!files.custom.contains(NameOf(path))) {
            ok &= fs::remove(path, error);
        }
    }
    return ok;
}

void Prune(const fs::path& config, const std::string& just_made) {
    std::vector<Copy> copies = List(config);
    while (copies.size() > KeptCopies) {
        // The oldest automatic one, else the oldest.
        auto victim = std::find_if(copies.rbegin(), copies.rend(), [&](const Copy& copy) {
            return copy.name.empty() && copy.folder != just_made;
        });
        if (victim == copies.rend()) {
            victim = copies.rbegin();
        }
        std::error_code error;
        fs::remove_all(Root(config) / victim->folder, error);
        copies.erase(std::next(victim).base());
    }
}

} // Anonymous namespace

std::optional<Files> Read(const fs::path& folder) {
    Files files;
    auto main = ReadFile(folder / MainFile);
    if (!main || Parse(*main).empty()) {
        return std::nullopt;
    }
    files.main = std::move(*main);
    std::error_code error;
    if (fs::exists(folder / TunedFile, error)) {
        files.tuned = ReadFile(folder / TunedFile);
        if (!files.tuned) {
            return std::nullopt;
        }
    }
    for (const fs::path& path : Inside(folder / "custom", false)) {
        auto text = ReadFile(path);
        if (!text) {
            return std::nullopt; // half a copy is worse than none
        }
        files.custom[NameOf(path)] = std::move(*text);
    }
    return files;
}

std::vector<Change> Difference(const Files& before, const Files& after) {
    std::vector<Change> changes;
    Compare({}, before.main, after.main, changes);
    std::set<std::string> games;
    for (const Files* const files : {&before, &after}) {
        for (const auto& [name, text] : files->custom) {
            games.insert(name);
        }
    }
    for (const std::string& name : games) {
        const auto text = [&name](const Files& files) {
            const auto it = files.custom.find(name);
            return it == files.custom.end() ? std::string{} : it->second;
        };
        Compare(name.substr(0, name.size() - 4), text(before), text(after), changes);
    }
    return changes;
}

std::vector<Copy> List(const fs::path& config) {
    std::vector<Copy> copies;
    for (const fs::path& path : Inside(Root(config), true)) {
        const std::string name = NameOf(path);
        std::error_code error;
        if (!IsCopyName(name) || !fs::exists(path / MainFile, error)) {
            continue;
        }
        Copy copy{.folder = name};
        if (const auto note = ReadFile(path / NoteFile)) {
            ReadNote(copy, *note);
        }
        copies.push_back(std::move(copy));
    }
    std::ranges::sort(copies, std::greater{}, &Copy::folder);
    return copies;
}

SaveResult Save(const fs::path& config, By by, std::string_view name, std::time_t now) {
    const std::optional<Files> files = Read(config);
    if (!files) {
        return {};
    }
    const fs::path root = Root(config);
    std::vector<Copy> copies = List(config);
    Copy copy{.by = by,
              .name = Clean(Trim(Short(name))),
              .content = ContentOf(*files)};
    if (!copies.empty()) {
        Copy& newest = copies.front();
        if (const auto before = Read(root / newest.folder)) {
            copy.changes = Difference(*before, *files);
            if (copy.changes.empty()) {
                if (!copy.name.empty() && copy.name != newest.name) {
                    newest.name = copy.name;
                    newest.content = copy.content;
                    if (!Common::FS::ReplaceFileContents(root / newest.folder / NoteFile,
                                                         WriteNote(newest))) {
                        return {};
                    }
                }
                return {Saved::Same, newest.folder};
            }
        }
    }
    if (copy.changes.size() > MostChanges) {
        copy.changes.resize(MostChanges);
    }
    // The same settings further back: that copy moves here.
    std::vector<std::string> same;
    for (const Copy& older : copies) {
        u64 content = older.content;
        if (content == 0) {
            const auto read = Read(root / older.folder);
            content = read ? ContentOf(*read) : 0;
        }
        if (content == copy.content) {
            same.push_back(older.folder);
            copy.name = copy.name.empty() ? older.name : copy.name;
        }
    }

    // Written beside the others under another name, then put in place in one step: a copy is
    // whole or not there.
    std::error_code error;
    fs::remove_all(root / NewFolder, error);
    fs::create_directories(root / NewFolder, error);
    if (!Write(root / NewFolder, *files) ||
        !Common::FS::ReplaceFileContents(root / NewFolder / NoteFile, WriteNote(copy))) {
        fs::remove_all(root / NewFolder, error);
        return {};
    }
    copy.folder = NextFolder(now, copies.empty() ? std::string{} : copies.front().folder);
    fs::rename(root / NewFolder, root / copy.folder, error);
    if (error) {
        fs::remove_all(root / NewFolder, error);
        return {};
    }
    for (const std::string& folder : same) {
        fs::remove_all(root / folder, error);
    }
    Prune(config, copy.folder);
    return {Saved::New, copy.folder};
}

Restored Restore(const fs::path& config, std::string_view folder, std::time_t now) {
    if (!IsCopyName(folder)) {
        return Restored::Unreadable;
    }
    // Read first: saving may move this very copy, or drop it as the oldest.
    const std::optional<Files> wanted = Read(Root(config) / folder);
    if (!wanted) {
        return Restored::Unreadable;
    }
    const std::optional<Files> current = Read(config);
    if (!current || Save(config, By::Player, {}, now).saved == Saved::Failed) {
        return Restored::NotSaved;
    }
    if (Write(config, *wanted)) {
        return Restored::Done;
    }
    static_cast<void>(Write(config, *current));
    return Restored::Failed;
}

} // namespace Ember::SettingsHistory
