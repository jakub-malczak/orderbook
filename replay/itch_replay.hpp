#pragma once

#include <cstddef>
#include <cstdint>
#include <istream>
#include <span>
#include <string_view>
#include <vector>

#include "orderbook/order_book.hpp"
#include "orderbook/types.hpp"

// Replays the orders of one stock from a NASDAQ ITCH file.
namespace orderbook::replay {

enum class Operation : std::uint8_t { Add, Reduce, Delete, Replace };

struct Command {
  OrderId id;
  OrderId newId = 0;      // only for Replace
  Price price = 0;        // in cents, only for Add and Replace
  Quantity quantity = 0;  // not for Delete
  Operation operation;
  Side side = Side::Buy;  // only for Add

  bool operator==(const Command&) const = default;
};

struct StockCommands {
  std::vector<Command> commands;
  std::size_t unevenPrices = 0;  // prices rounded down to whole cents
};

// Reads the whole stream and keeps only the orders of the given stock.
// Throws std::invalid_argument if the symbol is empty or longer than 8 characters, and
// std::runtime_error if it is not in the stream.
StockCommands loadStock(std::istream& input, std::string_view symbol);

// The exchange has already matched the orders, so both counts should be zero.
struct ReplayResult {
  std::size_t trades = 0;
  std::size_t missingOrders = 0;  // commands for orders that are not in the book
};

ReplayResult replay(OrderBook& book, std::span<const Command> commands);

}  // namespace orderbook::replay
