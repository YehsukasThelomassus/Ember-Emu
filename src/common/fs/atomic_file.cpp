// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/fs/atomic_file.h"

#include <cstdio>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace Common::FS {
namespace {

namespace fs = std::filesystem;

std::FILE* OpenToWrite(const fs::path& path) {
#ifdef _WIN32
    return _wfopen(path.c_str(), L"wb");
#else
    return std::fopen(path.c_str(), "wb");
#endif
}

/// Writes, flushes to the disk and closes. False when any of it failed.
bool WriteAndClose(std::FILE* file, std::string_view contents) {
    bool ok = contents.empty() ||
              std::fwrite(contents.data(), 1, contents.size(), file) == contents.size();
    ok = std::fflush(file) == 0 && ok;
#ifdef _WIN32
    ok = _commit(_fileno(file)) == 0 && ok;
#else
    ok = fsync(fileno(file)) == 0 && ok;
#endif
    return std::fclose(file) == 0 && ok;
}

bool TakePlace(const fs::path& from, const fs::path& to) {
#ifdef _WIN32
    // A virus scanner or a backup program may hold the old file for a moment.
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (MoveFileExW(from.c_str(), to.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return true;
        }
        const DWORD error = GetLastError();
        if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION &&
            error != ERROR_LOCK_VIOLATION) {
            return false;
        }
        Sleep(20);
    }
    return false;
#else
    std::error_code error;
    fs::rename(from, to, error);
    return !error;
#endif
}

} // Anonymous namespace

bool ReplaceFileContents(const fs::path& path, std::string_view contents) {
    std::error_code error;
    fs::path target = path;
    if (fs::is_symlink(path, error)) {
        if (const fs::path real = fs::canonical(path, error); !error) {
            target = real;
        }
    }
    // The process id keeps two running copies apart.
#ifdef _WIN32
    const unsigned long process = GetCurrentProcessId();
#else
    const long process = getpid();
#endif
    fs::path temporary = target;
    temporary += "." + std::to_string(process) + ".tmp";

    std::FILE* const file = OpenToWrite(temporary);
    if (file == nullptr) {
        std::FILE* const in_place = OpenToWrite(target);
        return in_place != nullptr && WriteAndClose(in_place, contents);
    }
    if (WriteAndClose(file, contents) && TakePlace(temporary, target)) {
        return true;
    }
    fs::remove(temporary, error);
    return false;
}

} // namespace Common::FS
