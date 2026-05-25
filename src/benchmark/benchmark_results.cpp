#include "benchmark.h"

#include <fstream>
#include <iomanip>
#include <iostream>

namespace pegasus {

void OrderBookBenchmark::BenchmarkResult::print() const
{
    std::cout << "=============================" << std::endl;
    std::cout << "Benchmark: " << name << std::endl;
    std::cout << "=============================" << std::endl;
    std::cout << "Configuration:" << std::endl;
    std::cout << "  - Threads: " << threadCount << std::endl;
    std::cout << "  - Symbols: " << symbolCount << std::endl;
    std::cout << "  - Operations: " << operationCount << std::endl;
    std::cout << "  - Duration: " << std::fixed << std::setprecision(2) << durationSec << " sec" << std::endl;

    std::cout << "Throughput:" << std::endl;
    std::cout << "  - " << std::fixed << std::setprecision(2) << operationsPerSecond
              << " ops/sec" << std::endl;

    std::cout << "Latency:" << std::endl;
    std::cout << "  - Average: " << std::fixed << std::setprecision(2) << averageLatencyNs
              << " ns" << std::endl;
    std::cout << "  - Median (P50): " << std::fixed << std::setprecision(2) << p50LatencyNs
              << " ns" << std::endl;
    std::cout << "  - P95: " << std::fixed << std::setprecision(2) << p95LatencyNs
              << " ns" << std::endl;
    std::cout << "  - P99: " << std::fixed << std::setprecision(2) << p99LatencyNs
              << " ns" << std::endl;
    std::cout << "  - Max: " << std::fixed << std::setprecision(2) << maxLatencyNs
              << " ns" << std::endl;

    std::cout << "Memory:" << std::endl;
    std::cout << "  - Total: " << (memoryUsageBytes / 1024.0 / 1024.0) << " MB" << std::endl;
    if (operationCount > 0) {
        std::cout << "  - Per operation: " << (memoryUsageBytes / static_cast<double>(operationCount))
                  << " bytes" << std::endl;
    }
    std::cout << "=============================" << std::endl;
}

void OrderBookBenchmark::BenchmarkResult::saveToCSV(const std::string& filename) const
{
    bool fileExists = std::ifstream(filename).good();
    std::ofstream file(filename, std::ios::app);

    if (!fileExists) {
        file << "Name,OperationType,OperationCount,ThreadCount,SymbolCount,Duration(s),"
             << "Throughput(ops/s),AvgLatency(ns),P50Latency(ns),P95Latency(ns),"
             << "P99Latency(ns),MaxLatency(ns),MemoryUsage(bytes)\n";
    }

    file << name << ","
         << static_cast<int>(type) << ","
         << operationCount << ","
         << threadCount << ","
         << symbolCount << ","
         << durationSec << ","
         << operationsPerSecond << ","
         << averageLatencyNs << ","
         << p50LatencyNs << ","
         << p95LatencyNs << ","
         << p99LatencyNs << ","
         << maxLatencyNs << ","
         << memoryUsageBytes << "\n";
}

} // namespace pegasus
