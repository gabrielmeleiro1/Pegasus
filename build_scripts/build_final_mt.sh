#!/bin/bash
set -euo pipefail

g++ -std=c++17 -Wall -Werror -Wextra -o pegasus_final_mt src/core/*.cpp src/threading/final_mt.cpp -I include
