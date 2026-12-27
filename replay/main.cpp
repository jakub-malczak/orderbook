#include <chrono>
#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>

#include "itch_replay.hpp"
#include "orderbook/order_book.hpp"

namespace orderbook::replay {
namespace {

void run(const char* symbol) {
  // Much faster than std::cin, which libc++ reads one character at a time.
  std::ifstream input("/dev/stdin", std::ios::binary);
  if (!input) throw std::runtime_error("Cannot open the standard input!");

  const StockCommands stock = loadStock(input, symbol);

  OrderBook book;
  const auto start = std::chrono::steady_clock::now();
  const ReplayResult result = replay(book, stock.commands);
  const std::chrono::duration<double, std::nano> elapsed = std::chrono::steady_clock::now() - start;

  std::cout << "commands: " << stock.commands.size() << '\n'
            << "uneven prices: " << stock.unevenPrices << '\n'
            << "trades: " << result.trades << '\n'
            << "missing orders: " << result.missingOrders << '\n'
            << "orders left: " << book.orderCount() << '\n';

  if (!stock.commands.empty())
    std::cout << "time per command: "
              << elapsed.count() / static_cast<double>(stock.commands.size()) << " ns\n";
}

}  // namespace
}  // namespace orderbook::replay

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: gunzip -c FILE.gz | " << argv[0] << " SYMBOL\n";
    return 1;
  }

  try {
    orderbook::replay::run(argv[1]);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
