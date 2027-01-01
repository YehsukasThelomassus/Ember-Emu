// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <limits>

#include "common/common_types.h"

namespace VideoCommon {

/// Commit the texture cache leaves to the rest of the process and the system.
constexpr u64 HostCommitReserve = u64{2} << 30;

/// The cache is not shrunk below this for host memory: a scene needs about this much, and under
/// it the collector only deletes and decodes the same textures again.
constexpr u64 MinHostCriticalMemory = u64{3} << 30;

/// The most device memory the texture cache may hold before it collects in earnest, as host
/// memory allows it. Windows charges device memory to the system's commit limit (RAM plus the
/// page files) like any other memory, since each allocation has a backing store there. A 16 GB
/// card's budget alone let the cache fill 9.7 GiB on a PC with 16 GiB of RAM and a 16 GiB page
/// file, where the guest's memory already takes 14 GiB of commit: the driver then refused a
/// 2.6 MiB image in every heap, host memory included, and the session ended (Ocarina of Time,
/// RX 7600 XT). `device_usage` is the device memory in use now and `commit_room` the commit the
/// system can still hand out: their sum is what the cache would hold with all of it.
constexpr u64 HostCriticalMemory(u64 device_usage, u64 commit_room) {
    const u64 limit = commit_room > (std::numeric_limits<u64>::max)() - device_usage
                          ? (std::numeric_limits<u64>::max)()
                          : device_usage + commit_room;
    return (std::max)(limit - (std::min)(limit, HostCommitReserve), MinHostCriticalMemory);
}

/// The most of the page file's growth (Common::GetCommitGrowthRoom) the cache counts on.
constexpr u64 MaxCountedGrowth = u64{8} << 30;

/// Fritchii's ceiling for the critical threshold (EDEN_NX2_TC_CEILING_MIB).
constexpr u64 DefaultCacheCeiling = u64{7680} << 20;

/// The ceiling for this PC. 7680 MiB keeps RAM free on a PC with 16 GiB of it, but buffers and
/// everything else on the card take ~4 GiB of that in Ocarina of Time, and with ~2 GiB left for
/// textures the collector deletes ones the scene comes back to: a 6144x6144 one is 21 to 26 ms
/// each time. A 16 GB card in a PC with 32 GiB of RAM has room for 2.5 GiB more.
constexpr u64 CacheCeiling(u64 ceiling, u64 device_budget, u64 physical_ram) {
    constexpr u64 RoomyBudget = u64{14} << 30;
    constexpr u64 RoomyRam = u64{30} << 30; // a PC with 32 GiB reports a little less
    return ceiling == DefaultCacheCeiling && device_budget >= RoomyBudget &&
                   physical_ram >= RoomyRam
               ? ceiling + (u64{2560} << 20)
               : ceiling;
}

} // namespace VideoCommon
