#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "orderbook/types.hpp"

// Parser for NASDAQ TotalView-ITCH 5.0 files.
namespace orderbook::itch {

// Identifies a stock within one day.
using StockLocate = std::uint16_t;

// Price with 4 implied decimal places (101.00 -> 1'010'000), not in ticks.
using RawPrice = std::uint32_t;

// Message R.
struct StockDirectory {
  StockLocate stockLocate;
  std::array<char, 8> symbol;  // padded with spaces on the right

  bool operator==(const StockDirectory&) const = default;
};

// Messages A and F.
struct AddOrder {
  StockLocate stockLocate;
  OrderId id;
  Side side;
  Quantity quantity;
  RawPrice price;

  bool operator==(const AddOrder&) const = default;
};

// Messages E, C and X: an execution or a partial cancellation.
struct ReduceOrder {
  StockLocate stockLocate;
  OrderId id;
  Quantity quantity;  // the number of shares removed

  bool operator==(const ReduceOrder&) const = default;
};

// Message D.
struct DeleteOrder {
  StockLocate stockLocate;
  OrderId id;

  bool operator==(const DeleteOrder&) const = default;
};

// Message U.
struct ReplaceOrder {
  StockLocate stockLocate;
  OrderId oldId;
  OrderId newId;
  Quantity quantity;
  RawPrice price;

  bool operator==(const ReplaceOrder&) const = default;
};

using Message = std::variant<StockDirectory, AddOrder, ReduceOrder, DeleteOrder, ReplaceOrder>;

// Returns std::nullopt for message types that the order book does not need.
// Throws std::runtime_error if the payload is empty, or if a known message has a wrong length or
// an invalid side.
std::optional<Message> parseMessage(std::span<const std::byte> payload);

// Splits a BinaryFILE stream into messages. Each one is preceded by its length in 2 bytes.
class MessageReader {
public:
  // The stream must outlive the reader.
  explicit MessageReader(std::istream& input) : input_(input) {}

  // Returns the payload of the next message, valid until the next call, or std::nullopt at the end
  // of the session. Throws std::runtime_error if the stream ends inside a message.
  std::optional<std::span<const std::byte>> next();

private:
  std::istream& input_;
  std::vector<std::byte> buffer_;
};

}  // namespace orderbook::itch
