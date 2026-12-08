/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace pc::flight {
/* One producer and one consumer. A full ring drops new diagnostic records;
 * the game must never wait for the disk. The fixed payload stays valid until
 * the consumer releases its slot. This is not a general MPSC queue. */
template <class T, size_t Capacity> class Ring {
    static_assert(Capacity > 1 && (Capacity & (Capacity - 1)) == 0);
    static_assert(std::is_trivially_copyable_v<T>);
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::array<T, Capacity> rows_{};
    alignas(64) std::atomic<uint64_t> write_{0};
    alignas(64) std::atomic<uint64_t> read_{0};
    alignas(64) std::atomic<uint64_t> dropped_{0};
public:
    bool push(const T& row) noexcept {
        const auto w = write_.load(std::memory_order_relaxed);
        if (w - read_.load(std::memory_order_acquire) == Capacity) {
            dropped_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        rows_[w & (Capacity - 1)] = row;
        write_.store(w + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& row) noexcept {
        const auto r = read_.load(std::memory_order_relaxed);
        if (r == write_.load(std::memory_order_acquire)) return false;
        row = rows_[r & (Capacity - 1)];
        read_.store(r + 1, std::memory_order_release);
        return true;
    }
    uint64_t dropped() const noexcept { return dropped_.load(std::memory_order_relaxed); }
};
} // namespace pc::flight
