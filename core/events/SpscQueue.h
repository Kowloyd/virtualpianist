#pragma once
/// \file SpscQueue.h  Wait-free single-producer single-consumer ring buffer.
#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace va {

/// One thread may push and one thread may pop. Neither side allocates, locks or waits.
/// Holds up to Capacity items; Capacity must be a power of two.
template <typename T, std::size_t Capacity>
class SpscQueue {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "Items must be trivially copyable");
public:
    /// Returns false when full; the item is then not queued.
    bool push(const T& item) noexcept {
        const auto w = write_.load(std::memory_order_relaxed);
        if (w - read_.load(std::memory_order_acquire) == Capacity) return false;
        items_[w & (Capacity - 1)] = item;
        write_.store(w + 1, std::memory_order_release);
        return true;
    }
    /// Returns false when empty.
    bool pop(T& out) noexcept {
        const auto r = read_.load(std::memory_order_relaxed);
        if (r == write_.load(std::memory_order_acquire)) return false;
        out = items_[r & (Capacity - 1)];
        read_.store(r + 1, std::memory_order_release);
        return true;
    }
    /// Producer side only: true when the next push would fail.
    [[nodiscard]] bool full() const noexcept {
        return write_.load(std::memory_order_relaxed) - read_.load(std::memory_order_acquire) == Capacity;
    }
private:
    alignas(64) std::atomic<std::size_t> write_{0};
    alignas(64) std::atomic<std::size_t> read_{0};
    alignas(64) std::array<T, Capacity> items_{};
};

} // namespace va
