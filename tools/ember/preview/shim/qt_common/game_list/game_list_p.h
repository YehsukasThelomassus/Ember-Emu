// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStandardItem>

#include "common/common_types.h"

// What home.cpp reads of the game list, for the preview.
enum class GameListItemType { Game = QStandardItem::UserType + 1 };
struct GameListItem {
    static constexpr int TypeRole = Qt::UserRole + 1;
};
struct GameListItemPath {
    static constexpr int TitleRole = Qt::UserRole + 3;
    static constexpr int FullPathRole = Qt::UserRole + 4;
    static constexpr int ProgramIdRole = Qt::UserRole + 5;
    static constexpr int IconDataRole = Qt::UserRole + 7;
};
