// Two-thread producer/consumer benchmark: MutexQueue vs SpscRingBuffer.
//  1) Throughput: producer pushes as fast as it can, consumer drains.
//  2) Latency: producer paces itself; each item carries its enqueue timestamp and the
//     consumer computes (pop time - enqueue time). Uses rdtsc (steady_clock is 100 ns ticks
//     here, too coarse), calibrated against steady_clock.
// Needs an x86 CPU for rdtsc. Thread pinning is Windows-only.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <intrin.h>
#include <windows.h>
#else
#include <x86intrin.h>
#endif

#include "MutexQueue.h"
#include "SpscRingBuffer.h"

using Clock = std::chrono::steady_clock;

static double g_nsPerTick = 1.0;

static void calibrate() {
    auto t0 = Clock::now();
    std::uint64_t c0 = __rdtsc();
    while (Clock::now() - t0 < std::chrono::milliseconds(200)) {}
    std::uint64_t c1 = __rdtsc();
    auto t1 = Clock::now();
    g_nsPerTick = std::chrono::duration<double, std::nano>(t1 - t0).count() / double(c1 - c0);
}

struct Item {
    std::uint64_t ts;
};

// Pinning: producer and consumer each get their own physical core (on this i3-1305U,
// logical 0/1 are SMT siblings of the P-core and 2..5 are separate E-cores).
static bool g_pin = false;
constexpr int kProducerCpu = 2;
constexpr int kConsumerCpu = 3;

#ifdef _WIN32
struct PinGuard {
    DWORD_PTR oldMask = 0;
    int oldPrio = 0;
    bool active;
    explicit PinGuard(int cpu) : active(g_pin) {
        if (!active) return;
        oldMask = SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR(1) << cpu);
        oldPrio = GetThreadPriority(GetCurrentThread());
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    }
    ~PinGuard() {
        if (!active) return;
        SetThreadAffinityMask(GetCurrentThread(), oldMask);
        SetThreadPriority(GetCurrentThread(), oldPrio);
    }
};
constexpr bool kCanPin = true;
#else
struct PinGuard {
    explicit PinGuard(int) {}
};
constexpr bool kCanPin = false;
#endif

// Uniform helpers: SpscRingBuffer::push returns bool (retry when full), MutexQueue never fails.
static bool tryPush(MutexQueue<Item>& q, Item v) {
    q.push(v);
    return true;
}
template <std::size_t N>
static bool tryPush(SpscRingBuffer<Item, N>& q, Item v) {
    return q.push(v);
}

template <typename Q>
double runThroughput(Q& q, std::uint64_t n) {
    auto start = Clock::now();
    PinGuard consumerPin(kConsumerCpu);
    std::thread producer([&] {
        PinGuard pin(kProducerCpu);
        for (std::uint64_t i = 0; i < n; ++i)
            while (!tryPush(q, Item{i})) {}
    });
    std::uint64_t got = 0;
    while (got < n) {
        if (q.pop()) ++got;
    }
    producer.join();
    double secs = std::chrono::duration<double>(Clock::now() - start).count();
    return static_cast<double>(n) / secs / 1e6; // M items/s
}

struct Lat {
    double p50, p99, p999, max;
};

template <typename Q>
Lat runLatency(Q& q, std::uint64_t n, double paceNs) {
    std::vector<double> lat;
    lat.reserve(n);
    const std::uint64_t paceTicks = std::uint64_t(paceNs / g_nsPerTick);

    PinGuard consumerPin(kConsumerCpu);
    std::thread producer([&] {
        PinGuard pin(kProducerCpu);
        std::uint64_t next = __rdtsc();
        for (std::uint64_t i = 0; i < n; ++i) {
            while (__rdtsc() < next) {}
            next += paceTicks;
            while (!tryPush(q, Item{__rdtsc()})) {}
        }
    });
    std::uint64_t got = 0;
    while (got < n) {
        if (auto v = q.pop()) {
            lat.push_back((__rdtsc() - v->ts) * g_nsPerTick);
            ++got;
        }
    }
    producer.join();

    std::sort(lat.begin(), lat.end());
    auto pct = [&](double p) { return lat[std::size_t(p * static_cast<double>(lat.size() - 1))]; };
    return {pct(0.5), pct(0.99), pct(0.999), lat.back()};
}

int main() {
    calibrate();
    constexpr std::uint64_t kThroughputN = 5'000'000;
    constexpr std::uint64_t kLatencyN = 200'000;
    constexpr double kPaceNs = 2000; // one item per 2 us

    std::printf("rdtsc: %.3f ns/tick\n", g_nsPerTick);

    for (bool pin : {false, true}) {
        if (pin && !kCanPin) break;
        g_pin = pin;
        std::printf("\n===== %s =====\n",
                    pin ? "PINNED (producer cpu 2, consumer cpu 3, highest priority)" : "UNPINNED");

        std::printf("Throughput (%llu items)\n", (unsigned long long)kThroughputN);
        for (int r = 0; r < 3; ++r) {
            MutexQueue<Item> mq;
            auto rb = std::make_unique<SpscRingBuffer<Item, 1024>>();
            double m = runThroughput(mq, kThroughputN);
            double l = runThroughput(*rb, kThroughputN);
            std::printf("  run %d: MutexQueue %7.2f M/s | SpscRingBuffer %7.2f M/s | %.1fx\n",
                        r + 1, m, l, l / m);
        }

        std::printf("Enqueue->dequeue latency, paced 1 item / %.0f ns, %llu items (ns)\n", kPaceNs,
                    (unsigned long long)kLatencyN);
        for (int r = 0; r < 3; ++r) {
            MutexQueue<Item> mq;
            auto rb = std::make_unique<SpscRingBuffer<Item, 1024>>();
            Lat m = runLatency(mq, kLatencyN, kPaceNs);
            Lat l = runLatency(*rb, kLatencyN, kPaceNs);
            std::printf("  run %d MutexQueue     p50=%7.0f p99=%8.0f p99.9=%9.0f max=%10.0f\n",
                        r + 1, m.p50, m.p99, m.p999, m.max);
            std::printf("        SpscRingBuffer p50=%7.0f p99=%8.0f p99.9=%9.0f max=%10.0f\n",
                        l.p50, l.p99, l.p999, l.max);
        }
    }
    return 0;
}
