#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>

namespace orderbook {

// Reads the first sizeof(T) bytes. The span must have at least that many.
template <std::unsigned_integral T>
T readBigEndian(std::span<const std::byte> bytes) {
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i)
    value = (value << 8) + std::to_integer<std::uint64_t>(bytes[i]);
  return static_cast<T>(value);
}

}  // namespace orderbook
