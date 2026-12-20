# Matching Engine

[![CI](https://github.com/ChamaniNiroshani/matching_engine/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/ChamaniNiroshani/matching_engine/actions/workflows/ci.yml)

A price-time priority limit-order matching engine in C++20, plus a lock-free
single-producer/single-consumer (SPSC) ring buffer and benchmarks comparing it against a
mutex-protected queue.

## Architecture

| Component | File | What it does |
|---|---|---|
| `Order` | [src/Order.h](src/Order.h) | Plain struct: id, side, price, quantity, timestamp. |
| `OrderBook` | [src/OrderBook.h](src/OrderBook.h), [src/OrderBook.cpp](src/OrderBook.cpp) | Matches an incoming order against the opposite side, then rests any remainder. |
| `SpscRingBuffer<T, N>` | [src/SpscRingBuffer.h](src/SpscRingBuffer.h) | Lock-free SPSC queue (acquire/release atomics, head and tail on separate cache lines). |
| `MutexQueue<T>` | [src/MutexQueue.h](src/MutexQueue.h) | `std::queue` behind a `std::mutex`. Baseline for the benchmarks. |

**Matching rules.** Bids live in a `std::map<double, std::deque<Order>, std::greater<>>` and
asks in a `std::map<double, std::deque<Order>>`, so the best price is always `begin()`.
Each price level is a FIFO `deque`, which gives time priority within a price. An incoming
order trades at the resting order's price, walks the opposite book while prices cross, and
whatever is left rests on its own side. Orders with quantity <= 0 or a non-finite / non-positive
price are rejected.

The order book and the queue are separate, independently tested pieces. The queue is **not**
wired into `OrderBook` yet.

## Build & test

Requires CMake >= 3.20 and a C++20 compiler. On Ubuntu or WSL:

```sh
sudo apt install build-essential cmake
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
ctest --test-dir build-release --output-on-failure
```

On Windows the project is developed with MinGW-w64 GCC via MSYS2 UCRT64 and Ninja; the same
`cmake` and `ctest` commands apply. On WSL, use a different build directory from the Windows one
(for example `-B build`), because a CMake cache cannot be shared between the two.

Use a Release build for anything performance related.

```sh
build-release/engine                 # tiny demo: one sell, one crossing buy
build-release/queue_benchmark        # single-thread push+pop overhead
build-release/contention_benchmark   # two-thread throughput and latency (Windows only)
```

(The contention benchmark uses `<intrin.h>`, `__rdtsc` and the Win32 affinity API, so CMake only
builds it on Windows, and it needs an x86 CPU.)

### Tests

- **`matching`** ([tests/matching_tests.cpp](tests/matching_tests.cpp)): captures the trade output and compares it exactly. Covers resting orders, partial fills (both sides), time priority incl. a partially filled order keeping its place, multi-level price priority for bids and asks, and invalid orders (zero/negative quantity, zero/negative/NaN/infinite price) neither resting nor trading.
- **`spsc`** ([tests/spsc_tests.cpp](tests/spsc_tests.cpp)): single-thread checks (empty, full at capacity-1, FIFO, index wrap-around, move-only type), then two-thread stress runs verifying order and integrity: 200k items at capacity 2, 10M items at capacity 1024, and 1M `std::string` items at capacity 8.

**ThreadSanitizer:** CI builds and runs both tests under TSan, and under ASan + UBSan, on every
push to `main` and every pull request. It was also run under WSL Ubuntu (TSan isn't supported under MinGW). Result: zero
warnings across the full stress suite (200k items at capacity 2, 10M items at capacity 1024, 1M
`std::string` items at capacity 8) — no data race reported on the head/tail atomics or on the
`buffer_` slots they protect. The same process also caught a real, reproducible data race in an
earlier non-atomic version of a shared-flag pattern used elsewhere in this project, so this is a clean run on code that has actually been exercised
under a sanitizer, not just one that was never checked. To reproduce on Linux/WSL:

```sh
g++ -std=c++20 -O1 -g -fsanitize=thread -Isrc tests/spsc_tests.cpp -o spsc_tsan -pthread && ./spsc_tsan
```

## Benchmarks

Machine: Intel Core i3-1305U (1 P-core + 4 E-cores, 6 logical), Windows 11, GCC (UCRT64), Release build.
Numbers are from a laptop with background activity and varied between runs, so treat them as
orders of magnitude, not precise figures. Ranges below are min–max over 3 runs.

**Single thread, push+pop on one thread (no contention): ns per operation pair**
([src/queue_benchmark.cpp](src/queue_benchmark.cpp)). Each sample times 1000 calls and divides, because
`steady_clock` only ticks every 100 ns here; percentiles are over those batch averages.

| | p50 | p99 | p99.9 |
|---|---|---|---|
| `MutexQueue` | 23–29 | 71–192 | 187–1294 |
| `SpscRingBuffer` | 1.3–1.6 | 2.3–3.3 | 17–28 |

p50 ratio: about 18x. This is pure synchronization cost (mutex lock/unlock vs atomics).

**Two threads, producer -> consumer** ([src/contention_benchmark.cpp](src/contention_benchmark.cpp)).
Throughput: producer pushes 5M items as fast as it can. Latency: producer paced at one item
per 2 µs, each item carries an `rdtsc` timestamp, latency = dequeue time − enqueue time.

| | Mutex | Lock-free |
|---|---|---|
| Throughput, unpinned | 14–16 M items/s | 47–132 M items/s |
| Throughput, pinned to two E-cores | 11.5–13 M items/s | 25–30 M items/s |
| Latency p50 (both modes) | ~1000 ns | ~115–135 ns |

Lock-free is consistently ahead on throughput (about 2–8x depending on thread placement) and median latency (about 8x).
Tail latency is **not** a reliable comparison; see below.

## Design decisions

- **One empty slot** in the ring buffer distinguishes full from empty, so capacity N holds N−1 items. This avoids a shared size counter.
- **Memory ordering:** each index is written by only one thread (relaxed load of your own index); the other thread's index is read with `acquire` and your own is published with `release`. See comments in [SpscRingBuffer.h](src/SpscRingBuffer.h).
- **`alignas(64)` on head and tail** to avoid false sharing.
- **`std::map` + `std::deque` per level** for the book: simple and obviously correct, chosen over a faster but more complex structure.
- **Mutex baseline has the same interface** as the ring buffer so the benchmark compares the synchronization mechanism, not the API.

## Known limitations

- **Tail latency is not measured reliably.** p99 and above reached hundreds of µs to several ms for *both* queues, and varied several-fold between runs. Pinning threads to separate cores and raising priority steadied p99 but did not remove the large p99.9/max values. The cause was not diagnosed (OS interrupts, scheduling, power management on a low-power laptop CPU are suspects, not confirmed). Only p50 and throughput comparisons should be trusted.
- **Throughput depends heavily on thread placement.** Unpinned runs varied 47–132 M/s; pinned E-core runs were lower (25–30 M/s). The benchmark's relative result held, absolute numbers did not.
- **Single-thread percentiles are batch averages**, not per-call latencies (timer resolution).
- **Failed `push` of a move-only type loses the value.** `push(T value)` takes its argument by value, so `q.push(std::move(x))` on a full queue returns `false` but `x` has already been moved from. Retrying with the same object is unsafe; the caller must rebuild the value (the stress test does). A `push(T&&)`/`try_emplace` signature would fix this.
- `SpscRingBuffer` requires `T` to be default-constructible, and popped slots keep a moved-from object.
- `OrderBook` uses `double` prices (exact tick-based comparison would use integers), has no cancel/modify, does not use the order timestamp for priority (arrival order does), and prints trades to stdout instead of returning them.
- The contention benchmark is Windows/x86 only. Mutex queue is unbounded while the ring buffer is bounded, which slightly favors the mutex in throughput runs.
