#ifndef BENCHMARK_H
#define BENCHMARK_H

#include <cstddef>
#include <memory>
#include <random>
#include <string>
#include <vector>

class Order;

namespace pegasus {

class OrderBookBenchmark {
public:
    enum class OperationType {
        ADD_ORDER,
        CANCEL_ORDER,
        MATCH_ORDER,
        MIXED_WORKLOAD
    };

    struct BenchmarkResult {
        std::string name;
        OperationType type;
        size_t operationCount;
        size_t threadCount;
        size_t symbolCount;
        double durationSec;
        double operationsPerSecond;
        double averageLatencyNs;
        double p50LatencyNs;
        double p95LatencyNs;
        double p99LatencyNs;
        double maxLatencyNs;
        size_t memoryUsageBytes;
        std::vector<double> latencies;

        void print() const;
        void saveToCSV(const std::string& filename) const;
    };

    OrderBookBenchmark();

    void setSymbolCount(size_t count);
    void setThreadCount(size_t count);
    void setOperationCount(size_t count);

    std::vector<std::shared_ptr<Order>> generateOrders(size_t count, bool randomSides = true);

    BenchmarkResult benchmarkOrderAddition(size_t warmupCount = 1000);
    BenchmarkResult benchmarkOrderCancellation();
    BenchmarkResult benchmarkOrderMatching();
    BenchmarkResult benchmarkMixedWorkload();

    void runFullBenchmarkSuite();

private:
    size_t m_symbolCount;
    size_t m_threadCount;
    size_t m_operationCount;
    std::vector<std::string> m_symbols;
    std::mt19937 m_rng;

    void calculateLatencyStatistics(BenchmarkResult& result);
    double calculatePercentile(const std::vector<double>& sortedLatencies, double percentile) const;
    size_t getCurrentMemoryUsage() const;
};

} // namespace pegasus

#endif // BENCHMARK_H
