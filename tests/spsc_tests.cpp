#include "SpscRingBuffer.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <thread>

// One producer thread pushes make(0..count-1) while one consumer thread pops them.
// Every value must arrive exactly once, uncorrupted and in order.
template <typename T, std::size_t N, typename Make>
static void stress(std::uint64_t count, Make make) {
    SpscRingBuffer<T, N> q;
    std::uint64_t bad = 0;
    std::thread producer([&] {
        for (std::uint64_t i = 0; i < count; ++i)
            while (!q.push(make(i))) std::this_thread::yield();
    });
    std::thread consumer([&] {
        for (std::uint64_t i = 0; i < count; ++i) {
            std::optional<T> v;
            while (!(v = q.pop())) std::this_thread::yield();
            if (*v != make(i)) ++bad;
        }
    });
    producer.join();
    consumer.join();
    EXPECT_EQ(bad, 0u);
    EXPECT_FALSE(q.pop());
}

// Rule: popping an empty queue returns nothing.
TEST(SpscRingBufferTest, PopOnEmptyReturnsNothing) {
    SpscRingBuffer<int, 4> q;
    EXPECT_FALSE(q.pop());
}

// Rule: a queue of capacity N is full after N - 1 items.
TEST(SpscRingBufferTest, PushFailsWhenFull) {
    SpscRingBuffer<int, 4> q;
    EXPECT_TRUE(q.push(1));
    EXPECT_TRUE(q.push(2));
    EXPECT_TRUE(q.push(3));
    EXPECT_FALSE(q.push(4));
}

// Rule: items come out first in, first out, and a popped slot can be used again.
TEST(SpscRingBufferTest, FifoOrderAndSlotReuse) {
    SpscRingBuffer<int, 4> q;
    EXPECT_TRUE(q.push(1));
    EXPECT_TRUE(q.push(2));
    EXPECT_TRUE(q.push(3));
    EXPECT_EQ(q.pop(), 1);
    EXPECT_TRUE(q.push(4)); // slot reusable, index wraps
    EXPECT_EQ(q.pop(), 2);
    EXPECT_EQ(q.pop(), 3);
    EXPECT_EQ(q.pop(), 4);
    EXPECT_FALSE(q.pop());
}

// Rule: the queue works with types that can be moved but not copied.
TEST(SpscRingBufferTest, WorksWithMoveOnlyType) {
    SpscRingBuffer<std::unique_ptr<int>, 2> q;
    EXPECT_TRUE(q.push(std::make_unique<int>(7)));
    auto v = q.pop();
    ASSERT_TRUE(v && *v);
    EXPECT_EQ(**v, 7);
}

// Rule: two threads, smallest capacity (one usable slot), so full and empty happen constantly.
TEST(SpscRingBufferTest, StressCapacity2) {
    stress<std::uint64_t, 2>(200000, [](std::uint64_t i) { return i; });
}

// Rule: two threads, many items through a larger queue.
TEST(SpscRingBufferTest, StressCapacity1024) {
    stress<std::uint64_t, 1024>(10000000, [](std::uint64_t i) { return i; });
}

// Rule: two threads, heap-allocated values arrive uncorrupted.
TEST(SpscRingBufferTest, StressStrings) {
    stress<std::string, 8>(1000000, [](std::uint64_t i) {
        return "order-number-with-a-long-payload-" + std::to_string(i);
    });
}
