// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>

#include "common/common_types.h"

// Aiming with the mouse. Ocarina of Time aims its slingshot, bow and hookshot with the controller's
// motion sensor ("Aim with Motion Controls", on by default). That takes a turn as it is, without the
// stick's dead zone, curve and top speed. So the mouse turns a controller that exists only here. It
// does so all the time: the game itself knows in which views it listens.
namespace Common::MouseAim {

using Vec = std::array<float, 3>;

/// What a sensor in the controller reports, in nn::hid's axes: x right, y away from the player, z up.
struct Motion {
    Vec accel;    ///< g; a controller lying flat reads (0, 0, -1)
    Vec gyro;     ///< full turns per second
    Vec rotation; ///< the gyro added up, in full turns
    std::array<Vec, 3> orientation; ///< the controller's own axes, seen from the room
    bool at_rest;
};

/// A controller held in front of the player that turns left/right about the room's vertical and
/// up/down about its own x axis, like a camera.
class VirtualPad {
public:
    /// One sensor sample in the emulated HID service.
    static constexpr double SampleSeconds = 0.005;
    /// A movement is spread over this many samples, a little more than one frame at 60 fps. So a
    /// game that reads only the newest sample of a frame sees it too. The whole turn stays exact.
    static constexpr int Spread = 4;
    /// The sensor's range (MotionInput::GyroMaxValue). A faster turn is caught up with.
    static constexpr double MaxTurns = 5.0;
    static constexpr double MaxPitch = 80.0;

    /// Degrees; right and down are positive, as the mouse moves.
    void Turn(double right, double down);
    /// Level again and facing ahead: when an aim begins.
    void Level();
    [[nodiscard]] Motion Sample();

private:
    double owed_yaw{}, owed_pitch{};
    std::array<std::array<double, 2>, Spread> recent{};
    int at{};
    double yaw{}, pitch{}; ///< degrees; left and up are positive
    std::array<double, 3> rotation{};
};

/// Left click shoots: the game shoots when "use item" is let go, so a click while it is held lets it
/// go for a moment and takes it again. The click itself is then no attack.
class Trigger {
public:
    static constexpr u32 AimedFor = 200; ///< ms of aiming before a click can be a shot
    static constexpr u32 LetGo = 100;    ///< ms, several frames even at 45 fps

    struct Result {
        bool release; ///< "use item" is up for the game
        bool click;   ///< what is left of the click
    };
    [[nodiscard]] Result Step(bool enabled, bool aim_held, bool click, u32 now);

private:
    u32 since{}, until{};
    bool held{}, click_was{}, mine{}, firing{};
};

} // namespace Common::MouseAim
