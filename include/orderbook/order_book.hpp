#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "orderbook/order_index_map.hpp"
#include "orderbook/order_pool.hpp"
#include "orderbook/price_levels.hpp"
#include "orderbook/types.hpp"

namespace orderbook {

class OrderBook {
public:
  OrderBook() = default;

  // Prices in [windowStart, windowStart + windowSize) are faster. All other prices work too.
  OrderBook(Price windowStart, std::size_t windowSize);

  // Matches with price-time priority; any unfilled remainder rests in the book.
  // Returns the trades in execution order. The reference is valid until the next order is added.
  // Throws std::invalid_argument if quantity is zero or id is already resting; the book is then
  // left unchanged.
  const std::vector<Trade>& addOrder(OrderId id, Side side, Price price, Quantity quantity);

  // Matches at any price; any unfilled remainder is dropped.
  // Returns and throws like addOrder.
  const std::vector<Trade>& addMarketOrder(OrderId id, Side side, Quantity quantity);

  // Matches like a limit order, but any unfilled remainder is dropped.
  // Returns and throws like addOrder.
  const std::vector<Trade>& addIocOrder(OrderId id, Side side, Price price, Quantity quantity);

  // Returns false if no such order is resting.
  bool cancelOrder(OrderId id);

  // Lowers the quantity of a resting order, which keeps its place in the queue. Removes the order
  // if nothing is left. Returns false if no such order is resting.
  bool reduceOrder(OrderId id, Quantity quantity);

  // Removes oldId and adds newId on the same side, at the end of the queue.
  // Returns and throws like addOrder. Also throws std::invalid_argument if oldId is not resting.
  const std::vector<Trade>& replaceOrder(OrderId oldId, OrderId newId, Price price,
                                         Quantity quantity);

  std::optional<Price> bestBid() const;
  std::optional<Price> bestAsk() const;
  std::uint64_t volumeAt(Side side, Price price) const;
  std::size_t orderCount() const;

private:
  void validateNewOrder(OrderId id, Quantity quantity) const;

  template <typename Levels, typename Crosses>
  void match(Levels& opposite, Crosses crosses, OrderId incomingId, Quantity& quantity);

  void matchUpTo(OrderId id, Side side, Price limit, Quantity& quantity);

  void removeOrder(OrderId id, OrderIndex index);

  OrderPool orders_;
  PriceLevels<Side::Buy> bids_;
  PriceLevels<Side::Sell> asks_;
  OrderIndexMap ordersById_;
  std::vector<Trade> trades_;
};

}  // namespace orderbook
