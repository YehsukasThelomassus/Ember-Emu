// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <limits>
#include <utility>
#include <catch2/catch_test_macros.hpp>

#include "core/core.h"
#include "core/device_memory.h"
#include "tests/core/system_test_context.h"
#include "video_core/engines/engine_interface.h"
#include "video_core/engines/nv01_timer.h"
#include "video_core/host1x/syncpoint_manager.h"
#include "video_core/memory_manager.h"

TEST_CASE("GPU command ranges cannot walk past the address space", "[gpu_command_safety]") {
    ScopedSystemTestContext context;
    Core::System system;
    Core::DeviceMemory physical;
    Tegra::MaxwellDeviceMemoryManager device_memory{physical};
    Tegra::MemoryManager memory{system, device_memory, 32, 1ULL << 31};
    constexpr GPUVAddr end = 1ULL << 32;

    for (const auto& [address, size] : std::array{
             std::pair<GPUVAddr, size_t>{end, 1},
             std::pair<GPUVAddr, size_t>{end - 1, 2},
             std::pair<GPUVAddr, size_t>{std::numeric_limits<u64>::max(), 2},
             std::pair<GPUVAddr, size_t>{1, std::numeric_limits<size_t>::max()}}) {
        CAPTURE(address, size);
        REQUIRE_FALSE(memory.IsFullyMappedRange(address, size));
        REQUIRE_FALSE(memory.IsGranularRange(address, size));
        REQUIRE_FALSE(memory.IsContinuousRange(address, size));
        REQUIRE(memory.GetSubmappedRange(address, size).empty());
    }
    REQUIRE_FALSE(memory.IsFullyMappedRange(end - 1, 1));
    REQUIRE_FALSE(memory.GpuToCpuAddress(end));

    for (const GPUVAddr address : {end, end - 1, std::numeric_limits<u64>::max()}) {
        std::array<u8, 8> bytes;
        bytes.fill(0xff);
        memory.ReadBlock(address, bytes.data(), bytes.size());
        REQUIRE(std::ranges::all_of(bytes, [](u8 value) { return value == 0; }));
        bytes.fill(0xff);
        memory.ReadBlockUnsafe(address, bytes.data(), bytes.size());
        REQUIRE(std::ranges::all_of(bytes, [](u8 value) { return value == 0; }));
    }
}

TEST_CASE("Invalid GPU syncpoint increments leave valid counters and actions intact",
          "[gpu_command_safety]") {
    Tegra::Host1x::SyncpointManager manager;
    constexpr u32 last = Tegra::Host1x::SyncpointManager::NUM_MAX_SYNCPOINTS - 1;
    u32 guest_actions{};
    u32 host_actions{};
    manager.RegisterGuestAction(last, 1, [&] { ++guest_actions; });
    manager.RegisterHostAction(last, 1, [&] { ++host_actions; });

    for (const u32 invalid : {last + 1, 0x80000e1cU, std::numeric_limits<u32>::max()}) {
        manager.IncrementGuest(invalid);
        manager.IncrementHost(invalid);
    }
    for (u32 id = 0; id <= last; ++id) {
        REQUIRE(manager.GetGuestSyncpointValue(id) == 0);
        REQUIRE(manager.GetHostSyncpointValue(id) == 0);
    }
    REQUIRE(guest_actions == 0);
    REQUIRE(host_actions == 0);

    manager.IncrementGuest(last);
    manager.IncrementHost(last);
    REQUIRE(manager.GetGuestSyncpointValue(last) == 1);
    REQUIRE(manager.GetHostSyncpointValue(last) == 1);
    REQUIRE(guest_actions == 1);
    REQUIRE(host_actions == 1);
}

TEST_CASE("An engine that only gets state writes does not keep them all", "[gpu_command_safety]") {
    using Tegra::Engines::EngineInterface;
    struct Engine final : EngineInterface {
        void CallMethod(Core::System&, u32 method, u32 argument, bool) override {
            in_order &= method == 7 && argument == applied;
            ++applied;
        }
        void CallMultiMethod(Core::System&, u32, const u32*, u32, u32) override {}
        u32 applied{};
        bool in_order = true;
    };
    Core::System system;
    Engine engine;
    constexpr u32 writes = static_cast<u32>(EngineInterface::MaxSunkMethods) * 2 + 16;
    size_t longest = 0;
    for (u32 i = 0; i < writes; ++i) {
        engine.method_sink.emplace_back(7, i);
        engine.LimitSink(system);
        longest = std::max(longest, engine.method_sink.size());
    }
    REQUIRE(longest == EngineInterface::MaxSunkMethods - 1);
    REQUIRE(engine.method_sink.size() == 16);
    engine.ConsumeSink(system);
    REQUIRE(engine.applied == writes);
    REQUIRE(engine.in_order);

    // Its writes do nothing, so nothing else ever emptied its queue
    Core::DeviceMemory physical;
    Tegra::MaxwellDeviceMemoryManager device_memory{physical};
    Tegra::MemoryManager memory{system, device_memory, 32, 1ULL << 31};
    Tegra::Engines::Nv01Timer timer{memory};
    timer.method_sink.emplace_back(0x40, 1);
    timer.ConsumeSink(system);
    REQUIRE(timer.method_sink.empty());
}
