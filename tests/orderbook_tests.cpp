#include "orderbook.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Fill
{
    double price;
    double quantity;
    Side aggressorSide;
    Order::OrderID takerOrderId;
    Order::OrderID makerOrderId;
};

std::shared_ptr<Order> makeOrder(Order::OrderID id,
                                 Side side,
                                 OrderType type,
                                 double price,
                                 double quantity)
{
    return std::make_shared<Order>(id, side, type, "AAPL", price, quantity);
}

void assertNear(double actual, double expected)
{
    assert(std::fabs(actual - expected) < 0.000001);
}

void crossingLimitOrderMatchesThroughAddOrder()
{
    OrderBook book("AAPL");
    std::vector<Fill> fills;

    auto restingAsk = makeOrder(1, Side::SELL, OrderType::LIMIT, 101.0, 10.0);
    auto takerBid = makeOrder(2, Side::BUY, OrderType::LIMIT, 102.0, 4.0);

    assert(book.addOrder(restingAsk));
    assert(book.addOrder(takerBid, [&fills](const Execution& execution) {
        fills.push_back({
            execution.price,
            execution.quantity,
            execution.aggressorSide,
            execution.takerOrderId,
            execution.makerOrderId
        });
    }));

    assert(fills.size() == 1);
    assertNear(fills[0].price, 101.0);
    assertNear(fills[0].quantity, 4.0);
    assert(fills[0].aggressorSide == Side::BUY);
    assert(fills[0].takerOrderId == takerBid->getID());
    assert(fills[0].makerOrderId == restingAsk->getID());
    assertNear(restingAsk->getFilledQty(), 4.0);
    assertNear(takerBid->getFilledQty(), 4.0);
    assert(!takerBid->isActive());
    assert(restingAsk->isActive());
    assertNear(book.getBestAsk(), 101.0);
    assertNear(book.getBestBid(), 0.0);
}

void partiallyFilledLimitOrderRestsRemainder()
{
    OrderBook book("AAPL");

    auto restingAsk = makeOrder(1, Side::SELL, OrderType::LIMIT, 101.0, 5.0);
    auto takerBid = makeOrder(2, Side::BUY, OrderType::LIMIT, 102.0, 8.0);

    assert(book.addOrder(restingAsk));
    assert(book.addOrder(takerBid));

    assert(!restingAsk->isActive());
    assert(takerBid->isActive());
    assertNear(takerBid->getFilledQty(), 5.0);
    assertNear(book.getBestAsk(), std::numeric_limits<double>::max());
    assertNear(book.getBestBid(), 102.0);
    assert(book.cancelOrder(takerBid->getID()));
    assertNear(book.getBestBid(), 0.0);
}

void marketOrderDoesNotRestUnfilledQuantity()
{
    OrderBook book("AAPL");

    auto restingAsk = makeOrder(1, Side::SELL, OrderType::LIMIT, 101.0, 3.0);
    auto marketBid = makeOrder(2, Side::BUY, OrderType::MARKET, 0.0, 10.0);

    assert(book.addOrder(restingAsk));
    assert(book.addOrder(marketBid));

    assert(!restingAsk->isActive());
    assert(!marketBid->isActive());
    assertNear(marketBid->getFilledQty(), 3.0);
    assertNear(book.getBestBid(), 0.0);
    assertNear(book.getBestAsk(), std::numeric_limits<double>::max());
    assert(!book.cancelOrder(marketBid->getID()));
}

void depthSnapshotDoesNotMutateBook()
{
    OrderBook book("AAPL");

    auto bid = makeOrder(1, Side::BUY, OrderType::LIMIT, 100.0, 2.5);
    auto ask = makeOrder(2, Side::SELL, OrderType::LIMIT, 101.0, 3.5);

    assert(book.addOrder(bid));
    assert(book.addOrder(ask));

    auto bids = book.getBidLevels(5);
    auto asks = book.getAskLevels(5);

    assert(bids.size() == 1);
    assert(asks.size() == 1);
    assertNear(bids[0].price, 100.0);
    assertNear(bids[0].quantity, 2.5);
    assertNear(asks[0].price, 101.0);
    assertNear(asks[0].quantity, 3.5);
    assertNear(book.getBestBid(), 100.0);
    assertNear(book.getBestAsk(), 101.0);
}

} // namespace

int main()
{
    crossingLimitOrderMatchesThroughAddOrder();
    partiallyFilledLimitOrderRestsRemainder();
    marketOrderDoesNotRestUnfilledQuantity();
    depthSnapshotDoesNotMutateBook();
    return 0;
}
