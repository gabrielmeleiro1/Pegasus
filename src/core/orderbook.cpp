#include "orderbook.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr double PriceScale = 1000000.0;

double remainingQuantity(const OrderBook::OrderPtr& order)
{
    return order->getQuantity() - order->getFilledQty();
}

} // namespace

OrderBook::OrderBook(const std::string& symbol)
    : m_symbol(symbol)
{
}

bool OrderBook::addOrder(OrderPtr order, const ExecutionCallback& executionCallback)
{
    if (!isSupportedOrder(order)) {
        return false;
    }

    if (m_orders.find(order->getID()) != m_orders.end()) {
        return false;
    }

    return matchOrder(order, executionCallback);
}

bool OrderBook::cancelOrder(Order::OrderID orderId)
{
    auto it = m_orders.find(orderId);
    if (it == m_orders.end()) {
        return false;
    }

    OrderPtr order = it->second;
    order->deactivate();
    return removeOrderFromBook(order);
}

bool OrderBook::matchOrder(OrderPtr order, const ExecutionCallback& executionCallback)
{
    if (!isSupportedOrder(order)) {
        return false;
    }

    double remainingQty = remainingQuantity(order);

    if (order->getSide() == Side::BUY) {
        while (remainingQty > 0.0 && !m_asks.empty()) {
            auto it = m_asks.begin();
            Limit* limit = it->second.get();

            if (order->getType() == OrderType::LIMIT && limit->getPrice() > order->getPrice()) {
                break;
            }

            auto matchingOrder = limit->frontOrder();
            if (!matchingOrder) {
                m_asks.erase(it);
                continue;
            }

            double fillQty = std::min(remainingQty, remainingQuantity(matchingOrder));
            double fillPrice = limit->getPrice();

            order->fillQuantity(fillQty);
            matchingOrder->fillQuantity(fillQty);
            limit->reduceVolume(fillQty);

            if (executionCallback) {
                executionCallback(Execution{
                    m_symbol,
                    fillPrice,
                    fillQty,
                    order->getSide(),
                    order->getID(),
                    matchingOrder->getID()
                });
            }

            remainingQty -= fillQty;

            if (remainingQuantity(matchingOrder) <= 0.0) {
                matchingOrder->deactivate();
                removeOrderFromBook(matchingOrder);
            }
        }
    } else {
        while (remainingQty > 0.0 && !m_bids.empty()) {
            auto it = m_bids.begin();
            Limit* limit = it->second.get();

            if (order->getType() == OrderType::LIMIT && limit->getPrice() < order->getPrice()) {
                break;
            }

            auto matchingOrder = limit->frontOrder();
            if (!matchingOrder) {
                m_bids.erase(it);
                continue;
            }

            double fillQty = std::min(remainingQty, remainingQuantity(matchingOrder));
            double fillPrice = limit->getPrice();

            order->fillQuantity(fillQty);
            matchingOrder->fillQuantity(fillQty);
            limit->reduceVolume(fillQty);

            if (executionCallback) {
                executionCallback(Execution{
                    m_symbol,
                    fillPrice,
                    fillQty,
                    order->getSide(),
                    order->getID(),
                    matchingOrder->getID()
                });
            }

            remainingQty -= fillQty;

            if (remainingQuantity(matchingOrder) <= 0.0) {
                matchingOrder->deactivate();
                removeOrderFromBook(matchingOrder);
            }
        }
    }

    if (remainingQuantity(order) <= 0.0) {
        order->deactivate();
        return true;
    }

    if (order->getType() == OrderType::LIMIT) {
        addOrderToBook(order);
    } else {
        order->deactivate();
    }

    return true;
}

double OrderBook::getBestBid() const
{
    if (m_bids.empty()) {
        return 0.0;
    }
    return keyToPrice(m_bids.begin()->first);
}

double OrderBook::getBestAsk() const
{
    if (m_asks.empty()) {
        return std::numeric_limits<double>::max();
    }
    return keyToPrice(m_asks.begin()->first);
}

std::vector<PriceLevel> OrderBook::getBidLevels(std::size_t maxLevels) const
{
    std::vector<PriceLevel> levels;
    levels.reserve(std::min(maxLevels, m_bids.size()));

    for (const auto& [price, limit] : m_bids) {
        double quantity = limit->getTotalVolume();
        if (quantity > 0.0) {
            levels.push_back({keyToPrice(price), quantity});
        }
        if (levels.size() >= maxLevels) {
            break;
        }
    }

    return levels;
}

std::vector<PriceLevel> OrderBook::getAskLevels(std::size_t maxLevels) const
{
    std::vector<PriceLevel> levels;
    levels.reserve(std::min(maxLevels, m_asks.size()));

    for (const auto& [price, limit] : m_asks) {
        double quantity = limit->getTotalVolume();
        if (quantity > 0.0) {
            levels.push_back({keyToPrice(price), quantity});
        }
        if (levels.size() >= maxLevels) {
            break;
        }
    }

    return levels;
}

void OrderBook::addOrderToBook(OrderPtr order)
{
    PriceKey price = priceToKey(order->getPrice());
    Limit* limit = nullptr;

    if (order->getSide() == Side::BUY) {
        auto it = m_bids.find(price);
        if (it == m_bids.end()) {
            auto [newIt, _] = m_bids.emplace(price, std::make_unique<Limit>(keyToPrice(price)));
            limit = newIt->second.get();
        } else {
            limit = it->second.get();
        }
    } else {
        auto it = m_asks.find(price);
        if (it == m_asks.end()) {
            auto [newIt, _] = m_asks.emplace(price, std::make_unique<Limit>(keyToPrice(price)));
            limit = newIt->second.get();
        } else {
            limit = it->second.get();
        }
    }

    limit->addOrder(order);
    m_orders[order->getID()] = order;
}

bool OrderBook::removeOrderFromBook(OrderPtr order)
{
    auto it = m_orders.find(order->getID());
    if (it == m_orders.end()) {
        return false;
    }

    m_orders.erase(it);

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

bool OrderBook::isSupportedOrder(const OrderPtr& order) const
{
    if (!order || !order->isActive()) {
        return false;
    }
    if (order->getQuantity() <= 0.0 || remainingQuantity(order) <= 0.0) {
        return false;
    }
    if (order->getType() == OrderType::STOP_LIMIT) {
        return false;
    }
    if (order->getType() == OrderType::LIMIT && order->getPrice() <= 0.0) {
        return false;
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
