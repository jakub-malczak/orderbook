#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <vector>

#include "commands.hpp"
#include "orderbook/order_book.hpp"

namespace orderbook::bench {
namespace {

// Nearest-rank percentile. Expects samples sorted in ascending order and p in [0, 100].
std::uint64_t percentile(std::span<const std::uint64_t> sorted, double p) {
  const double rank = std::ceil(p * static_cast<double>(sorted.size()) / 100);
  return sorted[static_cast<std::size_t>(std::max(rank, 1.0)) - 1];
}

// Returns the duration of every command in nanoseconds.
std::vector<std::uint64_t> measureLatencies(const std::vector<Command>& commands) {
  using Clock = std::chrono::steady_clock;

  std::vector<std::uint64_t> latencies;
  latencies.reserve(commands.size());

  OrderBook book(kWindowStart, kWindowSize);

  for (const auto& command : commands) {
    const auto start = Clock::now();
    execute(book, command);
    const auto end = Clock::now();

    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start);
    latencies.push_back(static_cast<std::uint64_t>(elapsed.count()));
  }

  return latencies;
}

}  // namespace
}  // namespace orderbook::bench

int main() {
  using namespace orderbook::bench;

  std::vector<std::uint64_t> latencies = measureLatencies(generateCommands(1, 1'000'000));
  std::ranges::sort(latencies);

  for (const double p : {50.0, 99.0, 99.9}) {
    std::cout << "p" << p << ": " << percentile(latencies, p) << " ns\n";
  }
}
