// SPDX-FileCopyrightText: Copyright 2027 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

#include "common/common_types.h"

namespace VideoCommon {

/// Where the game's texture table describes each depth image Ocarina of Time's scene was drawn to.
/// The game tells us only through one of its compute programs, and leaves that program out in some
/// views, often for seconds while the camera turns. The temporal upscaler had no depth then and the
/// game's own upscale drew. A depth image seen once in both places, as the scene's target and in
/// that program, can be found again from the target alone.
///
/// Image is anything that names the image exactly and compares with ==.
template <typename Image>
class OcarinaKnownDepths {
public:
    struct Entry {
        const void* channel{};
        u64 address{};
        Image image{};
        u32 tic{};
        u32 width{};
        u32 height{};
    };

    /// The program read `read`, and this frame's scene was drawn to `drawn`. Kept only when both
    /// are the same image.
    void Learn(const Entry& read, const std::optional<Image>& drawn) {
        if (!drawn || !(*drawn == read.image) || read.address == 0) {
            return;
        }
        // One entry an image and one a table place: what was known of either is out of date now.
        const auto same = [&read](const std::optional<Entry>& entry) {
            return entry && entry->channel == read.channel &&
                   (entry->image == read.image || entry->tic == read.tic);
        };
        const auto found = std::ranges::find_if(entries, same);
        if (found != entries.end()) {
            *found = read;
            for (auto it = std::next(found); it != entries.end(); ++it) {
                if (same(*it)) {
                    it->reset();
                }
            }
            return;
        }
        entries[next] = read;
        next = (next + 1) % entries.size();
    }

    /// The table place of the image this frame's scene was drawn to. The caller still has to check
    /// that the table says the same as when it was learned.
    [[nodiscard]] std::optional<Entry> Find(const void* channel, const std::optional<Image>& drawn,
                                            u32 width, u32 height) const {
        if (!drawn) {
            return std::nullopt;
        }
        const auto found = std::ranges::find_if(entries, [&](const std::optional<Entry>& entry) {
            return entry && entry->channel == channel && entry->image == *drawn &&
                   entry->width == width && entry->height == height;
        });
        return found == entries.end() ? std::nullopt : *found;
    }

private:
    /// A game with a depth image for each frame in flight uses two or three.
    std::array<std::optional<Entry>, 6> entries{};
    std::size_t next{};
};

} // namespace VideoCommon
