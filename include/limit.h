#ifndef LIMIT_H
#define LIMIT_H

#include <list>
#include <algorithm>
#include <memory>
#include <atomic>
#include <mutex>
#include "order.h"

/**
 * @brief Represents all orders at a given price level (a "limit").
 * 
 * Stores a FIFO list of orders at `m_price`.
 * Add orders using addOrder() (end of list),
 * and remove orders (by pointer) using removeOrder().
 * 
 * Thread-safety: All public methods are thread-safe.
 */
class Limit {
public:
    using OrderPtr = std::shared_ptr<Order>;
    
    explicit Limit(double price);
    
    // Disable copying and moving (owned by OrderBook)
    Limit(const Limit&) = delete;
    Limit& operator=(const Limit&) = delete;
    Limit(Limit&&) = delete;
    Limit& operator=(Limit&&) = delete;

    /**
     * @brief Add an order at the back (FIFO)
     */
    void addOrder(OrderPtr order);

    /**
     * @brief Remove the specified order from this limit
     * @return true if order was found and removed
     */
    bool removeOrder(OrderPtr order);

    // Accessors
    double getPrice() const { return m_price; }
    
    /**
     * @brief Get total volume at this price level
     */
    double getTotalVolume() const { 
        return m_totalVolumeAtomic.load(std::memory_order_acquire); 
    }

    /**
     * @brief Reduce total volume after an execution at this level
     */
    void reduceVolume(double quantity);

    /**
     * @brief Adjust total volume after a resting order quantity change
     */
    void changeVolume(double delta);
    
    /**
     * @brief Get number of orders at this price level
     */
    size_t getOrderCount() const {
        return m_orderCountAtomic.load(std::memory_order_acquire);
    }

    /**
     * @brief Check if this limit has no orders
     */
    bool empty() const { 
        std::lock_guard<std::mutex> lock(m_ordersMutex);
        return m_orders.empty(); 
    }

    /**
     * @brief Get the first (oldest) order at this limit
     * @return Shared pointer to the front order, or nullptr if empty
     */
    OrderPtr frontOrder() const;
    
    /**
     * @brief Get the last (newest) order at this limit
     * @return Shared pointer to the back order, or nullptr if empty
     */
    OrderPtr backOrder() const;
    
    /**
     * @brief Get all orders at this limit (for snapshot purposes)
     * @return Vector of shared pointers to orders
     */
    std::vector<OrderPtr> getOrders() const;

private:
    double m_price;       ///< Price of this limit
    
    // Atomic counters for thread-safe access
    std::atomic<double> m_totalVolumeAtomic;  ///< Total volume at this level
    std::atomic<size_t> m_orderCountAtomic;   ///< Number of orders at this level

    // Orders in FIFO order
    mutable std::mutex m_ordersMutex; ///< Mutex for protecting the orders list
    std::list<OrderPtr> m_orders;

    /**
     * @brief Atomically adjust total volume
     */
    void adjustVolume(double delta);
    
    /**
     * @brief Atomically adjust order count
     */
    void adjustOrderCount(int delta);
};

#endif // LIMIT_H
