// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Says so when this PC's processor can't run the build, instead of a crash without a word. It runs
// as a C initializer, before the C++ ones, the first code that may use AVX2. For the same reason
// CMakeLists.txt compiles this file for plain x86-64: keep it free of the project's own headers,
// whose inline functions the linker could take from a file built for AVX2.

#include <intrin.h>
#include <windows.h>

// In main.cpp, which is built with the same options as the rest.
extern "C" const bool ember_needs_avx2;

namespace {

bool HasBits(int value, int bits) {
    return (value & bits) == bits;
}

/// What compilers call x86-64-v3, as far as it is newer than AVX.
bool CanRunAvx2Build() {
    int leaf[4]{};
    __cpuid(leaf, 0);
    if (leaf[0] < 7) {
        return false;
    }
    __cpuid(leaf, 1);
    constexpr int Fma = 1 << 12, Movbe = 1 << 22, Osxsave = 1 << 27, Avx = 1 << 28, F16c = 1 << 29;
    if (!HasBits(leaf[2], Fma | Movbe | Osxsave | Avx | F16c)) {
        return false;
    }
    __cpuidex(leaf, 7, 0);
    constexpr int Bmi1 = 1 << 3, Avx2 = 1 << 5, Bmi2 = 1 << 8;
    if (!HasBits(leaf[1], Bmi1 | Avx2 | Bmi2)) {
        return false;
    }
    // Windows has to save the wide registers too.
    return (GetEnabledXStateFeatures() & XSTATE_MASK_AVX) != 0;
}

int __cdecl CheckProcessor() {
    if (ember_needs_avx2 && !CanRunAvx2Build()) {
        MessageBoxW(nullptr,
                    L"Ember can't run on this PC: its processor has no AVX2, or Windows has it "
                    L"turned off.\n\nEmber is built for AMD Ryzen 5000 and newer.",
                    L"Ember", MB_OK | MB_ICONERROR);
        ExitProcess(1);
    }
    return 0;
}

} // namespace

// The C runtime calls what is in .CRT$XI* before .CRT$XC*, where C++ initializers are.
#pragma section(".CRT$XIB", long, read)
extern "C" __declspec(allocate(".CRT$XIB")) int(__cdecl* const ember_check_processor)() =
    CheckProcessor;
#pragma comment(linker, "/include:ember_check_processor")
