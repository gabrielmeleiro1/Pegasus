#include "benchmark.h"

#include "bench_orderbook.h"
#include "memory_usage.h"
#include "order.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numeric>
#include <thread>

namespace pegasus {
namespace {

void initializeBooks(BenchOrderBookManager& manager, const std::vector<std::string>& symbols)
{
    for (const auto& symbol : symbols) {
        manager.createOrderBook(symbol);
    }
}

void appendThreadLatencies(
    std::vector<double>& latencies,
    const std::vector<std::vector<double>>& threadLatencies)
{
    for (const auto& threadLatency : threadLatencies) {
        latencies.insert(latencies.end(), threadLatency.begin(), threadLatency.end());
    }
}

double secondsBetween(
    std::chrono::high_resolution_clock::time_point start,
    std::chrono::high_resolution_clock::time_point end)
{
    return std::chrono::duration_cast<std::chrono::microseconds>(end - start).count() / 1000000.0;
}

void finishResult(
    OrderBookBenchmark::BenchmarkResult& result,
    std::chrono::high_resolution_clock::time_point start,
    std::chrono::high_resolution_clock::time_point end,
    size_t startMemory,
    size_t endMemory,
    std::vector<double> latencies,
    bool expectMemoryRelease)
{
    result.durationSec = secondsBetween(start, end);
    result.operationsPerSecond = result.durationSec > 0.0
        ? result.operationCount / result.durationSec
        : 0.0;
    result.memoryUsageBytes = expectMemoryRelease
        ? (startMemory > endMemory ? startMemory - endMemory : 0)
        : (endMemory > startMemory ? endMemory - startMemory : 0);
    result.latencies = std::move(latencies);
}

} // namespace

OrderBookBenchmark::BenchmarkResult OrderBookBenchmark::benchmarkOrderAddition(size_t warmupCount)
{
    BenchmarkResult result;
    result.name = "Order Addition Benchmark";
    result.type = OperationType::ADD_ORDER;
    result.operationCount = m_operationCount;
    result.threadCount = m_threadCount;
    result.symbolCount = m_symbolCount;

    BenchOrderBookManager manager;
    initializeBooks(manager, m_symbols);

    auto orders = generateOrders(m_operationCount + warmupCount);
    size_t warmupEnd = std::min(warmupCount, orders.size());
    for (size_t i = 0; i < warmupEnd; ++i) {
        manager.addOrder(orders[i], nullptr);
    }

    size_t startMemory = getCurrentMemoryUsage();
    std::vector<double> latencies;
    latencies.reserve(m_operationCount);
    auto startTime = std::chrono::high_resolution_clock::now();

    size_t workerCount = std::max<size_t>(1, m_threadCount);
    if (workerCount == 1) {
        for (size_t i = warmupEnd; i < orders.size(); ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            manager.addOrder(orders[i], nullptr);
            auto end = std::chrono::high_resolution_clock::now();
            latencies.push_back(static_cast<double>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
        }
    } else {
        std::vector<std::thread> threads;
        std::vector<std::vector<double>> threadLatencies(workerCount);
        std::atomic<size_t> nextOrderIndex{warmupEnd};

        for (size_t t = 0; t < workerCount; ++t) {
            threads.emplace_back([&, t]() {
                threadLatencies[t].reserve(m_operationCount / workerCount + 1);
                while (true) {
                    size_t i = nextOrderIndex.fetch_add(1, std::memory_order_relaxed);
                    if (i >= orders.size()) {
                        break;
                    }

                    auto start = std::chrono::high_resolution_clock::now();
                    manager.addOrder(orders[i], nullptr);
                    auto end = std::chrono::high_resolution_clock::now();
                    threadLatencies[t].push_back(static_cast<double>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }
        appendThreadLatencies(latencies, threadLatencies);
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    size_t endMemory = getCurrentMemoryUsage();
    finishResult(result, startTime, endTime, startMemory, endMemory, std::move(latencies), false);
    calculateLatencyStatistics(result);
    return result;
}

OrderBookBenchmark::BenchmarkResult OrderBookBenchmark::benchmarkOrderCancellation()
{
    BenchmarkResult result;
    result.name = "Order Cancellation Benchmark";
    result.type = OperationType::CANCEL_ORDER;
    result.operationCount = m_operationCount;
    result.threadCount = m_threadCount;
    result.symbolCount = m_symbolCount;

    BenchOrderBookManager manager;
    initializeBooks(manager, m_symbols);

    auto orders = generateOrders(m_operationCount * 2);
    for (const auto& order : orders) {
        manager.addOrder(order, nullptr);
    }

    size_t targetOps = std::min(m_operationCount, orders.size());
    size_t startMemory = getCurrentMemoryUsage();
    std::vector<double> latencies;
    latencies.reserve(targetOps);
    auto startTime = std::chrono::high_resolution_clock::now();

    size_t workerCount = std::max<size_t>(1, m_threadCount);
    if (workerCount == 1) {
        for (size_t i = 0; i < targetOps; ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            manager.cancelOrder(orders[i]->getID());
            auto end = std::chrono::high_resolution_clock::now();
            latencies.push_back(static_cast<double>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
        }
    } else {
        std::vector<std::thread> threads;
        std::vector<std::vector<double>> threadLatencies(workerCount);
        std::atomic<size_t> nextOrderIndex{0};

        for (size_t t = 0; t < workerCount; ++t) {
            threads.emplace_back([&, t]() {
                threadLatencies[t].reserve(targetOps / workerCount + 1);
                while (true) {
                    size_t i = nextOrderIndex.fetch_add(1, std::memory_order_relaxed);
                    if (i >= targetOps) {
                        break;
                    }

                    auto start = std::chrono::high_resolution_clock::now();
                    manager.cancelOrder(orders[i]->getID());
                    auto end = std::chrono::high_resolution_clock::now();
                    threadLatencies[t].push_back(static_cast<double>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }
        appendThreadLatencies(latencies, threadLatencies);
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    size_t endMemory = getCurrentMemoryUsage();
    finishResult(result, startTime, endTime, startMemory, endMemory, std::move(latencies), true);
    calculateLatencyStatistics(result);
    return result;
}

OrderBookBenchmark::BenchmarkResult OrderBookBenchmark::benchmarkOrderMatching()
{
    BenchmarkResult result;
    result.name = "Order Matching Benchmark";
    result.type = OperationType::MATCH_ORDER;
    result.operationCount = m_operationCount;
    result.threadCount = m_threadCount;
    result.symbolCount = m_symbolCount;

    BenchOrderBookManager manager;
    initializeBooks(manager, m_symbols);

    auto restingOrders = generateOrders(m_operationCount);
    for (auto& order : restingOrders) {
        auto buyOrder = std::make_shared<Order>(
            order->getID(),
            Side::BUY,
            order->getType(),
            order->getSymbol(),
            order->getPrice(),
            order->getQuantity()
        );
        manager.addOrder(buyOrder, nullptr);
    }

    auto matchingOrders = generateOrders(m_operationCount, false);
    for (size_t i = 0; i < matchingOrders.size() && !restingOrders.empty(); ++i) {
        const auto& restingOrder = restingOrders[i % restingOrders.size()];
        matchingOrders[i] = std::make_shared<Order>(
            matchingOrders[i]->getID(),
            Side::SELL,
            matchingOrders[i]->getType(),
            restingOrder->getSymbol(),
            restingOrder->getPrice(),
            matchingOrders[i]->getQuantity()
        );
    }

    size_t startMemory = getCurrentMemoryUsage();
    std::vector<double> latencies;
    latencies.reserve(matchingOrders.size());
    auto startTime = std::chrono::high_resolution_clock::now();

    size_t workerCount = std::max<size_t>(1, m_threadCount);
    if (workerCount == 1) {
        for (const auto& order : matchingOrders) {
            auto start = std::chrono::high_resolution_clock::now();
            manager.addOrder(order, [](const FillEvent&) {});
            auto end = std::chrono::high_resolution_clock::now();
            latencies.push_back(static_cast<double>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
        }
    } else {
        std::vector<std::thread> threads;
        std::vector<std::vector<double>> threadLatencies(workerCount);
        std::atomic<size_t> nextOrderIndex{0};

        for (size_t t = 0; t < workerCount; ++t) {
            threads.emplace_back([&, t]() {
                threadLatencies[t].reserve(matchingOrders.size() / workerCount + 1);
                while (true) {
                    size_t i = nextOrderIndex.fetch_add(1, std::memory_order_relaxed);
                    if (i >= matchingOrders.size()) {
                        break;
                    }

                    auto start = std::chrono::high_resolution_clock::now();
                    manager.addOrder(matchingOrders[i], [](const FillEvent&) {});
                    auto end = std::chrono::high_resolution_clock::now();
                    threadLatencies[t].push_back(static_cast<double>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }
        appendThreadLatencies(latencies, threadLatencies);
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    size_t endMemory = getCurrentMemoryUsage();
    finishResult(result, startTime, endTime, startMemory, endMemory, std::move(latencies), false);
    calculateLatencyStatistics(result);
    return result;
}

OrderBookBenchmark::BenchmarkResult OrderBookBenchmark::benchmarkMixedWorkload()
{
    BenchmarkResult result;
    result.name = "Mixed Workload Benchmark";
    result.type = OperationType::MIXED_WORKLOAD;
    result.operationCount = m_operationCount;
    result.threadCount = m_threadCount;
    result.symbolCount = m_symbolCount;

    BenchOrderBookManager manager;
    initializeBooks(manager, m_symbols);

    auto orders = generateOrders(m_operationCount * 2);
    size_t initialOrderCount = std::min(m_operationCount / 4, orders.size());
    for (size_t i = 0; i < initialOrderCount; ++i) {
        manager.addOrder(orders[i], nullptr);
    }

    std::vector<int> operationTypes(m_operationCount);
    size_t addOrderCount = m_operationCount / 2;
    size_t cancelOrderCount = (m_operationCount * 3) / 10;
    std::fill(operationTypes.begin(), operationTypes.begin() + addOrderCount, 0);
    std::fill(operationTypes.begin() + addOrderCount,
              operationTypes.begin() + addOrderCount + cancelOrderCount,
              1);
    std::fill(operationTypes.begin() + addOrderCount + cancelOrderCount, operationTypes.end(), 2);
    std::shuffle(operationTypes.begin(), operationTypes.end(), m_rng);

    std::vector<Order::OrderID> cancellationCandidates;
    cancellationCandidates.reserve(initialOrderCount);
    for (size_t i = 0; i < initialOrderCount; ++i) {
        cancellationCandidates.push_back(orders[i]->getID());
    }

    size_t startMemory = getCurrentMemoryUsage();
    std::vector<double> latencies;
    latencies.reserve(m_operationCount);
    auto startTime = std::chrono::high_resolution_clock::now();

    size_t workerCount = std::max<size_t>(1, m_threadCount);
    if (workerCount == 1) {
        size_t nextCancelIndex = 0;
        size_t nextAddIndex = initialOrderCount;

        for (size_t operation : operationTypes) {
            auto start = std::chrono::high_resolution_clock::now();

            if (operation == 0 && nextAddIndex < orders.size()) {
                manager.addOrder(orders[nextAddIndex++], nullptr);
            } else if (operation == 1 && !cancellationCandidates.empty()) {
                size_t idx = nextCancelIndex++ % cancellationCandidates.size();
                manager.cancelOrder(cancellationCandidates[idx]);
            } else if (operation == 2 && !cancellationCandidates.empty() && nextAddIndex < orders.size()) {
                size_t idx = nextCancelIndex++ % cancellationCandidates.size();
                manager.cancelOrder(cancellationCandidates[idx]);
                manager.addOrder(orders[nextAddIndex++], nullptr);
            }

            auto end = std::chrono::high_resolution_clock::now();
            latencies.push_back(static_cast<double>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
        }
    } else {
        std::vector<std::thread> threads;
        std::vector<std::vector<double>> threadLatencies(workerCount);
        std::atomic<size_t> nextOperationIndex{0};
        std::atomic<size_t> nextCancelIndex{0};
        std::atomic<size_t> nextAddIndex{initialOrderCount};

        for (size_t t = 0; t < workerCount; ++t) {
            threads.emplace_back([&, t]() {
                threadLatencies[t].reserve(m_operationCount / workerCount + 1);
                while (true) {
                    size_t i = nextOperationIndex.fetch_add(1, std::memory_order_relaxed);
                    if (i >= operationTypes.size()) {
                        break;
                    }

                    auto start = std::chrono::high_resolution_clock::now();

                    if (operationTypes[i] == 0) {
                        size_t addIdx = nextAddIndex.fetch_add(1, std::memory_order_relaxed);
                        if (addIdx < orders.size()) {
                            manager.addOrder(orders[addIdx], nullptr);
                        }
                    } else if (operationTypes[i] == 1 && !cancellationCandidates.empty()) {
                        size_t cancelIdx = nextCancelIndex.fetch_add(1, std::memory_order_relaxed);
                        manager.cancelOrder(cancellationCandidates[cancelIdx % cancellationCandidates.size()]);
                    } else if (operationTypes[i] == 2 && !cancellationCandidates.empty()) {
                        size_t cancelIdx = nextCancelIndex.fetch_add(1, std::memory_order_relaxed);
                        manager.cancelOrder(cancellationCandidates[cancelIdx % cancellationCandidates.size()]);
                        size_t addIdx = nextAddIndex.fetch_add(1, std::memory_order_relaxed);
                        if (addIdx < orders.size()) {
                            manager.addOrder(orders[addIdx], nullptr);
                        }
                    }

                    auto end = std::chrono::high_resolution_clock::now();
                    threadLatencies[t].push_back(static_cast<double>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()));
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }
        appendThreadLatencies(latencies, threadLatencies);
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    size_t endMemory = getCurrentMemoryUsage();
    finishResult(result, startTime, endTime, startMemory, endMemory, std::move(latencies), false);
    calculateLatencyStatistics(result);
    return result;
}

void OrderBookBenchmark::runFullBenchmarkSuite()
{
    std::string csvFilename = "pegasus_benchmark_results.csv";
    std::ofstream csvHeader(csvFilename);
    csvHeader << "Name,OperationType,OperationCount,ThreadCount,SymbolCount,Duration(s),"
              << "Throughput(ops/s),AvgLatency(ns),P50Latency(ns),P95Latency(ns),"
              << "P99Latency(ns),MaxLatency(ns),MemoryUsage(bytes)\n";
    csvHeader.close();

    size_t origThreadCount = m_threadCount;
    size_t origSymbolCount = m_symbolCount;
    size_t origOperationCount = m_operationCount;

    std::vector<size_t> threadCounts = {1, 2, 4, 8};
    m_symbolCount = 1;
    setSymbolCount(m_symbolCount);
    m_operationCount = 100000;

    std::cout << "Running single-symbol benchmarks with different thread counts..." << std::endl;
    for (size_t threads : threadCounts) {
        m_threadCount = threads;
        std::cout << "\nRunning with " << threads << " thread(s)..." << std::endl;

        auto addResult = benchmarkOrderAddition();
        addResult.name = "SingleSymbol_Add_T" + std::to_string(threads);
        addResult.print();
        addResult.saveToCSV(csvFilename);

        auto cancelResult = benchmarkOrderCancellation();
        cancelResult.name = "SingleSymbol_Cancel_T" + std::to_string(threads);
        cancelResult.print();
        cancelResult.saveToCSV(csvFilename);

        auto matchResult = benchmarkOrderMatching();
        matchResult.name = "SingleSymbol_Match_T" + std::to_string(threads);
        matchResult.print();
        matchResult.saveToCSV(csvFilename);

        auto mixedResult = benchmarkMixedWorkload();
        mixedResult.name = "SingleSymbol_Mixed_T" + std::to_string(threads);
        mixedResult.print();
        mixedResult.saveToCSV(csvFilename);
    }

    m_threadCount = 4;
    std::vector<size_t> symbolCounts = {1, 5, 10, 20};
    m_operationCount = 100000;

    std::cout << "\nRunning multi-symbol benchmarks with " << m_threadCount << " threads..." << std::endl;
    for (size_t symbols : symbolCounts) {
        m_symbolCount = symbols;
        setSymbolCount(symbols);
        std::cout << "\nRunning with " << symbols << " symbol(s)..." << std::endl;

        auto addResult = benchmarkOrderAddition();
        addResult.name = "MultiSymbol_Add_S" + std::to_string(symbols);
        addResult.print();
        addResult.saveToCSV(csvFilename);

        auto cancelResult = benchmarkOrderCancellation();
        cancelResult.name = "MultiSymbol_Cancel_S" + std::to_string(symbols);
        cancelResult.print();
        cancelResult.saveToCSV(csvFilename);

        auto matchResult = benchmarkOrderMatching();
        matchResult.name = "MultiSymbol_Match_S" + std::to_string(symbols);
        matchResult.print();
        matchResult.saveToCSV(csvFilename);

        auto mixedResult = benchmarkMixedWorkload();
        mixedResult.name = "MultiSymbol_Mixed_S" + std::to_string(symbols);
        mixedResult.print();
        mixedResult.saveToCSV(csvFilename);
    }

    m_threadCount = 8;
    m_symbolCount = 20;
    setSymbolCount(m_symbolCount);
    m_operationCount = 1000000;

    std::cout << "\nRunning high-volume mixed workload benchmark..." << std::endl;
    auto highVolumeResult = benchmarkMixedWorkload();
    highVolumeResult.name = "HighVolume_Mixed_T" + std::to_string(m_threadCount)
        + "_S" + std::to_string(m_symbolCount);
    highVolumeResult.print();
    highVolumeResult.saveToCSV(csvFilename);

    m_threadCount = origThreadCount;
    m_symbolCount = origSymbolCount;
    setSymbolCount(m_symbolCount);
    m_operationCount = origOperationCount;

    std::cout << "\nBenchmark suite completed. Results saved to " << csvFilename << std::endl;
}

void OrderBookBenchmark::calculateLatencyStatistics(BenchmarkResult& result)
{
    if (result.latencies.empty()) {
        result.averageLatencyNs = 0;
        result.p50LatencyNs = 0;
        result.p95LatencyNs = 0;
        result.p99LatencyNs = 0;
        result.maxLatencyNs = 0;
        return;
    }

    result.averageLatencyNs = std::accumulate(result.latencies.begin(), result.latencies.end(), 0.0)
        / result.latencies.size();

    std::vector<double> sortedLatencies = result.latencies;
    std::sort(sortedLatencies.begin(), sortedLatencies.end());

    result.p50LatencyNs = calculatePercentile(sortedLatencies, 0.5);
    result.p95LatencyNs = calculatePercentile(sortedLatencies, 0.95);
    result.p99LatencyNs = calculatePercentile(sortedLatencies, 0.99);
    result.maxLatencyNs = sortedLatencies.back();
}

double OrderBookBenchmark::calculatePercentile(
    const std::vector<double>& sortedLatencies,
    double percentile) const
{
    if (sortedLatencies.empty()) {
        return 0;
    }

    double idx = percentile * (sortedLatencies.size() - 1);
    size_t idxLow = static_cast<size_t>(std::floor(idx));
    size_t idxHigh = static_cast<size_t>(std::ceil(idx));

    if (idxLow == idxHigh) {
        return sortedLatencies[idxLow];
    }

    double weight = idx - idxLow;
    return (1.0 - weight) * sortedLatencies[idxLow] + weight * sortedLatencies[idxHigh];
}

size_t OrderBookBenchmark::getCurrentMemoryUsage() const
{
    return pegasus::getCurrentMemoryUsage();
}

} // namespace pegasus
