#include "SpscRingBuffer.h"
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

template <typename T, std::size_t N, typename Make>
static void stress(const char* name, std::uint64_t count, Make make) {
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
    CHECK(bad == 0);
    CHECK(!q.pop());
    std::cout << name << ": " << count << " items, out-of-order/corrupt = " << bad << '\n';
}

int main() {
    {
        SpscRingBuffer<int, 4> q;
        CHECK(!q.pop());                       // empty
        CHECK(q.push(1)); CHECK(q.push(2)); CHECK(q.push(3));
        CHECK(!q.push(4));                     // full at Capacity - 1
        CHECK(q.pop() == 1);                   // FIFO
        CHECK(q.push(4));                      // slot reusable, index wraps
        CHECK(q.pop() == 2); CHECK(q.pop() == 3); CHECK(q.pop() == 4);
        CHECK(!q.pop());
    }
    {
        SpscRingBuffer<std::unique_ptr<int>, 2> q;   // move-only type
        CHECK(q.push(std::make_unique<int>(7)));
        auto v = q.pop();
        CHECK(v && *v && **v == 7);
    }
    std::cout << "single-thread checks done\n";

    stress<std::uint64_t, 2>("int, capacity 2", 200000, [](std::uint64_t i) { return i; });
    stress<std::uint64_t, 1024>("int, capacity 1024", 10000000, [](std::uint64_t i) { return i; });
    stress<std::string, 8>("string, capacity 8", 1000000,
        [](std::uint64_t i) { return "order-number-with-a-long-payload-" + std::to_string(i); });

    std::cout << "failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
