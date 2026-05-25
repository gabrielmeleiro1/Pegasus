#ifndef ORDER_H
#define ORDER_H

#include <string>
#include <cstdint>
#include <atomic>
#include <chrono>
#include <functional>

/**
 * @brief Order side - buy or sell
 */
enum class Side {
    BUY,
    SELL
};

/**
 * @brief Order type - market, limit, or stop-limit
 */
enum class OrderType {
    MARKET,
    LIMIT,
    STOP_LIMIT
};

/**
 * @brief Time-in-force instructions for order validity
 * 
 * GTC - Good Till Cancelled (default, order remains until filled or cancelled)
 * IOC - Immediate Or Cancel (fill what you can immediately, cancel the rest)
 * FOK - Fill Or Kill (fill entire order immediately or cancel it entirely)
 * DAY - Good for the current trading day only
 */
enum class TimeInForce {
    GTC,    // Good Till Cancelled
    IOC,    // Immediate Or Cancel
    FOK,    // Fill Or Kill
    DAY     // Day order
};

/**
 * @brief Order status tracking
 */
enum class OrderStatus {
    NEW,            // Order created but not yet submitted
    PENDING,        // Order submitted, pending acknowledgement
    ACCEPTED,       // Order accepted and resting in book
    PARTIALLY_FILLED, // Order has some fills
    FILLED,         // Order completely filled
    CANCELLED,      // Order cancelled
    REJECTED,       // Order rejected by system
    EXPIRED         // Order expired (e.g., DAY order at end of day)
};

/**
 * @brief Represents a single order in the order book system.
 * 
 * Thread-safe for concurrent access with atomic operations on critical fields.
 * Supports limit, market, and stop-limit orders with time-in-force instructions.
 */
class Order {
public:
    using OrderID = std::uint64_t;
    using Timestamp = std::chrono::steady_clock::time_point;

    /**
     * @brief Construct a new Order object.
     * 
     * @param id         Unique identifier for this order.
     * @param side       BUY or SELL.
     * @param type       MARKET, LIMIT, or STOP_LIMIT.
     * @param symbol     Symbol (e.g. "AAPL", "BTCUSD").
     * @param price      Limit price (if type == LIMIT or STOP_LIMIT). 
     * @param quantity   Quantity of the order.
     * @param stopPrice  Trigger price (only meaningful if type == STOP_LIMIT).
     * @param tif        Time-in-force instruction (default: GTC).
     */
    Order(OrderID id,
          Side side,
          OrderType type,
          const std::string& symbol,
          double price,
          double quantity,
          double stopPrice = 0.0,
          TimeInForce tif = TimeInForce::GTC);

    // Getters
    OrderID             getID()           const { return m_id; }
    Side                getSide()         const { return m_side; }
    OrderType           getType()         const { return m_type; }
    const std::string&  getSymbol()       const { return m_symbol; }
    double              getPrice()        const { return m_price; }
    double              getStopPrice()    const { return m_stopPrice; }
    double              getQuantity()     const { return m_quantity; }
    TimeInForce         getTimeInForce()  const { return m_tif; }
    Timestamp           getCreatedAt()    const { return m_createdAt; }
    Timestamp           getUpdatedAt()    const { return m_updatedAt; }
    
    // Thread-safe atomic getters
    double              getFilledQty()    const { return m_filledQtyAtomic.load(std::memory_order_acquire); }
    OrderStatus         getStatus()       const { return m_statusAtomic.load(std::memory_order_acquire); }
    bool                isActive()        const { return m_isActiveAtomic.load(std::memory_order_acquire); }

    /**
     * @brief Get remaining quantity (unfilled portion)
     */
    double getRemainingQty() const {
        double filled = getFilledQty();
        return (m_quantity > filled) ? (m_quantity - filled) : 0.0;
    }
    
    /**
     * @brief Check if order is fully filled
     */
    bool isFilled() const {
        return getFilledQty() >= m_quantity;
    }
    
    /**
     * @brief Check if order is partially filled
     */
    bool isPartiallyFilled() const {
        double filled = getFilledQty();
        return filled > 0 && filled < m_quantity;
    }

    // Setters / updaters with atomic operations for thread safety
    void setQuantity(double newQuantity) { 
        m_quantity = newQuantity; 
        updateTimestamp();
    }

    void setPrice(double newPrice) {
        m_price = newPrice;
        updateTimestamp();
    }
    
    /**
     * @brief Thread-safe fill quantity operation
     * 
     * @param fillAmount Amount to add to filled quantity
     */
    void fillQuantity(double fillAmount) { 
        double current = m_filledQtyAtomic.load(std::memory_order_acquire);
        double desired = current + fillAmount;
        
        // Atomic compare-and-swap loop
        while (!m_filledQtyAtomic.compare_exchange_weak(current, desired,
                                                         std::memory_order_release,
                                                         std::memory_order_acquire)) {
            desired = current + fillAmount;
        }
        
        // Update status based on fill
        if (desired >= m_quantity) {
            setStatus(OrderStatus::FILLED);
        } else if (desired > 0) {
            setStatus(OrderStatus::PARTIALLY_FILLED);
        }
        
        updateTimestamp();
    }
    
    /**
     * @brief Thread-safe status update
     */
    void setStatus(OrderStatus status) {
        m_statusAtomic.store(status, std::memory_order_release);
        
        // If status is terminal, deactivate the order
        if (status == OrderStatus::FILLED || 
            status == OrderStatus::CANCELLED ||
            status == OrderStatus::REJECTED ||
            status == OrderStatus::EXPIRED) {
            m_isActiveAtomic.store(false, std::memory_order_release);
        }
        
        updateTimestamp();
    }
    
    /**
     * @brief Thread-safe deactivation
     */
    void deactivate() { 
        m_isActiveAtomic.store(false, std::memory_order_release);
        if (getStatus() == OrderStatus::NEW || 
            getStatus() == OrderStatus::PENDING ||
            getStatus() == OrderStatus::ACCEPTED) {
            setStatus(OrderStatus::CANCELLED);
        }
        updateTimestamp();
    }
    
    /**
     * @brief Mark order as accepted (resting in book)
     */
    void accept() {
        setStatus(OrderStatus::ACCEPTED);
    }
    
    /**
     * @brief Mark order as rejected
     */
    void reject() {
        setStatus(OrderStatus::REJECTED);
    }

    // Utility functions
    
    /**
     * @brief Convert Side enum to string
     */
    static const char* sideToString(Side side) {
        return side == Side::BUY ? "BUY" : "SELL";
    }
    
    /**
     * @brief Convert OrderType enum to string
     */
    static const char* typeToString(OrderType type) {
        switch (type) {
            case OrderType::MARKET:     return "MARKET";
            case OrderType::LIMIT:      return "LIMIT";
            case OrderType::STOP_LIMIT: return "STOP_LIMIT";
        }
        return "UNKNOWN";
    }
    
    /**
     * @brief Convert TimeInForce enum to string
     */
    static const char* tifToString(TimeInForce tif) {
        switch (tif) {
            case TimeInForce::GTC: return "GTC";
            case TimeInForce::IOC: return "IOC";
            case TimeInForce::FOK: return "FOK";
            case TimeInForce::DAY: return "DAY";
        }
        return "UNKNOWN";
    }
    
    /**
     * @brief Convert OrderStatus enum to string
     */
    static const char* statusToString(OrderStatus status) {
        switch (status) {
            case OrderStatus::NEW:              return "NEW";
            case OrderStatus::PENDING:          return "PENDING";
            case OrderStatus::ACCEPTED:         return "ACCEPTED";
            case OrderStatus::PARTIALLY_FILLED: return "PARTIALLY_FILLED";
            case OrderStatus::FILLED:           return "FILLED";
            case OrderStatus::CANCELLED:        return "CANCELLED";
            case OrderStatus::REJECTED:         return "REJECTED";
            case OrderStatus::EXPIRED:          return "EXPIRED";
        }
        return "UNKNOWN";
    }

private:
    OrderID       m_id;
    Side          m_side;
    OrderType     m_type;
    std::string   m_symbol;
    TimeInForce   m_tif;

    double        m_price;      ///< Limit price
    double        m_quantity;   ///< Initial/total quantity
    double        m_stopPrice;  ///< For STOP_LIMIT; 0 if not used.
    
    // Atomic fields for thread-safe access
    std::atomic<double> m_filledQtyAtomic;    ///< How much has been filled
    std::atomic<OrderStatus> m_statusAtomic;  ///< Current order status
    std::atomic<bool> m_isActiveAtomic;       ///< Whether order is still live
    
    // Timestamps
    Timestamp     m_createdAt;  ///< When order was created
    Timestamp     m_updatedAt;  ///< Last modification time
    
    /**
     * @brief Update the modification timestamp
     */
    void updateTimestamp() {
        m_updatedAt = std::chrono::steady_clock::now();
    }
};

#endif // ORDER_H
