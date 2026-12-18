#!/bin/sh
# Builds and runs the Loop Player's renderer tests (onsets, slices, stretch), sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_loop_render.cpp" -framework Accelerate -o "$out/test_loop_render"
"$out/test_loop_render"
