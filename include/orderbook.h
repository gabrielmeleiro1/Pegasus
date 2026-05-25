#ifndef ORDERBOOK_H
#define ORDERBOOK_H

#include <map>
#include <unordered_map>
#include <vector>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <cstdint>
#include <limits>
#include "limit.h"
#include "order.h"

/**
 * @brief Represents a price level in the order book snapshot
 */
struct PriceLevel {
    double price;
    double quantity;      // Total quantity at this level
    int    orderCount;    // Number of orders at this level
};

/**
 * @brief Snapshot of the entire order book state
 */
struct OrderBookSnapshot {
    std::string symbol;
    std::vector<PriceLevel> bids;
    std::vector<PriceLevel> asks;
    double bestBid;
    double bestAsk;
    double spread;
    std::chrono::steady_clock::time_point timestamp;
};

/**
 * @brief Trading statistics for the order book
 */
struct OrderBookStats {
    std::string symbol;
    uint64_t totalOrders;        // Total orders processed
    uint64_t totalFills;         // Total fills executed
    uint64_t totalCancels;       // Total cancellations
    double   totalVolume;        // Total volume traded
    double   totalValue;         // Total value traded (price * quantity)
    double   vwap;               // Volume Weighted Average Price
    double   highPrice;          // Highest trade price
    double   lowPrice;           // Lowest trade price
    double   lastPrice;          // Most recent trade price
    
    OrderBookStats() 
        : totalOrders(0), totalFills(0), totalCancels(0),
          totalVolume(0.0), totalValue(0.0), vwap(0.0),
          highPrice(0.0), lowPrice(std::numeric_limits<double>::max()),
          lastPrice(0.0) {}
    
    void recordFill(double price, double quantity) {
        totalFills++;
        totalVolume += quantity;
        totalValue += price * quantity;
        vwap = totalVolume > 0 ? totalValue / totalVolume : 0.0;
        lastPrice = price;
        if (price > highPrice) highPrice = price;
        if (price < lowPrice) lowPrice = price;
    }
};

/**
 * @brief Fill event details passed to callbacks
 */
struct FillEvent {
    std::string symbol;
    Order::OrderID takerOrderId;
    Order::OrderID makerOrderId;
    Side takerSide;
    double price;
    double quantity;
    std::chrono::steady_clock::time_point timestamp;
};

/**
 * @brief Type alias for fill callback function
 */
using FillCallback = std::function<void(const FillEvent&)>;

/**
 * @brief OrderBook maintains a set of buy and sell orders, organized by price level.
 * 
 * Provides functionality to add/cancel orders and match incoming orders against
 * existing resting orders using price-time priority.
 * 
 * Thread-safety: Individual operations are thread-safe. For consistent snapshots
 * across multiple operations, external synchronization may be needed.
 */
class OrderBook {
public:
    using OrderPtr = std::shared_ptr<Order>;
    using OrderMap = std::unordered_map<Order::OrderID, OrderPtr>;
    
    explicit OrderBook(const std::string& symbol);
    ~OrderBook() = default;
    
    // Delete copy/move constructors and assignment operators
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) = delete;
    OrderBook& operator=(OrderBook&&) = delete;

    //=========================================================================
    // Core Operations
    //=========================================================================
    
    /**
     * @brief Add a new order to the book
     * 
     * For limit orders, the order is matched against the opposite side first,
     * and any remaining quantity is added to the book.
     * For market orders, the order is matched immediately and not added to the book.
     * 
     * @param order The order to add
     * @param fillCallback Optional callback function to be called for each fill
     * @return true if processed successfully, false otherwise
     */
    bool addOrder(OrderPtr order, const FillCallback& fillCallback = nullptr);
    
    /**
     * @brief Cancel an existing order
     * 
     * @param orderId ID of the order to cancel
     * @return true if cancelled successfully, false if order not found
     */
    bool cancelOrder(Order::OrderID orderId);
    
    /**
     * @brief Modify an existing order (cancel and replace)
     * 
     * Note: If the order has already been partially filled, only the remaining
     * quantity can be modified. Price changes result in loss of time priority.
     * 
     * @param orderId ID of the order to modify
     * @param newPrice New price (0 to keep existing)
     * @param newQuantity New quantity (0 to keep existing)
     * @return true if modified successfully, false if order not found
     */
    bool modifyOrder(Order::OrderID orderId, double newPrice, double newQuantity);
    
    /**
     * @brief Match a new order against existing orders in the book
     * 
     * For market orders, continues crossing until filled or no more matches.
     * For limit orders, crosses against eligible orders and adds the remainder to the book.
     * 
     * @param order The order to match
     * @param fillCallback Function called with details of each fill
     * @return true if order fully processed, false otherwise
     */
    bool matchOrder(OrderPtr order, const FillCallback& fillCallback);

    //=========================================================================
    // Market Data Queries
    //=========================================================================
    
    /**
     * @brief Get current best bid price
     * @return Best bid price or 0.0 if no bids
     */
    double getBestBid() const;
    
    /**
     * @brief Get current best ask price
     * @return Best ask price or max double if no asks
     */
    double getBestAsk() const;
    
    /**
     * @brief Get current spread (best ask - best bid)
     * @return Spread or 0.0 if either side is empty
     */
    double getSpread() const;
    
    /**
     * @brief Get mid price ((best bid + best ask) / 2)
     * @return Mid price or 0.0 if either side is empty
     */
    double getMidPrice() const;
    
    /**
     * @brief Get total volume at the best bid
     * @return Total quantity at best bid or 0.0 if no bids
     */
    double getBestBidVolume() const;
    
    /**
     * @brief Get total volume at the best ask
     * @return Total quantity at best ask or 0.0 if no asks
     */
    double getBestAskVolume() const;
    
    /**
     * @brief Get order book depth (number of price levels) on a given side
     * @param side Side to query
     * @return Number of price levels
     */
    size_t getDepth(Side side) const;
    
    /**
     * @brief Get total number of orders in the book
     * @return Total order count
     */
    size_t getTotalOrderCount() const;
    
    /**
     * @brief Get an order by ID
     * @param orderId Order ID to look up
     * @return Shared pointer to order, or nullptr if not found
     */
    OrderPtr getOrder(Order::OrderID orderId) const;

    //=========================================================================
    // Snapshots and Statistics
    //=========================================================================
    
    /**
     * @brief Get a snapshot of the order book
     * @param maxLevels Maximum number of price levels to include per side
     * @return OrderBookSnapshot containing current state
     */
    OrderBookSnapshot getSnapshot(size_t maxLevels = 10) const;
    
    /**
     * @brief Get trading statistics
     * @return Current statistics
     */
    OrderBookStats getStats() const;
    
    /**
     * @brief Reset trading statistics
     */
    void resetStats();
    
    /**
     * @brief Get symbol associated with this order book
     */
    const std::string& getSymbol() const { return m_symbol; }

private:
    using PriceKey = std::int64_t;
    using LimitPtr = std::unique_ptr<Limit>;

    std::string m_symbol;
    
    // Maps price -> limit level
    std::map<PriceKey, LimitPtr, std::greater<PriceKey>> m_bids; // Sorted high to low
    std::map<PriceKey, LimitPtr> m_asks;                         // Sorted low to high
    
    // Maps order ID -> order for quick lookup
    OrderMap m_orders;
    
    // Trading statistics
    mutable OrderBookStats m_stats;
    
    // Mutex for thread safety (mutable for const methods)
    mutable std::mutex m_mutex;
    
    // Helper methods
    using FillEvents = std::vector<FillEvent>;

    bool processOrderLocked(OrderPtr order, FillEvents& fillEvents);
    void addOrderToBook(OrderPtr order);
    bool removeOrderFromBook(OrderPtr order);
    Limit* findLimitForOrder(const OrderPtr& order) const;
    static void dispatchFillEvents(const FillEvents& fillEvents, const FillCallback& fillCallback);
    
    // Matching helpers (public versions acquire lock)
    bool matchBuyOrder(OrderPtr order, const FillCallback& fillCallback);
    bool matchSellOrder(OrderPtr order, const FillCallback& fillCallback);
    
    // Internal matching (must be called with m_mutex already held)
    bool matchBuyOrderInternal(OrderPtr order, FillEvents& fillEvents);
    bool matchSellOrderInternal(OrderPtr order, FillEvents& fillEvents);
    template <typename LimitMap, typename Crosses>
    bool matchAgainst(OrderPtr order, LimitMap& oppositeBook, Crosses crosses, FillEvents& fillEvents);

    static PriceKey priceToKey(double price);
    static double keyToPrice(PriceKey key);
};

#endif // ORDERBOOK_H
