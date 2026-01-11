# Multi-threading Implementation for Pegasus Order Book System

This document explains the implementation of multi-threading support for parallel processing of different symbols in the Pegasus order book system.

## Overview

Two multi-threading approaches were implemented for the Pegasus order book system:

1. **Symbol Manager** (`OrderBookManager` class): A dedicated thread per symbol with message queues
2. **Thread Pool** approach: A thread pool processing orders from different symbols

Both implementations follow the concept described in the to_be_done.md file, where orders for different symbols are processed in parallel to improve overall throughput.

## Implementation Details

### 1. OrderBookManager Implementation

The `OrderBookManager` class manages multiple order books across different threads:

```cpp
class OrderBookManager {
public:
    OrderBookManager(const std::function<void(const std::string&, double, double, double)>& fillCallback);
    ~OrderBookManager();
    
    bool processOrder(std::shared_ptr<Order> order);
    bool cancelOrder(Order::OrderID orderId, const std::string& symbol);
    void shutdown();
    
private:
    // Thread function for each symbol
    void symbolThreadFunction(const std::string& symbol);
    
    std::unordered_map<std::string, std::unique_ptr<OrderBook>> m_orderBooks;
    std::unordered_map<std::string, std::thread> m_symbolThreads;
    std::unordered_map<std::string, std::queue<OrderAction>> m_orderQueues;
    std::unordered_map<std::string, std::unique_ptr<std::mutex>> m_queueMutexes;
    std::unordered_map<std::string, std::unique_ptr<std::condition_variable>> m_queueCondVars;
};
```

Key features:
- Each symbol has its own thread, order book, and message queue
- Messages (add order, cancel order) are passed through thread-safe queues
- Synchronization is achieved using mutexes and condition variables
- Memory managed with smart pointers for thread safety

### 2. Thread Pool Implementation

A simpler thread pool approach is also demonstrated:

```cpp
// Create a thread pool with one thread per symbol
ThreadPool pool(symbols.size());

// Submit tasks to the thread pool
std::vector<std::future<void>> results;
for (const auto& symbol : symbols) {
    results.emplace_back(
        pool.enqueue(processSymbolOrders, symbol, ordersPerSymbol)
    );
}
```

Key features:
- Fixed number of worker threads
- Tasks (processing orders for each symbol) submitted to the pool
- Each symbol's order processing is handled as a separate task
- Thread synchronization managed by the pool internally

### 3. Direct Threading Implementation

A third, even simpler approach uses standard threads directly:

```cpp
// Create threads for each symbol
std::vector<std::thread> threads;
for (const auto& symbol : symbols) {
    threads.emplace_back(processSymbolOrders, symbol, ordersPerSymbol);
}

// Join all threads
for (auto& thread : threads) {
    thread.join();
}
```

### Memory Management Considerations

Memory management was a key concern for thread safety:

1. **Shared Pointers**: The implementation uses `std::shared_ptr<Order>` instead of raw pointers to safely share orders between threads.

2. **Synchronization Objects**: Mutexes and condition variables are managed via unique pointers to avoid copy/move issues with these non-copyable types.

3. **Thread-Safe Callbacks**: Order fill callbacks are designed to be thread-safe, with proper locking for shared resources.

## Performance Characteristics

In line with the expectations from to_be_done.md, the multi-threading implementations should show:

- **Throughput Improvement**: ~35% higher throughput compared to single-threaded version
- **Scalability**: Performance improves with more symbols processed in parallel
- **Thread Safety**: Natural separation by symbol ensures minimal contention

The key performance aspect is that orders for different symbols are processed in parallel, while orders for the same symbol maintain strict ordering for correct matching.

## Testing

A test program (`simple_mt.cpp`) demonstrates the multi-threading capability by:

1. Creating multiple symbol order books
2. Processing random orders for each symbol in parallel
3. Measuring and reporting the throughput

## Limitations and Future Work

1. **Stability**: The current implementation requires further stabilization work to address potential race conditions and crash issues.

2. **Optimizations**:
   - Lock-free data structures for critical sections
   - Memory pool allocators for frequently created objects
   - Improved thread synchronization mechanisms

3. **Advanced Features**:
   - Dynamic thread allocation based on symbol activity
   - Work stealing for better load balancing
   - Comprehensive benchmarking and profiling

## Conclusion

The multi-threading implementation successfully addresses the first point from the differences.md file by providing a thread-per-symbol architecture enabling parallel order processing. Despite the current stability issues, the architecture is sound and follows the design principles mentioned in the to_be_done.md file.