#include <gtest/gtest.h>
#include "orderbook.h"
#include <memory>
#include <vector>

class MatchingTest : public ::testing::Test {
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
// Basic Matching Tests
//=============================================================================

TEST_F(MatchingTest, BuyOrderMatchesSellOrder) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 50), nullptr);
    
    auto buyOrder = createLimitOrder(2, Side::BUY, 100.00, 50);
    book->matchOrder(buyOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_DOUBLE_EQ(std::get<1>(fills[0]), 100.00);  // price
    EXPECT_DOUBLE_EQ(std::get<2>(fills[0]), 50);      // quantity
    EXPECT_DOUBLE_EQ(std::get<3>(fills[0]), 1.0);     // BUY side
    
    EXPECT_TRUE(buyOrder->isFilled());
    EXPECT_DOUBLE_EQ(book->getBestAsk(), std::numeric_limits<double>::max());
}

TEST_F(MatchingTest, SellOrderMatchesBuyOrder) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    
    auto sellOrder = createLimitOrder(2, Side::SELL, 100.00, 50);
    book->matchOrder(sellOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_DOUBLE_EQ(std::get<3>(fills[0]), -1.0);    // SELL side
    
    EXPECT_TRUE(sellOrder->isFilled());
    EXPECT_DOUBLE_EQ(book->getBestBid(), 0.0);
}

TEST_F(MatchingTest, PartialFillLeaveRemainder) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 30), nullptr);
    
    auto buyOrder = createLimitOrder(2, Side::BUY, 100.00, 100);
    book->matchOrder(buyOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_DOUBLE_EQ(std::get<2>(fills[0]), 30);
    
    EXPECT_DOUBLE_EQ(buyOrder->getFilledQty(), 30);
    EXPECT_DOUBLE_EQ(buyOrder->getRemainingQty(), 70);
    EXPECT_TRUE(buyOrder->isActive());
}

//=============================================================================
// Price-Time Priority Tests
//=============================================================================

TEST_F(MatchingTest, BetterPriceMatchedFirst) {
    // Add two sell orders at different prices
    book->addOrder(createLimitOrder(1, Side::SELL, 102.00, 50), nullptr);  // Worse price
    book->addOrder(createLimitOrder(2, Side::SELL, 100.00, 50), nullptr);  // Better price
    
    auto buyOrder = createLimitOrder(3, Side::BUY, 105.00, 50);
    book->matchOrder(buyOrder, getFillCallback());
    
    // Should match with the better price (100.00)
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_DOUBLE_EQ(std::get<1>(fills[0]), 100.00);
}

TEST_F(MatchingTest, TimePriorityAtSamePrice) {
    auto order1 = createLimitOrder(1, Side::SELL, 100.00, 50);
    auto order2 = createLimitOrder(2, Side::SELL, 100.00, 50);
    
    book->addOrder(order1, nullptr);
    book->addOrder(order2, nullptr);
    
    // Buy order for 50 - should match with order1 (first in)
    auto buyOrder = createLimitOrder(3, Side::BUY, 100.00, 50);
    book->matchOrder(buyOrder, getFillCallback());
    
    EXPECT_FALSE(order1->isActive());
    EXPECT_TRUE(order2->isActive());
}

//=============================================================================
// Cross-Book Matching Tests
//=============================================================================

TEST_F(MatchingTest, AgressiveBuyMatchesMultipleLevels) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 30), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 101.00, 40), nullptr);
    book->addOrder(createLimitOrder(3, Side::SELL, 102.00, 50), nullptr);
    
    auto buyOrder = createLimitOrder(4, Side::BUY, 105.00, 100);
    book->matchOrder(buyOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 3u);
    EXPECT_DOUBLE_EQ(std::get<1>(fills[0]), 100.00);
    EXPECT_DOUBLE_EQ(std::get<2>(fills[0]), 30);
    EXPECT_DOUBLE_EQ(std::get<1>(fills[1]), 101.00);
    EXPECT_DOUBLE_EQ(std::get<2>(fills[1]), 40);
    EXPECT_DOUBLE_EQ(std::get<1>(fills[2]), 102.00);
    EXPECT_DOUBLE_EQ(std::get<2>(fills[2]), 30);
    
    EXPECT_TRUE(buyOrder->isFilled());
}

TEST_F(MatchingTest, PassiveBuyDoesNotMatch) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 50), nullptr);
    
    // Buy at 99 should not match with sell at 100
    auto buyOrder = createLimitOrder(2, Side::BUY, 99.00, 50);
    book->matchOrder(buyOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 0u);
    EXPECT_TRUE(buyOrder->isActive());
    EXPECT_DOUBLE_EQ(book->getBestBid(), 99.00);
}

//=============================================================================
// Market Order Tests
//=============================================================================

TEST_F(MatchingTest, MarketBuyMatchesAllLiquidity) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 30), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 101.00, 40), nullptr);
    
    auto marketBuy = createMarketOrder(3, Side::BUY, 70);
    book->addOrder(marketBuy, getFillCallback());
    
    EXPECT_EQ(fills.size(), 2u);
    EXPECT_DOUBLE_EQ(marketBuy->getFilledQty(), 70);
    EXPECT_FALSE(marketBuy->isActive());
}

TEST_F(MatchingTest, MarketOrderPartialFillDeactivates) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 30), nullptr);
    
    auto marketBuy = createMarketOrder(2, Side::BUY, 100);
    book->addOrder(marketBuy, getFillCallback());
    
    // Only 30 available, but order should be deactivated anyway
    EXPECT_DOUBLE_EQ(marketBuy->getFilledQty(), 30);
    EXPECT_FALSE(marketBuy->isActive());
}

TEST_F(MatchingTest, MarketOrderOnEmptyBook) {
    auto marketBuy = createMarketOrder(1, Side::BUY, 100);
    book->addOrder(marketBuy, getFillCallback());
    
    EXPECT_EQ(fills.size(), 0u);
    EXPECT_DOUBLE_EQ(marketBuy->getFilledQty(), 0);
    EXPECT_FALSE(marketBuy->isActive());
}

//=============================================================================
// Self-Matching Tests
//=============================================================================

TEST_F(MatchingTest, ImmediateMatchOnAdd) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 50), nullptr);
    
    // Adding a buy order at the ask price should immediately match
    auto buyOrder = createLimitOrder(2, Side::BUY, 100.00, 50);
    book->addOrder(buyOrder, getFillCallback());  // Using addOrder, not matchOrder
    
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_TRUE(buyOrder->isFilled());
}

TEST_F(MatchingTest, AggressiveSellImmediatelyMatches) {
    book->addOrder(createLimitOrder(1, Side::BUY, 100.00, 50), nullptr);
    
    // Sell below best bid should immediately match
    auto sellOrder = createLimitOrder(2, Side::SELL, 99.00, 30);
    book->addOrder(sellOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_DOUBLE_EQ(std::get<1>(fills[0]), 100.00);  // Matches at resting order's price
}

//=============================================================================
// Statistics Update Tests
//=============================================================================

TEST_F(MatchingTest, FillsUpdateStatistics) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 50), nullptr);
    
    auto buyOrder = createLimitOrder(2, Side::BUY, 100.00, 50);
    book->addOrder(buyOrder, getFillCallback());
    
    const auto& stats = book->getStats();
    EXPECT_EQ(stats.totalFills, 1u);
    EXPECT_DOUBLE_EQ(stats.totalVolume, 50);
    EXPECT_DOUBLE_EQ(stats.totalValue, 5000.0);
    EXPECT_DOUBLE_EQ(stats.vwap, 100.0);
    EXPECT_DOUBLE_EQ(stats.lastPrice, 100.0);
}

TEST_F(MatchingTest, MultipleTradesUpdateStats) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 50), nullptr);
    book->addOrder(createLimitOrder(2, Side::SELL, 101.00, 50), nullptr);
    
    auto buyOrder = createLimitOrder(3, Side::BUY, 105.00, 100);
    book->addOrder(buyOrder, getFillCallback());
    
    const auto& stats = book->getStats();
    EXPECT_EQ(stats.totalFills, 2u);
    EXPECT_DOUBLE_EQ(stats.totalVolume, 100);
    EXPECT_DOUBLE_EQ(stats.lowPrice, 100.0);
    EXPECT_DOUBLE_EQ(stats.highPrice, 101.0);
}

//=============================================================================
// Edge Case Tests
//=============================================================================

TEST_F(MatchingTest, VerySmallQuantity) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 0.001), nullptr);
    
    auto buyOrder = createLimitOrder(2, Side::BUY, 100.00, 0.001);
    book->matchOrder(buyOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_DOUBLE_EQ(std::get<2>(fills[0]), 0.001);
}

TEST_F(MatchingTest, LargeQuantity) {
    book->addOrder(createLimitOrder(1, Side::SELL, 100.00, 1000000), nullptr);
    
    auto buyOrder = createLimitOrder(2, Side::BUY, 100.00, 1000000);
    book->matchOrder(buyOrder, getFillCallback());
    
    EXPECT_EQ(fills.size(), 1u);
    EXPECT_DOUBLE_EQ(std::get<2>(fills[0]), 1000000);
}
