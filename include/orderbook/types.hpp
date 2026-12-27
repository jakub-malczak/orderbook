#pragma once

#include <cstdint>

namespace orderbook {

// Prices are integer ticks (101.00 -> 10'100), never floating point.
using Price = std::int32_t;
using Quantity = std::uint32_t;
using OrderId = std::uint64_t;

enum class Side : std::uint8_t { Buy, Sell };

struct Trade {
  OrderId restingId;
  OrderId incomingId;
  Price price;  // always the resting order's price
  Quantity quantity;

  bool operator==(const Trade&) const = default;
};

}  // namespace orderbook
