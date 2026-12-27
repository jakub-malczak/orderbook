#include "orderbook/order_book.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <stdexcept>
#include <vector>

namespace orderbook {
namespace {

using Trades = std::vector<Trade>;

TEST(OrderBook, StartsEmpty) {
  const OrderBook book;
  EXPECT_EQ(book.bestBid(), std::nullopt);
  EXPECT_EQ(book.bestAsk(), std::nullopt);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 0u);
  EXPECT_EQ(book.orderCount(), 0u);
}

TEST(AddOrder, RestsWhenBookIsEmpty) {
  OrderBook book;
  EXPECT_TRUE(book.addOrder(1, Side::Buy, 10'000, 40).empty());
  EXPECT_EQ(book.bestBid(), 10'000);
  EXPECT_EQ(book.bestAsk(), std::nullopt);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 40u);
  EXPECT_EQ(book.volumeAt(Side::Sell, 10'000), 0u);
  EXPECT_EQ(book.orderCount(), 1u);
}

TEST(AddOrder, TracksBestPrices) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 9'900, 10);
  book.addOrder(2, Side::Buy, 10'000, 10);
  book.addOrder(3, Side::Buy, 9'800, 10);
  book.addOrder(4, Side::Sell, 10'200, 10);
  book.addOrder(5, Side::Sell, 10'100, 10);
  book.addOrder(6, Side::Sell, 10'300, 10);

  EXPECT_EQ(book.bestBid(), 10'000);
  EXPECT_EQ(book.bestAsk(), 10'100);
  EXPECT_EQ(book.orderCount(), 6u);
}

TEST(AddOrder, SumsVolumeAtOnePrice) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);
  book.addOrder(2, Side::Sell, 10'100, 30);

  EXPECT_EQ(book.volumeAt(Side::Sell, 10'100), 80u);
}

TEST(AddOrder, VolumeCanExceedQuantityRange) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 3'000'000'000);
  book.addOrder(2, Side::Sell, 10'100, 3'000'000'000);

  EXPECT_EQ(book.volumeAt(Side::Sell, 10'100), 6'000'000'000u);
}

TEST(AddOrder, RejectsZeroQuantity) {
  OrderBook book;
  EXPECT_THROW(book.addOrder(1, Side::Buy, 10'000, 0), std::invalid_argument);
  EXPECT_EQ(book.orderCount(), 0u);
}

TEST(AddOrder, RejectsDuplicateRestingId) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 10'000, 10);

  EXPECT_THROW(book.addOrder(1, Side::Sell, 10'000, 10), std::invalid_argument);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 10u);
  EXPECT_EQ(book.orderCount(), 1u);
}

TEST(Matching, FullFillEmptiesTheBook) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);

  EXPECT_EQ(book.addOrder(2, Side::Buy, 10'100, 50), (Trades{{1, 2, 10'100, 50}}));
  EXPECT_EQ(book.bestAsk(), std::nullopt);
  EXPECT_EQ(book.bestBid(), std::nullopt);
  EXPECT_EQ(book.orderCount(), 0u);
}

TEST(Matching, PartiallyFilledRestingOrderStays) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);

  EXPECT_EQ(book.addOrder(2, Side::Buy, 10'100, 20), (Trades{{1, 2, 10'100, 20}}));
  EXPECT_EQ(book.volumeAt(Side::Sell, 10'100), 30u);
  EXPECT_EQ(book.bestBid(), std::nullopt);
  EXPECT_EQ(book.orderCount(), 1u);
}

TEST(Matching, PartiallyFilledOrderKeepsItsPlaceInQueue) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);
  book.addOrder(2, Side::Sell, 10'100, 50);
  book.addOrder(3, Side::Buy, 10'100, 20);

  EXPECT_EQ(book.addOrder(4, Side::Buy, 10'100, 40),
            (Trades{{1, 4, 10'100, 30}, {2, 4, 10'100, 10}}));
}

TEST(Matching, TradesAtRestingPrice) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 10);

  EXPECT_EQ(book.addOrder(2, Side::Buy, 10'500, 10), (Trades{{1, 2, 10'100, 10}}));
}

TEST(Matching, SellTakesHighestBidFirst) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 9'900, 70);
  book.addOrder(2, Side::Buy, 10'000, 40);

  EXPECT_EQ(book.addOrder(3, Side::Sell, 9'900, 60),
            (Trades{{2, 3, 10'000, 40}, {1, 3, 9'900, 20}}));
  EXPECT_EQ(book.bestBid(), 9'900);
  EXPECT_EQ(book.volumeAt(Side::Buy, 9'900), 50u);
  EXPECT_EQ(book.bestAsk(), std::nullopt);
}

TEST(Matching, SweepsLevelThenRestsRemainder) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'200, 100);
  book.addOrder(2, Side::Sell, 10'100, 50);
  book.addOrder(3, Side::Sell, 10'100, 30);
  book.addOrder(4, Side::Buy, 10'000, 40);
  book.addOrder(5, Side::Buy, 9'900, 70);

  EXPECT_EQ(book.addOrder(6, Side::Buy, 10'100, 100),
            (Trades{{2, 6, 10'100, 50}, {3, 6, 10'100, 30}}));
  EXPECT_EQ(book.bestBid(), 10'100);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'100), 20u);
  EXPECT_EQ(book.bestAsk(), 10'200);
  EXPECT_EQ(book.orderCount(), 4u);
}

TEST(IocOrder, FullFill) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);

  EXPECT_EQ(book.addIocOrder(2, Side::Buy, 10'100, 20), (Trades{{1, 2, 10'100, 20}}));
  EXPECT_EQ(book.volumeAt(Side::Sell, 10'100), 30u);
  EXPECT_EQ(book.orderCount(), 1u);
}

TEST(IocOrder, PartialFillDropsRemainder) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);

  EXPECT_EQ(book.addIocOrder(2, Side::Buy, 10'100, 80), (Trades{{1, 2, 10'100, 50}}));
  EXPECT_EQ(book.bestBid(), std::nullopt);
  EXPECT_EQ(book.bestAsk(), std::nullopt);
  EXPECT_EQ(book.orderCount(), 0u);
  EXPECT_FALSE(book.cancelOrder(2));
}

TEST(IocOrder, NoFillLeavesBookUnchanged) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'200, 50);

  EXPECT_TRUE(book.addIocOrder(2, Side::Buy, 10'100, 20).empty());
  EXPECT_EQ(book.bestBid(), std::nullopt);
  EXPECT_EQ(book.volumeAt(Side::Sell, 10'200), 50u);
  EXPECT_EQ(book.orderCount(), 1u);
  EXPECT_FALSE(book.cancelOrder(2));
}

TEST(IocOrder, SellRespectsLimitPrice) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 10'000, 40);
  book.addOrder(2, Side::Buy, 9'900, 70);

  EXPECT_EQ(book.addIocOrder(3, Side::Sell, 10'000, 60), (Trades{{1, 3, 10'000, 40}}));
  EXPECT_EQ(book.bestBid(), 9'900);
  EXPECT_EQ(book.volumeAt(Side::Buy, 9'900), 70u);
  EXPECT_EQ(book.bestAsk(), std::nullopt);
}

TEST(IocOrder, RejectsInvalidOrders) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 10);

  EXPECT_THROW(book.addIocOrder(2, Side::Buy, 10'100, 0), std::invalid_argument);
  EXPECT_THROW(book.addIocOrder(1, Side::Buy, 10'100, 10), std::invalid_argument);
  EXPECT_EQ(book.volumeAt(Side::Sell, 10'100), 10u);
}

TEST(MarketOrder, BuySweepsLevelsFromLowestAsk) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'300, 50);
  book.addOrder(2, Side::Sell, 10'100, 50);
  book.addOrder(3, Side::Sell, 10'200, 50);

  EXPECT_EQ(book.addMarketOrder(4, Side::Buy, 120),
            (Trades{{2, 4, 10'100, 50}, {3, 4, 10'200, 50}, {1, 4, 10'300, 20}}));
  EXPECT_EQ(book.bestAsk(), 10'300);
  EXPECT_EQ(book.volumeAt(Side::Sell, 10'300), 30u);
}

TEST(MarketOrder, SellSweepsLevelsFromHighestBid) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 9'900, 50);
  book.addOrder(2, Side::Buy, 10'000, 50);

  EXPECT_EQ(book.addMarketOrder(3, Side::Sell, 70),
            (Trades{{2, 3, 10'000, 50}, {1, 3, 9'900, 20}}));
  EXPECT_EQ(book.bestBid(), 9'900);
  EXPECT_EQ(book.volumeAt(Side::Buy, 9'900), 30u);
}

TEST(MarketOrder, LargerThanBookDropsRemainder) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);

  EXPECT_EQ(book.addMarketOrder(2, Side::Buy, 80), (Trades{{1, 2, 10'100, 50}}));
  EXPECT_EQ(book.bestBid(), std::nullopt);
  EXPECT_EQ(book.bestAsk(), std::nullopt);
  EXPECT_EQ(book.orderCount(), 0u);
  EXPECT_FALSE(book.cancelOrder(2));
}

TEST(MarketOrder, EmptyOppositeSideReturnsNoTrades) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 10'000, 40);

  EXPECT_TRUE(book.addMarketOrder(2, Side::Buy, 10).empty());
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 40u);
  EXPECT_EQ(book.orderCount(), 1u);
}

TEST(MarketOrder, RejectsInvalidOrders) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 10);

  EXPECT_THROW(book.addMarketOrder(2, Side::Buy, 0), std::invalid_argument);
  EXPECT_THROW(book.addMarketOrder(1, Side::Buy, 10), std::invalid_argument);
  EXPECT_EQ(book.volumeAt(Side::Sell, 10'100), 10u);
}

TEST(CancelOrder, UnknownIdReturnsFalse) {
  OrderBook book;
  EXPECT_FALSE(book.cancelOrder(42));
}

TEST(CancelOrder, RemovesOrderAndEmptyLevel) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 10'000, 10);
  book.addOrder(2, Side::Buy, 9'900, 10);

  EXPECT_TRUE(book.cancelOrder(1));
  EXPECT_EQ(book.bestBid(), 9'900);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 0u);
  EXPECT_EQ(book.orderCount(), 1u);
  EXPECT_FALSE(book.cancelOrder(1));
}

TEST(CancelOrder, MiddleOfQueueKeepsTimePriority) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 10);
  book.addOrder(2, Side::Sell, 10'100, 10);
  book.addOrder(3, Side::Sell, 10'100, 10);

  EXPECT_TRUE(book.cancelOrder(2));
  EXPECT_EQ(book.addOrder(4, Side::Buy, 10'100, 20),
            (Trades{{1, 4, 10'100, 10}, {3, 4, 10'100, 10}}));
}

TEST(CancelOrder, FilledOrderCannotBeCancelled) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 10);
  book.addOrder(2, Side::Buy, 10'100, 10);

  EXPECT_FALSE(book.cancelOrder(1));
  EXPECT_FALSE(book.cancelOrder(2));
}

TEST(CancelOrder, PartiallyFilledOrderCanBeCancelled) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);
  book.addOrder(2, Side::Buy, 10'100, 20);

  EXPECT_TRUE(book.cancelOrder(1));
  EXPECT_EQ(book.bestAsk(), std::nullopt);
  EXPECT_EQ(book.orderCount(), 0u);
}

TEST(ReduceOrder, UnknownIdReturnsFalse) {
  OrderBook book;
  EXPECT_FALSE(book.reduceOrder(42, 10));
}

TEST(ReduceOrder, LowersVolume) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 10'000, 50);

  EXPECT_TRUE(book.reduceOrder(1, 20));
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 30u);
  EXPECT_EQ(book.orderCount(), 1u);
}

TEST(ReduceOrder, KeepsPlaceInQueue) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 50);
  book.addOrder(2, Side::Sell, 10'100, 50);

  EXPECT_TRUE(book.reduceOrder(1, 20));
  EXPECT_EQ(book.addOrder(3, Side::Buy, 10'100, 40),
            (Trades{{1, 3, 10'100, 30}, {2, 3, 10'100, 10}}));
}

TEST(ReduceOrder, RemovesOrderWhenNothingIsLeft) {
  for (const Quantity quantity : {50u, 51u}) {
    OrderBook book;
    book.addOrder(1, Side::Buy, 10'000, 50);
    book.addOrder(2, Side::Buy, 9'900, 10);

    EXPECT_TRUE(book.reduceOrder(1, quantity));
    EXPECT_EQ(book.bestBid(), 9'900);
    EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 0u);
    EXPECT_EQ(book.orderCount(), 1u);
    EXPECT_FALSE(book.cancelOrder(1));
  }
}

TEST(ReplaceOrder, MovesOrderToNewPrice) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 10'000, 50);

  EXPECT_TRUE(book.replaceOrder(1, 2, 9'900, 30).empty());
  EXPECT_EQ(book.bestBid(), 9'900);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 0u);
  EXPECT_EQ(book.volumeAt(Side::Buy, 9'900), 30u);
  EXPECT_FALSE(book.cancelOrder(1));
  EXPECT_TRUE(book.cancelOrder(2));
}

TEST(ReplaceOrder, GoesToEndOfQueue) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 10);
  book.addOrder(2, Side::Sell, 10'100, 10);

  EXPECT_TRUE(book.replaceOrder(1, 3, 10'100, 10).empty());
  EXPECT_EQ(book.addOrder(4, Side::Buy, 10'100, 20),
            (Trades{{2, 4, 10'100, 10}, {3, 4, 10'100, 10}}));
}

TEST(ReplaceOrder, MatchesAtNewPrice) {
  OrderBook book;
  book.addOrder(1, Side::Sell, 10'100, 20);
  book.addOrder(2, Side::Buy, 10'000, 50);

  EXPECT_EQ(book.replaceOrder(2, 3, 10'100, 50), (Trades{{1, 3, 10'100, 20}}));
  EXPECT_EQ(book.bestAsk(), std::nullopt);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'100), 30u);
  EXPECT_EQ(book.orderCount(), 1u);
}

TEST(ReplaceOrder, RejectsInvalidOrders) {
  OrderBook book;
  book.addOrder(1, Side::Buy, 10'000, 10);
  book.addOrder(2, Side::Buy, 9'900, 20);

  EXPECT_THROW(book.replaceOrder(42, 3, 10'000, 10), std::invalid_argument);
  EXPECT_THROW(book.replaceOrder(1, 3, 10'000, 0), std::invalid_argument);
  EXPECT_THROW(book.replaceOrder(1, 2, 10'000, 10), std::invalid_argument);
  EXPECT_EQ(book.volumeAt(Side::Buy, 10'000), 10u);
  EXPECT_EQ(book.volumeAt(Side::Buy, 9'900), 20u);
  EXPECT_EQ(book.orderCount(), 2u);
}

}  // namespace
}  // namespace orderbook
