#pragma once

#include <bit>
#include <cstddef>
#include <vector>

#include "orderbook/order_pool.hpp"
#include "orderbook/types.hpp"

namespace orderbook {

// Hash table from order id to pool index, stored in one vector. Colliding ids take the next
// free slots.
class OrderIndexMap {
public:
  // Returns kNoOrder if the id is not in the map.
  OrderIndex find(OrderId id) const;

  // The id must not be in the map.
  void insert(OrderId id, OrderIndex index);

  // The id must be in the map.
  void erase(OrderId id);

  std::size_t size() const { return size_; }

private:
  struct Slot {
    OrderId id = 0;
    OrderIndex index = kNoOrder;  // kNoOrder marks a free slot
  };

  // The slot where the search for an id starts. Multiplying spreads consecutive ids over the
  // table; otherwise they would form long runs of taken slots.
  std::size_t homeOf(OrderId id) const {
    return (id * 0x9E37'79B9'7F4A'7C15) >> (64 - std::countr_zero(slots_.size()));
  }

  // Wraps around at the end of the table.
  std::size_t nextOf(std::size_t position) const { return (position + 1) & (slots_.size() - 1); }

  // The slot that holds the id, or the free slot where it belongs.
  std::size_t positionOf(OrderId id) const;

  void grow();

  std::vector<Slot> slots_ = std::vector<Slot>(16);  // the size is always a power of two
  std::size_t size_ = 0;
};

inline OrderIndex OrderIndexMap::find(OrderId id) const { return slots_[positionOf(id)].index; }

inline void OrderIndexMap::insert(OrderId id, OrderIndex index) {
  if ((size_ + 1) * 2 > slots_.size()) grow();

  slots_[positionOf(id)] = {id, index};
  ++size_;
}

inline void OrderIndexMap::erase(OrderId id) {
  const std::size_t mask = slots_.size() - 1;
  std::size_t hole = positionOf(id);

  for (std::size_t position = nextOf(hole); slots_[position].index != kNoOrder;
       position = nextOf(position)) {
    const std::size_t fromHome = (position - homeOf(slots_[position].id)) & mask;
    const std::size_t fromHole = (position - hole) & mask;

    if (fromHome >= fromHole) {
      slots_[hole] = slots_[position];
      hole = position;
    }
  }

  slots_[hole].index = kNoOrder;
  --size_;
}

inline std::size_t OrderIndexMap::positionOf(OrderId id) const {
  std::size_t position = homeOf(id);
  while (slots_[position].index != kNoOrder && slots_[position].id != id)
    position = nextOf(position);
  return position;
}

inline void OrderIndexMap::grow() {
  std::vector<Slot> oldSlots(slots_.size() * 2);
  oldSlots.swap(slots_);

  for (const Slot& slot : oldSlots)
    if (slot.index != kNoOrder) slots_[positionOf(slot.id)] = slot;
}

}  // namespace orderbook
