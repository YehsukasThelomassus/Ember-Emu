// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

#include "yuzu/fritchii/ember_adrenalin.h"

namespace Ember::Adrenalin {

/// Asks AMD's driver (Windows). `program` is the file name as AMD Software's game list has it, e.g.
/// L"ember.exe"; `gpu_name` picks the card. Nothing is changed. Takes some tens of milliseconds; a
/// driver that does not answer within three seconds, or crashes in the question, counts as unread.
[[nodiscard]] State Read(const std::wstring& program, const std::string& gpu_name);

/// Opens AMD Software. False when it is not installed.
bool OpenSoftware();

} // namespace Ember::Adrenalin
