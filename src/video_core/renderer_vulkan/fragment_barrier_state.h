// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace Vulkan {

class FragmentBarrierState {
public:
    void Defer(bool render_pass_active) {
        pending = render_pass_active;
    }

    bool Pending() const {
        return pending;
    }

    void Reset() {
        pending = false;
    }

    /// Whether the next draw has to end the render pass the barrier was deferred in. It does when
    /// it could see what an earlier draw of the pass wrote (stores outside the attachments, or an
    /// attachment it samples), and also when it stores itself: an earlier draw may still read
    /// what it overwrites. samples_target is only asked when nothing else decides.
    template <typename SamplesTarget>
    bool EndsPass(bool pass_has_stores, bool draw_stores, SamplesTarget&& samples_target) const {
        return pending && (pass_has_stores || draw_stores || samples_target());
    }

private:
    bool pending{};
};

} // namespace Vulkan
