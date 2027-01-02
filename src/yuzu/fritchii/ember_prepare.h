// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "common/common_types.h"

class QWidget;

// Ember's own shader list (video_core/nx2_predict.h) needs a little recorded play, so the first
// session goes without it and stutters most. Once enough is recorded, the player hears about it
// when the game has closed: one restart prepares the rest. Without an answer the next start does
// the same by itself.
namespace EmberPrepare {

/// Asks at most once a title. Returns the title to start again, 0 when there is nothing to ask or
/// the player wants to go on later.
[[nodiscard]] u64 OfferOnce(QWidget* parent);

} // namespace EmberPrepare
