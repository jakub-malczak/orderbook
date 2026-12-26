#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <random>
#include <vector>

#include "commands.hpp"
#include "orderbook/order_book.hpp"

namespace orderbook::bench {
namespace {

std::vector<Command> generateRestingOrders(std::uint32_t seed, std::size_t count) {
  std::mt19937 rng(seed);
  std::uniform_int_distribution<Price> price(100, 900);
  std::uniform_int_distribution<Quantity> quantity(1, 20);

  OrderId nextId = 1;

  std::vector<Command> commands;
  commands.reserve(count);

  for (std::size_t i = 0; i < count; ++i) {
    const Price p = price(rng);
    const Side side = p > 500 ? Side::Sell : Side::Buy;
    const Quantity q = quantity(rng);

    commands.push_back({Operation::Limit, side, nextId++, p, q});
  }

  return commands;
}

void addWithoutMatch(benchmark::State& state) {
  const std::vector<Command> commands = generateRestingOrders(1, 100'000);

  for (auto _ : state) {
    OrderBook book(kWindowStart, kWindowSize);

    for (const auto& command : commands) execute(book, command);

    benchmark::DoNotOptimize(book);

    state.PauseTiming();
    book = OrderBook();
    state.ResumeTiming();
  }

  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(commands.size()));
}
BENCHMARK(addWithoutMatch)->Unit(benchmark::kMillisecond);

void cancel(benchmark::State& state) {
  const std::vector<Command> commands = generateRestingOrders(1, 100'000);
  std::vector<OrderId> ids(commands.size());
  std::iota(ids.begin(), ids.end(), 1);
  std::ranges::shuffle(ids, std::mt19937(1));

  for (auto _ : state) {
    state.PauseTiming();

    OrderBook book(kWindowStart, kWindowSize);

    for (const auto& command : commands) execute(book, command);

    state.ResumeTiming();

    for (const OrderId id : ids) book.cancelOrder(id);

    benchmark::DoNotOptimize(book);
  }

  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(ids.size()));
}
BENCHMARK(cancel)->Unit(benchmark::kMillisecond);

void sweepLevels(benchmark::State& state) {
  constexpr OrderId levelCount = 10'000;
  constexpr Quantity quantityPerLevel = 10;

  const auto levelsPerOrder = static_cast<std::uint64_t>(state.range(0));
  const std::uint64_t sweepCount = levelCount / levelsPerOrder;

  for (auto _ : state) {
    state.PauseTiming();

    OrderBook book(1, levelCount);

    for (OrderId id = 1; id <= levelCount; ++id)
      book.addOrder(id, Side::Sell, static_cast<Price>(id), quantityPerLevel);

    state.ResumeTiming();

    for (std::uint64_t i = 1; i <= sweepCount; ++i)
      book.addMarketOrder(levelCount + i, Side::Buy, levelsPerOrder * quantityPerLevel);

    benchmark::DoNotOptimize(book);
  }

  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(sweepCount));
}
BENCHMARK(sweepLevels)->Arg(1)->Arg(10)->Arg(100)->Unit(benchmark::kMillisecond);

void mixedCommands(benchmark::State& state) {
  const std::vector<Command> commands = generateCommands(1, 1'000'000);

  for (auto _ : state) {
    OrderBook book(kWindowStart, kWindowSize);

    for (const auto& command : commands) execute(book, command);

    benchmark::DoNotOptimize(book);
  }

  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(commands.size()));
}
BENCHMARK(mixedCommands)->Unit(benchmark::kMillisecond);

}  // namespace
}  // namespace orderbook::bench
