// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_saves.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <system_error>

#include <fmt/format.h>

#include "common/fs/atomic_file.h"

namespace Ember {
namespace {

namespace fs = std::filesystem;

/// Lines of "name=value".
using Lines = std::map<std::string, std::string, std::less<>>;

Lines ReadLines(const fs::path& path) {
    Lines lines;
    std::ifstream file(path, std::ios::binary);
    std::string line;
    for (int count = 0; count < 32 && std::getline(file, line); ++count) {
        if (const size_t at = line.find('='); at != std::string::npos && line.size() < 1024) {
            lines[line.substr(0, at)] = line.substr(at + 1);
        }
    }
    return lines;
}

std::string WriteLines(const Lines& lines) {
    std::string text;
    for (const auto& [name, value] : lines) {
        text += name + '=' + value + '\n';
    }
    return text;
}

std::string OneLine(std::string_view text) {
    std::string line{text.substr(0, 200)};
    std::ranges::replace_if(line, [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
    return line;
}

template <typename Number>
Number ToNumber(const Lines& lines, std::string_view name, int base = 10) {
    Number value{};
    if (const auto it = lines.find(name); it != lines.end()) {
        const std::string& text = it->second;
        if (std::from_chars(text.data(), text.data() + text.size(), value, base).ec != std::errc{}) {
            return {};
        }
    }
    return value;
}

std::string TextOf(const Lines& lines, std::string_view name) {
    const auto it = lines.find(name);
    return it == lines.end() ? std::string{} : it->second;
}

} // Anonymous namespace

namespace SaveCopies {
namespace {

constexpr const char* NoteFile = "ember-copy.txt";
constexpr const char* NewFolder = ".new";

std::string Hex(u64 title) {
    return fmt::format("{:016X}", title);
}

bool IsHex(std::string_view text, size_t length) {
    return text.size() == length && text.find_first_not_of("0123456789abcdefABCDEF") == text.npos;
}

/// The names of the folders directly in `folder`. Links are left out.
std::vector<std::string> Folders(const fs::path& folder) {
    std::vector<std::string> names;
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (!it->is_symlink(ignored) && it->is_directory(ignored)) {
            const std::u8string name = it->path().filename().u8string();
            names.emplace_back(name.begin(), name.end());
        }
    }
    return names;
}

/// Every file below a folder with its size; "" as a size marks an empty folder's entry.
struct Tree {
    std::map<fs::path, u64> files;
    std::set<fs::path> folders;
    u64 bytes{};
    bool whole{true}; ///< everything could be listed
};
void Add(Tree& tree, const fs::path& root, const fs::path& under) {
    std::error_code error;
    fs::recursive_directory_iterator it(root / under, error), end;
    for (; !error && it != end; it.increment(error)) {
        std::error_code failed;
        const fs::path name = it->path().lexically_relative(root);
        if (it->is_symlink(failed)) {
            continue;
        }
        if (it->is_directory(failed)) {
            tree.folders.insert(name);
        } else if (it->is_regular_file(failed)) {
            const u64 size = it->file_size(failed);
            tree.files[name] = size;
            tree.bytes += failed ? 0 : size;
        }
        tree.whole &= !failed;
    }
    tree.whole &= !error;
}

bool SameBytes(const fs::path& a, const fs::path& b) {
    std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
    std::array<char, 16384> p, q;
    while (x && y) {
        x.read(p.data(), p.size());
        y.read(q.data(), q.size());
        if (x.gcount() != y.gcount() ||
            !std::equal(p.data(), p.data() + x.gcount(), q.data())) {
            return false;
        }
    }
    return x.eof() && y.eof();
}

bool CopyTree(const Tree& tree, const fs::path& from, const fs::path& to) {
    std::error_code error;
    for (const fs::path& folder : tree.folders) {
        fs::create_directories(to / folder, error);
        if (error) return false;
    }
    for (const auto& [name, size] : tree.files) {
        fs::create_directories((to / name).parent_path(), error);
        if (error || !fs::copy_file(from / name, to / name, error) || error ||
            fs::file_size(to / name, error) != size || error) {
            return false;
        }
        std::error_code ignored;
        fs::last_write_time(to / name, fs::last_write_time(from / name, ignored), ignored);
    }
    return true;
}

/// The users that have a save of this game, and everything in them, named "<user>/<title>/...".
Tree SavesOf(const fs::path& saves, const std::string& title) {
    Tree tree;
    for (const std::string& user : Folders(saves)) {
        std::error_code error;
        if (IsHex(user, 32) && fs::is_directory(saves / user / title, error)) {
            tree.folders.insert(fs::path{user} / title);
            Add(tree, saves, fs::path{user} / title);
        }
    }
    return tree;
}

std::string Stamp(std::time_t now) {
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::array<char, 32> text{};
    return {text.data(), std::strftime(text.data(), text.size(), "%Y-%m-%d %H%M%S", &local)};
}

bool IsStamp(std::string_view name) {
    constexpr std::string_view Form = "0000-00-00 000000";
    if (name.size() < Form.size()) return false;
    for (size_t i = 0; i < Form.size(); ++i) {
        const bool digit = name[i] >= '0' && name[i] <= '9';
        if (Form[i] == '0' ? !digit : name[i] != Form[i]) return false;
    }
    return true;
}

/// Newest first.
std::vector<std::string> Stamps(const fs::path& game) {
    auto names = Folders(game);
    std::erase_if(names, [](const std::string& name) { return !IsStamp(name); });
    std::ranges::sort(names, std::greater{});
    return names;
}

void Prune(const fs::path& game) {
    std::set<std::string> days;
    size_t place = 0;
    for (const std::string& name : Stamps(game)) {
        const bool first_of_day =
            days.size() < KeptDays && days.insert(name.substr(0, 10)).second;
        if (place++ >= KeptNewest && !first_of_day) {
            std::error_code ignored;
            fs::remove_all(game / name, ignored);
        }
    }
}

} // Anonymous namespace

fs::path Store(const fs::path& saves) {
    return saves.parent_path().parent_path() / "save-backups" / "automatic";
}

Kept Keep(const fs::path& saves, u64 title, std::string_view game_name, std::time_t now,
          bool before_restore) {
    const std::string id = Hex(title);
    const Tree tree = SavesOf(saves, id);
    if (tree.files.empty()) return Kept::NoSave;
    if (!tree.whole) return Kept::Failed;
    if (tree.bytes > MostBytes && !before_restore) return Kept::TooLarge;

    const fs::path game = Store(saves) / id;
    const auto older = Stamps(game);
    if (!older.empty()) {
        Tree newest;
        for (const std::string& user : Folders(game / older.front())) {
            newest.folders.insert(fs::path{user});
            Add(newest, game / older.front(), user);
        }
        for (const std::string& user : Folders(game / older.front())) {
            newest.folders.erase(fs::path{user});
        }
        if (newest.whole && newest.files == tree.files && newest.folders == tree.folders &&
            std::ranges::all_of(tree.files, [&](const auto& file) {
                return SameBytes(saves / file.first, game / older.front() / file.first);
            })) {
            return Kept::Same;
        }
    }

    std::error_code error;
    const fs::path fresh = game / NewFolder;
    fs::remove_all(fresh, error);
    fs::create_directories(fresh, error);
    Lines note{{"game", OneLine(game_name)}};
    if (before_restore) note["why"] = "restore";
    bool done = !error && CopyTree(tree, saves, fresh) &&
                Common::FS::ReplaceFileContents(fresh / NoteFile, WriteLines(note));
    if (done) {
        const std::string stamp = Stamp(now);
        std::string name = stamp;
        for (int n = 2; fs::exists(game / name, error); ++n) {
            name = fmt::format("{} {:02}", stamp, n);
        }
        fs::rename(fresh, game / name, error);
        done = !error;
    }
    if (!done) {
        fs::remove_all(fresh, error);
        return Kept::Failed;
    }
    Prune(game);
    return Kept::New;
}

std::vector<Copy> List(const fs::path& saves) {
    std::vector<Copy> copies;
    const fs::path store = Store(saves);
    for (const std::string& id : Folders(store)) {
        if (!IsHex(id, 16)) continue;
        for (const std::string& name : Stamps(store / id)) {
            const Lines note = ReadLines(store / id / name / NoteFile);
            copies.push_back({.title = std::stoull(id, nullptr, 16),
                              .folder = name,
                              .game = TextOf(note, "game"),
                              .before_restore = TextOf(note, "why") == "restore"});
        }
    }
    std::ranges::stable_sort(copies, std::greater{}, &Copy::folder);
    return copies;
}

bool Restore(const fs::path& saves, const Copy& copy, std::time_t now) {
    const std::string id = Hex(copy.title);
    const fs::path from = Store(saves) / id / copy.folder;
    if (!IsStamp(copy.folder)) return false;
    std::vector<std::string> users = Folders(from);
    std::erase_if(users, [](const std::string& user) { return !IsHex(user, 32); });
    if (users.empty()) return false;

    // Everything is put beside its place first. Only then, and only by renaming, does it change.
    struct Step {
        fs::path place, fresh, old;
        bool had{}, moved{}, put{};
    };
    std::vector<Step> steps;
    std::error_code error;
    bool good = true;
    for (const std::string& user : users) {
        const fs::path place = saves / user / id;
        Step step{place, saves / user / (id + ".ember-new"), saves / user / (id + ".ember-old")};
        fs::remove_all(step.fresh, error);
        fs::remove_all(step.old, error);
        Tree tree;
        Add(tree, from / user / id, {});
        fs::create_directories(step.fresh, error);
        good = good && !error && tree.whole && CopyTree(tree, from / user / id, step.fresh);
        step.had = fs::exists(place, error);
        steps.push_back(std::move(step));
    }
    // The copy itself may be the oldest one, which the next line lets go: it is beside its place.
    if (good) {
        const Kept kept = Keep(saves, copy.title, copy.game, now, true);
        good = kept == Kept::New || kept == Kept::Same || kept == Kept::NoSave;
    }
    for (Step& step : steps) {
        if (!good) break;
        if (step.had) {
            fs::rename(step.place, step.old, error);
            step.moved = !error;
        }
        if (!error) {
            fs::rename(step.fresh, step.place, error);
            step.put = !error;
        }
        good = !error;
    }
    for (Step& step : steps) {
        std::error_code ignored;
        if (!good) {
            if (step.put) fs::remove_all(step.place, ignored);
            if (step.moved) fs::rename(step.old, step.place, ignored);
        } else {
            fs::remove_all(step.old, ignored);
        }
        fs::remove_all(step.fresh, ignored);
    }
    return good;
}

} // namespace SaveCopies

namespace LastGame {

void Started(const fs::path& file, u64 title, std::string_view game, u64 process) {
    Lines lines = ReadLines(file);
    lines["state"] = "running";
    lines["process"] = fmt::format("{}", process);
    lines["title"] = fmt::format("{:016X}", title);
    lines["game"] = OneLine(game);
    (void)Common::FS::ReplaceFileContents(file, WriteLines(lines));
}

void Ended(const fs::path& file) {
    std::error_code ignored;
    fs::remove(file, ignored);
}

std::optional<Interrupted> Look(const fs::path& file, bool (*runs)(u64 process)) {
    Lines lines = ReadLines(file);
    if (TextOf(lines, "state") != "running" || runs(ToNumber<u64>(lines, "process"))) {
        return std::nullopt;
    }
    const int count = std::clamp(ToNumber<int>(lines, "in_a_row"), 0, 1000) + 1;
    lines["state"] = "interrupted";
    lines["in_a_row"] = fmt::format("{}", count);
    (void)Common::FS::ReplaceFileContents(file, WriteLines(lines));
    return Interrupted{ToNumber<u64>(lines, "title", 16), TextOf(lines, "game"), count};
}

void Asked(const fs::path& file) {
    Lines lines = ReadLines(file);
    if (TextOf(lines, "state") == "interrupted") {
        Ended(file);
    }
}

} // namespace LastGame
} // namespace Ember
