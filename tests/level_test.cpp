#include "orderbook/level.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <random>
#include <vector>

namespace orderbook {
namespace {

using Indices = std::vector<OrderIndex>;

OrderIndex append(OrderPool& pool, Level& level, OrderId id) {
  const OrderIndex index = pool.acquire({id, Side::Buy, 100, 10});
  pushBack(pool, level, index);
  return index;
}

// Walks the level in both directions, so a wrong prev link is caught as well as a wrong next.
// The walks stop after one extra order, so a cycle fails the test instead of hanging it.
void expectOrders(const OrderPool& pool, const Level& level, const Indices& expected) {
  Indices forward;
  for (OrderIndex i = level.head; i != kNoOrder && forward.size() <= expected.size();
       i = pool[i].next)
    forward.push_back(i);

  Indices backward;
  for (OrderIndex i = level.tail; i != kNoOrder && backward.size() <= expected.size();
       i = pool[i].prev)
    backward.push_back(i);
  std::ranges::reverse(backward);

  EXPECT_EQ(forward, expected);
  EXPECT_EQ(backward, expected);
  EXPECT_EQ(level.empty(), expected.empty());
}

TEST(Level, StartsEmpty) {
  const OrderPool pool;
  expectOrders(pool, Level{}, {});
}

TEST(PushBack, KeepsInsertionOrder) {
  OrderPool pool;
  Level level;

  const OrderIndex a = append(pool, level, 1);
  const OrderIndex b = append(pool, level, 2);
  const OrderIndex c = append(pool, level, 3);

  expectOrders(pool, level, {a, b, c});
}

TEST(PushBack, IgnoresOldLinksOfTheOrder) {
  OrderPool pool;
  Level level;
  const OrderIndex a = append(pool, level, 1);
  const OrderIndex b = append(pool, level, 2);

  unlink(pool, level, a);
  pushBack(pool, level, a);

  expectOrders(pool, level, {b, a});
}

TEST(Unlink, First) {
  OrderPool pool;
  Level level;
  const OrderIndex a = append(pool, level, 1);
  const OrderIndex b = append(pool, level, 2);
  const OrderIndex c = append(pool, level, 3);

  unlink(pool, level, a);

  expectOrders(pool, level, {b, c});
}

TEST(Unlink, Middle) {
  OrderPool pool;
  Level level;
  const OrderIndex a = append(pool, level, 1);
  const OrderIndex b = append(pool, level, 2);
  const OrderIndex c = append(pool, level, 3);

  unlink(pool, level, b);

  expectOrders(pool, level, {a, c});
}

TEST(Unlink, Last) {
  OrderPool pool;
  Level level;
  const OrderIndex a = append(pool, level, 1);
  const OrderIndex b = append(pool, level, 2);
  const OrderIndex c = append(pool, level, 3);

  unlink(pool, level, c);

  expectOrders(pool, level, {a, b});
}

TEST(Unlink, OnlyOrderLeavesLevelEmpty) {
  OrderPool pool;
  Level level;
  const OrderIndex a = append(pool, level, 1);

  unlink(pool, level, a);

  expectOrders(pool, level, {});
}

TEST(Level, RandomOperationsMatchVector) {
  std::mt19937 rng(1);
  OrderPool pool;
  Level level;
  Indices expected;

  for (OrderId id = 1; id <= 10'000; ++id) {
    if (expected.empty() || rng() % 2 == 0) {
      expected.push_back(append(pool, level, id));
    } else {
      const std::size_t position = rng() % expected.size();
      const OrderIndex index = expected[position];

      unlink(pool, level, index);
      pool.release(index);
      expected.erase(expected.begin() + static_cast<std::ptrdiff_t>(position));
    }

    expectOrders(pool, level, expected);
    if (HasFailure()) FAIL() << "after operation " << id;
  }
}

}  // namespace
}  // namespace orderbook
