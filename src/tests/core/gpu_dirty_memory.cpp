// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <functional>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/gpu_dirty_memory_manager.h"

TEST_CASE("GPUDirtyMemoryManager reports collected writes until they are gathered",
          "[core][gpu_dirty_memory]") {
    Core::GPUDirtyMemoryManager manager;
    manager.Collect(0x10040, 0x10);
    manager.Collect(0x20000, 0x40);

    REQUIRE(manager.Overlaps(0x10040, 1));
    REQUIRE(manager.Overlaps(0x10000, 0x1000));
    REQUIRE(manager.Overlaps(0x20000, 4));
    REQUIRE_FALSE(manager.Overlaps(0x10000, 0x40));
    REQUIRE_FALSE(manager.Overlaps(0x10080, 0x40));
    REQUIRE_FALSE(manager.Overlaps(0x30000, 0x1000));

    std::vector<std::pair<PAddr, size_t>> gathered;
    std::function<void(PAddr, size_t)> callback = [&](PAddr address, size_t size) {
        gathered.emplace_back(address, size);
    };
    manager.Gather(callback);

    REQUIRE(gathered.size() == 2);
    REQUIRE_FALSE(manager.Overlaps(0x10000, 0x1000));
    REQUIRE_FALSE(manager.Overlaps(0x20000, 4));
}

namespace {
/// Every 64-byte line a gather hands out.
std::set<PAddr> GatherLines(Core::GPUDirtyMemoryManager& manager) {
    std::set<PAddr> lines;
    std::function<void(PAddr, size_t)> callback = [&](PAddr address, size_t size) {
        for (PAddr line = address; line < address + size; line += 64) {
            lines.insert(line);
        }
    };
    manager.Gather(callback);
    return lines;
}
} // namespace

// Adapted from Lichii #4435, with the writes that 6.5 lost.
TEST_CASE("GPUDirtyMemoryManager keeps every line of writes past a 2 KiB page",
          "[core][gpu_dirty_memory]") {
    for (const size_t size : {size_t{1}, size_t{0x30}, size_t{0x400}, size_t{0x800}, size_t{0x1000},
                              size_t{0x2345}}) {
        for (const PAddr address : {PAddr{0x100000}, PAddr{0x100600}, PAddr{0x1007f0}, PAddr{0x100fff}}) {
            Core::GPUDirtyMemoryManager manager;
            REQUIRE(manager.NothingCollected());
            manager.Collect(address, size);
            REQUIRE_FALSE(manager.NothingCollected());
            REQUIRE(manager.Overlaps(address, 1));
            REQUIRE(manager.Overlaps(address + size - 1, 1));
            std::set<PAddr> expected;
            for (PAddr line = address & ~PAddr{63}; line < address + size; line += 64) {
                expected.insert(line);
            }
            REQUIRE(GatherLines(manager) == expected);
            REQUIRE(manager.NothingCollected());
        }
    }
}

TEST_CASE("GPUDirtyMemoryManager keeps writes that take turns between many pages",
          "[core][gpu_dirty_memory]") {
    Core::GPUDirtyMemoryManager manager;
    std::set<PAddr> expected;
    for (size_t round = 0; round < 3; ++round) {
        for (PAddr page = 0; page < 20; ++page) {
            const PAddr address = 0x100000 + page * 0x800 + round * 0x80;
            manager.Collect(address, 8);
            expected.insert(address);
        }
    }
    size_t pending = 0;
    manager.ForEachPending([&](PAddr, size_t) { ++pending; });
    REQUIRE(pending >= 20);
    REQUIRE(GatherLines(manager) == expected);
    REQUIRE(manager.NothingCollected());
}

TEST_CASE("GPUDirtyMemoryManager loses no write between two writers and a gatherer",
          "[core][gpu_dirty_memory]") {
    constexpr size_t Lines = 40'000;
    Core::GPUDirtyMemoryManager manager;
    std::atomic<int> writing{2};
    const auto write = [&](PAddr base) {
        for (size_t i = 0; i < Lines; ++i) {
            // The pages of both writers share slots; the order jumps between nine pages.
            manager.Collect(base + ((i % 9) * Lines / 9 + i / 9) * 64, 8);
        }
        --writing;
    };
    std::set<PAddr> seen;
    std::thread first{write, PAddr{0x1000000}};
    std::thread second{write, PAddr{0x8000000}};
    while (writing != 0) {
        seen.merge(GatherLines(manager));
    }
    first.join();
    second.join();
    seen.merge(GatherLines(manager));
    std::set<PAddr> expected;
    for (const PAddr base : {PAddr{0x1000000}, PAddr{0x8000000}}) {
        for (size_t i = 0; i < Lines; ++i) {
            expected.insert(base + ((i % 9) * Lines / 9 + i / 9) * 64);
        }
    }
    REQUIRE(seen == expected);
}
