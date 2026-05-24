# Pegasus Order Book System

Pegasus is a C++17 limit order book for experimenting with matching logic, multi-symbol routing, threading models, and benchmark workloads.

## Features

- Price-time priority matching for market and limit orders.
- Order model fields for stop-limit orders and GTC, IOC, FOK, and DAY time-in-force values.
- Order status tracking, fill quantity tracking, timestamps, and validation.
- Per-price FIFO queues through `Limit` objects.
- `OrderBook` queries for best bid/ask, spread, mid price, depth, snapshots, and trading stats.
- `OrderBookManager` for per-symbol threaded routing.
- Fixed-point internal price keys for stable price-level lookup.
- Structured `FillEvent` callbacks with taker/maker order IDs.
- Shell build scripts, CMake build support, examples, benchmarks, and Google Test unit tests.

## Layout

```text
include/          Public headers
src/core/         Order, limit, order book, and manager implementations
src/examples/     Basic, threaded, and ETH/USD demo programs
src/threading/    Alternative threading examples
src/benchmark/    Benchmark runner and helpers
tests/            Google Test coverage
build_scripts/    Small shell build wrappers
docs/             Notes, comparisons, threading docs, and roadmap
```

## Build

Use the scripts for quick local builds:

```bash
./build_scripts/build.sh             # pegasus example/test executable
./build_scripts/build_mt.sh          # OrderBookManager example
./build_scripts/build_benchmark.sh   # benchmark runner
./build_scripts/build_crypto.sh      # ETH/USD simulation
./build_scripts/build_basic_mt.sh
./build_scripts/build_simple_mt.sh
./build_scripts/build_final_mt.sh
./build_scripts/build_release.sh     # optimized release build of main targets
```

Use CMake when available:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Google Test is optional. If CMake cannot find it, the core examples and benchmark targets still build.
CMake currently builds the main example, benchmark, ETH/USD demo, and basic/simple threading examples. The final threading demo is available through its shell script.

## Run

```bash
./pegasus
./pegasus_mt
./crypto_book
./pegasus_basic_mt
./pegasus_simple_mt
./pegasus_final_mt
./pegasus_benchmark --benchmark=add --operations=100000 --threads=4 --symbols=10
```

The interactive launcher is also available:

```bash
./pegasus_cli.sh
```

## Core API

```cpp
#include "orderbook.h"

OrderBook book("AAPL");

auto buy = std::make_shared<Order>(
    1,
    Side::BUY,
    OrderType::LIMIT,
    "AAPL",
    150.00,
    100
);

book.addOrder(buy, [](const FillEvent& fill) {
    std::cout << fill.symbol << " fill " << fill.quantity << " @ " << fill.price
              << " taker=" << Order::sideToString(fill.takerSide) << std::endl;
});

auto snapshot = book.getSnapshot(10);
auto stats = book.getStats();
```

Notes:

- `addOrder()` is the normal entry point for new orders. It attempts matching before resting eligible remainder quantity.
- `matchOrder()` is still available for direct matching flows used by examples and tests.
- Market orders do not rest after matching.
- Stop-limit trigger handling and IOC/FOK/DAY enforcement are not implemented yet.
- `getSnapshot()` returns top-of-book depth, best bid/ask, spread, and timestamp.

## Benchmarks

```bash
./build_scripts/build_benchmark.sh
./pegasus_benchmark --benchmark=all
./pegasus_benchmark --benchmark=add
./pegasus_benchmark --benchmark=cancel
./pegasus_benchmark --benchmark=match
./pegasus_benchmark --benchmark=mixed
./pegasus_benchmark --benchmark=suite
```

Benchmark output includes throughput, average latency, P50/P95/P99 latency, max latency, and memory usage.

## Requirements

- C++17 compiler
- POSIX threads on Linux/macOS
- CMake 3.16+ for CMake builds
- Google Test for unit-test targets

## Status

This is an educational and research project, not production trading infrastructure. Good next improvements include stop-limit trigger handling, IOC/FOK/DAY enforcement, richer market-data APIs, allocator work, protocol integration, and more realistic replay/backtest tooling.
