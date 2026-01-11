# Pegasus C++ Order Book System

## Build Commands

### Quick Build (Shell Scripts)
```bash
# Compile the core order book with test suite
./build_scripts/build.sh

# Compile multi-threaded version
./build_scripts/build_mt.sh

# Compile benchmarks
./build_scripts/build_benchmark.sh

# Compile crypto simulation
./build_scripts/build_crypto.sh
```

### CMake Build (Recommended)
```bash
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
cmake --build . -j$(nproc)
ctest --output-on-failure
```

### Debug Build
```bash
cmake -DCMAKE_BUILD_TYPE=Debug ..
cmake --build .
```

## Run Commands
```bash
./pegasus                  # Run test suite
./pegasus_mt               # Run multi-threaded example
./pegasus_benchmark        # Run benchmarks
./crypto_book              # Run ETH/USD simulation
./pegasus_cli.sh           # Interactive CLI
```

## Code Style Guidelines

### Naming Conventions
- Classes: `PascalCase` (e.g., `OrderBook`, `ThreadPool`)
- Methods: `camelCase` (e.g., `getPrice()`, `addOrder()`)
- Member variables: `m_` prefix (e.g., `m_price`, `m_orders`)
- Constants: `UPPER_SNAKE_CASE` (e.g., `MAX_ORDERS`)
- Enums: `enum class` with `PascalCase` values

### Code Style
- Use `nullptr` instead of `NULL` or `0`
- Initialize all members in constructor initialization lists
- Document with Doxygen-style comments (`/** @brief */`)
- Return pointers for optional/nullable returns
- Use `const` references for non-primitive parameters
- Opening braces on their own line for functions
- Header guards: `#ifndef SYMBOL_H`

### Thread Safety
- Use `std::atomic<>` for shared counters and flags
- Use `std::mutex` with `std::lock_guard<>` for critical sections
- Prefer `std::shared_ptr<>` for cross-thread object ownership
- Mark mutable methods that modify internal state

### Error Handling
- Use assertions for debug-mode validation
- Throw custom exceptions from `exceptions.h` for runtime errors
- Return `bool` for operations that may fail gracefully

## Key Classes

### Order (`include/order.h`)
- Represents a trading order (buy/sell, market/limit/stop-limit)
- Thread-safe fill tracking with atomic operations
- Status tracking: NEW → ACCEPTED → FILLED/CANCELLED
- Time-in-force: GTC, IOC, FOK, DAY

### Limit (`include/limit.h`)
- Manages orders at a single price level
- FIFO queue for price-time priority
- Thread-safe volume tracking

### OrderBook (`include/orderbook.h`)
- Matching engine with price-time priority
- Separate bid/ask maps for efficient lookups
- Order snapshots and trading statistics

### OrderBookManager (`include/orderbookmanager.h`)
- Multi-symbol order routing
- Thread-per-symbol architecture
- Graceful shutdown handling

## Testing

### Test Files
- `tests/test_order.cpp` - Order class unit tests
- `tests/test_limit.cpp` - Limit/price level tests
- `tests/test_orderbook.cpp` - Order book tests
- `tests/test_matching.cpp` - Matching engine tests

### Running Tests
```bash
./pegasus                   # Built-in test suite
# Or with Google Test:
cd build && ctest
```

## Benchmarking
```bash
./pegasus_benchmark --benchmark=all --operations=100000
./pegasus_benchmark --benchmark=suite  # Full suite
```

## Directory Structure
```
include/          # Headers
src/core/         # Core implementations
src/threading/    # Multi-threading examples
src/benchmark/    # Benchmark infrastructure
src/examples/     # Example applications
tests/            # Unit tests
build_scripts/    # Build automation
```
