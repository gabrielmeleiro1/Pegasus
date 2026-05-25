#!/bin/bash

# Build optimized release version with all optimizations
echo "Building Pegasus Order Book (Release Mode)..."

# Common flags
CXX_FLAGS="-std=c++17 -O3 -march=native -flto -DNDEBUG"
WARNINGS="-Wall -Wextra -Wpedantic"

# Core source files
CORE_SRC="src/core/*.cpp"

# Build the main test executable
echo "[1/4] Building pegasus (test suite)..."
g++ $CXX_FLAGS $WARNINGS -o pegasus $CORE_SRC src/examples/main.cpp -I include

# Build multi-threaded version
echo "[2/4] Building pegasus_mt..."
g++ $CXX_FLAGS $WARNINGS -o pegasus_mt $CORE_SRC src/examples/main_mt.cpp -I include -pthread

# Build benchmark
echo "[3/4] Building pegasus_benchmark..."
g++ $CXX_FLAGS $WARNINGS -o pegasus_benchmark $CORE_SRC \
    src/benchmark/benchmark.cpp \
    src/benchmark/benchmark_orders.cpp \
    src/benchmark/benchmark_results.cpp \
    src/benchmark/benchmark_runner.cpp \
    -I include -pthread

# Build crypto simulation
echo "[4/4] Building crypto_book..."
g++ $CXX_FLAGS $WARNINGS -o crypto_book $CORE_SRC src/examples/crypto_book.cpp -I include -pthread

echo ""
echo "Build complete! Executables:"
echo "  ./pegasus           - Test suite"
echo "  ./pegasus_mt        - Multi-threaded example"
echo "  ./pegasus_benchmark - Benchmark tool"
echo "  ./crypto_book       - ETH/USD simulation"
