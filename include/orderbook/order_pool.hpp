#pragma once

#include <cstdint>
#include <limits>
#include <vector>

#include "orderbook/types.hpp"

namespace orderbook {

using OrderIndex = std::uint32_t;
inline constexpr OrderIndex kNoOrder = std::numeric_limits<OrderIndex>::max();

struct Order {
  OrderId id;
  Side side;
  Price price;
  Quantity quantity;
  OrderIndex prev = kNoOrder;
  OrderIndex next = kNoOrder;
};

// Stores orders in one vector and reuses released slots. An index stays valid until its slot is
// released; a reference only until the next acquire, which may reallocate the vector.
class OrderPool {
public:
  OrderIndex acquire(const Order& order) {
    if (freeHead_ != kNoOrder) {
      const OrderIndex index = freeHead_;
      freeHead_ = slots_[index].next;
      slots_[index] = order;
      return index;
    }

    slots_.push_back(order);
    return static_cast<OrderIndex>(slots_.size() - 1);
  }

  void release(OrderIndex index) {
    slots_[index].next = freeHead_;
    freeHead_ = index;
  }

  Order& operator[](OrderIndex index) { return slots_[index]; }
  const Order& operator[](OrderIndex index) const { return slots_[index]; }

private:
  std::vector<Order> slots_;
  OrderIndex freeHead_ = kNoOrder;  // free slots form a stack linked through Order::next
};

}  // namespace orderbook
