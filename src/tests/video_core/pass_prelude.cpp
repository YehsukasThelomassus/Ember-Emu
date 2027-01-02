// SPDX-FileCopyrightText: Copyright 2027 Ember Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <string>

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/vk_pass_prelude.h"

using namespace Vulkan;
using PassPrelude::Bit;
using PassPrelude::Step;

namespace {
/// What ran, in order: a step of a draw as "<draw><step>", a barrier as "<", "-" or ">".
struct Trace {
    std::string text;

    PassPrelude::Batch::Work Draw(char name) {
        return [this, name](vk::CommandBuffer, Step step) {
            text += name;
            text += static_cast<char>('0' + step);
        };
    }
    auto Barriers() {
        return [this](PassPrelude::Barrier barrier) {
            text += barrier == PassPrelude::Barrier::Before    ? '<'
                    : barrier == PassPrelude::Barrier::Between ? '-'
                                                               : '>';
        };
    }
};

constexpr u32 TASK_DRAW = Bit(Step::Programs) | Bit(Step::Distribute) | Bit(Step::Meshes);
constexpr u32 TASK_LIST = TASK_DRAW | Bit(Step::Count);
constexpr u32 MESH_DRAW = Bit(Step::Programs);
constexpr u32 MESH_LIST = MESH_DRAW | Bit(Step::Count);
} // namespace

TEST_CASE("Pass prelude: a pass without work records nothing", "[video_core][pass_prelude]") {
    Trace trace;
    PassPrelude::Batch batch;
    batch.Run(vk::CommandBuffer{}, trace.Barriers());
    REQUIRE(batch.Size() == 0);
    REQUIRE(trace.text.empty());
}

TEST_CASE("Pass prelude: one draw runs its steps with a barrier before, between and after",
          "[video_core][pass_prelude]") {
    for (const auto& [steps, expected] :
         {std::pair{MESH_DRAW, "<a1>"}, std::pair{MESH_LIST, "<a0-a1>"},
          std::pair{TASK_DRAW, "<a1-a2-a3>"}, std::pair{TASK_LIST, "<a0-a1-a2-a3>"}}) {
        Trace trace;
        PassPrelude::Batch batch;
        batch.Add(steps, trace.Draw('a'));
        batch.Run(vk::CommandBuffer{}, trace.Barriers());
        REQUIRE(trace.text == expected);
    }
}

TEST_CASE("Pass prelude: the draws of a pass share their barriers", "[video_core][pass_prelude]") {
    Trace trace;
    PassPrelude::Batch batch;
    batch.Add(TASK_LIST, trace.Draw('a'));
    batch.Add(MESH_DRAW, trace.Draw('b'));
    batch.Add(TASK_LIST, trace.Draw('c'));
    batch.Add(MESH_LIST, trace.Draw('d'));
    batch.Run(vk::CommandBuffer{}, trace.Barriers());
    REQUIRE(batch.Size() == 4);
    REQUIRE(trace.text == "<a0c0d0-a1b1c1d1-a2c2-a3c3>");
}
