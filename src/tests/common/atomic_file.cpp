// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <catch2/catch_test_macros.hpp>
#include "common/fs/atomic_file.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {
struct Folder {
    fs::path path = fs::temp_directory_path() / "ember-atomic-file-test";
    Folder() {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~Folder() {
        std::error_code error;
        fs::remove_all(path, error);
    }
    size_t Files() const {
        return static_cast<size_t>(
            std::distance(fs::directory_iterator{path}, fs::directory_iterator{}));
    }
};
std::string Read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>{file}, {}};
}
} // namespace

TEST_CASE("A file is made, replaced and shortened whole", "[atomic_file]") {
    const Folder folder;
    const fs::path file = folder.path / fs::path{u8"se\u00f1al.ini"};
    REQUIRE(Common::FS::ReplaceFileContents(file, "first=1\r\nsecond=2\n"));
    CHECK(Read(file) == "first=1\r\nsecond=2\n"); // the bytes, no line end changes
    REQUIRE(Common::FS::ReplaceFileContents(file, "x"));
    CHECK(Read(file) == "x");
    REQUIRE(Common::FS::ReplaceFileContents(file, ""));
    CHECK(Read(file).empty());
    CHECK(folder.Files() == 1); // no temporary file left
}

TEST_CASE("A folder that is not there fails without a trace", "[atomic_file]") {
    const Folder folder;
    CHECK_FALSE(Common::FS::ReplaceFileContents(folder.path / "none" / "a.ini", "x"));
    CHECK(folder.Files() == 0);
}

#ifdef _WIN32
TEST_CASE("A file that can't be replaced keeps its old contents", "[atomic_file]") {
    const Folder folder;
    const fs::path file = folder.path / "held.ini";
    REQUIRE(Common::FS::ReplaceFileContents(file, "old"));
    // Another program holds it: reading is shared, replacing is not.
    const HANDLE held = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
    REQUIRE(held != INVALID_HANDLE_VALUE);
    CHECK_FALSE(Common::FS::ReplaceFileContents(file, "new"));
    CHECK(Read(file) == "old");
    CHECK(folder.Files() == 1);
    CloseHandle(held);
    CHECK(Common::FS::ReplaceFileContents(file, "new"));
    CHECK(Read(file) == "new");
}
#endif
