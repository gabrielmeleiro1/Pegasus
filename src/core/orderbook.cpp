#include "orderbook.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

namespace {

constexpr double PriceScale = 1000000.0;

} // namespace

OrderBook::OrderBook(const std::string& symbol)
    : m_symbol(symbol)
{
    m_stats.symbol = symbol;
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
        auto* limit = it->second.get();
        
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
            continue;
        }
        
        // Calculate the fill quantity
        double matchingOrderRemaining = matchingOrder->getRemainingQty();
        double fillQty = std::min(remainingQty, matchingOrderRemaining);
        double fillPrice = limit->getPrice();
        
        // Execute the fill
        order->fillQuantity(fillQty);
        matchingOrder->fillQuantity(fillQty);
        limit->reduceVolume(fillQty);
        
        // Update statistics
        m_stats.recordFill(fillPrice, fillQty);
        
        // Invoke the callback
        if (fillCallback) {
            fillCallback(FillEvent{
                m_symbol,
                order->getID(),
                matchingOrder->getID(),
                order->getSide(),
                fillPrice,
                fillQty,
                std::chrono::steady_clock::now()
            });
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
        auto* limit = it->second.get();
        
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
            continue;
        }
        
        // Calculate the fill quantity
        double matchingOrderRemaining = matchingOrder->getRemainingQty();
        double fillQty = std::min(remainingQty, matchingOrderRemaining);
        double fillPrice = limit->getPrice();
        
        // Execute the fill
        order->fillQuantity(fillQty);
        matchingOrder->fillQuantity(fillQty);
        limit->reduceVolume(fillQty);
        
        // Update statistics
        m_stats.recordFill(fillPrice, fillQty);
        
        // Invoke the callback
        if (fillCallback) {
            fillCallback(FillEvent{
                m_symbol,
                order->getID(),
                matchingOrder->getID(),
                order->getSide(),
                fillPrice,
                fillQty,
                std::chrono::steady_clock::now()
            });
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
    return keyToPrice(m_bids.begin()->first);
}

double OrderBook::getBestAsk() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_asks.empty()) {
        return std::numeric_limits<double>::max();
    }
    return keyToPrice(m_asks.begin()->first);
}

double OrderBook::getSpread() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_bids.empty() || m_asks.empty()) {
        return 0.0;
    }
    return keyToPrice(m_asks.begin()->first) - keyToPrice(m_bids.begin()->first);
}

double OrderBook::getMidPrice() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_bids.empty() || m_asks.empty()) {
        return 0.0;
    }
    return (keyToPrice(m_asks.begin()->first) + keyToPrice(m_bids.begin()->first)) / 2.0;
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
    snapshot.bestBid = m_bids.empty() ? 0.0 : keyToPrice(m_bids.begin()->first);
    snapshot.bestAsk = m_asks.empty() ? std::numeric_limits<double>::max() : keyToPrice(m_asks.begin()->first);
    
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
        level.price = keyToPrice(price);
        level.quantity = limit->getTotalVolume();
        level.orderCount = static_cast<int>(limit->getOrderCount());
        snapshot.bids.push_back(level);
        count++;
    }
    
    // Collect ask levels
    count = 0;
    for (const auto& [price, limit] : m_asks) {
        if (count >= maxLevels) break;
        PriceLevel level;
        level.price = keyToPrice(price);
        level.quantity = limit->getTotalVolume();
        level.orderCount = static_cast<int>(limit->getOrderCount());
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
    
    PriceKey price = priceToKey(order->getPrice());
    Limit* limit = nullptr;
    
    if (order->getSide() == Side::BUY) {
        auto it = m_bids.find(price);
        if (it == m_bids.end()) {
            auto [newIt, inserted] = m_bids.emplace(price, std::make_unique<Limit>(keyToPrice(price)));
            (void)inserted;
            limit = newIt->second.get();
        } else {
            limit = it->second.get();
        }
    } else {
        auto it = m_asks.find(price);
        if (it == m_asks.end()) {
            auto [newIt, inserted] = m_asks.emplace(price, std::make_unique<Limit>(keyToPrice(price)));
            (void)inserted;
            limit = newIt->second.get();
        } else {
            limit = it->second.get();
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
    PriceKey price = priceToKey(order->getPrice());
    
    if (order->getSide() == Side::BUY) {
        auto limitIt = m_bids.find(price);
        if (limitIt == m_bids.end()) {
            return false;
        }
        
        limitIt->second->removeOrder(order);
        
        if (limitIt->second->empty()) {
            m_bids.erase(limitIt);
        }
    } else {
        auto limitIt = m_asks.find(price);
        if (limitIt == m_asks.end()) {
            return false;
        }
        
        limitIt->second->removeOrder(order);
        
        if (limitIt->second->empty()) {
            m_asks.erase(limitIt);
        }
    }
    
    return true;
}

OrderBook::PriceKey OrderBook::priceToKey(double price)
{
    return static_cast<PriceKey>(std::llround(price * PriceScale));
}

double OrderBook::keyToPrice(PriceKey key)
{
    return static_cast<double>(key) / PriceScale;
}
