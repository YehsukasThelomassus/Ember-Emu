// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A64::UserConfig::shorter_integer_code must not change what the guest sees.

#include <array>
#include <map>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "tests/core/jit_codegen_test_env.h"

namespace {
using namespace JitTest;

struct State {
    std::array<u64, 31> regs;
    std::array<Vector, 32> vecs;
    u64 sp, pc;
    u32 pstate, fpsr;
    std::map<u64, u8> memory;
    bool operator==(const State&) const = default;
};

State Run(bool shorter, const std::vector<u32>& code, const State& start, u32 fpcr) {
    BlockEnv env;
    env.code = code;
    env.code_start = 0x1000;
    env.memory = start.memory;
    Dynarmic::ExclusiveMonitor monitor{1};
    A64::UserConfig config{};
    config.callbacks = &env;
    config.global_monitor = &monitor;
    config.enable_cycle_counting = false;
    config.shorter_integer_code = shorter;
    A64::Jit jit{config};
    env.jit = &jit;
    jit.SetRegisters(start.regs);
    jit.SetVectors(start.vecs);
    jit.SetSP(start.sp);
    jit.SetPstate(start.pstate);
    jit.SetFpcr(fpcr);
    jit.SetFpsr(0);
    jit.SetPC(env.code_start);
    jit.Run();
    return {jit.GetRegisters(), jit.GetVectors(), jit.GetSP(),  jit.GetPC(),
            jit.GetPstate(),    jit.GetFpsr(),    env.memory};
}

State RandomState(std::mt19937_64& rng) {
    static constexpr std::array<u32, 8> special{0x7FC00001, 0x7F800002, 0xFF800000, 0x80000000,
                                                0x00000001, 0x3F800000, 0xC0490FDB, 0x7F7FFFFF};
    State state{};
    for (u64& reg : state.regs) {
        reg = rng();
    }
    for (Vector& vec : state.vecs) {
        vec = {rng(), rng()};
        if (rng() % 2) {
            vec[0] = (vec[0] & 0xFFFFFFFF00000000ULL) | special[rng() % special.size()];
        } else if (rng() % 4 == 0) {
            vec[0] = u64(special[rng() % 3]) << 32 | 1;
        }
    }
    state.sp = 0x8000;
    state.pstate = u32(rng()) & 0xF0000000;
    return state;
}

// Few registers, so results are used again while they are still in host registers.
u32 RandomInstruction(std::mt19937_64& rng) {
    const auto r = [&](u32 n) { return u32(rng() % n); };
    const u32 d = r(10), n = r(10) << 5, m = r(10) << 16, a = r(10) << 10, sf = r(2) << 31;
    const u32 fp = r(2) << 22;
    switch (r(26)) {
    case 0: case 1: return 0x0B000000 | sf | d | n | m | r(6) << 10;            // add, lsl #0-5
    case 2: return 0x0B204000 | sf | d | n | m | r(4) << 10;                    // add, uxtw #0-3
    case 3: return 0x2B000000 | sf | d | n | m | r(4) << 10;                    // adds, lsl
    case 4: return 0x4B000000 | sf | d | n | m | r(4) << 10;                    // sub, lsl
    case 5: return 0x11000000 | sf | d | n | r(4096) << 10;                     // add imm
    case 6: return 0x4A000000 | sf | d | n | m;                                 // eor
    case 7: return 0x12001C00 | d | n;                                          // and w, #0xff
    case 8: return 0x92403C00 | d | n;                                          // and x, #0xffff
    case 9: return 0x53000000 | d | n | r(32) << 16 | r(32) << 10;              // ubfm w
    case 10: return 0xD3400000 | d | n | r(64) << 16 | r(64) << 10;             // ubfm x
    case 11: return 0x93407C00 | d | n;                                         // sxtw
    case 12: return 0x1B000000 | sf | d | n | m | a;                            // madd
    case 13: return 0x52800000 | r(2) << 31 | d | r(65536) << 5;                // mov imm
    case 14: return 0x12800000 | d | r(8) << 5;                                 // mov w, #~imm
    case 15: return 0x1A800000 | sf | d | n | m | r(16) << 12;                  // csel
    case 16: return 0x1E202800 | fp | d | n | m;                                // fadd
    case 17: return 0x1E200800 | fp | d | n | m;                                // fmul
    case 18: return 0x1E203800 | fp | d | n | m;                                // fsub
    case 19: return 0x1E201800 | fp | d | n | m;                                // fdiv
    case 20: return 0x1F000000 | fp | d | n | m | a;                            // fmadd
    case 21: return r(2) ? 0x1E260000 | d | n : 0x1E270000 | d | n;             // fmov w,s / s,w
    case 22: return 0xB9000000 | r(2) << 22 | r(2) << 30 | d | 31 << 5 | r(16) << 10; // ldr/str w/x [sp]
    case 23: return 0xBD000000 | r(2) << 22 | r(2) << 30 | d | 31 << 5 | r(16) << 10; // ldr/str s/d [sp]
    case 24: return 0x39400000 | d | 31 << 5 | r(64) << 10;                     // ldrb [sp]
    default: return 0x4E20D400 | d | n | m;                                     // fadd v.4s
    }
}
} // namespace

TEST_CASE("Shorter x64 code: random blocks end in the same guest state", "[jit_codegen]") {
    std::mt19937_64 rng{20270101};
    for (int round = 0; round < 400; ++round) {
        std::vector<u32> code(4 + rng() % 60);
        for (u32& instruction : code) {
            instruction = RandomInstruction(rng);
        }
        code.push_back(Svc0);
        const State start{RandomState(rng)};
        // Default, default NaN, flush to zero, both.
        const u32 fpcr = u32(rng() % 4) << 24;
        INFO("round " << round);
        REQUIRE(Run(true, code, start, fpcr) == Run(false, code, start, fpcr));
    }
}

TEST_CASE("Shorter x64 code: an X read sees a W write zero-extended, a W read keeps the upper half",
          "[jit_codegen]") {
    State start{};
    start.sp = 0x8000;
    start.regs[1] = 0xDEADBEEF00000005ULL;
    start.regs[2] = 0xCAFEBABEFFFFFFFCULL;
    start.regs[3] = 0x1122334455667788ULL;
    for (const bool shorter : {false, true}) {
        const State written{Run(shorter,
                                {
                                    0x0B020024, // add w4, w1, w2
                                    0x8B040065, // add x5, x3, x4
                                    0x12800006, // mov w6, #-1
                                    0x8B060C67, // add x7, x3, x6, lsl #3
                                    0x0B020848, // add w8, w2, w2, lsl #2
                                    0x8B010429, // add x9, x1, x1, lsl #1
                                    0x8B234C2A, // add x10, x1, w3, uxtw #3
                                    Svc0,
                                },
                                start, 0)};
        CHECK(written.regs[4] == 1);
        CHECK(written.regs[5] == 0x1122334455667789ULL);
        CHECK(written.regs[6] == 0xFFFFFFFF);
        CHECK(written.regs[7] == 0x1122334455667788ULL + 0x7FFFFFFF8ULL);
        CHECK(written.regs[8] == 0xFFFFFFEC);
        CHECK(written.regs[9] == 0xDEADBEEF00000005ULL * 3);
        CHECK(written.regs[10] == 0xDEADBEEF00000005ULL + (0x55667788ULL << 3));
        const State read{Run(shorter,
                             {
                                 0x0B010024, // add w4, w1, w1
                                 0x8B010065, // add x5, x3, x1
                                 Svc0,
                             },
                             start, 0)};
        CHECK(read.regs[4] == 10);
        CHECK(read.regs[5] == 0x1122334455667788ULL + 0xDEADBEEF00000005ULL);
    }
}
