#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <stdexcept>
#include <vector>

#include "orderbook/order_book.hpp"

namespace orderbook {
namespace {

// A narrow price range makes orders cross often.
constexpr Price kMinPrice = 9'990;
constexpr Price kMaxPrice = 10'010;

class NaiveOrderBook {
public:
  std::vector<Trade> addOrder(OrderId id, Side side, Price price, Quantity quantity) {
    std::vector<Trade> trades = match(id, side, price, quantity);

    if (quantity > 0) {
      auto& orders = side == Side::Buy ? bids_ : asks_;
      orders.push_back({id, price, quantity});
    }

    return trades;
  }

  std::vector<Trade> addMarketOrder(OrderId id, Side side, Quantity quantity) {
    return match(id, side, std::nullopt, quantity);
  }

  std::vector<Trade> addIocOrder(OrderId id, Side side, Price price, Quantity quantity) {
    return match(id, side, price, quantity);
  }

  bool cancelOrder(OrderId id) {
    const auto hasId = [id](const Order& order) { return order.id == id; };
    return std::erase_if(bids_, hasId) + std::erase_if(asks_, hasId) > 0;
  }

  bool reduceOrder(OrderId id, Quantity quantity) {
    for (Orders* orders : {&bids_, &asks_}) {
      const auto order = std::ranges::find(*orders, id, &Order::id);
      if (order == orders->end()) continue;

      if (quantity >= order->quantity)
        orders->erase(order);
      else
        order->quantity -= quantity;

      return true;
    }

    return false;
  }

  std::vector<Trade> replaceOrder(OrderId oldId, OrderId newId, Price price, Quantity quantity) {
    const Side side = hasOrder(bids_, oldId) ? Side::Buy : Side::Sell;

    cancelOrder(oldId);
    return addOrder(newId, side, price, quantity);
  }

  bool hasOrder(OrderId id) const { return hasOrder(bids_, id) || hasOrder(asks_, id); }

  std::optional<Price> bestBid() const {
    const auto best = std::ranges::max_element(bids_, {}, &Order::price);
    if (best == bids_.end()) return std::nullopt;
    return best->price;
  }

  std::optional<Price> bestAsk() const {
    const auto best = std::ranges::min_element(asks_, {}, &Order::price);
    if (best == asks_.end()) return std::nullopt;
    return best->price;
  }

  Quantity volumeAt(Side side, Price price) const {
    const auto& orders = side == Side::Buy ? bids_ : asks_;

    Quantity total = 0;
    for (const auto& order : orders)
      if (order.price == price) total += order.quantity;

    return total;
  }

  std::size_t orderCount() const { return bids_.size() + asks_.size(); }

private:
  struct Order {
    OrderId id;
    Price price;
    Quantity quantity;
  };

  using Orders = std::vector<Order>;

  static bool hasOrder(const Orders& orders, OrderId id) {
    return std::ranges::find(orders, id, &Order::id) != orders.end();
  }

  Orders bids_;
  Orders asks_;

  // On equal prices both algorithms return the first element, i.e. the oldest order.
  Orders::iterator findBest(Side side) {
    return side == Side::Buy ? std::ranges::max_element(bids_, {}, &Order::price)
                             : std::ranges::min_element(asks_, {}, &Order::price);
  }

  std::vector<Trade> match(OrderId id, Side side, std::optional<Price> limit, Quantity& quantity) {
    auto& opposite = side == Side::Buy ? asks_ : bids_;

    const auto crosses = [side, limit](Price price) {
      if (!limit) return true;
      return side == Side::Buy ? price <= *limit : price >= *limit;
    };

    std::vector<Trade> trades;

    while (quantity > 0 && !opposite.empty()) {
      const auto best = findBest(side == Side::Buy ? Side::Sell : Side::Buy);
      if (!crosses(best->price)) break;

      const Quantity filled = std::min(quantity, best->quantity);
      trades.push_back({best->id, id, best->price, filled});

      quantity -= filled;
      best->quantity -= filled;

      if (best->quantity == 0) opposite.erase(best);
    }

    return trades;
  }
};

void expectSameState(const OrderBook& book, const NaiveOrderBook& naive) {
  const auto bestBid = book.bestBid();
  const auto bestAsk = book.bestAsk();

  EXPECT_EQ(bestBid, naive.bestBid());
  EXPECT_EQ(bestAsk, naive.bestAsk());
  EXPECT_EQ(book.orderCount(), naive.orderCount());

  for (Price price = kMinPrice; price <= kMaxPrice; ++price) {
    EXPECT_EQ(book.volumeAt(Side::Buy, price), naive.volumeAt(Side::Buy, price))
        << "price " << price;
    EXPECT_EQ(book.volumeAt(Side::Sell, price), naive.volumeAt(Side::Sell, price))
        << "price " << price;
  }

  if (bestBid && bestAsk) {
    EXPECT_LT(*bestBid, *bestAsk);
  }
}

enum class Operation { Limit, Cancel, Reduce, Replace, Market, Ioc };

void runRandomOperations(OrderBook book, std::uint32_t seed, int operations) {
  std::mt19937 rng(seed);
  std::discrete_distribution<int> operation({45, 15, 10, 10, 10, 10});  // same order as Operation
  std::bernoulli_distribution isBuy(0.5);
  std::uniform_int_distribution<Price> price(kMinPrice, kMaxPrice);
  std::uniform_int_distribution<Quantity> quantity(1, 20);

  NaiveOrderBook naive;
  OrderId nextId = 1;

  // The range includes filled, already cancelled and not yet issued ids.
  const auto randomId = [&] { return std::uniform_int_distribution<OrderId>(1, nextId)(rng); };

  for (int i = 0; i < operations; ++i) {
    SCOPED_TRACE(testing::Message() << "operation " << i);

    const Side side = isBuy(rng) ? Side::Buy : Side::Sell;
    const Price p = price(rng);
    const Quantity q = quantity(rng);

    switch (static_cast<Operation>(operation(rng))) {
      case Operation::Limit: {
        const OrderId id = nextId++;
        EXPECT_EQ(book.addOrder(id, side, p, q), naive.addOrder(id, side, p, q));
        break;
      }
      case Operation::Cancel: {
        const OrderId id = randomId();
        EXPECT_EQ(book.cancelOrder(id), naive.cancelOrder(id));
        break;
      }
      case Operation::Reduce: {
        const OrderId id = randomId();
        EXPECT_EQ(book.reduceOrder(id, q), naive.reduceOrder(id, q));
        break;
      }
      case Operation::Replace: {
        const OrderId oldId = randomId();
        const OrderId newId = nextId++;

        if (naive.hasOrder(oldId))
          EXPECT_EQ(book.replaceOrder(oldId, newId, p, q), naive.replaceOrder(oldId, newId, p, q));
        else
          EXPECT_THROW(book.replaceOrder(oldId, newId, p, q), std::invalid_argument);

        break;
      }
      case Operation::Market: {
        const OrderId id = nextId++;
        EXPECT_EQ(book.addMarketOrder(id, side, q), naive.addMarketOrder(id, side, q));
        break;
      }
      case Operation::Ioc: {
        const OrderId id = nextId++;
        EXPECT_EQ(book.addIocOrder(id, side, p, q), naive.addIocOrder(id, side, p, q));
        break;
      }
    }

    expectSameState(book, naive);
    if (testing::Test::HasFailure()) return;
  }
}

TEST(RandomOperations, MatchesNaiveOrderBook) {
  for (std::uint32_t seed = 1; seed <= 20; ++seed) {
    SCOPED_TRACE(testing::Message() << "seed " << seed);
    runRandomOperations(OrderBook(), seed, 2'000);
    if (HasFailure()) return;
  }
}

// The window is narrower than the price range, so orders rest below, inside and above it.
TEST(RandomOperations, MatchesNaiveOrderBookWithWindow) {
  for (std::uint32_t seed = 1; seed <= 20; ++seed) {
    SCOPED_TRACE(testing::Message() << "seed " << seed);
    runRandomOperations(OrderBook(9'995, 10), seed, 2'000);
    if (HasFailure()) return;
  }
}

}  // namespace
}  // namespace orderbook
