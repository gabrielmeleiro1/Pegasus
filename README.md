# Pegasus Order Book System v2.0

<p align="center">
  <strong>A high-performance limit order book system for financial trading applications</strong>
</p>

<p align="center">
  <em>Named after the divine winged horse of Greek mythology,<br/>
  Pegasus embodies speed, power, and elegance in order processing.</em>
</p>

---

## Overview

The Pegasus Order Book System is a modern C++17 implementation of a limit order book with price-time priority matching. Designed for low-latency trading applications, it supports multiple threading models, comprehensive benchmarking, and real-time market simulation.

### Key Features

- **Price-Time Priority Matching** - FIFO execution at each price level
- **Multiple Order Types** - Market, Limit, and Stop-Limit orders
- **Time-in-Force Support** - GTC, IOC, FOK, and DAY orders
- **Thread-Safe Design** - Atomic operations and fine-grained locking
- **Multi-Threading Models**:
  - Thread-per-symbol architecture
  - Thread pool implementation
  - Lock-free atomic operations
- **Real-Time Statistics** - VWAP, volume, trade count, high/low prices
- **Order Book Snapshots** - Level 2 market data support
- **Comprehensive Benchmarking** - Latency percentiles, throughput metrics
- **Interactive CLI** - Easy-to-use command interface
- **ETH/USD Simulation** - Live cryptocurrency order book demo

### Performance Highlights

| Metric | Single-Threaded | Multi-Threaded |
|--------|-----------------|----------------|
| Order Addition | ~385K ops/sec | ~1M+ ops/sec |
| Average Latency | ~2.5 μs | ~3.5 μs |
| P99 Latency | ~6 μs | ~12 μs |
| Memory per Order | ~72 bytes | ~72 bytes |

## Project Structure

```
/include                 # Header files
  order.h               # Order class with timestamps, status, TIF
  limit.h               # Price level management
  orderbook.h           # Order book with matching engine
  orderbookmanager.h    # Multi-threaded order manager
  threadpool.h          # Generic thread pool
  benchmark.h           # Benchmarking infrastructure
  exceptions.h          # Custom exception types

/src
  /core                 # Core order book components
    order.cpp           # Order implementation with validation
    limit.cpp           # Price level with thread-safe volume tracking
    orderbook.cpp       # Matching engine with statistics
    orderbookmanager.cpp # Multi-symbol thread management

  /threading            # Multi-threading implementations
    basic_mt.cpp        # Basic multi-threading example
    simple_mt.cpp       # Thread pool implementation
    final_mt.cpp        # Production-ready implementation
    atomic_mt.cpp       # Lock-free operations example

  /benchmark            # Benchmarking infrastructure
    benchmark_runner.cpp # Command-line benchmark tool
    bench_orderbook.h   # Simplified book for benchmarks
    memory_usage.h      # Cross-platform memory monitoring

  /examples             # Example applications
    main.cpp            # Comprehensive test suite
    main_mt.cpp         # Multi-threaded example
    crypto_book.cpp     # ETH/USD simulation

/tests                  # Unit tests (Google Test)
  test_order.cpp        # Order class tests
  test_limit.cpp        # Limit/price level tests
  test_orderbook.cpp    # Order book tests
  test_matching.cpp     # Matching engine tests

/build_scripts          # Build automation
  build.sh              # Basic build
  build_mt.sh           # Multi-threaded build
  build_benchmark.sh    # Benchmark tool build
  build_crypto.sh       # Crypto simulation build
  build_basic_mt.sh     # Basic threading build
  build_simple_mt.sh    # Thread pool build

CMakeLists.txt          # CMake build configuration
pegasus_cli.sh          # Interactive CLI interface
```

## Building

### Using CMake (Recommended)

```bash
# Create build directory
mkdir build && cd build

# Configure
cmake -DCMAKE_BUILD_TYPE=Release ..

# Build all targets
cmake --build . -j$(nproc)

# Run tests (if Google Test is available)
ctest --output-on-failure
```

### Using Build Scripts

```bash
# Make scripts executable
chmod +x build_scripts/*.sh

# Build specific implementations
./build_scripts/build.sh          # Basic order book
./build_scripts/build_mt.sh       # Multi-threaded version
./build_scripts/build_benchmark.sh # Benchmark tool
./build_scripts/build_crypto.sh   # Crypto simulation
```

### Using the Interactive CLI

```bash
./pegasus_cli.sh
```

The CLI provides an interactive menu for:
- Building and running different implementations
- Viewing performance metrics
- Running benchmarks
- Project information

## Usage Examples

### Basic Order Book Operations

```cpp
#include "orderbook.h"

// Create an order book for AAPL
OrderBook book("AAPL");

// Create orders
auto buyOrder = std::make_shared<Order>(
    1,                    // Order ID
    Side::BUY,            // Side
    OrderType::LIMIT,     // Type
    "AAPL",               // Symbol
    150.00,               // Price
    100                   // Quantity
);

// Add order with fill callback
book.addOrder(buyOrder, [](const std::string& symbol, double price, 
                           double qty, double side) {
    std::cout << "Fill: " << qty << " @ " << price << std::endl;
});

// Query order book state
double bestBid = book.getBestBid();
double bestAsk = book.getBestAsk();
double spread = book.getSpread();
double midPrice = book.getMidPrice();

// Get order book snapshot
auto snapshot = book.getSnapshot(10);  // Top 10 levels
for (const auto& level : snapshot.bids) {
    std::cout << "Bid: " << level.price << " x " << level.quantity << std::endl;
}

// Cancel an order
book.cancelOrder(1);

// Get trading statistics
const auto& stats = book.getStats();
std::cout << "VWAP: " << stats.vwap << std::endl;
std::cout << "Volume: " << stats.totalVolume << std::endl;
```

### Multi-Threaded Order Processing

```cpp
#include "orderbookmanager.h"

// Create manager with fill callback
OrderBookManager manager([](const std::string& symbol, double price, 
                            double qty, double side) {
    std::cout << symbol << " Fill: " << qty << " @ " << price << std::endl;
});

// Process orders - automatically routes to correct symbol thread
manager.processOrder(std::make_shared<Order>(1, Side::BUY, OrderType::LIMIT, 
                                              "AAPL", 150.00, 100));
manager.processOrder(std::make_shared<Order>(2, Side::SELL, OrderType::LIMIT, 
                                              "GOOG", 2800.00, 10));

// Cancel order in specific symbol's book
manager.cancelOrder(1, "AAPL");

// Clean shutdown
manager.shutdown();
```

## Running Benchmarks

```bash
# Build benchmark tool
./build_scripts/build_benchmark.sh

# Run all benchmarks
./pegasus_benchmark --benchmark=all

# Run specific benchmark types
./pegasus_benchmark --benchmark=add      # Order addition
./pegasus_benchmark --benchmark=cancel   # Order cancellation
./pegasus_benchmark --benchmark=match    # Order matching
./pegasus_benchmark --benchmark=mixed    # Mixed workload

# Configure benchmark parameters
./pegasus_benchmark --threads=4 --symbols=10 --operations=100000

# Run complete benchmark suite with multiple configurations
./pegasus_benchmark --benchmark=suite
```

### Benchmark Output

```
=============================
Benchmark: Order Addition Benchmark
=============================
Configuration:
  - Threads: 1
  - Symbols: 1
  - Operations: 100000
  - Duration: 0.26 sec
Throughput:
  - 385594.20 ops/sec
Latency:
  - Average: 2487.27 ns
  - Median (P50): 2375.00 ns
  - P95: 4334.00 ns
  - P99: 6125.83 ns
  - Max: 53542.00 ns
Memory:
  - Total: 7.21 MB
  - Per operation: 72.09 bytes
=============================
```

## Architecture

### Order Class

The `Order` class represents a trading order with:
- Unique ID, symbol, side (buy/sell), type (market/limit/stop-limit)
- Price, quantity, filled quantity tracking
- Time-in-force instructions (GTC, IOC, FOK, DAY)
- Order status (NEW, PENDING, ACCEPTED, PARTIALLY_FILLED, FILLED, CANCELLED)
- Thread-safe atomic operations for fill updates
- Timestamps for creation and last update

### Limit Class

The `Limit` class manages orders at a single price level:
- FIFO order queue for time priority
- Atomic volume and order count tracking
- Thread-safe order addition/removal
- O(1) front/back order access

### OrderBook Class

The `OrderBook` implements the matching engine:
- Separate bid/ask trees (std::map) for price levels
- O(log M) price level lookup (M = number of price levels)
- O(1) order lookup by ID (hash map)
- Automatic matching on order addition
- Trading statistics (VWAP, volume, high/low)
- Order book snapshots for market data

### OrderBookManager

Multi-threaded order routing:
- One thread per symbol for isolation
- Lock-free message queues
- Graceful shutdown handling
- Dynamic symbol/thread creation

## Performance Optimization

The codebase is designed for high performance:

- **Lock-Free Operations**: Atomic counters and status flags
- **Fine-Grained Locking**: Mutex per order book, not global
- **Memory Efficiency**: ~72 bytes per order
- **Cache-Friendly Design**: Sequential order access at price levels
- **Move Semantics**: Reduced copying overhead
- **Shared Pointers**: Safe concurrent access to orders

## Build Requirements

- **C++17** compatible compiler (GCC 7+, Clang 5+, MSVC 2017+)
- **CMake 3.16+** (optional, for CMake builds)
- **Google Test** (optional, for unit tests)
- **pthreads** (Linux/macOS)

### Platform Support

- ✅ Linux (tested on Ubuntu 20.04+)
- ✅ macOS (tested on Catalina+)
- ✅ Windows (with MSVC)

## Testing

### Running the Test Suite

```bash
# Build and run the built-in test suite
./build_scripts/build.sh
./pegasus

# Or with CMake
cd build
ctest --output-on-failure
```

### Test Coverage

- Order construction and validation
- Fill quantity tracking and status updates
- Limit order matching at various price levels
- Market order execution
- Order cancellation
- Price-time priority verification
- Empty book handling
- Duplicate order ID rejection
- Inactive order rejection

## Contributing

Contributions are welcome! Areas for improvement:

- [ ] Lock-free order book implementation
- [ ] Custom memory allocator for orders
- [ ] FIX protocol integration
- [ ] WebSocket market data feed
- [ ] Order imbalance indicators
- [ ] Historical data replay
- [ ] GUI trading interface

## License

This project is for educational and research purposes.

## Acknowledgments

Named after **Pegasus**, the divine winged horse of Greek mythology, symbolizing the speed and power this trading system embodies - capable of processing hundreds of thousands of orders per second.

---

<p align="center">
  <em>Built with ❤️ for high-performance trading</em>
</p>
