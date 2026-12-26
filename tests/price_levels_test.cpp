#include "orderbook/price_levels.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <type_traits>
#include <vector>

namespace orderbook {
namespace {

using Prices = std::vector<Price>;

// Keeps the contract of PriceLevels: a created level gets an order, an erased one is empty.
template <Side S>
class Book {
public:
  explicit Book(Price minPrice = 0, std::size_t size = 0) : levels_(minPrice, size) {}

  void add(Price price) {
    const OrderIndex index = pool_.acquire({nextId_++, S, price, 10});
    pushBack(pool_, levels_.getOrCreate(price), index);
  }

  // Removes the oldest order at a price that has orders.
  void removeOne(Price price) {
    Level& level = *levels_.find(price);
    const OrderIndex index = level.head;

    unlink(pool_, level, index);
    pool_.release(index);
    if (level.empty()) levels_.erase(price);
  }

  // Empties the book from the best price and returns the prices in that order.
  Prices drain() {
    Prices prices;
    while (const std::optional<Price> best = levels_.bestPrice()) {
      prices.push_back(*best);
      removeOne(*best);
    }
    return prices;
  }

  std::optional<Price> bestPrice() const { return levels_.bestPrice(); }

  bool has(Price price) const { return levels_.find(price) != nullptr; }

private:
  OrderPool pool_;
  PriceLevels<S> levels_;
  OrderId nextId_ = 1;
};

TEST(PriceLevels, StartsEmpty) {
  const Book<Side::Sell> book(100, 5);

  EXPECT_EQ(book.bestPrice(), std::nullopt);
  EXPECT_FALSE(book.has(102));
  EXPECT_FALSE(book.has(200));
}

TEST(PriceLevels, AsksGoFromLowestPrice) {
  Book<Side::Sell> book(100, 5);
  for (const Price price : {104, 200, 99, 102}) book.add(price);

  EXPECT_EQ(book.drain(), (Prices{99, 102, 104, 200}));
}

TEST(PriceLevels, BidsGoFromHighestPrice) {
  Book<Side::Buy> book(100, 5);
  for (const Price price : {104, 200, 99, 102}) book.add(price);

  EXPECT_EQ(book.drain(), (Prices{200, 104, 102, 99}));
}

TEST(PriceLevels, WorksWithoutWindow) {
  Book<Side::Sell> asks;
  Book<Side::Buy> bids;
  for (const Price price : {0, 5, -5}) {
    asks.add(price);
    bids.add(price);
  }

  EXPECT_EQ(asks.drain(), (Prices{-5, 0, 5}));
  EXPECT_EQ(bids.drain(), (Prices{5, 0, -5}));
}

TEST(PriceLevels, HandlesWindowEdges) {
  for (const Price price : {99, 100, 104, 105}) {
    Book<Side::Sell> asks(100, 5);
    Book<Side::Buy> bids(100, 5);
    asks.add(price);
    bids.add(price);

    EXPECT_TRUE(asks.has(price)) << price;
    EXPECT_TRUE(bids.has(price)) << price;
    EXPECT_EQ(asks.drain(), Prices{price});
    EXPECT_EQ(bids.drain(), Prices{price});
  }
}

TEST(PriceLevels, AcceptsExtremePrices) {
  constexpr Price lowest = std::numeric_limits<Price>::min();
  constexpr Price highest = std::numeric_limits<Price>::max();

  Book<Side::Sell> book(-10, 20);
  for (const Price price : {highest, lowest, Price{0}}) book.add(price);

  EXPECT_EQ(book.drain(), (Prices{lowest, 0, highest}));
}

TEST(PriceLevels, FindsOnlyPricesWithOrders) {
  Book<Side::Sell> book(100, 5);
  book.add(102);
  book.add(200);

  EXPECT_TRUE(book.has(102));
  EXPECT_TRUE(book.has(200));
  EXPECT_FALSE(book.has(103));
  EXPECT_FALSE(book.has(201));
}

TEST(PriceLevels, ErasingWorseLevelKeepsBestPrice) {
  Book<Side::Sell> book(100, 5);
  for (const Price price : {101, 103, 200}) book.add(price);

  book.removeOne(103);
  book.removeOne(200);

  EXPECT_EQ(book.bestPrice(), 101);
  EXPECT_FALSE(book.has(103));
  EXPECT_FALSE(book.has(200));
}

TEST(PriceLevels, LevelStaysUntilLastOrderIsRemoved) {
  Book<Side::Sell> book(100, 5);
  book.add(101);
  book.add(101);
  book.add(103);

  book.removeOne(101);
  EXPECT_EQ(book.bestPrice(), 101);

  book.removeOne(101);
  EXPECT_EQ(book.bestPrice(), 103);
}

TEST(PriceLevels, CanBeRefilledAfterBecomingEmpty) {
  Book<Side::Buy> book(100, 5);
  book.add(104);
  book.drain();
  EXPECT_EQ(book.bestPrice(), std::nullopt);

  book.add(100);

  EXPECT_EQ(book.bestPrice(), 100);
}

// Compares with a plain std::map. The prices often cross both edges of the window.
template <Side S>
void expectMatchesMap(std::size_t windowSize) {
  using Better = std::conditional_t<S == Side::Buy, std::greater<>, std::less<>>;

  std::mt19937 rng(1);
  std::uniform_int_distribution<Price> randomPrice(80, 120);
  Book<S> book(90, windowSize);
  std::map<Price, int, Better> expected;  // number of orders at each price

  for (int i = 0; i < 20'000; ++i) {
    // Alternates between filling and emptying the book.
    const bool filling = i / 500 % 2 == 0;
    const Price price = randomPrice(rng);

    if (rng() % 10 < (filling ? 7u : 2u)) {
      book.add(price);
      ++expected[price];
    } else if (!expected.empty()) {
      const Price removed = expected.contains(price) ? price : expected.begin()->first;
      book.removeOne(removed);
      if (--expected[removed] == 0) expected.erase(removed);
    }

    const auto best = expected.empty() ? std::nullopt : std::optional(expected.begin()->first);
    ASSERT_EQ(book.bestPrice(), best) << "after operation " << i;

    for (Price p = 80; p <= 120; ++p)
      ASSERT_EQ(book.has(p), expected.contains(p)) << "price " << p << " after operation " << i;
  }
}

TEST(PriceLevels, RandomOperationsMatchMap) {
  for (const std::size_t windowSize : {0u, 1u, 20u, 100u}) {
    SCOPED_TRACE(windowSize);
    expectMatchesMap<Side::Buy>(windowSize);
    expectMatchesMap<Side::Sell>(windowSize);
  }
}

}  // namespace
}  // namespace orderbook
