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
    FillEvents fillEvents;
    bool result = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        result = processOrderLocked(order, fillEvents);
    }

    dispatchFillEvents(fillEvents, fillCallback);
    return result;
}

bool OrderBook::processOrderLocked(OrderPtr order, FillEvents& fillEvents)
{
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
            matchBuyOrderInternal(order, fillEvents);
        } else {
            matchSellOrderInternal(order, fillEvents);
        }
        
        // Market orders are never added to the book
        if (!order->isFilled()) {
            order->deactivate();
        }
        return true;
    }
    
    // For limit orders, try to match first, then add remainder to book
    if (order->getSide() == Side::BUY) {
        matchBuyOrderInternal(order, fillEvents);
    } else {
        matchSellOrderInternal(order, fillEvents);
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
    FillEvents fillEvents;
    bool result = false;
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
        if (!removeOrderFromBook(oldOrder)) {
            return false;
        }

        oldOrder->setPrice(finalPrice);
        oldOrder->setQuantity(oldOrder->getFilledQty() + finalQty);
        result = processOrderLocked(oldOrder, fillEvents);
    } else {
        Limit* limit = findLimitForOrder(oldOrder);
        if (!limit) {
            return false;
        }

        double volumeDelta = finalQty - currentQty;
        oldOrder->setQuantity(oldOrder->getFilledQty() + finalQty);
        limit->changeVolume(volumeDelta);
        result = true;
    }
    }

    dispatchFillEvents(fillEvents, nullptr);
    return result;
}

bool OrderBook::matchOrder(OrderPtr order, const FillCallback& fillCallback)
{
    return addOrder(order, fillCallback);
}

bool OrderBook::matchBuyOrder(OrderPtr order, const FillCallback& fillCallback)
{
    FillEvents fillEvents;
    bool result = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        result = matchBuyOrderInternal(order, fillEvents);
    }
    dispatchFillEvents(fillEvents, fillCallback);
    return result;
}

bool OrderBook::matchBuyOrderInternal(OrderPtr order, FillEvents& fillEvents)
{
    return matchAgainst(order, m_asks, [](double askPrice, double buyPrice) {
        return askPrice <= buyPrice;
    }, fillEvents);
}

bool OrderBook::matchSellOrder(OrderPtr order, const FillCallback& fillCallback)
{
    FillEvents fillEvents;
    bool result = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        result = matchSellOrderInternal(order, fillEvents);
    }
    dispatchFillEvents(fillEvents, fillCallback);
    return result;
}

bool OrderBook::matchSellOrderInternal(OrderPtr order, FillEvents& fillEvents)
{
    return matchAgainst(order, m_bids, [](double bidPrice, double sellPrice) {
        return bidPrice >= sellPrice;
    }, fillEvents);
}

template <typename LimitMap, typename Crosses>
bool OrderBook::matchAgainst(OrderPtr order,
                             LimitMap& oppositeBook,
                             Crosses crosses,
                             FillEvents& fillEvents)
{
    double remainingQty = order->getRemainingQty();

    while (remainingQty > 0 && !oppositeBook.empty()) {
        auto it = oppositeBook.begin();
        auto* limit = it->second.get();

        if (order->getType() == OrderType::LIMIT && !crosses(limit->getPrice(), order->getPrice())) {
            break;
        }

        auto matchingOrder = limit->frontOrder();
        if (!matchingOrder) {
            oppositeBook.erase(it);
            continue;
        }

        double matchingOrderRemaining = matchingOrder->getRemainingQty();
        double fillQty = std::min(remainingQty, matchingOrderRemaining);
        double fillPrice = limit->getPrice();

        order->fillQuantity(fillQty);
        matchingOrder->fillQuantity(fillQty);
        limit->reduceVolume(fillQty);

        m_stats.recordFill(fillPrice, fillQty);

        fillEvents.push_back(FillEvent{
            m_symbol,
            order->getID(),
            matchingOrder->getID(),
            order->getSide(),
            fillPrice,
            fillQty,
            std::chrono::steady_clock::now()
        });

        remainingQty = order->getRemainingQty();

        if (matchingOrder->isFilled()) {
            matchingOrder->deactivate();
            m_orders.erase(matchingOrder->getID());
            limit->removeOrder(matchingOrder);
        }

        if (limit->empty()) {
            oppositeBook.erase(it);
        }
    }

    if (order->isFilled()) {
        order->deactivate();
        return true;
    }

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

size_t OrderBook::getTotalOrderCount() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_orders.size();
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

OrderBookStats OrderBook::getStats() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_stats;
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

Limit* OrderBook::findLimitForOrder(const OrderPtr& order) const
{
    PriceKey price = priceToKey(order->getPrice());

    if (order->getSide() == Side::BUY) {
        auto it = m_bids.find(price);
        return it == m_bids.end() ? nullptr : it->second.get();
    }

    auto it = m_asks.find(price);
    return it == m_asks.end() ? nullptr : it->second.get();
}

void OrderBook::dispatchFillEvents(const FillEvents& fillEvents, const FillCallback& fillCallback)
{
    if (!fillCallback) {
        return;
    }

    for (const auto& fill : fillEvents) {
        fillCallback(fill);
    }
}

OrderBook::PriceKey OrderBook::priceToKey(double price)
{
    return static_cast<PriceKey>(std::llround(price * PriceScale));
}

double OrderBook::keyToPrice(PriceKey key)
{
    return static_cast<double>(key) / PriceScale;
}
