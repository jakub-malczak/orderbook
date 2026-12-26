#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "orderbook/order_book.hpp"

namespace orderbook::bench {

enum class Operation : std::uint8_t { Limit, Cancel, Market, Ioc };

struct Command {
  Operation operation;
  Side side;
  OrderId id;
  Price price;
  Quantity quantity;
};

// A window for OrderBook that covers every price in the generated commands.
inline constexpr Price kWindowStart = 100;
inline constexpr std::size_t kWindowSize = 901;

std::vector<Command> generateCommands(std::uint32_t seed, std::size_t count);

void execute(OrderBook& book, const Command& command);

}  // namespace orderbook::bench
