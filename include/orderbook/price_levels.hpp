#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <type_traits>
#include <vector>

#include "orderbook/level.hpp"
#include "orderbook/types.hpp"

namespace orderbook {

// Price levels of one side of the book. Prices inside the window are stored in an array,
// all others in a map, so every price works and the window only affects speed.
template <Side S>
class PriceLevels {
public:
  // The window covers prices [minPrice, minPrice + size). With size 0 only the map is used.
  explicit PriceLevels(Price minPrice = 0, std::size_t size = 0)
      : minPrice_(minPrice), window_(size), bestIndex_(size) {}

  // Highest price for bids, lowest for asks. Empty if there are no orders.
  std::optional<Price> bestPrice() const;

  // Returns nullptr if there are no orders at this price.
  Level* find(Price price);
  const Level* find(Price price) const;

  // The caller must add an order to the returned level right away.
  Level& getOrCreate(Price price);

  // Call after unlinking the last order at this price.
  void erase(Price price);

private:
  using Better = std::conditional_t<S == Side::Buy, std::greater<>, std::less<>>;

  // Distance from the start of the window. Requires price >= minPrice_.
  // Subtracts unsigned values, because the signed difference could overflow.
  std::uint64_t offsetOf(Price price) const {
    return static_cast<std::uint64_t>(price) - static_cast<std::uint64_t>(minPrice_);
  }

  bool inWindow(Price price) const {
    return price >= minPrice_ && offsetOf(price) < window_.size();
  }

  // Both require a position inside the window. A lower index is a better price on both sides.
  std::size_t indexOf(Price price) const {
    if constexpr (S == Side::Buy)
      return window_.size() - 1 - offsetOf(price);
    else
      return offsetOf(price);
  }

  Price priceAt(std::size_t index) const {
    if constexpr (S == Side::Buy)
      return minPrice_ + static_cast<Price>(window_.size() - 1 - index);
    else
      return minPrice_ + static_cast<Price>(index);
  }

  Price minPrice_;
  std::vector<Level> window_;
  std::size_t bestIndex_;  // window_.size() if the window has no orders
  std::map<Price, Level, Better> outside_;
};

template <Side S>
std::optional<Price> PriceLevels<S>::bestPrice() const {
  if (outside_.empty() && bestIndex_ == window_.size()) return std::nullopt;

  if (outside_.empty()) return priceAt(bestIndex_);

  if (bestIndex_ == window_.size()) return outside_.begin()->first;

  Price a = priceAt(bestIndex_);
  Price b = outside_.begin()->first;
  return Better{}(a, b) ? a : b;
}

template <Side S>
Level* PriceLevels<S>::find(Price price) {
  if (inWindow(price)) {
    Level* level = &window_[indexOf(price)];
    return level->empty() ? nullptr : level;
  }

  const auto it = outside_.find(price);
  return it == outside_.end() ? nullptr : &it->second;
}

template <Side S>
const Level* PriceLevels<S>::find(Price price) const {
  if (inWindow(price)) {
    const Level* level = &window_[indexOf(price)];
    return level->empty() ? nullptr : level;
  }

  const auto it = outside_.find(price);
  return it == outside_.end() ? nullptr : &it->second;
}

template <Side S>
Level& PriceLevels<S>::getOrCreate(Price price) {
  if (inWindow(price)) {
    const std::size_t idx = indexOf(price);
    if (idx < bestIndex_) bestIndex_ = idx;
    return window_[idx];
  }

  return outside_[price];
}

template <Side S>
void PriceLevels<S>::erase(Price price) {
  if (inWindow(price)) {
    while (bestIndex_ < window_.size() && window_[bestIndex_].empty()) ++bestIndex_;
    return;
  }

  outside_.erase(price);
}

}  // namespace orderbook
