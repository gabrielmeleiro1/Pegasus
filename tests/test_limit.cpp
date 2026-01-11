#include <gtest/gtest.h>
#include "limit.h"
#include <memory>

class LimitTest : public ::testing::Test {
protected:
    void SetUp() override {
        limit = std::make_unique<Limit>(100.00);
    }
    
    std::unique_ptr<Limit> limit;
    
    std::shared_ptr<Order> createOrder(Order::OrderID id, double qty) {
        return std::make_shared<Order>(id, Side::BUY, OrderType::LIMIT, "TEST", 100.00, qty);
    }
};

//=============================================================================
// Construction Tests
//=============================================================================

TEST_F(LimitTest, ConstructWithPrice) {
    Limit lim(150.50);
    
    EXPECT_DOUBLE_EQ(lim.getPrice(), 150.50);
    EXPECT_DOUBLE_EQ(lim.getTotalVolume(), 0);
    EXPECT_EQ(lim.getOrderCount(), 0u);
    EXPECT_TRUE(lim.empty());
}

//=============================================================================
// Add Order Tests
//=============================================================================

TEST_F(LimitTest, AddSingleOrder) {
    auto order = createOrder(1, 100);
    
    limit->addOrder(order);
    
    EXPECT_FALSE(limit->empty());
    EXPECT_EQ(limit->getOrderCount(), 1u);
    EXPECT_DOUBLE_EQ(limit->getTotalVolume(), 100);
}

TEST_F(LimitTest, AddMultipleOrders) {
    limit->addOrder(createOrder(1, 100));
    limit->addOrder(createOrder(2, 50));
    limit->addOrder(createOrder(3, 75));
    
    EXPECT_EQ(limit->getOrderCount(), 3u);
    EXPECT_DOUBLE_EQ(limit->getTotalVolume(), 225);
}

TEST_F(LimitTest, AddNullOrderIsIgnored) {
    limit->addOrder(nullptr);
    
    EXPECT_TRUE(limit->empty());
    EXPECT_EQ(limit->getOrderCount(), 0u);
}

//=============================================================================
// FIFO Order Tests
//=============================================================================

TEST_F(LimitTest, FrontOrderReturnsOldest) {
    auto order1 = createOrder(1, 100);
    auto order2 = createOrder(2, 50);
    auto order3 = createOrder(3, 75);
    
    limit->addOrder(order1);
    limit->addOrder(order2);
    limit->addOrder(order3);
    
    EXPECT_EQ(limit->frontOrder(), order1);
}

TEST_F(LimitTest, BackOrderReturnsNewest) {
    auto order1 = createOrder(1, 100);
    auto order2 = createOrder(2, 50);
    auto order3 = createOrder(3, 75);
    
    limit->addOrder(order1);
    limit->addOrder(order2);
    limit->addOrder(order3);
    
    EXPECT_EQ(limit->backOrder(), order3);
}

TEST_F(LimitTest, FrontOrderOnEmptyReturnsNull) {
    EXPECT_EQ(limit->frontOrder(), nullptr);
}

TEST_F(LimitTest, BackOrderOnEmptyReturnsNull) {
    EXPECT_EQ(limit->backOrder(), nullptr);
}

//=============================================================================
// Remove Order Tests
//=============================================================================

TEST_F(LimitTest, RemoveSingleOrder) {
    auto order = createOrder(1, 100);
    limit->addOrder(order);
    
    bool removed = limit->removeOrder(order);
    
    EXPECT_TRUE(removed);
    EXPECT_TRUE(limit->empty());
    EXPECT_EQ(limit->getOrderCount(), 0u);
    EXPECT_DOUBLE_EQ(limit->getTotalVolume(), 0);
}

TEST_F(LimitTest, RemoveMiddleOrder) {
    auto order1 = createOrder(1, 100);
    auto order2 = createOrder(2, 50);
    auto order3 = createOrder(3, 75);
    
    limit->addOrder(order1);
    limit->addOrder(order2);
    limit->addOrder(order3);
    
    bool removed = limit->removeOrder(order2);
    
    EXPECT_TRUE(removed);
    EXPECT_EQ(limit->getOrderCount(), 2u);
    EXPECT_DOUBLE_EQ(limit->getTotalVolume(), 175); // 100 + 75
    EXPECT_EQ(limit->frontOrder(), order1);
    EXPECT_EQ(limit->backOrder(), order3);
}

TEST_F(LimitTest, RemoveNonexistentOrderReturnsFalse) {
    auto order1 = createOrder(1, 100);
    auto order2 = createOrder(2, 50);
    
    limit->addOrder(order1);
    
    bool removed = limit->removeOrder(order2);
    
    EXPECT_FALSE(removed);
    EXPECT_EQ(limit->getOrderCount(), 1u);
}

TEST_F(LimitTest, RemoveNullOrderReturnsFalse) {
    auto order = createOrder(1, 100);
    limit->addOrder(order);
    
    bool removed = limit->removeOrder(nullptr);
    
    EXPECT_FALSE(removed);
    EXPECT_EQ(limit->getOrderCount(), 1u);
}

//=============================================================================
// Volume Tracking Tests
//=============================================================================

TEST_F(LimitTest, VolumeTracksPartiallyFilledOrders) {
    auto order = createOrder(1, 100);
    order->fillQuantity(30);  // 70 remaining
    
    limit->addOrder(order);
    
    EXPECT_DOUBLE_EQ(limit->getTotalVolume(), 70);
}

TEST_F(LimitTest, RemovePartiallyFilledOrderUpdatesVolume) {
    auto order = createOrder(1, 100);
    limit->addOrder(order);
    
    order->fillQuantity(30);  // Now 70 remaining
    limit->removeOrder(order);
    
    // Volume should reflect what was remaining when removed
    EXPECT_DOUBLE_EQ(limit->getTotalVolume(), 0);
}

//=============================================================================
// GetOrders Tests
//=============================================================================

TEST_F(LimitTest, GetOrdersReturnsAllOrders) {
    auto order1 = createOrder(1, 100);
    auto order2 = createOrder(2, 50);
    auto order3 = createOrder(3, 75);
    
    limit->addOrder(order1);
    limit->addOrder(order2);
    limit->addOrder(order3);
    
    auto orders = limit->getOrders();
    
    EXPECT_EQ(orders.size(), 3u);
    EXPECT_EQ(orders[0], order1);
    EXPECT_EQ(orders[1], order2);
    EXPECT_EQ(orders[2], order3);
}

TEST_F(LimitTest, GetOrdersOnEmptyReturnsEmpty) {
    auto orders = limit->getOrders();
    
    EXPECT_TRUE(orders.empty());
}
