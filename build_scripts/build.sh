#!/bin/bash
set -euo pipefail

g++ -std=c++17 -Wall -Werror -Wextra -o pegasus src/core/*.cpp src/examples/main.cpp -I include
