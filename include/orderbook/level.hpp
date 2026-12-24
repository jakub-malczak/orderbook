#pragma once

#include "orderbook/order_pool.hpp"

namespace orderbook {

// Orders resting at one price, oldest first, linked through Order::prev and Order::next.
struct Level {
  OrderIndex head = kNoOrder;
  OrderIndex tail = kNoOrder;

  bool empty() const { return head == kNoOrder; }
};

inline void pushBack(OrderPool& pool, Level& level, OrderIndex index) {
  Order& order = pool[index];
  order.prev = level.tail;
  order.next = kNoOrder;

  if (level.empty()) {
    level.head = index;
  } else {
    pool[level.tail].next = index;
  }

  level.tail = index;
}

// Detaches the order from the level. Does not release its slot.
inline void unlink(OrderPool& pool, Level& level, OrderIndex index) {
  const Order& order = pool[index];
  const OrderIndex prev = order.prev;
  const OrderIndex next = order.next;

  if (prev == kNoOrder) {
    level.head = next;
  } else {
    pool[prev].next = next;
  }

  if (next == kNoOrder) {
    level.tail = prev;
  } else {
    pool[next].prev = prev;
  }
}

}  // namespace orderbook
