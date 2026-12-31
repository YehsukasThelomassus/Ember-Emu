// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// Copyright Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <QMainWindow>
#include <QObject>
#include "common/fs/path_util.h"
#include "frontend_common/profile_import.h"

/// Copies another emulator's data into Ember's folder when the player asks for it: offered once
/// on the first launch, later with Help > Import from Another Emulator Folder. The other folder
/// is only read; nothing is moved out of it or shared with it.
class UserDataMigrator {
public:
    /// Runs before the settings are read. Throws when the player wants to close and try again.
    explicit UserDataMigrator(QMainWindow* main_window);

    /// The import dialog: which folder and what to copy from it. Nullopt when the player declines.
    /// `from_menu`: Ember has data already (what is replaced is kept as backups, Ember restarts).
    [[nodiscard]] static std::optional<FrontendCommon::ProfileImportChoice> AskImport(
        QWidget* parent, bool from_menu);

    /// The import runs before logging starts: writes down what it did once logging runs.
    static void LogImport();
};
