// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

#include "common/logging.h"
#include "common/mouse_play.h"
#include "common/text_probe.h"
#include "core/core.h"
#include "core/file_sys/oot_mouse_camera.h"
#include "core/hle/kernel/k_process.h"
#include "core/memory.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/resources/mouse/mouse_play_hid.h"

namespace MousePlayHid {

using namespace Common::MousePlay;

void ApplyOverride(Core::HID::NpadButtonState& buttons, const Core::HID::AnalogStickState& left,
                   Core::HID::AnalogStickState& right) {
    if (Common::TextProbe::On()) [[unlikely]] {
        using enum Core::HID::NpadButton;
        const auto bit = [&](Core::HID::NpadButton button, u32 to) {
            return True(buttons.raw & button) ? to : 0U;
        };
        Common::TextProbe::Buttons(bit(A, 1) | bit(B, 2) | bit(X, 4) | bit(Y, 8));
    }
    if (!Connected()) {
        return;
    }
    using Button = Core::HID::NpadButton;
    const auto held = [&](Button button) { return True(buttons.raw & button); };
    const auto bit = [&](Button button, u32 to) { return held(button) ? to : 0U; };
    constexpr Button sticks = Button::StickLLeft | Button::StickLUp | Button::StickLRight |
                              Button::StickLDown | Button::StickRLeft | Button::StickRUp |
                              Button::StickRRight | Button::StickRDown;
    const bool walking = std::abs(left.x) > 16000 || std::abs(left.y) > 16000;
    PublishPad({
        .pad = bit(Button::A, PadA) | bit(Button::X, PadX) | bit(Button::Plus, PadPlus) |
               bit(Button::Minus, PadMinus) | bit(Button::L, PadL) | bit(Button::R, PadR) |
               bit(Button::Up, PadDUp) | bit(Button::Down, PadDDown) |
               bit(Button::Left, PadDLeft) | bit(Button::Right, PadDRight),
        .attack = held(Button::Y),
        .aim = held(Button::ZR),
        .used = True(buttons.raw & ~sticks) || walking,
        .walking = walking,
    });
    const auto over = GetOverride();
    if (!over) {
        return;
    }
    if (over->replace) {
        buttons.raw &= ~(Button::A | Button::X | Button::Y | Button::Plus);
    }
    const auto put = [&](u32 from, Button button) {
        if (over->buttons & from) {
            buttons.raw |= button;
        }
    };
    put(OutA, Button::A);
    put(OutX, Button::X);
    put(OutY, Button::Y);
    put(OutPlus, Button::Plus);
    put(OutDUp, Button::Up);
    put(OutDRight, Button::Right);
    put(OutDDown, Button::Down);
    put(OutDLeft, Button::Left);
    if (over->back) {
        buttons.raw |= Button::B;
    }
    if (over->let_go) {
        buttons.raw &= ~Button::ZR;
    }
    if (over->no_attack) {
        buttons.raw &= ~Button::Y;
    }
    if (over->stick != StickCentre) {
        // As the helper's stick came in: 0..255 with 127 in the middle, no dead zone, full range.
        const auto axis = [](u32 value) { return (static_cast<float>(value & 0xFF) - 127.0f) / 127.0f; };
        const float x = std::min(axis(over->stick), 1.0f), y = std::min(axis(over->stick >> 8), 1.0f);
        right = {static_cast<s32>(x * Core::HID::HID_JOYSTICK_MAX),
                 static_cast<s32>(y * Core::HID::HID_JOYSTICK_MAX)};
        buttons.raw &= ~(Button::StickRLeft | Button::StickRUp | Button::StickRRight | Button::StickRDown);
        if (x < -0.5f) buttons.raw |= Button::StickRLeft;
        if (x > 0.5f) buttons.raw |= Button::StickRRight;
        if (y > 0.5f) buttons.raw |= Button::StickRUp;
        if (y < -0.5f) buttons.raw |= Button::StickRDown;
    }
}

void ApplyMotion(std::array<Core::HID::ControllerMotion, 2>& motion, bool reads) {
    const auto aim = SampleAim(reads);
    static bool told{};
    if (const bool on = aim && reads; on != told) {
        told = on;
        LOG_INFO(Input, "Mouse aim: the game {} the motion sensor", on ? "reads" : "no longer reads");
    }
    if (!aim) {
        return;
    }
    const auto vec = [](const Common::MouseAim::Vec& v) {
        return Common::Vec<f32, 3>{v[0], v[1], v[2]};
    };
    for (auto& state : motion) {
        state.accel = vec(aim->accel);
        state.gyro = vec(aim->gyro);
        state.rotation = vec(aim->rotation);
        state.orientation = {vec(aim->orientation[0]), vec(aim->orientation[1]),
                             vec(aim->orientation[2])};
        state.is_at_rest = aim->at_rest;
    }
}

void ReadGame(Core::System& system) {
    if (Common::TextProbe::On()) [[unlikely]] { // also with the helper program or a controller
        Kernel::KProcess* const process = system.ApplicationProcess();
        const u64 code = process != nullptr ? process->GetOotMainCodeAddress() : 0;
        Ctx ctx{};
        const bool found = code != 0 &&
                           process->GetMemory().ReadBlock(code + CtxOffset, &ctx, sizeof(ctx)) &&
                           std::memcmp(ctx.tag, "ZCX1", 4) == 0;
        Common::TextProbe::Step(found, ctx.frames);
    }
    if (!Connected()) {
        return;
    }
    Kernel::KProcess* const process = system.ApplicationProcess();
    const u64 code = process != nullptr ? process->GetOotMainCodeAddress() : 0;
    if (code == 0) {
        ForgetCtx();
        return;
    }
    auto& memory = process->GetMemory();
    Ctx ctx;
    if (memory.ReadBlock(code + CtxOffset, &ctx, sizeof(ctx))) {
        PublishCtx(ctx);
    } else {
        ForgetCtx();
    }

    // A cheat switched on later can write over the patch. Nothing repairs that; but the mouse lets
    // go and says why.
    namespace Camera = FileSys::OotMouseCamera;
    static_assert(Camera::StateOffset == CtxOffset && Camera::StateSize == sizeof(Ctx));
    static u32 samples{};
    if (++samples % 125 != 0 || GetPatch() != CameraPatch::BuiltIn) {
        return;
    }
    std::array<u8, Camera::Cave.size()> cave;
    std::array<u8, Camera::Routine.size()> routine;
    if (memory.ReadBlock(code + Camera::CaveOffset, cave.data(), cave.size()) &&
        memory.ReadBlock(code + Camera::RoutineOffset, routine.data(), routine.size()) &&
        (cave != Camera::Cave || routine != Camera::Routine)) {
        SetPatch(CameraPatch::None, "a cheat writes over it");
    }
}

} // namespace MousePlayHid
