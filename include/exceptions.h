#ifndef PEGASUS_EXCEPTIONS_H
#define PEGASUS_EXCEPTIONS_H

#include <exception>
#include <stdexcept>
#include <string>
#include <cstdint>

namespace pegasus {

/**
 * @brief Base exception class for all Pegasus trading system exceptions
 */
class PegasusException : public std::exception {
public:
    explicit PegasusException(const std::string& message)
        : m_message(message) {}
    
    const char* what() const noexcept override {
        return m_message.c_str();
    }
    
protected:
    std::string m_message;
};

/**
 * @brief Exception thrown for invalid order parameters
 */
class InvalidOrderException : public std::invalid_argument {
public:
    enum class Reason {
        INVALID_QUANTITY,
        INVALID_PRICE,
        INVALID_SYMBOL,
        INVALID_STOP_PRICE,
        INVALID_ORDER_TYPE,
        DUPLICATE_ORDER_ID
    };
    
    InvalidOrderException(Reason reason, const std::string& details = "")
        : std::invalid_argument(buildMessage(reason, details)),
          m_reason(reason) {}
    
    Reason getReason() const { return m_reason; }
    
private:
    Reason m_reason;
    
    static std::string buildMessage(Reason reason, const std::string& details) {
        std::string msg = "Invalid order: ";
        switch (reason) {
            case Reason::INVALID_QUANTITY:
                msg += "quantity must be positive";
                break;
            case Reason::INVALID_PRICE:
                msg += "price must be positive for limit orders";
                break;
            case Reason::INVALID_SYMBOL:
                msg += "symbol cannot be empty";
                break;
            case Reason::INVALID_STOP_PRICE:
                msg += "stop price must be positive for stop-limit orders";
                break;
            case Reason::INVALID_ORDER_TYPE:
                msg += "unsupported order type";
                break;
            case Reason::DUPLICATE_ORDER_ID:
                msg += "order ID already exists";
                break;
        }
        if (!details.empty()) {
            msg += " (" + details + ")";
        }
        return msg;
    }
};

/**
 * @brief Exception thrown when an order is not found
 */
class OrderNotFoundException : public PegasusException {
public:
    explicit OrderNotFoundException(uint64_t orderId)
        : PegasusException("Order not found: ID " + std::to_string(orderId)),
          m_orderId(orderId) {}
    
    uint64_t getOrderId() const { return m_orderId; }
    
private:
    uint64_t m_orderId;
};

/**
 * @brief Exception thrown when an order book is not found
 */
class OrderBookNotFoundException : public PegasusException {
public:
    explicit OrderBookNotFoundException(const std::string& symbol)
        : PegasusException("Order book not found for symbol: " + symbol),
          m_symbol(symbol) {}
    
    const std::string& getSymbol() const { return m_symbol; }
    
private:
    std::string m_symbol;
};

/**
 * @brief Exception thrown for order operations that failed
 */
class OrderOperationException : public PegasusException {
public:
    enum class Operation {
        ADD,
        CANCEL,
        MODIFY,
        MATCH
    };
    
    OrderOperationException(Operation op, const std::string& reason)
        : PegasusException(buildMessage(op, reason)),
          m_operation(op) {}
    
    Operation getOperation() const { return m_operation; }
    
private:
    Operation m_operation;
    
    static std::string buildMessage(Operation op, const std::string& reason) {
        std::string msg = "Order operation failed (";
        switch (op) {
            case Operation::ADD:    msg += "add"; break;
            case Operation::CANCEL: msg += "cancel"; break;
            case Operation::MODIFY: msg += "modify"; break;
            case Operation::MATCH:  msg += "match"; break;
        }
        msg += "): " + reason;
        return msg;
    }
};

/**
 * @brief Exception thrown when the trading system is in an invalid state
 */
class TradingSystemException : public PegasusException {
public:
    explicit TradingSystemException(const std::string& message)
        : PegasusException("Trading system error: " + message) {}
};

/**
 * @brief Exception thrown for concurrency-related errors
 */
class ConcurrencyException : public PegasusException {
public:
    explicit ConcurrencyException(const std::string& message)
        : PegasusException("Concurrency error: " + message) {}
};

} // namespace pegasus

#endif // PEGASUS_EXCEPTIONS_H
