// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "hid_core/hid_types.h"

namespace Core {
class System;
}

/// Where mouse and keyboard play (common/mouse_play.h) meets the emulated HID service. Without a
/// game that has the mouse camera, or with the feature off, both do nothing.
namespace MousePlayHid {

/// Player 1's buttons and sticks on their way to the game: says what the player holds, and puts in
/// what the input thread decided (aiming, conversations, Esc).
void ApplyOverride(Core::HID::NpadButtonState& buttons, const Core::HID::AnalogStickState& left,
                   Core::HID::AnalogStickState& right);

/// With each mouse sample: the camera patch's own 24 bytes in the game's memory, which tell whether
/// the player controls Link. Once a second also whether the patch is still whole.
void ReadGame(Core::System& system);

} // namespace MousePlayHid
