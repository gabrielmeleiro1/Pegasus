#include "limit.h"
#include <iterator>
#include <cassert>

Limit::Limit(double price)
    : m_price(price),
      m_totalVolumeAtomic(0.0),
      m_orderCountAtomic(0),
      m_ordersMutex()
{
}

void Limit::addOrder(OrderPtr order)
{
    if (!order) {
        return;
    }
    
    // Get remaining quantity for this order
    double remainingQty = order->getRemainingQty();
    
    // Insert at the back of the FIFO list with mutex protection
    {
        std::lock_guard<std::mutex> lock(m_ordersMutex);
        m_orders.push_back(order);
    }

    // Update counters
    adjustVolume(remainingQty);
    adjustOrderCount(1);
}

bool Limit::removeOrder(OrderPtr order)
{
    if (!order) {
        return false;
    }
    
    bool orderFound = false;
    double totalVolume = 0.0;
    
    {
        std::lock_guard<std::mutex> lock(m_ordersMutex);
        
        // Find the order in O(n) time in std::list
        auto it = std::find(m_orders.begin(), m_orders.end(), order);
        if (it != m_orders.end()) {
            m_orders.erase(it);
            for (const auto& restingOrder : m_orders) {
                totalVolume += restingOrder->getRemainingQty();
            }
            orderFound = true;
        }
    }
    
    if (orderFound) {
        m_totalVolumeAtomic.store(totalVolume, std::memory_order_release);
        adjustOrderCount(-1);
    }
    
    return orderFound;
}

void Limit::reduceVolume(double quantity)
{
    if (quantity > 0.0) {
        adjustVolume(-quantity);
    }
}

void Limit::changeVolume(double delta)
{
    adjustVolume(delta);
}

Limit::OrderPtr Limit::frontOrder() const
{
    std::lock_guard<std::mutex> lock(m_ordersMutex);
    if (m_orders.empty()) {
        return nullptr;
    }
    return m_orders.front();
}

Limit::OrderPtr Limit::backOrder() const
{
    std::lock_guard<std::mutex> lock(m_ordersMutex);
    if (m_orders.empty()) {
        return nullptr;
    }
    return m_orders.back();
}

std::vector<Limit::OrderPtr> Limit::getOrders() const
{
    std::lock_guard<std::mutex> lock(m_ordersMutex);
    return std::vector<OrderPtr>(m_orders.begin(), m_orders.end());
}

void Limit::adjustVolume(double delta)
{
    double old_value = m_totalVolumeAtomic.load(std::memory_order_relaxed);
    double new_value;
    do {
        new_value = old_value + delta;
        // Ensure volume doesn't go negative
        if (new_value < 0) new_value = 0;
    } while (!m_totalVolumeAtomic.compare_exchange_weak(old_value, new_value, 
                                                        std::memory_order_release,
                                                        std::memory_order_relaxed));
}

void Limit::adjustOrderCount(int delta)
{
    if (delta > 0) {
        m_orderCountAtomic.fetch_add(static_cast<size_t>(delta), std::memory_order_release);
    } else if (delta < 0) {
        size_t current = m_orderCountAtomic.load(std::memory_order_acquire);
        size_t decrement = static_cast<size_t>(-delta);
        if (current >= decrement) {
            m_orderCountAtomic.fetch_sub(decrement, std::memory_order_release);
        } else {
            m_orderCountAtomic.store(0, std::memory_order_release);
        }
    }
}
