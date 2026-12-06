#!/bin/sh
# Builds and runs the Compressor node's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_compressor_dsp.cpp" -o "$out/test_compressor_dsp"
"$out/test_compressor_dsp"
