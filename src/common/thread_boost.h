// SPDX-FileCopyrightText: Copyright 2026 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <mutex>

#include "common/common_types.h"

namespace Common {

/// Lets a waiter lift the thread it waits for from a low priority to the normal one. A pipeline
/// worker runs below normal; while a draw is held for the build it runs, every busy thread of the
/// game preempts it and the whole frame waits with it (priority inversion).
///
/// The runner puts its own priority back, so a waiter never touches a thread that has moved on to
/// other work or has ended. Windows only; elsewhere nothing changes.
class ThreadBoost {
public:
    /// The thread doing the work: call before it starts.
    void Begin() noexcept;
    /// The same thread: call when the work is done. Restores its priority if it was lifted.
    void End() noexcept;
    /// A waiter: lifts the runner if it runs below normal, now or, when the work has not begun, as
    /// soon as it does. Returns whether a running thread was lifted by this call.
    bool Request() noexcept;

private:
    bool LiftLocked() noexcept;

    std::mutex mutex;
    u32 runner{};       ///< The runner's thread id between Begin and End
    int previous{};     ///< Its priority before it was lifted
    bool wanted{};      ///< A waiter asked before the work began
    bool lifted{};
    bool ended{};
};

} // namespace Common
