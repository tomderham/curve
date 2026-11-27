#!/bin/sh
# Builds and runs the Interface Loopback (In) FIFO tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_loopback_fifo.cpp" -o "$out/test_loopback_fifo"
"$out/test_loopback_fifo"
