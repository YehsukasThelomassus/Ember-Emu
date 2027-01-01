// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>

#include "core/device_memory.h"

namespace Tests {

/// Guest memory at the start of the backing that fixtures write without a kernel allocation.
inline constexpr std::size_t FixtureGuestMemory = 0x100000;

/// On Windows the guest memory section only reserves its pages: commit what a fixture writes
/// directly. The fault handler that would do it watches one guest memory, the one made last, and a
/// fixture that also initializes a Core::System has two.
inline void CommitFixtureMemory(Core::DeviceMemory& memory,
                                std::size_t size = FixtureGuestMemory) {
    memory.buffer.Commit(0, size);
}

} // namespace Tests
