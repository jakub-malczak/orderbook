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

  // Matches at any price; any unfilled remainder is dropped. An empty opposite
  // side is not an error: no trades are returned.
  // Throws under the same conditions as addOrder.
  std::vector<Trade> addMarketOrder(OrderId id, Side side, Quantity quantity);

  // Matches like a limit order, but any unfilled remainder is dropped.
  // Throws under the same conditions as addOrder.
  std::vector<Trade> addIocOrder(OrderId id, Side side, Price price, Quantity quantity);

  // Removes a resting order. Returns false if no such order is resting.
  bool cancelOrder(OrderId id);

  std::optional<Price> bestBid() const;
  std::optional<Price> bestAsk() const;

  // Total resting quantity at a price, 0 if the level does not exist.
  Quantity volumeAt(Side side, Price price) const;

  std::size_t orderCount() const;

private:
  void validateNewOrder(OrderId id, Quantity quantity) const;

  template <typename Levels, typename Crosses>
  std::vector<Trade> match(Levels& opposite, Crosses crosses, OrderId incomingId,
                           Quantity& quantity);

  // Matches against the opposite side at limit or better, reducing quantity by
  // the filled amount.
  std::vector<Trade> matchUpTo(OrderId id, Side side, Price limit, Quantity& quantity);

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
