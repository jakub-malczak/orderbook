# orderbook

[![CI](https://github.com/jakub-malczak/orderbook/actions/workflows/ci.yml/badge.svg)](https://github.com/jakub-malczak/orderbook/actions/workflows/ci.yml)

Limit order book and matching engine in C++20 with price-time priority.

- Limit, market and IOC orders, and cancellation by order id
- Integer tick prices, no floating point
- Differential testing: randomized operations are cross-checked against a naive reference model
- CI on Linux and macOS, with and without AddressSanitizer and UndefinedBehaviorSanitizer
- Throughput and tail latency benchmarks

## Example

```cpp
#include "orderbook/order_book.hpp"

using namespace orderbook;

OrderBook book;
book.addOrder(1, Side::Sell, 10'100, 50);  // id, side, price in ticks, quantity
book.addOrder(2, Side::Sell, 10'100, 30);

// Buys 50 from order 1, then 30 from order 2. The remaining 20 rest in the book.
std::vector<Trade> trades = book.addOrder(3, Side::Buy, 10'100, 100);

book.bestBid();       // 10'100
book.cancelOrder(3);  // true
```

## Design

| Need | Data structure | Cost |
|---|---|---|
| Best price | `std::map` per side, best level first | O(1) |
| Find or create a price level | the same `std::map` | O(log levels) |
| Time priority within a level | intrusive doubly linked list of orders | O(1) at both ends |
| Order storage | memory pool: one `std::vector` with reused slots | O(1) amortized |
| Cancel by id | `std::unordered_map` from id to pool index | O(1) average, plus the level lookup |

The first version kept each level in a `std::list`, with one heap allocation per order. The benchmarks below compare it with the current design.

## Build and test

Requires CMake 3.20+ and a C++20 compiler with `std::format`.

```bash
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Add `-DORDERBOOK_SANITIZE=ON` to enable the sanitizers.

The randomized test runs 40,000 operations. After each one it compares the trades, best prices, order count and volume at every price with a naive model that stores orders in plain vectors.

## Benchmarks

```bash
cmake -S . -B build-bench -DORDERBOOK_BUILD_BENCHMARKS=ON -DBUILD_TESTING=OFF
cmake --build build-bench --parallel
./build-bench/orderbook_benchmark --benchmark_repetitions=10 --benchmark_report_aggregates_only=true
./build-bench/orderbook_latency
```

Measured on an Apple M2 with 24 GB of RAM, macOS 27.3.1, Apple clang 21.0.0, Release build. Throughput is the median of 10 repetitions.

| Benchmark | `std::list` | Memory pool | Throughput gain | Time per operation, pool |
|---|---|---|---|---|
| Add, no match | 19.3 M/s | 20.4 M/s | +6% | 49.1 ns |
| Cancel, random order | 12.8 M/s | 14.9 M/s | +16% | 67.3 ns |
| Market order sweeping 1 level | 16.9 M/s | 19.7 M/s | +17% | 50.8 ns |
| Market order sweeping 10 levels | 1.94 M/s | 2.36 M/s | +22% | 424 ns |
| Market order sweeping 100 levels | 0.242 M/s | 0.300 M/s | +24% | 3,339 ns |
| Mixed workload | 13.0 M/s | 14.5 M/s | +11% | 69.2 ns |

Latency of single operations in the mixed workload, median of 5 runs:

| Version | p50 | p99 | p99.9 |
|---|---|---|---|
| `std::list` | 83 ns | 250 ns | 375 ns |
| Memory pool | 83 ns | 209 ns | 375 ns |

The mixed workload is 1,000,000 synthetic commands: 48% limit orders, 47% cancels, 2% market orders and 3% IOC orders. Some cancels target orders that have already been filled.

The latencies include the cost of reading the clock, and the clock ticks only about every 42 ns on Apple silicon, so p50 is a rough figure and the p99 gain is a single tick. p99.9 did not improve: with the pool it was 375 ns in four runs and 458 ns in one. The other figures were the same in every run.

## Roadmap

- [x] Limit orders, cancellation and matching
- [x] Market and IOC orders, randomized tests
- [x] Benchmarks
- [x] Optimization: memory pool and intrusive lists
- [ ] Optimization: array of price levels
- [ ] Replay of NASDAQ ITCH data
- [ ] Lock-free SPSC queue between the input and the engine

## License

[MIT](LICENSE)
