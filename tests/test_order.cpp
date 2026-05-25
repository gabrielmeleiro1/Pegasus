#include <gtest/gtest.h>
#include "order.h"
#include <stdexcept>
#include <thread>

class OrderTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Common setup if needed
    }
};

//=============================================================================
// Construction Tests
//=============================================================================

TEST_F(OrderTest, ConstructLimitOrder) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    
    EXPECT_EQ(order.getID(), 1u);
    EXPECT_EQ(order.getSide(), Side::BUY);
    EXPECT_EQ(order.getType(), OrderType::LIMIT);
    EXPECT_EQ(order.getSymbol(), "AAPL");
    EXPECT_DOUBLE_EQ(order.getPrice(), 150.00);
    EXPECT_DOUBLE_EQ(order.getQuantity(), 100);
    EXPECT_DOUBLE_EQ(order.getFilledQty(), 0);
    EXPECT_DOUBLE_EQ(order.getRemainingQty(), 100);
    EXPECT_TRUE(order.isActive());
    EXPECT_EQ(order.getStatus(), OrderStatus::NEW);
    EXPECT_EQ(order.getTimeInForce(), TimeInForce::GTC);
}

TEST_F(OrderTest, ConstructMarketOrder) {
    // Market orders don't need a valid price
    Order order(2, Side::SELL, OrderType::MARKET, "MSFT", 0.0, 50);
    
    EXPECT_EQ(order.getID(), 2u);
    EXPECT_EQ(order.getSide(), Side::SELL);
    EXPECT_EQ(order.getType(), OrderType::MARKET);
    EXPECT_DOUBLE_EQ(order.getQuantity(), 50);
}

TEST_F(OrderTest, ConstructWithTimeInForce) {
    Order order(3, Side::BUY, OrderType::LIMIT, "GOOG", 2800.00, 10, 0.0, TimeInForce::IOC);
    
    EXPECT_EQ(order.getTimeInForce(), TimeInForce::IOC);
}

TEST_F(OrderTest, ConstructStopLimitOrder) {
    Order order(4, Side::SELL, OrderType::STOP_LIMIT, "TSLA", 200.00, 25, 195.00);
    
    EXPECT_EQ(order.getType(), OrderType::STOP_LIMIT);
    EXPECT_DOUBLE_EQ(order.getPrice(), 200.00);
    EXPECT_DOUBLE_EQ(order.getStopPrice(), 195.00);
}

//=============================================================================
// Validation Tests
//=============================================================================

TEST_F(OrderTest, RejectZeroQuantity) {
    EXPECT_THROW(
        Order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 0),
        std::invalid_argument
    );
}

TEST_F(OrderTest, RejectNegativeQuantity) {
    EXPECT_THROW(
        Order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, -100),
        std::invalid_argument
    );
}

TEST_F(OrderTest, RejectLimitOrderWithZeroPrice) {
    EXPECT_THROW(
        Order(1, Side::BUY, OrderType::LIMIT, "AAPL", 0.0, 100),
        std::invalid_argument
    );
}

TEST_F(OrderTest, RejectEmptySymbol) {
    EXPECT_THROW(
        Order(1, Side::BUY, OrderType::LIMIT, "", 150.00, 100),
        std::invalid_argument
    );
}

TEST_F(OrderTest, RejectStopLimitWithZeroStopPrice) {
    EXPECT_THROW(
        Order(1, Side::SELL, OrderType::STOP_LIMIT, "AAPL", 150.00, 100, 0.0),
        std::invalid_argument
    );
}

//=============================================================================
// Fill Quantity Tests
//=============================================================================

TEST_F(OrderTest, FillQuantityPartial) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    
    order.fillQuantity(30);
    
    EXPECT_DOUBLE_EQ(order.getFilledQty(), 30);
    EXPECT_DOUBLE_EQ(order.getRemainingQty(), 70);
    EXPECT_TRUE(order.isPartiallyFilled());
    EXPECT_FALSE(order.isFilled());
    EXPECT_TRUE(order.isActive());
    EXPECT_EQ(order.getStatus(), OrderStatus::PARTIALLY_FILLED);
}

TEST_F(OrderTest, FillQuantityFull) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    
    order.fillQuantity(100);
    
    EXPECT_DOUBLE_EQ(order.getFilledQty(), 100);
    EXPECT_DOUBLE_EQ(order.getRemainingQty(), 0);
    EXPECT_TRUE(order.isFilled());
    EXPECT_FALSE(order.isActive());
    EXPECT_EQ(order.getStatus(), OrderStatus::FILLED);
}

TEST_F(OrderTest, FillQuantityMultiplePartials) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    
    order.fillQuantity(30);
    order.fillQuantity(40);
    order.fillQuantity(30);
    
    EXPECT_DOUBLE_EQ(order.getFilledQty(), 100);
    EXPECT_TRUE(order.isFilled());
}

//=============================================================================
// Status and Lifecycle Tests
//=============================================================================

TEST_F(OrderTest, AcceptOrder) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    
    order.accept();
    
    EXPECT_EQ(order.getStatus(), OrderStatus::ACCEPTED);
    EXPECT_TRUE(order.isActive());
}

TEST_F(OrderTest, CancelOrder) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    
    order.deactivate();
    
    EXPECT_EQ(order.getStatus(), OrderStatus::CANCELLED);
    EXPECT_FALSE(order.isActive());
}

TEST_F(OrderTest, RejectOrder) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    
    order.reject();
    
    EXPECT_EQ(order.getStatus(), OrderStatus::REJECTED);
    EXPECT_FALSE(order.isActive());
}

//=============================================================================
// Timestamp Tests
//=============================================================================

TEST_F(OrderTest, TimestampsAreSet) {
    auto before = std::chrono::steady_clock::now();
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    auto after = std::chrono::steady_clock::now();
    
    EXPECT_GE(order.getCreatedAt(), before);
    EXPECT_LE(order.getCreatedAt(), after);
    EXPECT_GE(order.getUpdatedAt(), before);
    EXPECT_LE(order.getUpdatedAt(), after);
}

TEST_F(OrderTest, UpdatedAtChangesOnModification) {
    Order order(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    auto createdAt = order.getCreatedAt();
    auto updatedAt = order.getUpdatedAt();
    
    // Wait a tiny bit
    std::this_thread::sleep_for(std::chrono::microseconds(10));
    
    order.fillQuantity(10);
    
    EXPECT_EQ(order.getCreatedAt(), createdAt);  // Created should not change
    EXPECT_GT(order.getUpdatedAt(), updatedAt);  // Updated should change
}

//=============================================================================
// Utility Function Tests
//=============================================================================

TEST_F(OrderTest, SideToString) {
    EXPECT_STREQ(Order::sideToString(Side::BUY), "BUY");
    EXPECT_STREQ(Order::sideToString(Side::SELL), "SELL");
}

TEST_F(OrderTest, TypeToString) {
    EXPECT_STREQ(Order::typeToString(OrderType::MARKET), "MARKET");
    EXPECT_STREQ(Order::typeToString(OrderType::LIMIT), "LIMIT");
    EXPECT_STREQ(Order::typeToString(OrderType::STOP_LIMIT), "STOP_LIMIT");
}

TEST_F(OrderTest, TifToString) {
    EXPECT_STREQ(Order::tifToString(TimeInForce::GTC), "GTC");
    EXPECT_STREQ(Order::tifToString(TimeInForce::IOC), "IOC");
    EXPECT_STREQ(Order::tifToString(TimeInForce::FOK), "FOK");
    EXPECT_STREQ(Order::tifToString(TimeInForce::DAY), "DAY");
}

TEST_F(OrderTest, StatusToString) {
    EXPECT_STREQ(Order::statusToString(OrderStatus::NEW), "NEW");
    EXPECT_STREQ(Order::statusToString(OrderStatus::ACCEPTED), "ACCEPTED");
    EXPECT_STREQ(Order::statusToString(OrderStatus::FILLED), "FILLED");
    EXPECT_STREQ(Order::statusToString(OrderStatus::CANCELLED), "CANCELLED");
}
