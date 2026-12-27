#include "orderbook/order_index_map.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <random>
#include <unordered_map>
#include <vector>

namespace orderbook {
namespace {

TEST(OrderIndexMap, StartsEmpty) {
  const OrderIndexMap map;

  EXPECT_EQ(map.size(), 0u);
  EXPECT_EQ(map.find(0), kNoOrder);
  EXPECT_EQ(map.find(1), kNoOrder);
}

TEST(OrderIndexMap, FindsInsertedIds) {
  OrderIndexMap map;
  map.insert(1, 10);
  map.insert(2, 20);

  EXPECT_EQ(map.find(1), 10u);
  EXPECT_EQ(map.find(2), 20u);
  EXPECT_EQ(map.find(3), kNoOrder);
  EXPECT_EQ(map.size(), 2u);
}

TEST(OrderIndexMap, AcceptsExtremeIds) {
  constexpr OrderId highest = std::numeric_limits<OrderId>::max();

  OrderIndexMap map;
  map.insert(0, 10);
  map.insert(highest, 20);

  EXPECT_EQ(map.find(0), 10u);
  EXPECT_EQ(map.find(highest), 20u);

  map.erase(0);

  EXPECT_EQ(map.find(0), kNoOrder);
  EXPECT_EQ(map.find(highest), 20u);
}

TEST(OrderIndexMap, ErasedIdCanBeInsertedAgain) {
  OrderIndexMap map;
  map.insert(1, 10);

  map.erase(1);
  EXPECT_EQ(map.find(1), kNoOrder);
  EXPECT_EQ(map.size(), 0u);

  map.insert(1, 20);
  EXPECT_EQ(map.find(1), 20u);
  EXPECT_EQ(map.size(), 1u);
}

TEST(OrderIndexMap, KeepsAllIdsWhenGrowing) {
  constexpr OrderIndex count = 10'000;

  OrderIndexMap map;
  for (OrderIndex i = 0; i < count; ++i) map.insert(i, i + 1);

  EXPECT_EQ(map.size(), count);
  for (OrderIndex i = 0; i < count; ++i) ASSERT_EQ(map.find(i), i + 1);
}

// Checks every id after each operation, so an entry lost by erase is noticed at once.
void expectMatchesUnorderedMap(std::uint32_t seed, std::size_t idCount, OrderIndex operations) {
  std::mt19937_64 rng(seed);
  std::vector<OrderId> ids(idCount);
  std::ranges::generate(ids, std::ref(rng));

  OrderIndexMap map;
  std::unordered_map<OrderId, OrderIndex> expected;

  for (OrderIndex i = 0; i < operations; ++i) {
    const OrderId id = ids[rng() % ids.size()];

    if (expected.contains(id)) {
      map.erase(id);
      expected.erase(id);
    } else {
      map.insert(id, i);
      expected[id] = i;
    }

    ASSERT_EQ(map.size(), expected.size()) << "after operation " << i;

    for (const OrderId other : ids) {
      const auto it = expected.find(other);
      ASSERT_EQ(map.find(other), it == expected.end() ? kNoOrder : it->second)
          << "id " << other << " after operation " << i;
    }
  }
}

// Few ids keep the table small, so runs of colliding ids often wrap around its end. Every seed
// uses different ids, which start in different slots.
TEST(OrderIndexMap, RandomOperationsMatchUnorderedMap) {
  for (const std::size_t idCount : {10u, 30u, 200u}) {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
      SCOPED_TRACE(testing::Message() << idCount << " ids, seed " << seed);
      expectMatchesUnorderedMap(seed, idCount, 1'000);
      if (HasFatalFailure()) return;
    }
  }
}

}  // namespace
}  // namespace orderbook
