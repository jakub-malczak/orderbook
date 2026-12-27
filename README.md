# orderbook

[![CI](https://github.com/jakub-malczak/orderbook/actions/workflows/ci.yml/badge.svg)](https://github.com/jakub-malczak/orderbook/actions/workflows/ci.yml)

Limit order book and matching engine in C++20 with price-time priority.

- Limit, market and IOC orders
- Cancel, reduce and replace by order id
- Integer tick prices, no floating point
- Parser for NASDAQ TotalView-ITCH 5.0 files and replay of one stock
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
const std::vector<Trade>& trades = book.addOrder(3, Side::Buy, 10'100, 100);

book.bestBid();       // 10'100
book.cancelOrder(3);  // true
```

The returned trades are valid until the next order is added; copy the vector to keep them longer. Prices are signed and quantities unsigned 32-bit integers.

## Design

| Need | Data structure | Cost |
|---|---|---|
| Find or create a price level | array for prices inside a window, `std::map` for all others | O(1) inside the window, O(log levels) outside |
| Best price | index of the best level in the array, first level in the map | O(1); emptying the best level in the array scans for the next one |
| Time priority within a level | intrusive doubly linked list of orders | O(1) at both ends |
| Order storage | memory pool: one `std::vector` with reused slots | O(1) amortized |
| Cancel by id | flat hash table from id to pool index, linear probing | O(1) average, plus the level lookup |

The window is optional and only affects speed. `OrderBook book(9'500, 1'000)` is fastest for prices from 9'500 to 10'499 and still accepts any other price. `OrderBook book` uses only the map.

The design changed in four steps, and the benchmarks below compare all five versions:

1. `std::list`: levels in a `std::map`, each with a list that allocates every order on the heap.
2. Memory pool: orders in one vector, linked with an intrusive list.
3. Price window: levels near the market in an array instead of the map.
4. Flat hash table: order ids in one vector instead of a `std::unordered_map`, which allocates every entry on the heap.
5. Trade buffer: trades returned in one reused vector instead of a new one for every order. This step also includes 32-bit prices and quantities, which make an order 32 bytes instead of 48, and link-time optimization.

## Build and test

Requires CMake 3.20+ and a C++20 compiler with `std::format`.

```bash
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Add `-DORDERBOOK_SANITIZE=ON` to enable the sanitizers.

The randomized tests run 80,000 operations, half of them on a book with a window narrower than the price range. After each one they compare the trades, best prices, order count and volume at every price with a naive model that stores orders in plain vectors.

## Replay of NASDAQ data

NASDAQ publishes [sample days](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/) of its order feed. `itch_replay` applies all orders of one stock to an order book:

```bash
gunzip -c 12302019.NASDAQ_ITCH50.gz | ./build/itch_replay AAPL
```

The exchange has already matched these orders, so a correct book makes no trades of its own and never misses an order. For AAPL on December 30, 2019, all 1,512,179 commands were applied with no trades, no missing orders and an empty book at the end of the day.

Prices are rounded down to whole cents. That day it affected 13 AAPL orders, all of them bids below $1.

The optional arguments set the price window in cents, here from $250.00 to $329.99:

```bash
gunzip -c 12302019.NASDAQ_ITCH50.gz | ./build/itch_replay AAPL 25000 8000
```

| Price window | Median time per command | Speedup |
|---|---|---|
| none | 52.7 ns | |
| $284.00 to $293.99 | 30.6 ns | 1.7x |
| $250.00 to $329.99 | 27.4 ns | 1.9x |

Measured on the machine described below, as the median of 5 runs with 11 replays each. Reading and parsing the file is not included. The windows were chosen from the prices of the same day; in live use they would have to be set in advance, for example around the previous close.

## Benchmarks

```bash
cmake -S . -B build-bench -DORDERBOOK_BUILD_BENCHMARKS=ON -DBUILD_TESTING=OFF
cmake --build build-bench --parallel
./build-bench/orderbook_benchmark --benchmark_repetitions=10 --benchmark_report_aggregates_only=true
./build-bench/orderbook_latency
```

Measured on an Apple M2 with 24 GB of RAM, macOS 27.3.1, Apple clang 21.0.0, Release build. Throughput is the median of 10 repetitions.

| Benchmark | `std::list` | Memory pool | Price window | Flat hash table | Trade buffer | Total speedup | Time per operation, final |
|---|---|---|---|---|---|---|---|
| Add, no match | 19.3 M/s | 20.4 M/s | 45.7 M/s | 54.9 M/s | 63.8 M/s | 3.3x | 15.7 ns |
| Cancel, random order | 12.8 M/s | 14.9 M/s | 29.9 M/s | 59.1 M/s | 60.7 M/s | 4.8x | 16.5 ns |
| Market order sweeping 1 level | 16.9 M/s | 19.7 M/s | 31.6 M/s | 46.0 M/s | 111 M/s | 6.6x | 9.0 ns |
| Market order sweeping 10 levels | 1.94 M/s | 2.36 M/s | 3.81 M/s | 6.44 M/s | 14.0 M/s | 7.2x | 71.7 ns |
| Market order sweeping 100 levels | 0.242 M/s | 0.300 M/s | 0.539 M/s | 1.13 M/s | 1.64 M/s | 6.8x | 609 ns |
| Mixed workload | 13.0 M/s | 14.5 M/s | 23.3 M/s | 34.5 M/s | 40.0 M/s | 3.1x | 25.0 ns |

Latency of single operations in the mixed workload, median of 5 runs:

| Version | p50 | p99 | p99.9 |
|---|---|---|---|
| `std::list` | 83 ns | 250 ns | 375 ns |
| Memory pool | 83 ns | 209 ns | 375 ns |
| Price window | 42 ns | 208 ns | 292 ns |
| Flat hash table | 41 ns | 166 ns | 250 ns |
| Trade buffer | 41 ns | 84 ns | 167 ns |

The mixed workload is 1,000,000 synthetic commands: 48% limit orders, 47% cancels, 2% market orders and 3% IOC orders. Some cancels target orders that have already been filled.

The latencies include the cost of reading the clock, and the clock ticks only about every 42 ns on Apple silicon, so differences of a single tick, like the p50 gain, are rough. p99.9 varied by up to two ticks between runs; the other figures were stable.

The window covers every price in these benchmarks, which is the best case. Without a window the final version runs the mixed workload at about 19 M/s, half the speed with a window but still faster than the memory pool version.

## Roadmap

- [x] Limit orders, cancellation and matching
- [x] Market and IOC orders, randomized tests
- [x] Benchmarks
- [x] Optimization: memory pool and intrusive lists
- [x] Optimization: array of price levels
- [x] Optimization: flat hash table for order ids
- [x] Optimization: reused trade buffer and smaller orders
- [x] NASDAQ ITCH 5.0 parser
- [x] Replay of one stock from NASDAQ ITCH data
- [ ] Replay of all stocks
- [ ] Lock-free SPSC queue between the input and the engine

## License

[MIT](LICENSE)
