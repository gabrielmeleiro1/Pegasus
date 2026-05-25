#!/bin/bash
g++ -std=c++17 -Wall -Werror -Wextra -o pegasus_benchmark \
    src/core/*.cpp \
    src/benchmark/benchmark.cpp \
    src/benchmark/benchmark_orders.cpp \
    src/benchmark/benchmark_results.cpp \
    src/benchmark/benchmark_runner.cpp \
    -I include/ \
    -pthread
