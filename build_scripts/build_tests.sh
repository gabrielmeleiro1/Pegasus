#!/bin/bash
set -euo pipefail

g++ -std=c++17 -Wall -Werror -Wextra -o pegasus_orderbook_tests src/core/*.cpp tests/orderbook_tests.cpp -I include
./pegasus_orderbook_tests
