#include "order.h"
#include <stdexcept>

Order::Order(OrderID id,
             Side side,
             OrderType type,
             const std::string& symbol,
             double price,
             double quantity,
             double stopPrice,
             TimeInForce tif)
    : m_id(id),
      m_side(side),
      m_type(type),
      m_symbol(symbol),
      m_tif(tif),
      m_price(price),
      m_quantity(quantity),
      m_stopPrice(stopPrice),
      m_filledQtyAtomic(0.0),
      m_statusAtomic(OrderStatus::NEW),
      m_isActiveAtomic(true),
      m_createdAt(std::chrono::steady_clock::now()),
      m_updatedAt(std::chrono::steady_clock::now())
{
    // Validate order parameters
    if (quantity <= 0) {
        throw std::invalid_argument("Order quantity must be positive");
    }
    
    // For limit and stop-limit orders, price must be positive
    if ((type == OrderType::LIMIT || type == OrderType::STOP_LIMIT) && price <= 0) {
        throw std::invalid_argument("Limit order price must be positive");
    }
    
    // For stop-limit orders, stop price must be positive
    if (type == OrderType::STOP_LIMIT && stopPrice <= 0) {
        throw std::invalid_argument("Stop-limit order requires a positive stop price");
    }
    
    // Symbol must not be empty
    if (symbol.empty()) {
        throw std::invalid_argument("Order symbol cannot be empty");
    }
}
