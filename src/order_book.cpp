#include "orderbook/order_book.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>

#include "orderbook/level.hpp"

namespace orderbook {

OrderBook::OrderBook(Price windowStart, std::size_t windowSize)
    : bids_(windowStart, windowSize), asks_(windowStart, windowSize) {}

void OrderBook::validateNewOrder(OrderId id, Quantity quantity) const {
  if (quantity == 0) throw std::invalid_argument("Quantity cannot be 0!");

  if (ordersById_.find(id) != kNoOrder)
    throw std::invalid_argument(std::format("Order ID {} already exists!", id));
}

template <typename Levels, typename Crosses>
void OrderBook::match(Levels& opposite, Crosses crosses, OrderId incomingId, Quantity& quantity) {
  trades_.clear();

  while (quantity > 0) {
    const std::optional<Price> best = opposite.bestPrice();
    if (!best || !crosses(*best)) break;

    Level& bestLevel = *opposite.find(*best);
    const OrderIndex restingIndex = bestLevel.head;
    Order& resting = orders_[restingIndex];

    const Quantity filled = std::min(quantity, resting.quantity);
    trades_.push_back({resting.id, incomingId, resting.price, filled});

    quantity -= filled;
    resting.quantity -= filled;

    if (resting.quantity == 0) {
      ordersById_.erase(resting.id);
      unlink(orders_, bestLevel, restingIndex);
      orders_.release(restingIndex);
      if (bestLevel.empty()) opposite.erase(*best);
    }
  }
}

void OrderBook::matchUpTo(OrderId id, Side side, Price limit, Quantity& quantity) {
  const auto askCrosses = [limit](Price ask) { return ask <= limit; };
  const auto bidCrosses = [limit](Price bid) { return bid >= limit; };

  if (side == Side::Buy)
    match(asks_, askCrosses, id, quantity);
  else
    match(bids_, bidCrosses, id, quantity);
}

const std::vector<Trade>& OrderBook::addOrder(OrderId id, Side side, Price price,
                                              Quantity quantity) {
  validateNewOrder(id, quantity);

  matchUpTo(id, side, price, quantity);

  if (quantity > 0) {
    const OrderIndex index = orders_.acquire({id, side, price, quantity});
    Level& level = side == Side::Buy ? bids_.getOrCreate(price) : asks_.getOrCreate(price);
    pushBack(orders_, level, index);
    ordersById_.insert(id, index);
  }

  return trades_;
}

const std::vector<Trade>& OrderBook::addMarketOrder(OrderId id, Side side, Quantity quantity) {
  validateNewOrder(id, quantity);

  const auto crosses = [](Price) { return true; };

  if (side == Side::Buy)
    match(asks_, crosses, id, quantity);
  else
    match(bids_, crosses, id, quantity);

  return trades_;
}

const std::vector<Trade>& OrderBook::addIocOrder(OrderId id, Side side, Price price,
                                                 Quantity quantity) {
  validateNewOrder(id, quantity);
  matchUpTo(id, side, price, quantity);

  return trades_;
}

void OrderBook::removeOrder(OrderId id, OrderIndex index) {
  const Order& order = orders_[index];

  const auto removeFrom = [this, index, price = order.price](auto& levels) {
    Level& level = *levels.find(price);

    unlink(orders_, level, index);
    if (level.empty()) levels.erase(price);
  };

  if (order.side == Side::Buy)
    removeFrom(bids_);
  else
    removeFrom(asks_);

  orders_.release(index);
  ordersById_.erase(id);
}

bool OrderBook::cancelOrder(OrderId id) {
  const OrderIndex index = ordersById_.find(id);
  if (index == kNoOrder) return false;

  removeOrder(id, index);

  return true;
}

bool OrderBook::reduceOrder(OrderId id, Quantity quantity) {
  const OrderIndex index = ordersById_.find(id);
  if (index == kNoOrder) return false;

  Order& order = orders_[index];

  if (quantity >= order.quantity)
    removeOrder(id, index);
  else
    order.quantity -= quantity;

  return true;
}

const std::vector<Trade>& OrderBook::replaceOrder(OrderId oldId, OrderId newId, Price price,
                                                  Quantity quantity) {
  const OrderIndex index = ordersById_.find(oldId);
  if (index == kNoOrder)
    throw std::invalid_argument(std::format("Order ID {} doesn't exist!", oldId));

  validateNewOrder(newId, quantity);

  const Side side = orders_[index].side;

  removeOrder(oldId, index);

  return addOrder(newId, side, price, quantity);
}

std::optional<Price> OrderBook::bestBid() const { return bids_.bestPrice(); }

std::optional<Price> OrderBook::bestAsk() const { return asks_.bestPrice(); }

std::uint64_t OrderBook::volumeAt(Side side, Price price) const {
  const auto sumAt = [this, price](const auto& levels) -> std::uint64_t {
    const Level* level = levels.find(price);
    if (!level) return 0;

    std::uint64_t total = 0;
    for (OrderIndex i = level->head; i != kNoOrder; i = orders_[i].next)
      total += orders_[i].quantity;

    return total;
  };

  return side == Side::Buy ? sumAt(bids_) : sumAt(asks_);
}

std::size_t OrderBook::orderCount() const { return ordersById_.size(); }

}  // namespace orderbook
