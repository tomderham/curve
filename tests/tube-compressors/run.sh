#!/bin/sh
# Builds and runs the Compressor node's tube model tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_tube_compressors.cpp" -o "$out/test_tube_compressors"
"$out/test_tube_compressors"
