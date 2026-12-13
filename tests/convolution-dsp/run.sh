#!/bin/sh
# Builds and runs the IR Loader's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_convolution_dsp.cpp" -framework Accelerate -o "$out/test_convolution_dsp"
"$out/test_convolution_dsp"
