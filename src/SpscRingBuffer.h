#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <utility>

// Lock-free single-producer / single-consumer ring buffer.
// Only ONE thread may call push() and only ONE thread may call pop().
// One slot is always left empty to tell "full" from "empty", so it holds Capacity - 1 items.
template <typename T, std::size_t Capacity>
class SpscRingBuffer {
    static_assert(Capacity >= 2, "Capacity must be at least 2 (one slot stays empty)");

public:
    // Returns false if the buffer is full.
    bool push(T value) {
        // relaxed: only the producer writes head_.
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t nextHead = (head + 1) % Capacity;

        // acquire: pairs with the release in pop(), so the consumer has finished
        // moving out of a slot before we overwrite it.
        if (nextHead == tail_.load(std::memory_order_acquire)) {
            return false;
        }

        buffer_[head] = std::move(value);

        // release: publishes the slot write above to the consumer.
        head_.store(nextHead, std::memory_order_release);
        return true;
    }

    // Returns std::nullopt if the buffer is empty.
    std::optional<T> pop() {
        // relaxed: only the consumer writes tail_.
        const std::size_t tail = tail_.load(std::memory_order_relaxed);

        // acquire: pairs with the release in push(), so the slot contents are visible.
        if (tail == head_.load(std::memory_order_acquire)) {
            return std::nullopt;
        }

        std::optional<T> value{std::move(buffer_[tail])};

        // release: hands the slot back to the producer only after we have read it.
        tail_.store((tail + 1) % Capacity, std::memory_order_release);
        return value;
    }

private:
    std::array<T, Capacity> buffer_{};
    // Separate cache lines to avoid false sharing between producer and consumer.
    alignas(64) std::atomic<std::size_t> head_{0}; // next slot to write (producer)
    alignas(64) std::atomic<std::size_t> tail_{0}; // next slot to read (consumer)
};
