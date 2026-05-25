#include <iostream>
#include <iomanip>
#include <vector>
#include <memory>
#include <limits>
#include <cassert>
#include <atomic>
#include <thread>
#include "orderbook.h"
#include "orderbookmanager.h"

/**
 * @brief Test harness for the Pegasus Order Book System
 * 
 * This file provides comprehensive tests for:
 * - Adding limit orders to both sides of the book
 * - Order matching with price-time priority
 * - Order cancellation
 * - Market orders
 * - Edge cases and error handling
 */

// Test statistics
struct TestStats {
    int total = 0;
    int passed = 0;
    int failed = 0;
    
    void recordPass() { total++; passed++; }
    void recordFail() { total++; failed++; }
    
    void printSummary() const {
        std::cout << "\n========================================\n";
        std::cout << "TEST SUMMARY\n";
        std::cout << "========================================\n";
        std::cout << "Total:  " << total << std::endl;
        std::cout << "Passed: " << passed << " ✓" << std::endl;
        std::cout << "Failed: " << failed << (failed > 0 ? " ✗" : "") << std::endl;
        std::cout << "========================================\n";
    }
};

static TestStats g_stats;

// Assertion macro with better output
#define TEST_ASSERT(condition, message) \
    do { \
        if (!(condition)) { \
            std::cerr << "ASSERTION FAILED: " << message << std::endl; \
            std::cerr << "  File: " << __FILE__ << ", Line: " << __LINE__ << std::endl; \
            g_stats.recordFail(); \
        } else { \
            g_stats.recordPass(); \
        } \
    } while(0)

// Fill tracking structure
struct FillRecord {
    std::string symbol;
    double price;
    double quantity;
    Side side;
};

std::vector<FillRecord> g_fills;

// Fill callback that records fills for verification
void recordFill(const FillEvent& fill) {
    FillRecord record;
    record.symbol = fill.symbol;
    record.price = fill.price;
    record.quantity = fill.quantity;
    record.side = fill.takerSide;
    g_fills.push_back(record);

    std::cout << "  FILL: " << fill.symbol << " "
              << (fill.takerSide == Side::BUY ? "BUY" : "SELL") << " "
              << std::fixed << std::setprecision(2) << fill.quantity
              << " @ $" << fill.price << std::endl;
}

// Helper to clear fill records
void clearFills() {
    g_fills.clear();
}

// Helper to print order book state
void printOrderBook(const OrderBook& book) {
    std::cout << "\n--- " << book.getSymbol() << " Order Book ---\n";
    
    double bestBid = book.getBestBid();
    double bestAsk = book.getBestAsk();
    
    std::cout << "Best Bid: ";
    if (bestBid > 0.0) {
        std::cout << "$" << std::fixed << std::setprecision(2) << bestBid;
    } else {
        std::cout << "None";
    }
    
    std::cout << " | Best Ask: ";
    if (bestAsk < std::numeric_limits<double>::max()) {
        std::cout << "$" << std::fixed << std::setprecision(2) << bestAsk;
    } else {
        std::cout << "None";
    }
    
    std::cout << "\nSpread: ";
    if (bestBid > 0.0 && bestAsk < std::numeric_limits<double>::max()) {
        std::cout << "$" << std::fixed << std::setprecision(2) << (bestAsk - bestBid);
    } else {
        std::cout << "N/A";
    }
    
    std::cout << "\n--------------------------\n\n";
}

// Helper to create shared_ptr orders
std::shared_ptr<Order> createOrder(Order::OrderID id, Side side, OrderType type,
                                    const std::string& symbol, double price, double quantity) {
    return std::make_shared<Order>(id, side, type, symbol, price, quantity, 0.0);
}

//=============================================================================
// TEST CASES
//=============================================================================

void testBasicOrderAddition() {
    std::cout << "\n=== Test 1: Basic Order Addition ===\n";
    
        OrderBook book("AAPL");
    
    // Add buy orders
    auto order1 = createOrder(1, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 100);
    auto order2 = createOrder(2, Side::BUY, OrderType::LIMIT, "AAPL", 149.50, 200);
    auto order3 = createOrder(3, Side::BUY, OrderType::LIMIT, "AAPL", 150.00, 50);  // Same price level
    
    // Add sell orders
    auto order4 = createOrder(4, Side::SELL, OrderType::LIMIT, "AAPL", 150.50, 150);
    auto order5 = createOrder(5, Side::SELL, OrderType::LIMIT, "AAPL", 151.00, 100);
    
    // Add orders to book
    TEST_ASSERT(book.addOrder(order1, nullptr), "Should add buy order 1");
    TEST_ASSERT(book.addOrder(order2, nullptr), "Should add buy order 2");
    TEST_ASSERT(book.addOrder(order3, nullptr), "Should add buy order 3");
    TEST_ASSERT(book.addOrder(order4, nullptr), "Should add sell order 4");
    TEST_ASSERT(book.addOrder(order5, nullptr), "Should add sell order 5");
    
    // Verify best bid and ask
    TEST_ASSERT(book.getBestBid() == 150.00, "Best bid should be 150.00");
    TEST_ASSERT(book.getBestAsk() == 150.50, "Best ask should be 150.50");
    
    printOrderBook(book);
    std::cout << "Test 1 PASSED: Basic order addition works correctly.\n";
}

void testDuplicateOrderID() {
    std::cout << "\n=== Test 2: Duplicate Order ID Rejection ===\n";
    
    OrderBook book("MSFT");
    
    auto order1 = createOrder(100, Side::BUY, OrderType::LIMIT, "MSFT", 300.00, 50);
    auto order2 = createOrder(100, Side::SELL, OrderType::LIMIT, "MSFT", 301.00, 50); // Same ID
    
    TEST_ASSERT(book.addOrder(order1, nullptr), "Should add first order with ID 100");
    TEST_ASSERT(!book.addOrder(order2, nullptr), "Should reject duplicate order ID 100");
    
    std::cout << "Test 2 PASSED: Duplicate order IDs are rejected.\n";
}

void testLimitOrderMatching() {
    std::cout << "\n=== Test 3: Limit Order Matching ===\n";
    
    OrderBook book("GOOG");
    clearFills();
    
    // Add resting orders
    book.addOrder(createOrder(1, Side::SELL, OrderType::LIMIT, "GOOG", 100.00, 50), nullptr);
    book.addOrder(createOrder(2, Side::SELL, OrderType::LIMIT, "GOOG", 101.00, 100), nullptr);
    book.addOrder(createOrder(3, Side::SELL, OrderType::LIMIT, "GOOG", 102.00, 75), nullptr);
        
        printOrderBook(book);
        
    // Add aggressive buy order that crosses the spread
    std::cout << "Adding BUY order for 80 shares @ $101.50 (should match 50@100 + 30@101)...\n";
    auto buyOrder = createOrder(4, Side::BUY, OrderType::LIMIT, "GOOG", 101.50, 80);
    book.matchOrder(buyOrder, recordFill);
    
    // Verify fills
    TEST_ASSERT(g_fills.size() == 2, "Should have 2 fills");
    if (g_fills.size() >= 2) {
        TEST_ASSERT(g_fills[0].price == 100.00 && g_fills[0].quantity == 50, 
                    "First fill should be 50 @ $100.00");
        TEST_ASSERT(g_fills[1].price == 101.00 && g_fills[1].quantity == 30,
                    "Second fill should be 30 @ $101.00");
    }
    
    // Verify remaining best ask
    TEST_ASSERT(book.getBestAsk() == 101.00, "Best ask should now be 101.00 (70 remaining)");
    
    printOrderBook(book);
    std::cout << "Test 3 PASSED: Limit order matching with partial fills works.\n";
}

void testMarketOrders() {
    std::cout << "\n=== Test 4: Market Orders ===\n";
    
    OrderBook book("AMZN");
    clearFills();
    
    // Add liquidity
    book.addOrder(createOrder(1, Side::SELL, OrderType::LIMIT, "AMZN", 180.00, 100), nullptr);
    book.addOrder(createOrder(2, Side::SELL, OrderType::LIMIT, "AMZN", 181.00, 100), nullptr);
        
        printOrderBook(book);
        
    // Market buy order
    std::cout << "Submitting MARKET BUY for 150 shares...\n";
    auto marketBuy = createOrder(3, Side::BUY, OrderType::MARKET, "AMZN", 0.0, 150);
    book.matchOrder(marketBuy, recordFill);
    
    TEST_ASSERT(g_fills.size() == 2, "Market order should fill across 2 price levels");
    TEST_ASSERT(marketBuy->getFilledQty() == 150, "Market order should be fully filled");
    TEST_ASSERT(!marketBuy->isActive(), "Market order should be inactive after fill");
    
    printOrderBook(book);
    std::cout << "Test 4 PASSED: Market orders execute correctly.\n";
}

void testOrderCancellation() {
    std::cout << "\n=== Test 5: Order Cancellation ===\n";
    
    OrderBook book("META");
    
    auto order1 = createOrder(1, Side::BUY, OrderType::LIMIT, "META", 350.00, 100);
    auto order2 = createOrder(2, Side::BUY, OrderType::LIMIT, "META", 349.00, 200);
    auto order3 = createOrder(3, Side::BUY, OrderType::LIMIT, "META", 350.00, 50);
    
    book.addOrder(order1, nullptr);
    book.addOrder(order2, nullptr);
    book.addOrder(order3, nullptr);
    
    TEST_ASSERT(book.getBestBid() == 350.00, "Best bid should be 350.00");
    printOrderBook(book);
    
    // Cancel the best bid order
    std::cout << "Cancelling order 1 (BUY 100 @ $350.00)...\n";
    TEST_ASSERT(book.cancelOrder(1), "Should cancel order 1");
    TEST_ASSERT(!order1->isActive(), "Order 1 should be inactive after cancel");
    
    // Order 3 is also at 350.00, so best bid should remain
    TEST_ASSERT(book.getBestBid() == 350.00, "Best bid should still be 350.00 (order 3 remains)");
    
    // Cancel order 3
    std::cout << "Cancelling order 3 (BUY 50 @ $350.00)...\n";
    TEST_ASSERT(book.cancelOrder(3), "Should cancel order 3");
    
    // Now best bid should be 349.00
    TEST_ASSERT(book.getBestBid() == 349.00, "Best bid should now be 349.00");
    
    // Try to cancel non-existent order
    TEST_ASSERT(!book.cancelOrder(999), "Should not cancel non-existent order");
    
    printOrderBook(book);
    std::cout << "Test 5 PASSED: Order cancellation works correctly.\n";
}

void testPriceTimePriority() {
    std::cout << "\n=== Test 6: Price-Time Priority ===\n";
    
    OrderBook book("TSLA");
    clearFills();
    
    // Add multiple orders at the same price - order 1 added first should fill first
    auto order1 = createOrder(1, Side::SELL, OrderType::LIMIT, "TSLA", 250.00, 50);
    auto order2 = createOrder(2, Side::SELL, OrderType::LIMIT, "TSLA", 250.00, 75);
    auto order3 = createOrder(3, Side::SELL, OrderType::LIMIT, "TSLA", 250.00, 100);
    
    book.addOrder(order1, nullptr);
    book.addOrder(order2, nullptr);
    book.addOrder(order3, nullptr);
    
    // Buy order that will match with order1 and part of order2
    std::cout << "Submitting BUY for 80 shares @ $250.00...\n";
    auto buyOrder = createOrder(4, Side::BUY, OrderType::LIMIT, "TSLA", 250.00, 80);
    book.matchOrder(buyOrder, recordFill);
    
    // Verify order1 was filled first, then order2
    TEST_ASSERT(order1->getFilledQty() == 50, "Order 1 should be fully filled (50)");
    TEST_ASSERT(!order1->isActive(), "Order 1 should be inactive");
    TEST_ASSERT(order2->getFilledQty() == 30, "Order 2 should be partially filled (30)");
    TEST_ASSERT(order2->isActive(), "Order 2 should still be active");
    TEST_ASSERT(order3->getFilledQty() == 0, "Order 3 should not be filled yet");
        
        printOrderBook(book);
    std::cout << "Test 6 PASSED: Price-time priority is maintained.\n";
}

void testEmptyBook() {
    std::cout << "\n=== Test 7: Empty Order Book ===\n";
    
    OrderBook book("NVDA");
    
    // Empty book should have no best bid/ask
    TEST_ASSERT(book.getBestBid() == 0.0, "Empty book should have no best bid");
    TEST_ASSERT(book.getBestAsk() == std::numeric_limits<double>::max(), 
                "Empty book should have no best ask");
    
    // Market order on empty book should not crash
    clearFills();
    auto marketOrder = createOrder(1, Side::BUY, OrderType::MARKET, "NVDA", 0.0, 100);
    book.matchOrder(marketOrder, recordFill);
    TEST_ASSERT(g_fills.empty(), "No fills on empty book");
    TEST_ASSERT(!marketOrder->isActive(), "Unfilled market order should be deactivated");
    
    // Cancel on empty book should fail gracefully
    TEST_ASSERT(!book.cancelOrder(999), "Cancel on empty book should return false");
    
    std::cout << "Test 7 PASSED: Empty order book handled correctly.\n";
}

void testPartialFillAndRest() {
    std::cout << "\n=== Test 8: Partial Fill and Rest ===\n";
    
    OrderBook book("AMD");
    clearFills();
    
    // Add small sell order
    book.addOrder(createOrder(1, Side::SELL, OrderType::LIMIT, "AMD", 150.00, 30), nullptr);
    
    // Add larger buy order that will partially fill and rest
    // Using addOrder (not matchOrder) so the remainder gets added to the book
    std::cout << "Submitting BUY for 100 shares @ $150.00...\n";
    auto buyOrder = createOrder(2, Side::BUY, OrderType::LIMIT, "AMD", 150.00, 100);
    book.addOrder(buyOrder, recordFill);
    
    TEST_ASSERT(buyOrder->getFilledQty() == 30, "Buy order should be partially filled (30)");
    TEST_ASSERT(buyOrder->isActive(), "Buy order should still be active");
    TEST_ASSERT(book.getBestBid() == 150.00, "Remaining buy order should be best bid");
    TEST_ASSERT(book.getBestAsk() == std::numeric_limits<double>::max(), 
                "No more asks after sell order filled");
        
        printOrderBook(book);
    std::cout << "Test 8 PASSED: Partial fill with resting remainder works.\n";
}

void testCrossedBook() {
    std::cout << "\n=== Test 9: Crossed Book Prevention ===\n";
    
    OrderBook book("INTC");
    clearFills();
    
    // Add buy at 100
    book.addOrder(createOrder(1, Side::BUY, OrderType::LIMIT, "INTC", 100.00, 50), nullptr);
    
    // Add sell at 99 - should immediately match (not create crossed book)
    std::cout << "Submitting SELL at $99.00 (below best bid of $100.00)...\n";
    auto sellOrder = createOrder(2, Side::SELL, OrderType::LIMIT, "INTC", 99.00, 30);
    book.matchOrder(sellOrder, recordFill);
    
    TEST_ASSERT(!g_fills.empty(), "Should have fills when sell crosses the book");
    TEST_ASSERT(sellOrder->getFilledQty() == 30, "Sell order should be fully filled");
    TEST_ASSERT(book.getBestBid() == 100.00, "Best bid should remain (20 left)");
        
        printOrderBook(book);
    std::cout << "Test 9 PASSED: Crossed book is handled by immediate matching.\n";
}

void testInactiveOrderRejection() {
    std::cout << "\n=== Test 10: Inactive Order Rejection ===\n";
    
    OrderBook book("CRM");
    
    auto order = createOrder(1, Side::BUY, OrderType::LIMIT, "CRM", 200.00, 100);
    order->deactivate();  // Manually deactivate
    
    TEST_ASSERT(!book.addOrder(order, nullptr), "Should reject inactive order");
    
    std::cout << "Test 10 PASSED: Inactive orders are rejected.\n";
}

void testFillEventCallback() {
    std::cout << "\n=== Test 11: Fill Event Callback ===\n";

    OrderBook book("EVENT");
    std::vector<FillEvent> fills;

    book.addOrder(createOrder(1, Side::SELL, OrderType::LIMIT, "EVENT", 10.00, 5), nullptr);

    auto buyOrder = createOrder(2, Side::BUY, OrderType::LIMIT, "EVENT", 10.00, 5);
    book.addOrder(buyOrder, [&fills](const FillEvent& fill) {
        fills.push_back(fill);
    });

    TEST_ASSERT(fills.size() == 1, "Should receive one structured fill event");
    if (!fills.empty()) {
        TEST_ASSERT(fills[0].symbol == "EVENT", "Fill event should include symbol");
        TEST_ASSERT(fills[0].takerOrderId == 2, "Fill event should include taker order ID");
        TEST_ASSERT(fills[0].makerOrderId == 1, "Fill event should include maker order ID");
        TEST_ASSERT(fills[0].takerSide == Side::BUY, "Fill event should include aggressor side");
        TEST_ASSERT(fills[0].price == 10.00, "Fill event should include execution price");
        TEST_ASSERT(fills[0].quantity == 5, "Fill event should include execution quantity");
    }

    std::cout << "Test 11 PASSED: Structured fill callback works.\n";
}

void testPriceKeyNormalization() {
    std::cout << "\n=== Test 12: Price Key Normalization ===\n";

    OrderBook book("TICKS");

    double computedPrice = 0.1 + 0.2;
    auto order1 = createOrder(1, Side::BUY, OrderType::LIMIT, "TICKS", computedPrice, 10);
    auto order2 = createOrder(2, Side::BUY, OrderType::LIMIT, "TICKS", 0.3, 15);

    TEST_ASSERT(book.addOrder(order1, nullptr), "Should add computed-price order");
    TEST_ASSERT(book.addOrder(order2, nullptr), "Should add decimal-price order");
    TEST_ASSERT(book.getDepth(Side::BUY) == 1, "Equivalent prices should share one price level");
    TEST_ASSERT(book.getBestBid() == 0.3, "Best bid should normalize to the fixed price tick");

    std::cout << "Test 12 PASSED: Price keys normalize equivalent prices.\n";
}

void testModifyQuantityUpdatesBookVolume() {
    std::cout << "\n=== Test 13: Modify Quantity Updates Book Volume ===\n";

    OrderBook book("MODQ");
    auto order = createOrder(1, Side::BUY, OrderType::LIMIT, "MODQ", 100.00, 100);

    TEST_ASSERT(book.addOrder(order, nullptr), "Should add order before quantity modify");
    TEST_ASSERT(book.getBestBidVolume() == 100, "Initial best bid volume should be 100");
    TEST_ASSERT(book.modifyOrder(1, 0.0, 40.0), "Should reduce resting order quantity");
    TEST_ASSERT(order->getRemainingQty() == 40, "Order remaining quantity should be 40");
    TEST_ASSERT(book.getBestBidVolume() == 40, "Best bid volume should update after quantity reduction");

    std::cout << "Test 13 PASSED: Quantity modification keeps limit volume consistent.\n";
}

void testModifyPriceReplacesAtomically() {
    std::cout << "\n=== Test 14: Modify Price Replaces Atomically ===\n";

    OrderBook book("MODP");
    auto order1 = createOrder(1, Side::BUY, OrderType::LIMIT, "MODP", 100.00, 100);
    auto order2 = createOrder(2, Side::BUY, OrderType::LIMIT, "MODP", 99.00, 100);

    TEST_ASSERT(book.addOrder(order1, nullptr), "Should add first buy order");
    TEST_ASSERT(book.addOrder(order2, nullptr), "Should add second buy order");
    TEST_ASSERT(book.modifyOrder(1, 98.00, 0.0), "Price change should replace order atomically");

    auto modified = book.getOrder(1);
    TEST_ASSERT(modified != nullptr, "Modified order should remain addressable by ID");
    if (modified) {
        TEST_ASSERT(modified->getPrice() == 98.00, "Modified order should have new price");
        TEST_ASSERT(modified->isActive(), "Modified order should remain active after replacement");
        TEST_ASSERT(modified->getRemainingQty() == 100, "Modified order should preserve remaining quantity");
    }
    TEST_ASSERT(book.getBestBid() == 99.00, "Price replacement should lose time/price priority without deleting the order");

    std::cout << "Test 14 PASSED: Price modification is atomic cancel-replace.\n";
}

void testFillCallbackCanQueryBook() {
    std::cout << "\n=== Test 15: Fill Callback Can Query Book ===\n";

    auto book = std::make_shared<OrderBook>("CALLBACK");
    book->addOrder(createOrder(1, Side::SELL, OrderType::LIMIT, "CALLBACK", 10.00, 5), nullptr);

    std::atomic<bool> completed{false};
    std::thread worker([book, &completed]() {
        auto buyOrder = createOrder(2, Side::BUY, OrderType::LIMIT, "CALLBACK", 10.00, 5);
        book->addOrder(buyOrder, [book](const FillEvent&) {
            (void)book->getBestBid();
        });
        completed.store(true);
    });

    for (int i = 0; i < 50 && !completed.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    TEST_ASSERT(completed.load(), "Fill callback should be invoked outside the book lock");
    if (completed.load()) {
        worker.join();
    } else {
        worker.detach();
    }

    std::cout << "Test 15 PASSED: Fill callbacks can safely query the book.\n";
}

void testMatchOrderRestsLimitRemainder() {
    std::cout << "\n=== Test 16: Match Order Rests Limit Remainder ===\n";

    OrderBook book("REST");
    clearFills();

    book.addOrder(createOrder(1, Side::SELL, OrderType::LIMIT, "REST", 100.00, 30), nullptr);

    auto buyOrder = createOrder(2, Side::BUY, OrderType::LIMIT, "REST", 100.00, 100);
    TEST_ASSERT(book.matchOrder(buyOrder, recordFill), "matchOrder should process limit order");
    TEST_ASSERT(buyOrder->getFilledQty() == 30, "Incoming order should fill available quantity");
    TEST_ASSERT(buyOrder->getRemainingQty() == 70, "Incoming order should retain the remainder");
    TEST_ASSERT(book.getBestBid() == 100.00, "Limit order remainder should rest on the book");
    TEST_ASSERT(book.getTotalOrderCount() == 1, "Only the resting remainder should remain in the book");

    std::cout << "Test 16 PASSED: matchOrder shares add/match/rest semantics.\n";
}

void testManagerShutdownDrainsQueuedWork() {
    std::cout << "\n=== Test 17: Manager Shutdown Drains Queued Work ===\n";

    std::atomic<int> fillCount{0};
    OrderBookManager manager([&fillCount](const FillEvent&) {
        fillCount.fetch_add(1);
    });

    TEST_ASSERT(manager.processOrder(createOrder(1, Side::SELL, OrderType::LIMIT, "DRAIN", 10.00, 5)),
                "Should queue resting sell order");
    TEST_ASSERT(manager.processOrder(createOrder(2, Side::BUY, OrderType::LIMIT, "DRAIN", 10.00, 5)),
                "Should queue crossing buy order");

    manager.shutdown();

    TEST_ASSERT(fillCount.load() == 1, "Shutdown should drain queued matching work before joining");

    std::cout << "Test 17 PASSED: Manager shutdown drains queued work.\n";
}

//=============================================================================
// MAIN
//=============================================================================

int main() {
    std::cout << "╔════════════════════════════════════════════════════╗\n";
    std::cout << "║      PEGASUS ORDER BOOK TEST SUITE                 ║\n";
    std::cout << "║      High-Performance Trading System               ║\n";
    std::cout << "╚════════════════════════════════════════════════════╝\n";
    
    try {
        testBasicOrderAddition();
        testDuplicateOrderID();
        testLimitOrderMatching();
        testMarketOrders();
        testOrderCancellation();
        testPriceTimePriority();
        testEmptyBook();
        testPartialFillAndRest();
        testCrossedBook();
        testInactiveOrderRejection();
        testFillEventCallback();
        testPriceKeyNormalization();
        testModifyQuantityUpdatesBookVolume();
        testModifyPriceReplacesAtomically();
        testFillCallbackCanQueryBook();
        testMatchOrderRestsLimitRemainder();
        testManagerShutdownDrainsQueuedWork();
        
        g_stats.printSummary();
        
        return (g_stats.failed > 0) ? 1 : 0;
        
    } catch (const std::exception& e) {
        std::cerr << "\n!!! FATAL ERROR: " << e.what() << std::endl;
        return 1;
    } catch (...) {
        std::cerr << "\n!!! UNKNOWN FATAL ERROR" << std::endl;
        return 1;
    }
}
