#pragma once

#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

#include "orderbook/types.hpp"

namespace orderbook {

class OrderBook {
public:
  // Adds a limit order. Matches it against the opposite side with price-time
  // priority; any unfilled remainder rests in the book.
  // Returns the trades in execution order.
  // Throws std::invalid_argument if quantity is zero or id is already resting;
  // the book is then left unchanged.
  std::vector<Trade> addOrder(OrderId id, Side side, Price price, Quantity quantity);

  // Removes a resting order. Returns false if no such order is resting.
  bool cancelOrder(OrderId id);

  std::optional<Price> bestBid() const;
  std::optional<Price> bestAsk() const;

  // Total resting quantity at a price, 0 if the level does not exist.
  Quantity volumeAt(Side side, Price price) const;

  // Number of resting orders on both sides.
  std::size_t orderCount() const;

private:
  template <typename Levels, typename Crosses>
  std::vector<Trade> match(Levels& opposite, Crosses crosses, OrderId incomingId,
                           Quantity& quantity);

  struct Order {
    OrderId id;
    Side side;
    Price price;
    Quantity quantity;
  };

  using Level = std::list<Order>;

  std::map<Price, Level, std::greater<>> bids_;
  std::map<Price, Level> asks_;
  std::unordered_map<OrderId, Level::iterator> ordersById_;
};

}  // namespace orderbook
