#pragma once

#include <mutex>
#include <optional>
#include <queue>
#include <utility>

// Baseline for benchmarking: same push/pop interface as SpscRingBuffer,
// but every operation takes a mutex.
template <typename T>
class MutexQueue {
public:
    void push(T value) {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push(std::move(value));
    }

    std::optional<T> pop() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) return std::nullopt;
        T value = std::move(queue_.front());
        queue_.pop();
        return value;
    }

private:
    std::mutex mutex_;
    std::queue<T> queue_;
};
