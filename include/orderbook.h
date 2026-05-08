#ifndef ORDERBOOK_H
#define ORDERBOOK_H

#include <map>
#include <unordered_map>
#include <vector>
#include <functional>
#include <memory>
#include <cstdint>
#include <string>
#include "limit.h"
#include "order.h"

struct PriceLevel
{
    double price;
    double quantity;
};

struct Execution
{
    std::string symbol;
    double price;
    double quantity;
    Side aggressorSide;
    Order::OrderID takerOrderId;
    Order::OrderID makerOrderId;
};

/**
 * @brief OrderBook maintains a set of buy and sell orders, organized by price level.
 * 
 * Provides functionality to add/cancel orders and match incoming orders against
 * existing resting orders.
 */
class OrderBook {
public:
    using OrderPtr = std::shared_ptr<Order>;
    using OrderMap = std::unordered_map<Order::OrderID, OrderPtr>;
    using ExecutionCallback = std::function<void(const Execution&)>;
    
    explicit OrderBook(const std::string& symbol);
    ~OrderBook() = default;
    
    // Delete copy/move constructors and assignment operators
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) = delete;
    OrderBook& operator=(OrderBook&&) = delete;

    /**
     * @brief Add a new order to the book
     * 
     * @param order The order to add
     * @param executionCallback Optional callback function to be called for each fill
     * @return true if added successfully, false otherwise
     */
    bool addOrder(OrderPtr order, const ExecutionCallback& executionCallback = nullptr);
    
    /**
     * @brief Cancel an existing order
     * 
     * @param orderId ID of the order to cancel
     * @return true if cancelled successfully, false if order not found
     */
    bool cancelOrder(Order::OrderID orderId);
    
    /**
     * @brief Get current best bid price
     * 
     * @return Best bid price or 0.0 if no bids
     */
    double getBestBid() const;
    
    /**
     * @brief Get current best ask price
     * 
     * @return Best ask price or 0.0 if no asks
     */
    double getBestAsk() const;
    
    /**
     * @brief Get symbol associated with this order book
     */
    const std::string& getSymbol() const { return m_symbol; }
    std::vector<PriceLevel> getBidLevels(std::size_t maxLevels) const;
    std::vector<PriceLevel> getAskLevels(std::size_t maxLevels) const;

private:
    using PriceKey = std::int64_t;
    using LimitPtr = std::unique_ptr<Limit>;

    std::string m_symbol;
    
    // Maps price -> limit level
    std::map<PriceKey, LimitPtr, std::greater<PriceKey>> m_bids; // Sorted high to low
    std::map<PriceKey, LimitPtr> m_asks;                         // Sorted low to high
    
    // Maps order ID -> order for quick lookup
    OrderMap m_orders;
    
    // Helper methods
    bool matchOrder(OrderPtr order, const ExecutionCallback& executionCallback);
    void addOrderToBook(OrderPtr order);
    bool removeOrderFromBook(OrderPtr order);
    bool isSupportedOrder(const OrderPtr& order) const;
    static PriceKey priceToKey(double price);
    static double keyToPrice(PriceKey key);
};

#endif // ORDERBOOK_H
