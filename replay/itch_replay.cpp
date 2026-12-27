#include "itch_replay.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <stdexcept>
#include <variant>

#include "orderbook/itch.hpp"

namespace orderbook::replay {

namespace {

constexpr itch::RawPrice kRawPricePerCent = 100;

bool isWholeCents(itch::RawPrice price) { return price % kRawPricePerCent == 0; }

Price toCents(itch::RawPrice price) { return static_cast<Price>(price / kRawPricePerCent); }

Command toCommand(const itch::AddOrder& message) {
  return {.id = message.id,
          .price = toCents(message.price),
          .quantity = message.quantity,
          .operation = Operation::Add,
          .side = message.side};
}

Command toCommand(const itch::ReduceOrder& message) {
  return {.id = message.id, .quantity = message.quantity, .operation = Operation::Reduce};
}

Command toCommand(const itch::DeleteOrder& message) {
  return {.id = message.id, .operation = Operation::Delete};
}

Command toCommand(const itch::ReplaceOrder& message) {
  return {.id = message.oldId,
          .newId = message.newId,
          .price = toCents(message.price),
          .quantity = message.quantity,
          .operation = Operation::Replace};
}

std::array<char, 8> padSymbol(std::string_view symbol) {
  std::array<char, 8> padded;
  if (symbol.empty() || symbol.size() > padded.size())
    throw std::invalid_argument(std::format("Invalid symbol \"{}\"!", symbol));

  padded.fill(' ');
  std::ranges::copy(symbol, padded.begin());
  return padded;
}

}  // namespace

StockCommands loadStock(std::istream& input, std::string_view symbol) {
  const auto paddedSymbol = padSymbol(symbol);
  itch::MessageReader reader(input);
  StockCommands result;
  std::optional<itch::StockLocate> locate;

  while (const auto payload = reader.next()) {
    const auto message = itch::parseMessage(*payload);
    if (!message) continue;

    if (const auto* directory = std::get_if<itch::StockDirectory>(&*message)) {
      if (directory->symbol == paddedSymbol) locate = directory->stockLocate;
    } else if (const auto* add = std::get_if<itch::AddOrder>(&*message)) {
      if (add->stockLocate != locate) continue;
      if (!isWholeCents(add->price)) ++result.unevenPrices;
      result.commands.push_back(toCommand(*add));
    } else if (const auto* reduce = std::get_if<itch::ReduceOrder>(&*message)) {
      if (reduce->stockLocate == locate) result.commands.push_back(toCommand(*reduce));
    } else if (const auto* remove = std::get_if<itch::DeleteOrder>(&*message)) {
      if (remove->stockLocate == locate) result.commands.push_back(toCommand(*remove));
    } else if (const auto* replace = std::get_if<itch::ReplaceOrder>(&*message)) {
      if (replace->stockLocate != locate) continue;
      if (!isWholeCents(replace->price)) ++result.unevenPrices;
      result.commands.push_back(toCommand(*replace));
    }
  }

  if (!locate) throw std::runtime_error(std::format("Symbol {} not found!", symbol));

  return result;
}

ReplayResult replay(OrderBook& book, std::span<const Command> commands) {
  ReplayResult result;
  for (const auto& command : commands) {
    switch (command.operation) {
      case Operation::Add:
        result.trades +=
            book.addOrder(command.id, command.side, command.price, command.quantity).size();
        break;
      case Operation::Reduce:
        if (!book.reduceOrder(command.id, command.quantity)) ++result.missingOrders;
        break;
      case Operation::Delete:
        if (!book.cancelOrder(command.id)) ++result.missingOrders;
        break;
      case Operation::Replace:
        try {
          result.trades +=
              book.replaceOrder(command.id, command.newId, command.price, command.quantity).size();
        } catch (const std::invalid_argument&) {
          ++result.missingOrders;
        }
        break;
    }
  }
  return result;
}

}  // namespace orderbook::replay
