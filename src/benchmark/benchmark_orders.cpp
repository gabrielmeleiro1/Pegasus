#include "benchmark.h"

#include "order.h"

#include <atomic>
#include <cmath>

namespace pegasus {

OrderBookBenchmark::OrderBookBenchmark()
    : m_symbolCount(1),
      m_threadCount(1),
      m_operationCount(100000),
      m_symbols({"BTC/USD"}),
      m_rng(std::random_device{}())
{
}

void OrderBookBenchmark::setSymbolCount(size_t count)
{
    m_symbolCount = count;
    m_symbols.clear();

    static const std::vector<std::string> baseAssets = {
        "BTC", "ETH", "SOL", "ADA", "DOT", "AVAX", "MATIC", "LINK", "XRP", "DOGE",
        "SHIB", "LTC", "UNI", "ATOM", "ETC", "XLM", "ALGO", "MANA", "SAND", "AXS"
    };

    static const std::vector<std::string> quoteAssets = {
        "USD", "USDT", "USDC", "EUR", "BTC", "ETH"
    };

    size_t maxSymbols = baseAssets.size() * quoteAssets.size();
    for (size_t i = 0; i < count && i < maxSymbols; ++i) {
        size_t baseIdx = i % baseAssets.size();
        size_t quoteIdx = (i / baseAssets.size()) % quoteAssets.size();
        if (baseAssets[baseIdx] == quoteAssets[quoteIdx]) {
            quoteIdx = (quoteIdx + 1) % quoteAssets.size();
        }
        m_symbols.push_back(baseAssets[baseIdx] + "/" + quoteAssets[quoteIdx]);
    }
}

void OrderBookBenchmark::setThreadCount(size_t count)
{
    m_threadCount = count;
}

void OrderBookBenchmark::setOperationCount(size_t count)
{
    m_operationCount = count;
}

std::vector<std::shared_ptr<Order>> OrderBookBenchmark::generateOrders(size_t count, bool randomSides)
{
    std::vector<std::shared_ptr<Order>> orders;
    orders.reserve(count);
    if (m_symbols.empty()) {
        return orders;
    }

    std::uniform_int_distribution<size_t> symbolDist(0, m_symbols.size() - 1);
    std::uniform_int_distribution<int> sideDist(0, 1);
    std::uniform_real_distribution<double> priceDist(100.0, 10000.0);
    std::uniform_real_distribution<double> qtyDist(0.1, 10.0);

    static std::atomic<Order::OrderID> nextOrderId{1};

    for (size_t i = 0; i < count; ++i) {
        Side side = randomSides ? (sideDist(m_rng) == 0 ? Side::BUY : Side::SELL)
                                : (i % 2 == 0 ? Side::BUY : Side::SELL);
        double price = std::round(priceDist(m_rng) * 100.0) / 100.0;
        double quantity = std::round(qtyDist(m_rng) * 1000.0) / 1000.0;

        orders.push_back(std::make_shared<Order>(
            nextOrderId++,
            side,
            OrderType::LIMIT,
            m_symbols[symbolDist(m_rng)],
            price,
            quantity
        ));
    }

    return orders;
}

} // namespace pegasus
