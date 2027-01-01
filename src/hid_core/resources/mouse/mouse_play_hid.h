// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>

#include "hid_core/frontend/emulated_controller.h"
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

/// Player 1's motion sensor: the mouse in place of the controller's own, for aiming. `reads`: the
/// game has switched the sensor on.
void ApplyMotion(std::array<Core::HID::ControllerMotion, 2>& motion, bool reads);

/// With each mouse sample: the camera patch's own 24 bytes in the game's memory, which tell whether
/// the player controls Link. Once a second also whether the patch is still whole.
void ReadGame(Core::System& system);

} // namespace MousePlayHid
