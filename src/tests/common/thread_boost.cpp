// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifdef _WIN32

#include <future>
#include <thread>

#include <windows.h>

#include <catch2/catch_test_macros.hpp>

#include "common/thread_boost.h"

namespace {
int Priority() {
    return GetThreadPriority(GetCurrentThread());
}

struct Seen {
    int before{};
    int during{};
    int after{};
};

/// A runner at `priority`. `early`: the waiter asks before the work begins, else while it runs.
Seen RunBoosted(int priority, bool ask, bool early) {
    Common::ThreadBoost boost;
    Seen seen;
    std::promise<void> begun, asked;
    if (ask && early) {
        boost.Request();
    }
    std::thread runner{[&] {
        SetThreadPriority(GetCurrentThread(), priority);
        seen.before = Priority();
        boost.Begin();
        begun.set_value();
        asked.get_future().wait();
        seen.during = Priority();
        boost.End();
        seen.after = Priority();
    }};
    begun.get_future().wait();
    if (ask && !early) {
        boost.Request();
    }
    asked.set_value();
    runner.join();
    boost.Request(); // the work is done: nothing to lift, and no thread is touched
    return seen;
}
} // namespace

TEST_CASE("ThreadBoost lifts a low priority runner and puts it back", "[common]") {
    for (const int priority :
         {THREAD_PRIORITY_IDLE, THREAD_PRIORITY_LOWEST, THREAD_PRIORITY_BELOW_NORMAL}) {
        for (const bool early : {false, true}) {
            const Seen seen = RunBoosted(priority, true, early);
            REQUIRE(seen.before == priority);
            REQUIRE(seen.during == THREAD_PRIORITY_NORMAL);
            REQUIRE(seen.after == priority);
        }
    }
}

TEST_CASE("ThreadBoost never lowers a thread and does nothing unasked", "[common]") {
    for (const int priority : {THREAD_PRIORITY_NORMAL, THREAD_PRIORITY_ABOVE_NORMAL}) {
        const Seen seen = RunBoosted(priority, true, false);
        REQUIRE(seen.during == priority);
        REQUIRE(seen.after == priority);
    }
    const Seen unasked = RunBoosted(THREAD_PRIORITY_BELOW_NORMAL, false, false);
    REQUIRE(unasked.during == THREAD_PRIORITY_BELOW_NORMAL);
}

TEST_CASE("ThreadBoost asks once and refuses after the end", "[common]") {
    Common::ThreadBoost boost;
    REQUIRE_FALSE(boost.Request()); // not begun: remembered
    const int before = Priority();
    boost.Begin();
    REQUIRE_FALSE(boost.Request()); // a normal priority thread is left alone
    boost.End();
    REQUIRE_FALSE(boost.Request());
    REQUIRE(Priority() == before);
}

#endif
