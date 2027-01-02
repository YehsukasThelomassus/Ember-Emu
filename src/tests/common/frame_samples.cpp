// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <memory>
#include <thread>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "common/frame_samples.h"

using Common::LikelyCause;
using Common::StutterCause;
using Common::FrameSamples::Ring;
using Common::FrameSamples::Slow;

TEST_CASE("Nothing is kept while nobody asks", "[frame_samples]") {
    auto ring = std::make_unique<Ring>();
    std::vector<u32> out{1};
    ring->Note(16'667);
    CHECK(ring->Drain(out));
    CHECK(out.empty());
}

TEST_CASE("Gaps come out once, in order and clamped", "[frame_samples]") {
    auto ring = std::make_unique<Ring>();
    ring->SetWanted(true);
    std::vector<u32> out;
    ring->Note(16'000);
    ring->Note(-5);
    ring->Note(0x1'0000'0000LL);
    CHECK(ring->Drain(out));
    CHECK(out == std::vector<u32>{16'000, 0, 0xffffffffU});
    CHECK(ring->Drain(out));
    CHECK(out.empty());
}

TEST_CASE("A slow frame keeps its place and its cause", "[frame_samples]") {
    auto ring = std::make_unique<Ring>();
    ring->SetWanted(true);
    std::vector<u32> out;
    std::vector<Slow> slow{{9, StutterCause::Loading}};
    ring->Note(16'000);
    ring->Note(50'000, StutterCause::ShaderBuild);
    ring->Note(49'999);
    ring->Note(0x1'0000'0000LL, StutterCause::ReadBack); // clamped, not mixed with the cause
    ring->Note(70'000);
    CHECK(ring->Drain(out, &slow));
    CHECK(out == std::vector<u32>{16'000, 50'000, 49'999, 0xffffffffU, 70'000});
    CHECK(slow == std::vector<Slow>{{1, StutterCause::ShaderBuild},
                                    {3, StutterCause::ReadBack},
                                    {4, StutterCause::Unknown}});
    CHECK(ring->Drain(out, &slow));
    CHECK(slow.empty());
}

TEST_CASE("A cause is named only when it fills half of the gap", "[frame_samples]") {
    CHECK(LikelyCause({.gap = 100}) == StutterCause::Unknown);
    CHECK(LikelyCause({.gap = 100, .shader_build = 49}) == StutterCause::Unknown);
    CHECK(LikelyCause({.gap = 100, .shader_build = 50}) == StutterCause::ShaderBuild);
    CHECK(LikelyCause({.gap = 100, .loading = 80}) == StutterCause::Loading);
    CHECK(LikelyCause({.gap = 100, .save_data = 60}) == StutterCause::SaveData);
    CHECK(LikelyCause({.gap = 100, .textures = 60}) == StutterCause::Textures);
    CHECK(LikelyCause({.gap = 100, .memory = 60}) == StutterCause::Memory);
    // Three cores with 40 each say nothing sure about any one of them.
    CHECK(LikelyCause({.gap = 100, .new_code = 120}) == StutterCause::Unknown);
    CHECK(LikelyCause({.gap = 100, .new_code = 150}) == StutterCause::NewCode);
}

TEST_CASE("What a wait waited for comes before the wait", "[frame_samples]") {
    CHECK(LikelyCause({.gap = 100, .shader_build = 60, .read_back = 90, .gpu_wait = 95}) ==
          StutterCause::ShaderBuild);
    CHECK(LikelyCause({.gap = 100, .shader_build = 10, .read_back = 90, .gpu_wait = 95}) ==
          StutterCause::ReadBack);
    CHECK(LikelyCause({.gap = 100, .gpu_wait = 95}) == StutterCause::GpuWait);

    // Sixteen processors: full, and a quarter of them for somebody else. That leads to waits too.
    CHECK(LikelyCause({.gap = 100, .others = 400, .idle = 200, .capacity = 1600}) ==
          StutterCause::OtherPrograms);
    CHECK(LikelyCause({.gap = 100, .gpu_wait = 95, .others = 800, .capacity = 1600}) ==
          StutterCause::OtherPrograms);
    CHECK(LikelyCause({.gap = 100, .loading = 60, .others = 800, .capacity = 1600}) ==
          StutterCause::Loading);
    CHECK(LikelyCause({.gap = 100, .others = 399, .capacity = 1600}) == StutterCause::Unknown);
    CHECK(LikelyCause({.gap = 100, .others = 800, .idle = 201, .capacity = 1600}) ==
          StutterCause::Unknown);
    CHECK(LikelyCause({.gap = 100, .others = 800}) == StutterCause::Unknown); // not measured
}

TEST_CASE("A reader that fell behind is told, then goes on", "[frame_samples]") {
    auto ring = std::make_unique<Ring>();
    ring->SetWanted(true);
    std::vector<u32> out;
    for (int i = 0; i < 5000; ++i) {
        ring->Note(i);
    }
    CHECK_FALSE(ring->Drain(out));
    CHECK(out.empty());
    ring->Note(7);
    CHECK(ring->Drain(out));
    CHECK(out == std::vector<u32>{7});
}

TEST_CASE("Writer and reader on two threads lose nothing", "[frame_samples]") {
    auto ring = std::make_unique<Ring>();
    ring->SetWanted(true);
    constexpr u32 Count = 200'000;
    std::atomic<u32> read{};
    std::thread writer([&] {
        for (u32 i = 0; i < Count; ++i) {
            while (i - read.load(std::memory_order_acquire) > 1000) {
                std::this_thread::yield();
            }
            ring->Note(i);
        }
    });
    std::vector<u32> out;
    u32 next = 0;
    bool in_order = true;
    while (next < Count) {
        in_order = ring->Drain(out) && in_order;
        for (const u32 gap : out) {
            in_order = in_order && gap == next;
            ++next;
        }
        read.store(next, std::memory_order_release);
        if (!in_order) {
            break;
        }
    }
    read.store(Count, std::memory_order_release);
    writer.join();
    CHECK(in_order);
    CHECK(next == Count);
}
