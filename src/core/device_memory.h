// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#include <thread>
#endif

#include "common/host_memory.h"
#include "common/typed_address.h"

namespace Core {

/// Whether a zero-page pass (DeviceMemory::TrimZeroPages) is worth its work: it reads all of the
/// game's resident memory (~7 GB, ~600 ms of a thread and its share of the memory bus). Always
/// while passes still find much (`last_trimmed`, the boot), and when RAM is short.
[[nodiscard]] constexpr bool ZeroPassWorthwhile(u64 last_trimmed, u64 available_ram) noexcept {
    constexpr u64 Busy = u64{64} << 20;
    constexpr u64 Plenty = u64{4} << 30;
    return last_trimmed >= Busy || available_ram < Plenty;
}

namespace DramMemoryMap {
enum : u64 {
    Base = 0x80000000ULL,
    KernelReserveBase = Base + 0x60000,
    SlabHeapBase = KernelReserveBase + 0x85000,
};
}; // namespace DramMemoryMap

class DeviceMemory {
public:
    explicit DeviceMemory();
    ~DeviceMemory();

    DeviceMemory& operator=(const DeviceMemory&) = delete;
    DeviceMemory(const DeviceMemory&) = delete;

    template <typename T>
    Common::PhysicalAddress GetPhysicalAddr(const T* ptr) const {
        return GetPhysicalAddr(reinterpret_cast<uintptr_t>(ptr));
    }

    Common::PhysicalAddress GetPhysicalAddr(uintptr_t ptr) const {
        return (ptr - reinterpret_cast<uintptr_t>(buffer.BackingBasePointer())) +
               DramMemoryMap::Base;
    }

    template <typename T>
    PAddr GetRawPhysicalAddr(const T* ptr) const {
        return static_cast<PAddr>(reinterpret_cast<uintptr_t>(ptr) -
                                  reinterpret_cast<uintptr_t>(buffer.BackingBasePointer()));
    }

    template <typename T>
    T* GetPointer(Common::PhysicalAddress addr) {
        return reinterpret_cast<T*>(buffer.BackingBasePointer() +
                                    (GetInteger(addr) - DramMemoryMap::Base));
    }

    template <typename T>
    const T* GetPointer(Common::PhysicalAddress addr) const {
        return reinterpret_cast<T*>(buffer.BackingBasePointer() +
                                    (GetInteger(addr) - DramMemoryMap::Base));
    }

    template <typename T>
    T* GetPointerFromRaw(PAddr addr) {
        return reinterpret_cast<T*>(buffer.BackingBasePointer() + addr);
    }

    template <typename T>
    const T* GetPointerFromRaw(PAddr addr) const {
        return reinterpret_cast<T*>(buffer.BackingBasePointer() + addr);
    }

    Common::HostMemory buffer;

#ifdef _WIN32
private:
    void TrimZeroPages(std::stop_token stop);
    /// EDEN_NX2_MEM_OWNERS (on by default, =0 off): every 10 s, samples which guest pages are
    /// resident and the process's heaps for the "Memory owners" log line.
    void ProbeMemory(std::stop_token stop);

    std::jthread zero_trim_thread;
    std::jthread memory_probe_thread;
#endif
};

} // namespace Core
