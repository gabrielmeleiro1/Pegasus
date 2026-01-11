# Pegasus Order Book System Implementations

This document outlines the various implementations developed for the Pegasus order book system, with instructions for running each component.

## 1. Core Order Book Implementation

The base implementation includes:
- Limit order book with price-time priority
- Support for limit, market, and stop-limit orders
- Efficient order matching algorithm
- Price level management with cumulative volume

**Files:**
- `order.h/cpp`: Order class definition and implementation
- `limit.h/cpp`: Price level management
- `orderbook.h/cpp`: Core matching engine
- `main.cpp`: Basic testing code

**Build and Run:**
```bash
# Compile the core implementation
g++ -std=c++17 -Wall -Werror -Wextra -o pegasus *.cpp

# Run the basic test program
./pegasus
```

## 2. Multi-threading Support

Three different multi-threading approaches were implemented to enable parallel processing of orders across different symbols:

### 2.1 OrderBookManager Implementation

A dedicated manager class to handle multiple order books across different threads.

**Key Features:**
- Thread-per-symbol architecture
- Message queue for each symbol
- Thread-safe order routing
- Atomic operations for thread safety

**Files:**
- `orderbookmanager.h/cpp`: Thread management and order routing
- `main_mt.cpp`: Test for the OrderBookManager

**Build and Run:**
```bash
# Compile the OrderBookManager version
./build_mt.sh

# Run the test (if stability issues occur, try the simpler implementations below)
./pegasus_mt
```

### 2.2 Thread Pool Implementation

A thread pool approach for processing orders from different symbols.

**Key Features:**
- Fixed thread pool
- Task-based order processing
- Future-based result handling

**Files:**
- `threadpool.h`: Thread pool implementation
- `simple_mt.cpp`: Test using the thread pool

**Build and Run:**
```bash
# Compile the thread pool version
./build_simple_mt.sh

# Run the test
./pegasus_simple_mt
```

### 2.3 Basic Multi-threading Implementation

A simpler approach using standard threads directly.

**Key Features:**
- Direct thread creation for each symbol
- Atomic variables for shared counters
- Mutex protection for critical sections

**Files:**
- `basic_mt.cpp`: Simple multi-threaded test
- `final_mt.cpp`: More robust implementation

**Build and Run:**
```bash
# Compile the basic multi-threaded version
./build_basic_mt.sh

# Run the test
./pegasus_basic_mt

# For the improved version
./build_final_mt.sh
./pegasus_final_mt
```

## 3. ETH/USD Crypto Order Book Simulation

An interactive crypto order book simulation showing bids and asks at different price levels with realistic price movements.

**Key Features:**
- Real-time order book display
- Random walk with mean reversion for price evolution
- Cumulative volume display at each price level
- Market statistics (high/low, volume, trade count)
- Continuous simulation with screen refreshing

**Files:**
- `crypto_book.cpp`: ETH/USD order book simulation

**Build and Run:**
```bash
# Compile the crypto order book
./build_crypto.sh

# Run the simulation (press Ctrl+C to exit)
./crypto_book
```

### Price Model

The price model uses a combination of:
1. Random walk (Brownian motion)
2. Mean reversion (pull toward equilibrium price)
3. Realistic order clustering around current price

### Order Book Display

The order book shows:
- Bids (buy orders) in descending order by price
- Asks (sell orders) in ascending order by price
- Quantity at each price level
- Cumulative quantity totals
- Current spread between best bid and best ask

## 4. Atomic Operations & Thread Safety

Thread safety mechanisms implemented throughout the codebase:

**Key Features:**
- Atomic operations for order status updates
- Mutex protection for order lists
- Thread-safe callbacks for order fills
- Proper memory management with shared pointers

**Implementation Details:**
- `std::atomic<>` for shared counters and status flags
- `std::mutex` for protecting critical sections
- `std::shared_ptr<Order>` for thread-safe memory management
- Thread-safe callback mechanisms

## 5. Performance Characteristics

Based on the to_be_done.md file and the implementations:

**Single-threaded:**
- ~15,000 executions per second

**Multi-threaded:**
- ~23,000 executions per second (~35% improvement)
- Scales with the number of symbols

**Time Complexity:**
- Add order: O(log M) for first order at a price, O(1) for subsequent
- Cancel order: O(1) with direct lookup
- Execute order: O(1) with direct access to best prices

## 6. Future Improvements

Potential areas for further development:

1. **Lock-Free Algorithms**
   - Replace mutexes with lock-free data structures
   - Optimize critical paths

2. **Memory Optimization**
   - Custom memory allocators for high-frequency allocation
   - Pooled allocators for Order objects

3. **Advanced Order Types**
   - Iceberg orders
   - Stop market orders
   - Time-in-force options

4. **Real-time Market Data Integration**
   - Connectivity to external price feeds
   - Historical data analysis
   - Market maker simulation

5. **Performance Benchmarking**
   - Comprehensive performance measurement
   - Latency analysis
   - Bottleneck identification