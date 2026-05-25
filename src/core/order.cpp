#include "order.h"
#include "exceptions.h"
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
        throw pegasus::InvalidOrderException(pegasus::InvalidOrderException::Reason::INVALID_QUANTITY);
    }
    
    // For limit and stop-limit orders, price must be positive
    if ((type == OrderType::LIMIT || type == OrderType::STOP_LIMIT) && price <= 0) {
        throw pegasus::InvalidOrderException(pegasus::InvalidOrderException::Reason::INVALID_PRICE);
    }
    
    // For stop-limit orders, stop price must be positive
    if (type == OrderType::STOP_LIMIT && stopPrice <= 0) {
        throw pegasus::InvalidOrderException(pegasus::InvalidOrderException::Reason::INVALID_STOP_PRICE);
    }
    
    // Symbol must not be empty
    if (symbol.empty()) {
        throw pegasus::InvalidOrderException(pegasus::InvalidOrderException::Reason::INVALID_SYMBOL);
    }
}
