// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/mouse_aim.h"
#include "hid_core/frontend/motion_input.h"

using namespace Common::MouseAim;
using Catch::Approx;

TEST_CASE("Mouse aim: the whole movement arrives, slow or fast", "[ember_mouse][mouse_aim]") {
    for (const double step : {0.01, 0.15, 3.0, 60.0}) {
        VirtualPad pad;
        for (int i = 0; i < 10; ++i) pad.Turn(step, 0);
        Motion last{};
        for (int i = 0; i < 200; ++i) {
            last = pad.Sample();
            CHECK(std::abs(last.gyro[2]) <= VirtualPad::MaxTurns + 0.001);
        }
        CHECK(last.rotation[2] * 360 == Approx(-10 * step).epsilon(0.001)); // right is a negative turn
        CHECK(last.at_rest);
        CHECK(last.gyro[2] == 0.0f);
    }
}

TEST_CASE("Mouse aim: a small movement shows at once and is over within a frame or so",
          "[ember_mouse][mouse_aim]") {
    VirtualPad pad;
    pad.Turn(0.15, 0);
    CHECK(pad.Sample().gyro[2] < 0);
    for (int i = 1; i < VirtualPad::Spread; ++i) CHECK_FALSE(pad.Sample().at_rest);
    CHECK(pad.Sample().at_rest);
}

TEST_CASE("Mouse aim: up and down stop at the end and come back at once", "[ember_mouse][mouse_aim]") {
    VirtualPad pad;
    pad.Turn(0, -500); // far up
    for (int i = 0; i < 200; ++i) (void)pad.Sample();
    const Motion top = pad.Sample();
    CHECK(std::asin(top.orientation[1][2]) * 57.29578 == Approx(VirtualPad::MaxPitch).epsilon(0.001));
    pad.Turn(0, 10);
    for (int i = 0; i < 10; ++i) (void)pad.Sample();
    CHECK(std::asin(pad.Sample().orientation[1][2]) * 57.29578 ==
          Approx(VirtualPad::MaxPitch - 10).epsilon(0.001));
    pad.Level();
    CHECK(pad.Sample().accel[2] == Approx(-1.0f));
}

// The emulator's own filter for real controllers is the judge: fed with this gyro and accelerometer
// it must find no contradiction, and arrive at the same orientation.
TEST_CASE("Mouse aim: gyro, gravity and orientation belong together", "[ember_mouse][mouse_aim]") {
    VirtualPad pad;
    Core::HID::MotionInput real;
    real.SetGyroThreshold(0.0f);
    const auto feed = [&](const Motion& m) {
        real.SetAcceleration({m.accel[0], m.accel[1], m.accel[2]});
        real.SetGyroscope({m.gyro[0], m.gyro[1], m.gyro[2]});
        real.UpdateRotation(5000);
        real.UpdateOrientation(5000);
    };
    for (int i = 0; i < 400; ++i) {
        pad.Turn(i < 200 ? 0.2 : -0.35, i < 100 ? -0.25 : i < 300 ? 0.2 : -0.1);
        const Motion m = pad.Sample();
        feed(m);
        CHECK(std::hypot(m.accel[0], m.accel[1], m.accel[2]) == Approx(1.0f).epsilon(0.0001));
        REQUIRE(real.IsCalibrated(0.02f));
        const auto theirs = real.GetOrientation();
        for (size_t axis = 0; axis < 3; ++axis) {
            for (size_t k = 0; k < 3; ++k) {
                CAPTURE(i, axis, k);
                CHECK(m.orientation[axis][k] == Approx(theirs[axis][k]).margin(0.03));
            }
        }
    }
}

TEST_CASE("Mouse aim: a click while aiming shoots once", "[ember_mouse][mouse_aim]") {
    Trigger trigger;
    CHECK(trigger.Step(true, false, true, 1000).click); // not aiming: an attack
    CHECK_FALSE(trigger.Step(true, false, false, 1010).click);
    CHECK_FALSE(trigger.Step(true, true, false, 1100).release);
    const auto early = trigger.Step(true, true, true, 1150); // still raising the slingshot
    CHECK_FALSE(early.release);
    CHECK_FALSE(early.click);
    (void)trigger.Step(true, true, false, 1200);
    const auto shot = trigger.Step(true, true, true, 1400);
    CHECK(shot.release);
    CHECK_FALSE(shot.click);
    CHECK(trigger.Step(true, true, true, 1400 + Trigger::LetGo - 1).release);
    CHECK_FALSE(trigger.Step(true, true, true, 1400 + Trigger::LetGo).release); // aims again
    CHECK_FALSE(trigger.Step(true, true, true, 2500).release); // held down: no second shot
    CHECK_FALSE(trigger.Step(true, false, true, 2600).click);  // nor an attack when the aim ends
    CHECK_FALSE(trigger.Step(true, false, false, 2700).click);
    CHECK(trigger.Step(true, false, true, 2800).click);

    Trigger off;
    (void)off.Step(false, true, false, 1000);
    CHECK(off.Step(false, true, true, 2000).click);
    CHECK_FALSE(off.Step(false, true, true, 2000).release);
}
