#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <exception>
#include <format>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <vector>

#include "itch_replay.hpp"
#include "orderbook/order_book.hpp"
#include "orderbook/types.hpp"

namespace orderbook::replay {
namespace {

constexpr std::size_t kRepetitions = 11;

struct Window {
  Price start = 0;
  std::size_t size = 0;
};

struct Measurement {
  ReplayResult result;
  std::size_t ordersLeft;
  double nanoseconds;
};

template <typename T>
T parseNumber(std::string_view text) {
  T value = 0;
  const char* end = text.data() + text.size();
  const auto [parsedEnd, error] = std::from_chars(text.data(), end, value);
  if (error != std::errc{} || parsedEnd != end)
    throw std::invalid_argument(std::format("Invalid number \"{}\"!", text));
  return value;
}

Measurement measure(std::span<const Command> commands, Window window) {
  OrderBook book(window.start, window.size);

  const auto start = std::chrono::steady_clock::now();
  const ReplayResult result = replay(book, commands);
  const std::chrono::duration<double, std::nano> elapsed = std::chrono::steady_clock::now() - start;

  return {result, book.orderCount(), elapsed.count()};
}

void run(std::string_view symbol, Window window) {
  // Much faster than std::cin, which libc++ reads one character at a time.
  std::ifstream input("/dev/stdin", std::ios::binary);
  if (!input) throw std::runtime_error("Cannot open the standard input!");

  const StockCommands stock = loadStock(input, symbol);

  std::vector<Measurement> measurements;
  for (std::size_t i = 0; i < kRepetitions; ++i)
    measurements.push_back(measure(stock.commands, window));

  std::ranges::sort(measurements, {}, &Measurement::nanoseconds);
  const Measurement& median = measurements[kRepetitions / 2];

  std::cout << "commands: " << stock.commands.size() << '\n'
            << "uneven prices: " << stock.unevenPrices << '\n'
            << "trades: " << median.result.trades << '\n'
            << "missing orders: " << median.result.missingOrders << '\n'
            << "orders left: " << median.ordersLeft << '\n';

  if (!stock.commands.empty())
    std::cout << "median time per command: "
              << median.nanoseconds / static_cast<double>(stock.commands.size()) << " ns\n";
}

}  // namespace
}  // namespace orderbook::replay

int main(int argc, char** argv) {
  using namespace orderbook::replay;

  if (argc != 2 && argc != 4) {
    std::cerr << "Usage: gunzip -c FILE.gz | " << argv[0] << " SYMBOL [WINDOW_START WINDOW_SIZE]\n";
    return 1;
  }

  try {
    Window window;
    if (argc == 4)
      window = {parseNumber<orderbook::Price>(argv[2]), parseNumber<std::size_t>(argv[3])};

    run(argv[1], window);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
