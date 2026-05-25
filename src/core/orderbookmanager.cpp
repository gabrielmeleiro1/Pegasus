#include "orderbookmanager.h"
#include <iostream>
#include <utility>
#include <vector>

OrderBookManager::SymbolWorker::SymbolWorker(const std::string& workerSymbol)
    : symbol(workerSymbol),
      book(workerSymbol),
      accepting(true),
      drainAndStop(false)
{
}

OrderBookManager::OrderBookManager(const FillCallback& fillCallback)
    : m_accepting(true),
      m_fillCallback(fillCallback)
{
}

OrderBookManager::~OrderBookManager()
{
    shutdown();
}

void OrderBookManager::shutdown()
{
    if (!m_accepting.exchange(false)) {
        return;
    }

    std::vector<SymbolWorker*> workers;
    {
        std::lock_guard<std::mutex> lock(m_workersMutex);
        workers.reserve(m_workers.size());
        for (auto& [_, worker] : m_workers) {
            workers.push_back(worker.get());
        }
    }

    for (auto* worker : workers) {
        {
            std::lock_guard<std::mutex> lock(worker->mutex);
            worker->accepting = false;
            worker->drainAndStop = true;
        }
        worker->condition.notify_one();
    }

    for (auto* worker : workers) {
        if (worker->thread.joinable()) {
            worker->thread.join();
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_workersMutex);
        m_workers.clear();
    }
}

bool OrderBookManager::processOrder(std::shared_ptr<Order> order)
{
    if (!order || !m_accepting.load()) {
        return false;
    }

    const std::string symbol = order->getSymbol();
    SymbolWorker* worker = nullptr;
    {
        std::lock_guard<std::mutex> workersLock(m_workersMutex);
        worker = getOrCreateWorkerLocked(symbol);

        std::lock_guard<std::mutex> lock(worker->mutex);
        if (!worker->accepting) {
            return false;
        }
        worker->queue.push(OrderAction{OrderActionType::ADD, std::move(order), m_fillCallback, 0});
    }

    worker->condition.notify_one();
    return true;
}

bool OrderBookManager::cancelOrder(Order::OrderID orderId, const std::string& symbol)
{
    if (!m_accepting.load()) {
        return false;
    }

    SymbolWorker* worker = nullptr;
    {
        std::lock_guard<std::mutex> workersLock(m_workersMutex);
        auto it = m_workers.find(symbol);
        if (it == m_workers.end()) {
            return false;
        }
        worker = it->second.get();

        std::lock_guard<std::mutex> lock(worker->mutex);
        if (!worker->accepting) {
            return false;
        }
        worker->queue.push(OrderAction{OrderActionType::CANCEL, nullptr, nullptr, orderId});
    }

    worker->condition.notify_one();
    return true;
}

std::string OrderBookManager::getOrderBookState(const std::string& symbol)
{
    std::lock_guard<std::mutex> lock(m_workersMutex);

    auto it = m_workers.find(symbol);
    if (it == m_workers.end()) {
        return "No order book found for symbol: " + symbol;
    }

    auto snapshot = it->second->book.getSnapshot();
    return "Order book for " + snapshot.symbol + " exists";
}

OrderBookManager::SymbolWorker* OrderBookManager::getOrCreateWorkerLocked(const std::string& symbol)
{
    auto it = m_workers.find(symbol);
    if (it != m_workers.end()) {
        return it->second.get();
    }

    auto worker = std::make_unique<SymbolWorker>(symbol);
    auto* workerPtr = worker.get();
    m_workers.emplace(symbol, std::move(worker));
    workerPtr->thread = std::thread(&OrderBookManager::symbolThreadFunction, this, workerPtr);
    return workerPtr;
}

void OrderBookManager::symbolThreadFunction(SymbolWorker* worker)
{
    while (true) {
        OrderAction action;
        {
            std::unique_lock<std::mutex> lock(worker->mutex);
            worker->condition.wait(lock, [worker]() {
                return !worker->queue.empty() || worker->drainAndStop;
            });

            if (worker->queue.empty() && worker->drainAndStop) {
                break;
            }

            action = worker->queue.front();
            worker->queue.pop();
        }

        switch (action.type) {
            case OrderActionType::ADD:
                worker->book.addOrder(action.order, action.fillCallback);
                break;
            case OrderActionType::CANCEL:
                worker->book.cancelOrder(action.orderId);
                break;
            case OrderActionType::SHUTDOWN:
                {
                    std::lock_guard<std::mutex> lock(worker->mutex);
                    worker->accepting = false;
                    worker->drainAndStop = true;
                }
                break;
        }
    }
}
