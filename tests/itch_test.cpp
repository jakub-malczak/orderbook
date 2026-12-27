#include "orderbook/itch.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace orderbook::itch {
namespace {

using Bytes = std::vector<std::byte>;

// The fields every message starts with, followed by the given bytes from offset 11 on.
// The stock locate is 0x0102. Bytes that the parser should skip are 0xEE in all tests.
Bytes makePayload(char type, std::initializer_list<int> fields) {
  Bytes payload = {static_cast<std::byte>(type), std::byte{0x01}, std::byte{0x02}};
  payload.resize(11, std::byte{0xEE});
  for (const int field : fields) payload.push_back(static_cast<std::byte>(field));
  return payload;
}

Bytes stockDirectoryPayload() {
  Bytes payload = makePayload('R', {'A', 'A', 'P', 'L', ' ', ' ', ' ', ' '});
  payload.resize(39, std::byte{0xEE});
  return payload;
}

Bytes addOrderPayload(char side) {
  return makePayload('A', {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,  // id
                           side,                                            //
                           0x21, 0x22, 0x23, 0x24,                          // quantity
                           0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE,  // symbol
                           0x31, 0x32, 0x33, 0x34});                        // price
}

Bytes addOrderWithMpidPayload(char side) {
  Bytes payload = addOrderPayload(side);
  payload[0] = std::byte{'F'};
  payload.resize(40, std::byte{0xEE});
  return payload;
}

// Messages E, C and X differ only in the bytes after the quantity.
Bytes reduceOrderPayload(char type, std::size_t size) {
  Bytes payload = makePayload(type, {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,  // id
                                     0x21, 0x22, 0x23, 0x24});                        // quantity
  payload.resize(size, std::byte{0xEE});
  return payload;
}

Bytes deleteOrderPayload() {
  return makePayload('D', {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18});
}

Bytes replaceOrderPayload() {
  return makePayload('U', {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,  // old id
                           0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,  // new id
                           0x21, 0x22, 0x23, 0x24,                          // quantity
                           0x31, 0x32, 0x33, 0x34});                        // price
}

TEST(ParseMessage, ParsesStockDirectory) {
  const Message expected = StockDirectory{0x0102, {'A', 'A', 'P', 'L', ' ', ' ', ' ', ' '}};

  EXPECT_EQ(parseMessage(stockDirectoryPayload()), expected);
}

TEST(ParseMessage, ParsesAddOrder) {
  const Message buy = AddOrder{0x0102, 0x1112'1314'1516'1718, Side::Buy, 0x2122'2324, 0x3132'3334};
  const Message sell =
      AddOrder{0x0102, 0x1112'1314'1516'1718, Side::Sell, 0x2122'2324, 0x3132'3334};

  EXPECT_EQ(parseMessage(addOrderPayload('B')), buy);
  EXPECT_EQ(parseMessage(addOrderPayload('S')), sell);
  EXPECT_EQ(parseMessage(addOrderWithMpidPayload('B')), buy);
  EXPECT_EQ(parseMessage(addOrderWithMpidPayload('S')), sell);
}

TEST(ParseMessage, ParsesExecutionsAndCancellationsAsReduceOrder) {
  const Message expected = ReduceOrder{0x0102, 0x1112'1314'1516'1718, 0x2122'2324};

  EXPECT_EQ(parseMessage(reduceOrderPayload('E', 31)), expected);
  EXPECT_EQ(parseMessage(reduceOrderPayload('C', 36)), expected);
  EXPECT_EQ(parseMessage(reduceOrderPayload('X', 23)), expected);
}

TEST(ParseMessage, ParsesDeleteOrder) {
  const Message expected = DeleteOrder{0x0102, 0x1112'1314'1516'1718};

  EXPECT_EQ(parseMessage(deleteOrderPayload()), expected);
}

TEST(ParseMessage, ParsesReplaceOrder) {
  const Message expected =
      ReplaceOrder{0x0102, 0x1112'1314'1516'1718, 0x4142'4344'4546'4748, 0x2122'2324, 0x3132'3334};

  EXPECT_EQ(parseMessage(replaceOrderPayload()), expected);
}

TEST(ParseMessage, SkipsOtherMessageTypes) {
  EXPECT_EQ(parseMessage(makePayload('S', {'O'})), std::nullopt);
  EXPECT_EQ(parseMessage(makePayload('a', {})), std::nullopt);
}

TEST(ParseMessage, ThrowsOnEmptyPayload) {
  EXPECT_THROW(parseMessage(Bytes{}), std::runtime_error);
}

TEST(ParseMessage, ThrowsOnWrongSize) {
  const std::array payloads = {
      stockDirectoryPayload(),     addOrderPayload('B'),        addOrderWithMpidPayload('B'),
      reduceOrderPayload('E', 31), reduceOrderPayload('C', 36), reduceOrderPayload('X', 23),
      deleteOrderPayload(),        replaceOrderPayload(),
  };

  for (const Bytes& payload : payloads) {
    SCOPED_TRACE(std::to_integer<char>(payload[0]));

    Bytes tooShort = payload;
    tooShort.pop_back();
    EXPECT_THROW(parseMessage(tooShort), std::runtime_error);

    Bytes tooLong = payload;
    tooLong.push_back(std::byte{0xEE});
    EXPECT_THROW(parseMessage(tooLong), std::runtime_error);

    EXPECT_THROW(parseMessage(Bytes{payload[0]}), std::runtime_error);
  }
}

TEST(ParseMessage, ThrowsOnInvalidSide) {
  EXPECT_THROW(parseMessage(addOrderPayload('b')), std::runtime_error);
  EXPECT_THROW(parseMessage(addOrderWithMpidPayload(' ')), std::runtime_error);
}

std::istringstream makeStream(std::initializer_list<int> bytes) {
  std::string content;
  for (const int byte : bytes) content.push_back(static_cast<char>(byte));
  return std::istringstream(content);
}

// Reads the next message and copies it, because the span is valid only until the next call.
std::optional<Bytes> readNext(MessageReader& reader) {
  const auto payload = reader.next();
  if (!payload) return std::nullopt;
  return Bytes(payload->begin(), payload->end());
}

TEST(MessageReader, ReadsMessagesInOrder) {
  std::istringstream stream = makeStream({0x00, 0x03, 0x11, 0x12, 0x13,  //
                                          0x00, 0x01, 0x21,              //
                                          0x00, 0x02, 0x31, 0x32});
  MessageReader reader(stream);

  EXPECT_EQ(readNext(reader), (Bytes{std::byte{0x11}, std::byte{0x12}, std::byte{0x13}}));
  EXPECT_EQ(readNext(reader), (Bytes{std::byte{0x21}}));
  EXPECT_EQ(readNext(reader), (Bytes{std::byte{0x31}, std::byte{0x32}}));
  EXPECT_EQ(readNext(reader), std::nullopt);
}

TEST(MessageReader, KeepsWhitespaceAndZeroBytes) {
  std::istringstream stream = makeStream({0x00, 0x04, ' ', '\n', 0x00, 0xFF});
  MessageReader reader(stream);

  EXPECT_EQ(readNext(reader),
            (Bytes{std::byte{' '}, std::byte{'\n'}, std::byte{0x00}, std::byte{0xFF}}));
}

TEST(MessageReader, ReadsTheLongestMessage) {
  std::istringstream stream("\xFF\xFF" + std::string(65'535, 'x'));
  MessageReader reader(stream);

  EXPECT_EQ(readNext(reader), Bytes(65'535, std::byte{'x'}));
  EXPECT_EQ(readNext(reader), std::nullopt);
}

TEST(MessageReader, StopsAtTheEndOfTheSession) {
  std::istringstream stream = makeStream({0x00, 0x01, 0x11, 0x00, 0x00});
  MessageReader reader(stream);

  EXPECT_EQ(readNext(reader), (Bytes{std::byte{0x11}}));
  EXPECT_EQ(readNext(reader), std::nullopt);
}

TEST(MessageReader, ReturnsNothingForAnEmptyStream) {
  std::istringstream stream;
  MessageReader reader(stream);

  EXPECT_EQ(readNext(reader), std::nullopt);
  EXPECT_EQ(readNext(reader), std::nullopt);
}

TEST(MessageReader, ThrowsIfTheStreamEndsInsideALength) {
  std::istringstream stream = makeStream({0x00, 0x01, 0x11, 0x00});
  MessageReader reader(stream);

  EXPECT_EQ(readNext(reader), (Bytes{std::byte{0x11}}));
  EXPECT_THROW(reader.next(), std::runtime_error);
}

TEST(MessageReader, ThrowsIfTheStreamEndsInsideAMessage) {
  std::istringstream partialMessage = makeStream({0x00, 0x03, 0x11, 0x12});
  MessageReader partialReader(partialMessage);
  EXPECT_THROW(partialReader.next(), std::runtime_error);

  std::istringstream missingMessage = makeStream({0x00, 0x03});
  MessageReader missingReader(missingMessage);
  EXPECT_THROW(missingReader.next(), std::runtime_error);
}

TEST(MessageReader, ReturnsPayloadsThatCanBeParsed) {
  std::string content;
  for (const Bytes& payload : {addOrderPayload('B'), deleteOrderPayload()}) {
    content.push_back('\0');
    content.push_back(static_cast<char>(payload.size()));
    for (const std::byte byte : payload) content.push_back(std::to_integer<char>(byte));
  }

  std::istringstream stream(content);
  MessageReader reader(stream);

  EXPECT_EQ(parseMessage(reader.next().value()), parseMessage(addOrderPayload('B')));
  EXPECT_EQ(parseMessage(reader.next().value()), parseMessage(deleteOrderPayload()));
  EXPECT_FALSE(reader.next().has_value());
}

}  // namespace
}  // namespace orderbook::itch
