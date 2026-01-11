#include <gtest/gtest.h>
#include "orderbook.h"
#include <memory>
#include <vector>

class OrderBookTest : public ::testing::Test {
protected:
    void SetUp() override {
        book = std::make_unique<OrderBook>("TEST");
        fills.clear();
    }
    
    std::unique_ptr<OrderBook> book;
    std::vector<std::tuple<std::string, double, double, double>> fills;
    
    void recordFill(const std::string& symbol, double price, double qty, double side) {
        fills.emplace_back(symbol, price, qty, side);
    }
    
    FillCallback getFillCallback() {
        return [this](const std::string& s, double p, double q, double sd) {
            recordFill(s, p, q, sd);
        };
    }
    
    std::shared_ptr<Order> createLimitOrder(Order::OrderID id, Side side, double price, double qty) {
        return std::make_shared<Order>(id, side, OrderType::LIMIT, "TEST", price, qty);
    }
    
    std::shared_ptr<Order> createMarketOrder(Order::OrderID id, Side side, double qty) {
        return std::make_shared<Order>(id, side, OrderType::MARKET, "TEST", 0.0, qty);
    }
};

//=============================================================================
// Construction Tests
//=============================================================================

TEST_F(OrderBookTest, ConstructWithSymbol) {
    OrderBook ob("AAPL");
    
    EXPECT_EQ(ob.getSymbol(), "AAPL");
    EXPECT_EQ(ob.getTotalOrderCount(), 0u);
}

TEST_F(OrderBookTest, EmptyBookHasNoBestBidAsk) {
    EXPECT_DOUBLE_EQ(book->getBestBid(), 0.0);
    EXPECT_DOUBLE_EQ(book->getBestAsk(), std::numeric_limits<double>::max());
    EXPECT_DOUBLE_EQ(book->getSpread(), 0.0);
    EXPECT_DOUBLE_EQ(book->getMidPrice(), 0.0);
}

//=============================================================================
// Add Order Tests
//=============================================================================

TEST_F(OrderBookTest, AddBuyOrder) {
    auto order = createLimitOrder(1, Side::BUY, 100.00, 50);
    
    bool result = book->addOrder(order, nullptr);
    
    EXPECT_TRUE(result);
    EXPECT_DOUBLE_EQ(book->getBestBid(), 100.00);
    EXPECT_EQ(book->getTotalOrderCount(), 1u);
}

TEST_F(OrderBookTest, AddSellOrder) {
    auto order = createLimitOrder(1, Side::SELL, 100.00, 50);
    
    bool result = book->addOrder(order, nullptr);
    
    EXPECT_TRUE(result);
    EXPECT_DOUBLE_EQ(book->getBestAsk(), 100.00);
}

TEST_F(OrderBookTest, AddMultipleBuyOrders) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::BUY, 99.00, 100), nullptr);
    book->addOrder(createLimitOrder(3, Side::BUY, 101.00, 75), nullptr);
    
    // Best bid should be the highest
    EXPECT_DOUBLE_EQ(book->getBestBid(), 101.00);
    EXPECT_EQ(book->getTotalOrderCount(), 3u);
    EXPECT_EQ(book->getDepth(Side::BUY), 3u);
}

TEST_F(OrderBookTest, AddMultipleSellOrders) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 101.00, 100), nullptr);
    book->addOrder(createLimitOrder(3, Side::SELL, 99.00, 75), nullptr);
    
    // Best ask should be the lowest
    EXPECT_DOUBLE_EQ(book->getBestAsk(), 99.00);
    EXPECT_EQ(book->getDepth(Side::SELL), 3u);
}

TEST_F(OrderBookTest, RejectDuplicateOrderID) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    
    auto duplicate = createLimitOrder(1, Side::SELL, 105.00, 25);
    bool result = book->addOrder(duplicate, nullptr);
    
    EXPECT_FALSE(result);
    EXPECT_EQ(book->getTotalOrderCount(), 1u);
}

TEST_F(OrderBookTest, RejectInactiveOrder) {
    auto order = createLimitOrder(1, Side::BUY, 100.00, 50);
    order->deactivate();
    
    bool result = book->addOrder(order, nullptr);
    
    EXPECT_FALSE(result);
    EXPECT_EQ(book->getTotalOrderCount(), 0u);
}

//=============================================================================
// Cancel Order Tests
//=============================================================================

TEST_F(OrderBookTest, CancelExistingOrder) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::BUY, 99.00, 100), nullptr);
    
    bool result = book->cancelOrder(1);
    
    EXPECT_TRUE(result);
    EXPECT_EQ(book->getTotalOrderCount(), 1u);
    EXPECT_DOUBLE_EQ(book->getBestBid(), 99.00);
}

TEST_F(OrderBookTest, CancelNonexistentOrder) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    
    bool result = book->cancelOrder(999);
    
    EXPECT_FALSE(result);
    EXPECT_EQ(book->getTotalOrderCount(), 1u);
}

TEST_F(OrderBookTest, CancelUpdatesStatistics) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    book->cancelOrder(1);
    
    EXPECT_EQ(book->getStats().totalCancels, 1u);
}

//=============================================================================
// Spread and Mid Price Tests
//=============================================================================

TEST_F(OrderBookTest, SpreadCalculation) {
    book->addOrder(createLimitOrder(1, Side::BUY, 99.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 101.00, 50), nullptr);
    
    EXPECT_DOUBLE_EQ(book->getSpread(), 2.00);
}

TEST_F(OrderBookTest, MidPriceCalculation) {
    book->addOrder(createLimitOrder(1, Side::BUY, 99.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 101.00, 50), nullptr);
    
    EXPECT_DOUBLE_EQ(book->getMidPrice(), 100.00);
}

//=============================================================================
// Get Order Tests
//=============================================================================

TEST_F(OrderBookTest, GetExistingOrder) {
    auto order = createLimitOrder(1, Side::BUY, 100.00, 50);
    book->addOrder(order, nullptr);
    
    auto retrieved = book->getOrder(1);
    
    EXPECT_NE(retrieved, nullptr);
    EXPECT_EQ(retrieved->getID(), 1u);
}

TEST_F(OrderBookTest, GetNonexistentOrder) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    
    auto retrieved = book->getOrder(999);
    
    EXPECT_EQ(retrieved, nullptr);
}

//=============================================================================
// Volume Tests
//=============================================================================

TEST_F(OrderBookTest, BestBidVolume) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::BUY, 100.00, 75), nullptr);
    book->addOrder(createLimitOrder(3, Side::BUY, 99.00, 100), nullptr);
    
    EXPECT_DOUBLE_EQ(book->getBestBidVolume(), 125); // 50 + 75 at price 100
}

TEST_F(OrderBookTest, BestAskVolume) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 100.00, 25), nullptr);
    
    EXPECT_DOUBLE_EQ(book->getBestAskVolume(), 75);
}

//=============================================================================
// Snapshot Tests
//=============================================================================

TEST_F(OrderBookTest, SnapshotContainsCorrectData) {
    book->addOrder(createLimitOrder(1, Side::BUY, 99.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::BUY, 98.00, 100), nullptr);
    book->addOrder(createLimitOrder(3, Side::SELL, 101.00, 75), nullptr);
    book->addOrder(createLimitOrder(4, Side::SELL, 102.00, 25), nullptr);
    
    auto snapshot = book->getSnapshot(10);
    
    EXPECT_EQ(snapshot.symbol, "TEST");
    EXPECT_EQ(snapshot.bids.size(), 2u);
    EXPECT_EQ(snapshot.asks.size(), 2u);
    EXPECT_DOUBLE_EQ(snapshot.bestBid, 99.00);
    EXPECT_DOUBLE_EQ(snapshot.bestAsk, 101.00);
    EXPECT_DOUBLE_EQ(snapshot.spread, 2.00);
}

TEST_F(OrderBookTest, SnapshotLimitsLevels) {
    // Add many levels
    for (int i = 0; i < 20; i++) {
        book->addOrder(createLimitOrder(i + 1, Side::BUY, 100.0 - i, 50), nullptr);
    }
    
    auto snapshot = book->getSnapshot(5);
    
    EXPECT_EQ(snapshot.bids.size(), 5u);
}

//=============================================================================
// Statistics Tests
//=============================================================================

TEST_F(OrderBookTest, StatisticsTrackOrders) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 100.00, 50), nullptr);
    
    // Second order should match and fill
    EXPECT_GE(book->getStats().totalOrders, 2u);
}

TEST_F(OrderBookTest, ResetStatistics) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    
    book->resetStats();
    
    EXPECT_EQ(book->getStats().totalOrders, 0u);
    EXPECT_EQ(book->getStats().totalFills, 0u);
}
