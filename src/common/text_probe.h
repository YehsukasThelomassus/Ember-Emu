// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "common/common_types.h"

/// FRITCHII_EMBER_TEXT_PROBE=1 (boot, off by default): which of Ocarina of Time's own drawn pictures
/// are on screen while a text is. The game draws a text box's text once into a render target and
/// samples it while the box is open. That could tell Space and left click to mean A in the texts
/// where the player camera keeps running ("You got ..."), which the camera patch's counter cannot.
/// Logs sizes, a number per address and presses of A, B, X and Y. Never a picture, never game data.
namespace Common::TextProbe {

[[nodiscard]] bool On();

/// GPU thread: a picture the GPU drew is sampled.
void Sampled(u64 address, u32 width, u32 height, u32 format);
/// HID: player 1's buttons (bit 0 A, 1 B, 2 X, 3 Y), with every sample.
void Buttons(u32 held);
/// HID: the patch's counter of player camera frames, with every sample; `found` without it is false.
void Step(bool found, u32 camera_frames);

} // namespace Common::TextProbe
