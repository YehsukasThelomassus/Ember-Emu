// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _MSC_VER
#include <intrin.h>
#endif

#include "common/common_types.h"

namespace Common::X64 {

#ifdef _MSC_VER
__forceinline static u64 FencedRDTSC() {
    _mm_lfence();
    _ReadWriteBarrier();
    const u64 result = __rdtsc();
    _mm_lfence();
    _ReadWriteBarrier();
    return result;
}

/// The counter once everything before it has run. What follows may start before the read, which
/// a clock allows (FencedRDTSC waits for the read itself too, for timing code).
/// From Eglantine-Community/Eglantine f9654baf39 (kraibse), by way of zortos293/Lichii #4407.
__forceinline static u64 OrderedRDTSC() {
    _mm_lfence();
    _ReadWriteBarrier();
    const u64 result = __rdtsc();
    _ReadWriteBarrier();
    return result;
}
#else
static inline u64 FencedRDTSC() {
    u64 eax;
    u64 edx;
    asm volatile("lfence\n\t"
                 "rdtsc\n\t"
                 "lfence\n\t"
                 : "=a"(eax), "=d"(edx));
    return (edx << 32) | eax;
}

/// The counter once everything before it has run. What follows may start before the read, which
/// a clock allows (FencedRDTSC waits for the read itself too, for timing code).
/// From Eglantine-Community/Eglantine f9654baf39 (kraibse), by way of zortos293/Lichii #4407.
static inline u64 OrderedRDTSC() {
    u64 eax;
    u64 edx;
    asm volatile("lfence\n\t"
                 "rdtsc\n\t"
                 : "=a"(eax), "=d"(edx)
                 :
                 : "memory");
    return (edx << 32) | eax;
}
#endif

u64 EstimateRDTSCFrequency();

} // namespace Common::X64
