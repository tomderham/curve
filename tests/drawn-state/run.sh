#!/bin/sh
# Builds and runs the DrawnState tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_drawn_state.cpp" -o "$out/test_drawn_state"
"$out/test_drawn_state"
