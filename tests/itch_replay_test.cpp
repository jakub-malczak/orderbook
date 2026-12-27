#include "itch_replay.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace orderbook::replay {
namespace {

std::string bigEndian(std::uint64_t value, int size) {
  std::string bytes;
  for (int i = size - 1; i >= 0; --i) bytes.push_back(static_cast<char>(value >> (8 * i)));
  return bytes;
}

// A message with its length in front. The fields start at offset 11.
std::string makeMessage(char type, std::uint16_t stockLocate, const std::string& fields,
                        std::size_t size) {
  std::string payload = type + bigEndian(stockLocate, 2) + std::string(8, '\0') + fields;
  payload.resize(size, '\0');
  return bigEndian(size, 2) + payload;
}

std::string stockDirectory(std::uint16_t stockLocate, const std::string& paddedSymbol) {
  return makeMessage('R', stockLocate, paddedSymbol, 39);
}

std::string addOrder(std::uint16_t stockLocate, OrderId id, char side, Quantity quantity,
                     std::uint32_t price) {
  const std::string fields =
      bigEndian(id, 8) + side + bigEndian(quantity, 4) + std::string(8, ' ') + bigEndian(price, 4);
  return makeMessage('A', stockLocate, fields, 36);
}

std::string cancelShares(std::uint16_t stockLocate, OrderId id, Quantity quantity) {
  return makeMessage('X', stockLocate, bigEndian(id, 8) + bigEndian(quantity, 4), 23);
}

std::string deleteOrder(std::uint16_t stockLocate, OrderId id) {
  return makeMessage('D', stockLocate, bigEndian(id, 8), 19);
}

std::string replaceOrder(std::uint16_t stockLocate, OrderId oldId, OrderId newId, Quantity quantity,
                         std::uint32_t price) {
  const std::string fields =
      bigEndian(oldId, 8) + bigEndian(newId, 8) + bigEndian(quantity, 4) + bigEndian(price, 4);
  return makeMessage('U', stockLocate, fields, 35);
}

StockCommands loadStockFrom(const std::string& content, const std::string& symbol) {
  std::istringstream stream(content);
  return loadStock(stream, symbol);
}

Command add(OrderId id, Side side, Price price, Quantity quantity) {
  return {
      .id = id, .price = price, .quantity = quantity, .operation = Operation::Add, .side = side};
}

Command reduce(OrderId id, Quantity quantity) {
  return {.id = id, .quantity = quantity, .operation = Operation::Reduce};
}

Command remove(OrderId id) { return {.id = id, .operation = Operation::Delete}; }

Command replace(OrderId oldId, OrderId newId, Price price, Quantity quantity) {
  return {.id = oldId,
          .newId = newId,
          .price = price,
          .quantity = quantity,
          .operation = Operation::Replace};
}

TEST(LoadStock, ConvertsMessagesInOrder) {
  const std::string content = stockDirectory(7, "AAPL    ") +         //
                              addOrder(7, 1, 'B', 100, 1'010'000) +   //
                              addOrder(7, 2, 'S', 50, 1'010'100) +    //
                              cancelShares(7, 1, 30) +                //
                              replaceOrder(7, 1, 3, 60, 1'009'900) +  //
                              deleteOrder(7, 2);

  const std::vector<Command> expected = {
      add(1, Side::Buy, 10'100, 100),
      add(2, Side::Sell, 10'101, 50),
      reduce(1, 30),
      replace(1, 3, 10'099, 60),
      remove(2),
  };

  const StockCommands stock = loadStockFrom(content, "AAPL");
  EXPECT_EQ(stock.commands, expected);
  EXPECT_EQ(stock.unevenPrices, 0u);
}

TEST(LoadStock, SkipsOtherStocks) {
  const std::string content = stockDirectory(1, "AAP     ") +         //
                              stockDirectory(2, "AAPL    ") +         //
                              stockDirectory(3, "AAPLW   ") +         //
                              addOrder(1, 10, 'B', 100, 10'050) +     //
                              addOrder(2, 20, 'B', 100, 10'000) +     //
                              addOrder(3, 30, 'B', 100, 10'000) +     //
                              cancelShares(1, 10, 1) +                //
                              replaceOrder(3, 30, 31, 100, 10'050) +  //
                              deleteOrder(1, 10);

  const StockCommands stock = loadStockFrom(content, "AAPL");
  EXPECT_EQ(stock.commands, (std::vector<Command>{add(20, Side::Buy, 100, 100)}));
  EXPECT_EQ(stock.unevenPrices, 0u);
}

TEST(LoadStock, CountsPricesThatAreNotWholeCents) {
  const std::string content = stockDirectory(1, "AAPL    ") +     //
                              addOrder(1, 1, 'B', 100, 10'050) +  //
                              addOrder(1, 2, 'B', 100, 10'100) +  //
                              replaceOrder(1, 2, 3, 100, 10'199);

  EXPECT_EQ(loadStockFrom(content, "AAPL").unevenPrices, 2u);
}

TEST(LoadStock, ThrowsIfTheSymbolIsNotInTheStream) {
  EXPECT_THROW(loadStockFrom(stockDirectory(1, "AAPL    "), "MSFT"), std::runtime_error);
  EXPECT_THROW(loadStockFrom("", "AAPL"), std::runtime_error);
}

TEST(LoadStock, ThrowsOnInvalidSymbol) {
  EXPECT_THROW(loadStockFrom("", ""), std::invalid_argument);
  EXPECT_THROW(loadStockFrom("", "TOOLONGXX"), std::invalid_argument);
}

TEST(Replay, AppliesEveryOperation) {
  const std::vector<Command> commands = {
      add(1, Side::Buy, 100, 50), add(2, Side::Sell, 105, 40),
      add(3, Side::Buy, 99, 10),  reduce(1, 20),
      replace(2, 4, 104, 15),     remove(3),
  };

  OrderBook book;
  const ReplayResult result = replay(book, commands);

  EXPECT_EQ(result.trades, 0u);
  EXPECT_EQ(result.missingOrders, 0u);
  EXPECT_EQ(book.orderCount(), 2u);
  EXPECT_EQ(book.volumeAt(Side::Buy, 100), 30u);
  EXPECT_EQ(book.volumeAt(Side::Sell, 104), 15u);
}

TEST(Replay, CountsTrades) {
  const std::vector<Command> commands = {
      add(1, Side::Buy, 101, 5),  add(2, Side::Buy, 100, 5), add(3, Side::Sell, 100, 10),
      add(4, Side::Sell, 110, 5), add(5, Side::Buy, 100, 5), replace(4, 6, 100, 5),
  };

  OrderBook book;
  const ReplayResult result = replay(book, commands);

  EXPECT_EQ(result.trades, 3u);
  EXPECT_EQ(result.missingOrders, 0u);
  EXPECT_EQ(book.orderCount(), 0u);
}

TEST(Replay, CountsMissingOrdersAndContinues) {
  const std::vector<Command> commands = {
      reduce(9, 1),
      remove(9),
      replace(9, 10, 100, 5),
      add(1, Side::Buy, 100, 5),
  };

  OrderBook book;
  const ReplayResult result = replay(book, commands);

  EXPECT_EQ(result.trades, 0u);
  EXPECT_EQ(result.missingOrders, 3u);
  EXPECT_EQ(book.orderCount(), 1u);
}

}  // namespace
}  // namespace orderbook::replay
