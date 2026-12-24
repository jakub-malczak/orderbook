#include "orderbook/order_book.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>

namespace orderbook {

void OrderBook::validateNewOrder(OrderId id, Quantity quantity) const {
  if (quantity == 0) throw std::invalid_argument("Quantity cannot be 0!");

  if (ordersById_.contains(id))
    throw std::invalid_argument(std::format("Order ID {} already exists!", id));
}

template <typename Levels, typename Crosses>
std::vector<Trade> OrderBook::match(Levels& opposite, Crosses crosses, OrderId incomingId,
                                    Quantity& quantity) {
  std::vector<Trade> trades;

  while (quantity > 0 && !opposite.empty() && crosses(opposite.begin()->first)) {
    Level& bestLevel = opposite.begin()->second;
    const OrderIndex restingIndex = bestLevel.head;
    Order& resting = orders_[restingIndex];

    const Quantity filled = std::min(quantity, resting.quantity);
    trades.push_back({resting.id, incomingId, resting.price, filled});

    quantity -= filled;
    resting.quantity -= filled;

    if (resting.quantity == 0) {
      ordersById_.erase(resting.id);
      unlink(orders_, bestLevel, restingIndex);
      orders_.release(restingIndex);
      if (bestLevel.empty()) opposite.erase(opposite.begin());
    }
  }

  return trades;
}

std::vector<Trade> OrderBook::matchUpTo(OrderId id, Side side, Price limit, Quantity& quantity) {
  const auto askCrosses = [limit](Price ask) { return ask <= limit; };
  const auto bidCrosses = [limit](Price bid) { return bid >= limit; };

  return side == Side::Buy ? match(asks_, askCrosses, id, quantity)
                           : match(bids_, bidCrosses, id, quantity);
}

std::vector<Trade> OrderBook::addOrder(OrderId id, Side side, Price price, Quantity quantity) {
  validateNewOrder(id, quantity);

  std::vector<Trade> trades = matchUpTo(id, side, price, quantity);

  if (quantity > 0) {
    Level& level = side == Side::Buy ? bids_[price] : asks_[price];
    const OrderIndex index = orders_.acquire({id, side, price, quantity});
    pushBack(orders_, level, index);
    ordersById_[id] = index;
  }

  return trades;
}

std::vector<Trade> OrderBook::addMarketOrder(OrderId id, Side side, Quantity quantity) {
  validateNewOrder(id, quantity);

  const auto crosses = [](Price) { return true; };

  return side == Side::Buy ? match(asks_, crosses, id, quantity)
                           : match(bids_, crosses, id, quantity);
}

std::vector<Trade> OrderBook::addIocOrder(OrderId id, Side side, Price price, Quantity quantity) {
  validateNewOrder(id, quantity);
  return matchUpTo(id, side, price, quantity);
}

bool OrderBook::cancelOrder(OrderId id) {
  const auto found = ordersById_.find(id);
  if (found == ordersById_.end()) return false;

  const OrderIndex index = found->second;
  const Order& order = orders_[index];

  const auto removeFrom = [this, index, price = order.price](auto& levels) {
    const auto it = levels.find(price);
    Level& level = it->second;

    unlink(orders_, level, index);
    if (level.empty()) levels.erase(it);
  };

  if (order.side == Side::Buy)
    removeFrom(bids_);
  else
    removeFrom(asks_);

  orders_.release(index);
  ordersById_.erase(found);

  return true;
}

std::optional<Price> OrderBook::bestBid() const {
  if (bids_.empty()) return std::nullopt;
  return bids_.begin()->first;
}

std::optional<Price> OrderBook::bestAsk() const {
  if (asks_.empty()) return std::nullopt;
  return asks_.begin()->first;
}

Quantity OrderBook::volumeAt(Side side, Price price) const {
  const auto sumAt = [this, price](const auto& levels) -> Quantity {
    const auto it = levels.find(price);
    if (it == levels.end()) return 0;

    const Level& level = it->second;
    Quantity total = 0;
    for (OrderIndex i = level.head; i != kNoOrder; i = orders_[i].next)
      total += orders_[i].quantity;

    return total;
  };

  return side == Side::Buy ? sumAt(bids_) : sumAt(asks_);
}

std::size_t OrderBook::orderCount() const { return ordersById_.size(); }

}  // namespace orderbook
