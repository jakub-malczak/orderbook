#include "orderbook/big_endian.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace orderbook {
namespace {

template <typename... Values>
std::array<std::byte, sizeof...(Values)> makeBytes(Values... values) {
  return {static_cast<std::byte>(values)...};
}

TEST(ReadBigEndian, PutsTheFirstByteInTheHighestPosition) {
  const auto bytes = makeBytes(0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08);

  EXPECT_EQ(readBigEndian<std::uint8_t>(bytes), 0x01u);
  EXPECT_EQ(readBigEndian<std::uint16_t>(bytes), 0x0102u);
  EXPECT_EQ(readBigEndian<std::uint32_t>(bytes), 0x0102'0304u);
  EXPECT_EQ(readBigEndian<std::uint64_t>(bytes), 0x0102'0304'0506'0708u);
}

TEST(ReadBigEndian, ReadsBytesWithTheHighestBitSet) {
  const auto bytes = makeBytes(0x81, 0x92, 0xA3, 0xB4, 0xC5, 0xD6, 0xE7, 0xF8);

  EXPECT_EQ(readBigEndian<std::uint8_t>(bytes), 0x81u);
  EXPECT_EQ(readBigEndian<std::uint16_t>(bytes), 0x8192u);
  EXPECT_EQ(readBigEndian<std::uint32_t>(bytes), 0x8192'A3B4u);
  EXPECT_EQ(readBigEndian<std::uint64_t>(bytes), 0x8192'A3B4'C5D6'E7F8u);
}

TEST(ReadBigEndian, KeepsLeadingAndTrailingZeros) {
  EXPECT_EQ(readBigEndian<std::uint32_t>(makeBytes(0x00, 0x0F, 0x69, 0x50)), 1'010'000u);
  EXPECT_EQ(readBigEndian<std::uint32_t>(makeBytes(0x01, 0x00, 0x00, 0x00)), 0x0100'0000u);
}

TEST(ReadBigEndian, ReadsFromAnUnalignedOffset) {
  const auto bytes = makeBytes(0xFF, 0x01, 0x02, 0x03, 0x04, 0xFF);

  EXPECT_EQ(readBigEndian<std::uint32_t>(std::span(bytes).subspan(1)), 0x0102'0304u);
}

}  // namespace
}  // namespace orderbook
