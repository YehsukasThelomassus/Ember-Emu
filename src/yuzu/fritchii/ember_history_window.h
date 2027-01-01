// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include "yuzu/fritchii/ember_history.h"

class QWidget;

// Tools > Settings History, also behind Settings > General > Restore Settings: a dated copy
// whenever the settings changed, what changed in plain words, and the way back
// (ember_history.h has the copies, config/backups the files).
//
// UISettings ember_history or FRITCHII_EMBER_HISTORY=0 turn the automatic copies off. The one
// before a reset, a restore or Ember Auto Setup is always made.
namespace EmberHistory {

/// Once, when the settings are loaded: a copy if they differ from the last one.
void Watch();
/// After each write of a settings file, from any thread: a copy two seconds later, one for all
/// writes until then.
void Changed();
/// The change about to be made is not the player's own. What is not copied yet is copied first.
void NextIs(Ember::SettingsHistory::By by);

/// Copies the saved settings now. The folder that holds them, empty when that failed.
QString SaveNow(const QString& name = {});
/// Puts a copy's files in place. False when nothing was changed.
[[nodiscard]] bool Restore(const QString& folder);

/// The copy the player wants back, else empty. The caller restores it (MainWindow::OnConfigure).
[[nodiscard]] QString ShowWindow(QWidget* parent);

} // namespace EmberHistory
