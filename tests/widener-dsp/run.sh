#!/bin/sh
# Builds and runs the Widener's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_widener_dsp.cpp" -o "$out/test_widener_dsp"
"$out/test_widener_dsp"
