// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <string_view>

namespace Common::FS {

/// Writes `contents` as the whole of `path` so that a crash, a power cut or a full disk leaves
/// either the old file or the new one, never a part: a temporary file beside it is written and
/// flushed to the disk, then takes its place in one step. A link is followed, not replaced.
/// False when nothing was changed (the old file is as it was), except in the one case below.
///
/// Where the folder takes no new files but the file itself can be written, it is written in
/// place, as before.
[[nodiscard]] bool ReplaceFileContents(const std::filesystem::path& path,
                                       std::string_view contents);

} // namespace Common::FS
