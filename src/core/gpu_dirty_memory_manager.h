// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>

#include "common/fritchii_page_flags.h"
#include "core/device_memory_manager.h"

namespace Core {

class GPUDirtyMemoryManager {
public:
    GPUDirtyMemoryManager() {
        for (auto& slot : current) {
            slot.store(default_transform, std::memory_order_relaxed);
        }
        back_buffer.reserve(256);
        front_buffer.reserve(256);
    }

    ~GPUDirtyMemoryManager() = default;

    void Collect(PAddr address, size_t size) {
        // A transform covers one page: a write past its page goes in a page at a time. Its mask
        // was otherwise built with shifts of 32 or more, which could leave it empty and lose the
        // write (Lichii #4435).
        while (size != 0) {
            const size_t in_page = (std::min<size_t>)(size, page_size - (address & page_mask));
            CollectInPage(address, in_page);
            address += in_page;
            size -= in_page;
        }
    }

    /// Calls `callback` for each write collected and not yet applied, without consuming them: those
    /// still collecting and those a Gather is handing out.
    void ForEachPending(const std::function<void(PAddr, size_t)>& callback) {
        std::vector<TransformAddress> pending;
        {
            std::scoped_lock gather_lk(gather_guard);
            std::scoped_lock lk(guard);
            pending = back_buffer;
            pending.insert(pending.end(), front_buffer.begin(), front_buffer.end());
            for (const auto& slot : current) {
                const TransformAddress t = slot.load(std::memory_order_acquire);
                if (IsPopulated(t)) {
                    pending.push_back(t);
                }
            }
        }
        for (const auto& transform : pending) {
            ForEachRun(transform, callback);
        }
    }

    void Gather(std::function<void(PAddr, size_t)>& callback) {
        // FlushRegion also gathers off the GPU thread (host1x video decode reads); serialize
        // gatherers so one cannot swap or clear front_buffer while another iterates it.
        std::scoped_lock gather_lk(gather_guard);
        {
            std::scoped_lock lk(guard);
            // Nothing collected (front_buffer is always empty here): nothing to take, and no
            // clear for the store memo to hear of. A Collect landing after this look is the next
            // gather's, as if this one had run just before it (the exchange below races it the
            // same way); `current` already holds the empty words NothingCollected relies on.
            if (back_buffer.empty() && NothingCollected()) {
                return;
            }
            // FRITCHII_STORE_MEMO: the collected writes are taken here (g_store_memo_epoch).
            const Common::StoreMemoClear clear{Common::StoreMemoGatherGen};
            front_buffer.swap(back_buffer);
            for (auto& slot : current) {
                // Relaxed: only Gather empties a slot, under gather_guard. One filled after this
                // look is the next gather's.
                if (!IsPopulated(slot.load(std::memory_order_relaxed))) {
                    continue;
                }
                const TransformAddress t =
                    slot.exchange(default_transform, std::memory_order_relaxed);
                if (IsPopulated(t)) {
                    front_buffer.emplace_back(t);
                }
            }
        }
        // FRITCHII_WRITE_REMARK: the collected writes are taken, and their pages read from guest
        // memory after this; a write whose mark was taken and whose bytes may not have landed yet
        // sees the move after its store and marks again (Core::g_pages_tracked_generation).
        g_pages_tracked_generation.fetch_add(1, std::memory_order_seq_cst);
        std::atomic_thread_fence(std::memory_order_seq_cst);
        for (auto& transform : front_buffer) {
            ForEachRun(transform, callback);
        }
        front_buffer.clear();
    }

    /// FRITCHII_GATHER_EMPTY_TEST: true when no collected write waits for a gather, without a lock.
    /// Only Gather stores the empty word, in the locked section that also takes back_buffer;
    /// every Collect that adds bits leaves its page's slot of `current` holding a word that is not
    /// the empty one (its CAS, or the push's exchange, made in the same locked section as the
    /// push). So a Collect that happens before this load is seen as its own store or a later one
    /// to that slot: another Collect's (not empty) or a Gather's empty word, which took it
    /// (atomics' coherence). The slots fill one cache line, so this costs what one word did.
    [[nodiscard]] bool NothingCollected() const noexcept {
        for (const auto& slot : current) {
            if (IsPopulated(slot.load(std::memory_order_acquire))) {
                return false;
            }
        }
        return true;
    }

    /// Returns true when collected writes not yet gathered overlap [address, address + size).
    bool Overlaps(PAddr address, size_t size) {
        const PAddr end = address + size;
        const auto overlaps = [&](TransformAddress t) {
            if (!IsPopulated(t)) {
                return false;
            }
            const PAddr begin = static_cast<PAddr>(t.address) << page_bits;
            if (address >= begin + page_size || end <= begin) {
                return false;
            }
            const size_t minor_bit = address > begin ? (address - begin) >> align_bits : 0;
            const size_t top_bit = ((std::min)(end - begin, PAddr{page_size}) + align_mask) >> align_bits;
            return (t.mask & CreateMask<u32>(top_bit, minor_bit)) != 0;
        };
        std::scoped_lock lk(guard);
        for (const auto& slot : current) {
            if (overlaps(slot.load(std::memory_order_acquire))) {
                return true;
            }
        }
        for (const TransformAddress& t : back_buffer) {
            if (overlaps(t)) {
                return true;
            }
        }
        return false;
    }

private:
    struct alignas(8) TransformAddress {
        u32 address;
        u32 mask;
    };

    /// Pages a core can write in turns without a lock. Lichii #4435 has 32; 8 fill one cache line,
    /// which the GPU threads read in NothingCollected.
    static constexpr size_t NumSlots = 8;

    /// [address, address + size) lies in one page and size is not 0, so the mask has bits.
    void CollectInPage(PAddr address, size_t size) {
        const TransformAddress t = BuildTransform(address, size);
        auto& slot = current[t.address % NumSlots];
        TransformAddress seen = slot.load(std::memory_order_acquire);
        while (true) {
            TransformAddress next = t;
            if (seen.address == t.address) {
                next.mask |= seen.mask;
                if (next.mask == seen.mask) {
                    return;
                }
            } else if (IsPopulated(seen)) {
                std::scoped_lock lk(guard);
                // What the exchange returns, not `seen`: another thread of this core's manager
                // may have added bits or changed the page since.
                const TransformAddress evicted = slot.exchange(t, std::memory_order_acq_rel);
                if (IsPopulated(evicted)) {
                    back_buffer.emplace_back(evicted);
                }
                return;
            }
            if (slot.compare_exchange_weak(seen, next, std::memory_order_release,
                                           std::memory_order_acquire)) {
                return;
            }
        }
    }

    template <typename Func>
    static void ForEachRun(const TransformAddress& transform, Func&& callback) {
        size_t offset = 0;
        u64 mask = transform.mask;
        while (mask != 0) {
            const size_t empty_bits = std::countr_zero(mask);
            offset += empty_bits << align_bits;
            mask = mask >> empty_bits;
            const size_t continuous_bits = std::countr_one(mask);
            callback((static_cast<PAddr>(transform.address) << page_bits) + offset,
                     continuous_bits << align_bits);
            mask = continuous_bits < align_size ? (mask >> continuous_bits) : 0;
            offset += continuous_bits << align_bits;
        }
    }

    constexpr static size_t page_bits = DEVICE_PAGEBITS - 1;
    constexpr static size_t page_size = 1ULL << page_bits;
    constexpr static size_t page_mask = page_size - 1;

    constexpr static size_t align_bits = 6U;
    constexpr static size_t align_size = 1U << align_bits;
    constexpr static size_t align_mask = align_size - 1;
    constexpr static TransformAddress default_transform = {.address = ~0U, .mask = 0U};

    static constexpr bool IsPopulated(const TransformAddress& t) noexcept {
        return t.mask != 0;
    }

    template <typename T>
    T CreateMask(size_t top_bit, size_t minor_bit) {
        T mask = ~T(0);
        mask <<= (sizeof(T) * 8 - top_bit);
        mask >>= (sizeof(T) * 8 - top_bit);
        mask >>= minor_bit;
        mask <<= minor_bit;
        return mask;
    }

    TransformAddress BuildTransform(PAddr address, size_t size) {
        const size_t minor_address = address & page_mask;
        const size_t minor_bit = minor_address >> align_bits;
        const size_t top_bit = (minor_address + size + align_mask) >> align_bits;
        TransformAddress result{};
        result.address = static_cast<u32>(address >> page_bits);
        result.mask = CreateMask<u32>(top_bit, minor_bit);
        return result;
    }

    alignas(64) std::array<std::atomic<TransformAddress>, NumSlots> current{};
    alignas(64) std::mutex guard;
    std::mutex gather_guard;
    std::vector<TransformAddress> back_buffer;
    std::vector<TransformAddress> front_buffer;
};

/// The bank check's page flags live in common (common/fritchii_page_flags.h), where the write
/// ring and the guest store's after-store point set them too.
using Common::DevicePageFlags;
static_assert(DevicePageFlags::PageBits == DEVICE_PAGEBITS);
inline DevicePageFlags& g_collected_write_pages = Common::g_collected_write_pages;
inline DevicePageFlags& g_buffer_write_pages = Common::g_buffer_write_pages;
inline DevicePageFlags& g_watch_write_pages = Common::g_watch_write_pages;

} // namespace Core
