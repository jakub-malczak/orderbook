#include "orderbook/order_pool.hpp"

#include <gtest/gtest.h>

namespace orderbook {
namespace {

Order makeOrder(OrderId id) { return {id, Side::Buy, 100, 10}; }

TEST(OrderPool, StoresOrdersInDistinctSlots) {
  OrderPool pool;

  const OrderIndex a = pool.acquire(makeOrder(1));
  const OrderIndex b = pool.acquire(makeOrder(2));
  const OrderIndex c = pool.acquire(makeOrder(3));

  EXPECT_NE(a, b);
  EXPECT_NE(b, c);
  EXPECT_NE(a, c);
  EXPECT_EQ(pool[a].id, 1u);
  EXPECT_EQ(pool[b].id, 2u);
  EXPECT_EQ(pool[c].id, 3u);
}

TEST(OrderPool, ReusesReleasedSlot) {
  OrderPool pool;
  const OrderIndex released = pool.acquire(makeOrder(1));
  pool.release(released);

  const OrderIndex reused = pool.acquire(makeOrder(2));

  EXPECT_EQ(reused, released);
  EXPECT_EQ(pool[reused].id, 2u);
}

TEST(OrderPool, ReusedSlotHasNoLinks) {
  OrderPool pool;
  const OrderIndex a = pool.acquire(makeOrder(1));
  const OrderIndex b = pool.acquire(makeOrder(2));
  pool.release(a);
  pool.release(b);

  const OrderIndex reused = pool.acquire(makeOrder(3));

  EXPECT_EQ(pool[reused].prev, kNoOrder);
  EXPECT_EQ(pool[reused].next, kNoOrder);
}

TEST(OrderPool, ReusesAllReleasedSlotsBeforeGrowing) {
  OrderPool pool;
  const OrderIndex a = pool.acquire(makeOrder(1));
  const OrderIndex b = pool.acquire(makeOrder(2));
  const OrderIndex c = pool.acquire(makeOrder(3));
  pool.release(a);
  pool.release(c);

  // The most recently released slot is reused first.
  EXPECT_EQ(pool.acquire(makeOrder(4)), c);
  EXPECT_EQ(pool.acquire(makeOrder(5)), a);

  const OrderIndex grown = pool.acquire(makeOrder(6));
  EXPECT_NE(grown, a);
  EXPECT_NE(grown, b);
  EXPECT_NE(grown, c);
}

TEST(OrderPool, ReleaseLeavesOtherOrdersIntact) {
  OrderPool pool;
  const OrderIndex a = pool.acquire(makeOrder(1));
  const OrderIndex b = pool.acquire(makeOrder(2));
  const OrderIndex c = pool.acquire(makeOrder(3));

  pool.release(b);
  pool.acquire(makeOrder(4));

  EXPECT_EQ(pool[a].id, 1u);
  EXPECT_EQ(pool[c].id, 3u);
}

}  // namespace
}  // namespace orderbook
