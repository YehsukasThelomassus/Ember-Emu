// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/thread_boost.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace Common {

void ThreadBoost::Begin() noexcept {
#ifdef _WIN32
    std::scoped_lock lock{mutex};
    runner = GetCurrentThreadId();
    if (wanted) {
        LiftLocked();
    }
#endif
}

void ThreadBoost::End() noexcept {
#ifdef _WIN32
    std::scoped_lock lock{mutex};
    if (lifted) {
        SetThreadPriority(GetCurrentThread(), previous);
        lifted = false;
    }
    runner = 0;
    ended = true;
#endif
}

bool ThreadBoost::Request() noexcept {
#ifdef _WIN32
    std::scoped_lock lock{mutex};
    if (ended) {
        return false;
    }
    wanted = true;
    return runner != 0 && LiftLocked();
#else
    return false;
#endif
}

bool ThreadBoost::LiftLocked() noexcept {
#ifdef _WIN32
    if (lifted) {
        return false;
    }
    // The runner cannot end while the lock is held: End takes it first.
    const HANDLE thread =
        OpenThread(THREAD_SET_LIMITED_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION, FALSE,
                   static_cast<DWORD>(runner));
    if (thread == nullptr) {
        return false;
    }
    const int current = GetThreadPriority(thread);
    if (current != THREAD_PRIORITY_ERROR_RETURN && current < THREAD_PRIORITY_NORMAL &&
        SetThreadPriority(thread, THREAD_PRIORITY_NORMAL)) {
        previous = current;
        lifted = true;
    }
    CloseHandle(thread);
    return lifted;
#else
    return false;
#endif
}

} // namespace Common
