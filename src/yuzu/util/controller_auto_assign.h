// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

namespace Core::HID {
class HIDCore;
}

namespace InputCommon {
class InputSubsystem;
}

/// Binds Player 1 or Handheld to the only connected controller when its saved mapping points at
/// another one and no other connected player uses that controller. The live bindings change only;
/// the saved mapping, profile and player order stay untouched and come back when the saved
/// controller reconnects. A saved mapping that names no controller is replaced for good.
void AutoAssignController(Core::HID::HIDCore& hid_core,
                          InputCommon::InputSubsystem& input_subsystem);

/// The player chose to play with a controller: if Player 1's buttons name no controller, binds
/// Player 1 to the first connected one that no other player uses, for good. Returns that
/// controller's name, or nothing if the bindings stay.
std::string GiveController(Core::HID::HIDCore& hid_core,
                           InputCommon::InputSubsystem& input_subsystem);
