#!/bin/bash
set -euo pipefail

g++ -std=c++17 -Wall -Werror -Wextra -o crypto_book src/core/*.cpp src/examples/crypto_book.cpp -I include
