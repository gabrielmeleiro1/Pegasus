#include "orderbook.h"
#include <algorithm>
#include <cassert>
#include <limits>

OrderBook::OrderBook(const std::string& symbol)
    : m_symbol(symbol)
{
    m_stats.symbol = symbol;
}

OrderBook::~OrderBook()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    
    // Clean up all limits
    for (auto& [price, limit] : m_bids) {
        delete limit;
    }
    
    for (auto& [price, limit] : m_asks) {
        delete limit;
    }
}

bool OrderBook::addOrder(OrderPtr order, const FillCallback& fillCallback)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    
    // Validate order
    if (!order || !order->isActive()) {
        return false;
    }
    
    // Make sure order ID is unique
    if (m_orders.find(order->getID()) != m_orders.end()) {
        return false;
    }
    
    // Update statistics
    m_stats.totalOrders++;
    
    // For market orders, immediately try to match
    if (order->getType() == OrderType::MARKET) {
        if (order->getSide() == Side::BUY) {
            matchBuyOrderInternal(order, fillCallback);
        } else {
            matchSellOrderInternal(order, fillCallback);
        }
        
        // Market orders are never added to the book
        if (!order->isFilled()) {
            order->deactivate();
        }
        return true;
    }
    
    // For limit orders, try to match first, then add remainder to book
    if (order->getSide() == Side::BUY) {
        matchBuyOrderInternal(order, fillCallback);
    } else {
        matchSellOrderInternal(order, fillCallback);
    }
    
    // If there's remaining quantity and order is still active, add to book
    if (order->isActive() && order->getRemainingQty() > 0) {
        addOrderToBook(order);
        order->accept();
    }
    
    return true;
}

bool OrderBook::cancelOrder(Order::OrderID orderId)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    
    auto it = m_orders.find(orderId);
    if (it == m_orders.end()) {
        return false;
    }
    
    OrderPtr order = it->second;
    
    // Deactivate the order
    order->deactivate();
    
    // Update statistics
    m_stats.totalCancels++;
    
    // Remove from the book
    return removeOrderFromBook(order);
}

bool OrderBook::modifyOrder(Order::OrderID orderId, double newPrice, double newQuantity)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    
    auto it = m_orders.find(orderId);
    if (it == m_orders.end()) {
        return false;
    }
    
    OrderPtr oldOrder = it->second;
    
    // Get current values
    double currentPrice = oldOrder->getPrice();
    double currentQty = oldOrder->getRemainingQty();
    
    // Determine new values
    double finalPrice = (newPrice > 0) ? newPrice : currentPrice;
    double finalQty = (newQuantity > 0) ? newQuantity : currentQty;
    
    // If price changed, we need to remove and re-add (loses time priority)
    // If only quantity changed, we can modify in place
    bool priceChanged = (std::abs(finalPrice - currentPrice) > 1e-9);
    
    if (priceChanged) {
        // Remove old order
        removeOrderFromBook(oldOrder);
        oldOrder->deactivate();
        
        // Create new order (this is a cancel-replace)
        // Note: In a real system, you'd want a new order ID for audit purposes
        // Here we're simplifying by keeping the same ID
        return false; // For now, require explicit cancel + new order for price changes
    }
    
    // Quantity-only modification
    if (finalQty < currentQty) {
        // Reducing quantity is allowed
        oldOrder->setQuantity(oldOrder->getFilledQty() + finalQty);
        return true;
    } else if (finalQty > currentQty) {
        // Increasing quantity loses time priority in most exchanges
        // For simplicity, we'll allow it but note it's not standard
        oldOrder->setQuantity(oldOrder->getFilledQty() + finalQty);
        return true;
    }
    
    return true; // No change needed
}

bool OrderBook::matchOrder(OrderPtr order, const FillCallback& fillCallback)
{
    // Note: This is a public method that acquires the lock.
    // For internal calls, use matchBuyOrder/matchSellOrder directly with lock already held.
    std::lock_guard<std::mutex> lock(m_mutex);
    
    // Basic validations
    if (!order || !order->isActive()) {
        return false;
    }
    
    if (order->getSide() == Side::BUY) {
        return matchBuyOrderInternal(order, fillCallback);
    } else {
        return matchSellOrderInternal(order, fillCallback);
    }
}

bool OrderBook::matchBuyOrder(OrderPtr order, const FillCallback& fillCallback)
{
    // Public wrapper that acquires lock
    std::lock_guard<std::mutex> lock(m_mutex);
    return matchBuyOrderInternal(order, fillCallback);
}

bool OrderBook::matchBuyOrderInternal(OrderPtr order, const FillCallback& fillCallback)
{
    // Note: Must be called with m_mutex already held
    
    double remainingQty = order->getRemainingQty();
    
    while (remainingQty > 0 && !m_asks.empty()) {
        // Get the best price on the ask side
        auto it = m_asks.begin();
        auto limit = it->second;
        
        // For a limit order, check if the price is acceptable
        if (order->getType() == OrderType::LIMIT) {
            if (limit->getPrice() > order->getPrice()) {
                break;  // No more matching prices
            }
        }
        
        // Get the first order at this limit
        auto matchingOrder = limit->frontOrder();
        if (!matchingOrder) {
            m_asks.erase(it);
            delete limit;
            continue;
        }
        
        // Calculate the fill quantity
        double matchingOrderRemaining = matchingOrder->getRemainingQty();
        double fillQty = std::min(remainingQty, matchingOrderRemaining);
        double fillPrice = limit->getPrice();
        
        // Execute the fill
        order->fillQuantity(fillQty);
        matchingOrder->fillQuantity(fillQty);
        
        // Update statistics
        m_stats.recordFill(fillPrice, fillQty);
        
        // Invoke the callback
        if (fillCallback) {
            fillCallback(m_symbol, fillPrice, fillQty, 1.0); // 1.0 = BUY
        }
        
        // Update remaining quantity
        remainingQty = order->getRemainingQty();
        
        // If the matching order is now fully filled, remove it from the limit
        // (but don't call removeOrderFromBook which might delete the limit we're still using)
        if (matchingOrder->isFilled()) {
            matchingOrder->deactivate();
            // Remove from orders map
            m_orders.erase(matchingOrder->getID());
            // Remove from limit
            limit->removeOrder(matchingOrder);
        }
        
        // Now check if the limit is empty and remove it
        if (limit->empty()) {
            m_asks.erase(it);
            delete limit;
        }
    }
    
    // Check if order is fully filled
    if (order->isFilled()) {
        order->deactivate();
        return true;
    }
    
    // For market orders that don't fully fill
    if (order->getType() == OrderType::MARKET) {
        order->deactivate();
    }
    
    return true;
}

bool OrderBook::matchSellOrder(OrderPtr order, const FillCallback& fillCallback)
{
    // Public wrapper that acquires lock
    std::lock_guard<std::mutex> lock(m_mutex);
    return matchSellOrderInternal(order, fillCallback);
}

bool OrderBook::matchSellOrderInternal(OrderPtr order, const FillCallback& fillCallback)
{
    // Note: Must be called with m_mutex already held
    
    double remainingQty = order->getRemainingQty();
    
    while (remainingQty > 0 && !m_bids.empty()) {
        // Get the best price on the bid side
        auto it = m_bids.begin();
        auto limit = it->second;
        
        // For a limit order, check if the price is acceptable
        if (order->getType() == OrderType::LIMIT) {
            if (limit->getPrice() < order->getPrice()) {
                break;  // No more matching prices
            }
        }
        
        // Get the first order at this limit
        auto matchingOrder = limit->frontOrder();
        if (!matchingOrder) {
            m_bids.erase(it);
            delete limit;
            continue;
        }
        
        // Calculate the fill quantity
        double matchingOrderRemaining = matchingOrder->getRemainingQty();
        double fillQty = std::min(remainingQty, matchingOrderRemaining);
        double fillPrice = limit->getPrice();
        
        // Execute the fill
        order->fillQuantity(fillQty);
        matchingOrder->fillQuantity(fillQty);
        
        // Update statistics
        m_stats.recordFill(fillPrice, fillQty);
        
        // Invoke the callback
        if (fillCallback) {
            fillCallback(m_symbol, fillPrice, fillQty, -1.0); // -1.0 = SELL
        }
        
        // Update remaining quantity
        remainingQty = order->getRemainingQty();
        
        // If the matching order is now fully filled, remove it from the limit
        // (but don't call removeOrderFromBook which might delete the limit we're still using)
        if (matchingOrder->isFilled()) {
            matchingOrder->deactivate();
            // Remove from orders map
            m_orders.erase(matchingOrder->getID());
            // Remove from limit
            limit->removeOrder(matchingOrder);
        }
        
        // Now check if the limit is empty and remove it
        if (limit->empty()) {
            m_bids.erase(it);
            delete limit;
        }
    }
    
    // Check if order is fully filled
    if (order->isFilled()) {
        order->deactivate();
        return true;
    }
    
    // For market orders that don't fully fill
    if (order->getType() == OrderType::MARKET) {
        order->deactivate();
    }
    
    return true;
}

double OrderBook::getBestBid() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_bids.empty()) {
        return 0.0;
    }
    return m_bids.begin()->first;
}

double OrderBook::getBestAsk() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_asks.empty()) {
        return std::numeric_limits<double>::max();
    }
    return m_asks.begin()->first;
}

double OrderBook::getSpread() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_bids.empty() || m_asks.empty()) {
        return 0.0;
    }
    return m_asks.begin()->first - m_bids.begin()->first;
}

double OrderBook::getMidPrice() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_bids.empty() || m_asks.empty()) {
        return 0.0;
    }
    return (m_asks.begin()->first + m_bids.begin()->first) / 2.0;
}

double OrderBook::getBestBidVolume() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_bids.empty()) {
        return 0.0;
    }
    return m_bids.begin()->second->getTotalVolume();
}

double OrderBook::getBestAskVolume() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_asks.empty()) {
        return 0.0;
    }
    return m_asks.begin()->second->getTotalVolume();
}

size_t OrderBook::getDepth(Side side) const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return (side == Side::BUY) ? m_bids.size() : m_asks.size();
}

OrderBook::OrderPtr OrderBook::getOrder(Order::OrderID orderId) const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_orders.find(orderId);
    if (it != m_orders.end()) {
        return it->second;
    }
    return nullptr;
}

OrderBookSnapshot OrderBook::getSnapshot(size_t maxLevels) const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    
    OrderBookSnapshot snapshot;
    snapshot.symbol = m_symbol;
    snapshot.timestamp = std::chrono::steady_clock::now();
    
    // Get best bid/ask
    snapshot.bestBid = m_bids.empty() ? 0.0 : m_bids.begin()->first;
    snapshot.bestAsk = m_asks.empty() ? std::numeric_limits<double>::max() : m_asks.begin()->first;
    
    if (!m_bids.empty() && !m_asks.empty()) {
        snapshot.spread = snapshot.bestAsk - snapshot.bestBid;
    } else {
        snapshot.spread = 0.0;
    }
    
    // Collect bid levels
    size_t count = 0;
    for (const auto& [price, limit] : m_bids) {
        if (count >= maxLevels) break;
        PriceLevel level;
        level.price = price;
        level.quantity = limit->getTotalVolume();
        level.orderCount = 0; // Would need to track this in Limit class
        snapshot.bids.push_back(level);
        count++;
    }
    
    // Collect ask levels
    count = 0;
    for (const auto& [price, limit] : m_asks) {
        if (count >= maxLevels) break;
        PriceLevel level;
        level.price = price;
        level.quantity = limit->getTotalVolume();
        level.orderCount = 0;
        snapshot.asks.push_back(level);
        count++;
    }
    
    return snapshot;
}

void OrderBook::resetStats()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_stats = OrderBookStats();
    m_stats.symbol = m_symbol;
}

void OrderBook::addOrderToBook(OrderPtr order)
{
    // Note: Must be called with m_mutex held
    
    double price = order->getPrice();
    LimitPtr limit;
    
    if (order->getSide() == Side::BUY) {
        auto it = m_bids.find(price);
        if (it == m_bids.end()) {
            limit = new Limit(price);
            m_bids[price] = limit;
        } else {
            limit = it->second;
        }
    } else {
        auto it = m_asks.find(price);
        if (it == m_asks.end()) {
            limit = new Limit(price);
            m_asks[price] = limit;
        } else {
            limit = it->second;
        }
    }
    
    // Add the order to the limit
    limit->addOrder(order);
    
    // Add to our ID -> order map for quick lookup
    m_orders[order->getID()] = order;
}

bool OrderBook::removeOrderFromBook(OrderPtr order)
{
    // Note: Must be called with m_mutex held
    
    // First, find the order in our ID map
    auto it = m_orders.find(order->getID());
    if (it == m_orders.end()) {
        return false;
    }
    
    // Remove from ID map
    m_orders.erase(it);
    
    // Get the price limit based on side
    double price = order->getPrice();
    
    if (order->getSide() == Side::BUY) {
        auto limitIt = m_bids.find(price);
        if (limitIt == m_bids.end()) {
            return false;
        }
        
        LimitPtr limit = limitIt->second;
        limit->removeOrder(order);
        
        if (limit->empty()) {
            delete limit;
            m_bids.erase(limitIt);
        }
    } else {
        auto limitIt = m_asks.find(price);
        if (limitIt == m_asks.end()) {
            return false;
        }
        
        LimitPtr limit = limitIt->second;
        limit->removeOrder(order);
        
        if (limit->empty()) {
            delete limit;
            m_asks.erase(limitIt);
        }
    }
    
    return true;
}
