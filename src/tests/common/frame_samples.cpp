// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <memory>
#include <thread>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "common/frame_samples.h"

using Common::FrameSamples::Ring;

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
