// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <numbers>

#include "common/mouse_aim.h"

namespace Common::MouseAim {

void VirtualPad::Turn(double right, double down) {
    owed_yaw -= right;
    owed_pitch -= down;
}

void VirtualPad::Level() {
    yaw = pitch = 0;
}

Motion VirtualPad::Sample() {
    // At most what the sensor can report; the rest stays owed.
    constexpr double most = MaxTurns * 360.0 * SampleSeconds;
    const double length = std::hypot(owed_yaw, owed_pitch);
    const double part = length > most ? most / length : 1.0;
    recent[at] = {owed_yaw * part, owed_pitch * part};
    owed_yaw -= recent[at][0];
    owed_pitch -= recent[at][1];
    at = (at + 1) % Spread;

    double turn = 0, tilt = 0;
    for (const auto& [y, p] : recent) {
        turn += y / Spread;
        tilt += p / Spread;
    }
    const double before = pitch;
    pitch = std::clamp(pitch + tilt, -MaxPitch, MaxPitch);
    tilt = pitch - before;
    yaw = std::remainder(yaw + turn, 360.0);

    constexpr double radians = std::numbers::pi / 180.0;
    const double middle = (before + pitch) / 2 * radians;
    const std::array<double, 3> turned{tilt / 360.0, turn * std::sin(middle) / 360.0,
                                       turn * std::cos(middle) / 360.0};
    const double sp = std::sin(pitch * radians), cp = std::cos(pitch * radians);
    const double sy = std::sin(yaw * radians), cy = std::cos(yaw * radians);
    Motion out{};
    for (size_t i = 0; i < 3; ++i) {
        rotation[i] += turned[i];
        out.gyro[i] = static_cast<float>(turned[i] / SampleSeconds);
        out.rotation[i] = static_cast<float>(rotation[i]);
    }
    const auto vec = [](double x, double y, double z) {
        return Vec{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
    };
    out.accel = vec(0, -sp, -cp);
    out.orientation = {vec(cy, sy, 0), vec(-sy * cp, cy * cp, sp), vec(sy * sp, -cy * sp, cp)};
    out.at_rest = turn == 0 && tilt == 0;
    return out;
}

Trigger::Result Trigger::Step(bool enabled, bool aim_held, bool click, u32 now) {
    if (aim_held && !held) {
        since = now;
    }
    held = aim_held;
    const bool pressed = click && !click_was;
    click_was = click;
    if (enabled && pressed && aim_held && !firing && now - since >= AimedFor) {
        firing = true;
        until = now + LetGo;
        mine = true;
    }
    if (firing && static_cast<s32>(now - until) >= 0) {
        firing = false;
        since = now; // the next shot needs its own aim
    }
    if (!click) {
        mine = false;
    } else if (enabled && pressed && aim_held) {
        mine = true; // too early for a shot, but no attack either
    }
    return {firing, click && !mine};
}

} // namespace Common::MouseAim
