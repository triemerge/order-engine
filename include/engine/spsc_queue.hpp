#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>

#include "types.hpp"

namespace engine {

// Lock-free SPSC ring buffer. Capacity must be a power of two.
template <typename T, std::size_t Capacity>
    requires(Capacity > 0 && (Capacity & (Capacity - 1)) == 0)
class SPSCQueue {
public:
    SPSCQueue() : buffer_(std::make_unique<T[]>(Capacity)) {}

    SPSCQueue(const SPSCQueue&) = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;

    bool try_push(const T& item) noexcept {
        std::size_t head = head_.load(std::memory_order_relaxed);
        std::size_t next = (head + 1) & kMask;

        if (next == tail_.load(std::memory_order_acquire)) return false;

        buffer_[head] = item;
        head_.store(next, std::memory_order_release);
        return true;
    }

    std::optional<T> try_pop() noexcept {
        std::size_t tail = tail_.load(std::memory_order_relaxed);

        if (tail == head_.load(std::memory_order_acquire)) return std::nullopt;

        T item = buffer_[tail];
        tail_.store((tail + 1) & kMask, std::memory_order_release);
        return item;
    }

    bool empty() const noexcept {
        return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;

    std::unique_ptr<T[]> buffer_;

    // on separate cache lines to avoid false sharing
    alignas(kCacheLineSize) std::atomic<std::size_t> head_{0};
    alignas(kCacheLineSize) std::atomic<std::size_t> tail_{0};
};

}  // namespace engine
