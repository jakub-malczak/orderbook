#include "orderbook/itch.hpp"

#include <format>
#include <stdexcept>

#include "orderbook/big_endian.hpp"

namespace orderbook::itch {

namespace {

// The payload must not be empty.
void requireSize(std::span<const std::byte> payload, std::size_t expected) {
  if (payload.size() != expected)
    throw std::runtime_error(std::format("Message {} has {} bytes instead of {}!",
                                         std::to_integer<char>(payload[0]), payload.size(),
                                         expected));
}

Side parseSide(char side) {
  if (side == 'B') return Side::Buy;
  if (side == 'S') return Side::Sell;
  throw std::runtime_error(std::format("Invalid side {}!", side));
}

// Messages A and F. The size must already be checked.
AddOrder parseAddOrder(std::span<const std::byte> payload) {
  return AddOrder{
      readBigEndian<StockLocate>(payload.subspan(1)), readBigEndian<OrderId>(payload.subspan(11)),
      parseSide(std::to_integer<char>(payload[19])), readBigEndian<Quantity>(payload.subspan(20)),
      readBigEndian<RawPrice>(payload.subspan(32))};
}

// Messages E, C and X. The size must already be checked.
ReduceOrder parseReduceOrder(std::span<const std::byte> payload) {
  return ReduceOrder{readBigEndian<StockLocate>(payload.subspan(1)),
                     readBigEndian<OrderId>(payload.subspan(11)),
                     readBigEndian<Quantity>(payload.subspan(19))};
}

}  // namespace

std::optional<Message> parseMessage(std::span<const std::byte> payload) {
  if (payload.empty()) throw std::runtime_error("Message is empty!");

  switch (std::to_integer<char>(payload[0])) {
    case 'R': {
      requireSize(payload, 39);
      StockDirectory dir = {readBigEndian<StockLocate>(payload.subspan(1)), {}};
      for (std::size_t i = 0; i < 8; ++i) dir.symbol[i] = std::to_integer<char>(payload[i + 11]);
      return dir;
    }
    case 'A':
      requireSize(payload, 36);
      return parseAddOrder(payload);
    case 'F':
      requireSize(payload, 40);
      return parseAddOrder(payload);
    case 'E':
      requireSize(payload, 31);
      return parseReduceOrder(payload);
    case 'C':
      requireSize(payload, 36);
      return parseReduceOrder(payload);
    case 'X':
      requireSize(payload, 23);
      return parseReduceOrder(payload);
    case 'D':
      requireSize(payload, 19);
      return DeleteOrder{readBigEndian<StockLocate>(payload.subspan(1)),
                         readBigEndian<OrderId>(payload.subspan(11))};
    case 'U':
      requireSize(payload, 35);
      return ReplaceOrder{readBigEndian<StockLocate>(payload.subspan(1)),
                          readBigEndian<OrderId>(payload.subspan(11)),
                          readBigEndian<OrderId>(payload.subspan(19)),
                          readBigEndian<Quantity>(payload.subspan(27)),
                          readBigEndian<RawPrice>(payload.subspan(31))};
    default:
      return std::nullopt;
  }
}

std::optional<std::span<const std::byte>> MessageReader::next() {
  std::array<std::byte, 2> size;
  input_.read(reinterpret_cast<char*>(size.data()), size.size());

  if (input_.gcount() == 0) return std::nullopt;
  if (input_.gcount() != size.size())
    throw std::runtime_error("The stream ends inside a message length!");

  const auto length = readBigEndian<std::uint16_t>(size);
  if (length == 0) return std::nullopt;

  buffer_.resize(length);
  input_.read(reinterpret_cast<char*>(buffer_.data()), length);

  if (input_.gcount() != length) throw std::runtime_error("The stream ends inside a message!");

  return buffer_;
}

}  // namespace orderbook::itch
