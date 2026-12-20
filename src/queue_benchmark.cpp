// Single-threaded push+pop latency: MutexQueue vs SpscRingBuffer.
// Measures pure synchronization overhead (mutex lock/unlock vs atomic ops), no contention.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "MutexQueue.h"
#include "SpscRingBuffer.h"

struct Results {
    double p50, p99, p999, max, mean; // nanoseconds
};

// Keeps the compiler from optimising the measured work away.
static volatile int g_sink = 0;

// Each sample times `batch` calls and divides by batch (ns per call): steady_clock is too
// coarse (100 ns ticks on Windows) to time a single ~10 ns operation. Percentiles are
// therefore over batch averages, not individual calls.
template <typename F>
Results benchmark(F&& fn, int warmup, int measure, int batch) {
    using Clock = std::chrono::steady_clock;

    for (int i = 0; i < warmup * batch; ++i) fn();

    std::vector<double> samples;
    samples.reserve(measure);
    for (int i = 0; i < measure; ++i) {
        auto t0 = Clock::now();
        for (int j = 0; j < batch; ++j) fn();
        auto t1 = Clock::now();
        samples.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count() / batch);
    }

    std::sort(samples.begin(), samples.end());
    auto pct = [&](double p) {
        return samples[static_cast<std::size_t>(p * static_cast<double>(samples.size() - 1))];
    };
    double sum = 0;
    for (double s : samples) sum += s;
    return {pct(0.50), pct(0.99), pct(0.999), samples.back(),
            sum / static_cast<double>(samples.size())};
}

static void print(const char* name, const Results& r) {
    std::printf("%-22s p50=%8.1f  p99=%8.1f  p99.9=%9.1f  max=%10.1f  mean=%8.1f (ns)\n", name,
                r.p50, r.p99, r.p999, r.max, r.mean);
}

int main() {
    constexpr int kWarmup = 100;
    constexpr int kMeasure = 10000; // samples
    constexpr int kBatch = 1000;    // calls per sample

    MutexQueue<int> mutexQueue;
    SpscRingBuffer<int, 1024> ringBuffer;

    // Cost of the timing loop itself, to subtract mentally.
    auto clockOnly = benchmark([] {}, kWarmup, kMeasure, kBatch);

    auto mutexResults = benchmark(
        [&mutexQueue] {
            mutexQueue.push(1);
            auto v = mutexQueue.pop();
            g_sink = v.value_or(0);
        },
        kWarmup, kMeasure, kBatch);

    auto lockFreeResults = benchmark(
        [&ringBuffer] {
            ringBuffer.push(1);
            auto v = ringBuffer.pop();
            g_sink = v.value_or(0);
        },
        kWarmup, kMeasure, kBatch);

    std::printf("single-thread push+pop, %d samples\n", kMeasure);
    print("clock overhead", clockOnly);
    print("MutexQueue", mutexResults);
    print("SpscRingBuffer", lockFreeResults);
    std::printf("p50 ratio (mutex / lock-free): %.2fx\n", mutexResults.p50 / lockFreeResults.p50);
    return 0;
}
