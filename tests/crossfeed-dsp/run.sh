#!/bin/sh
# Builds and runs the Headphone Crossfeed's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_crossfeed_dsp.cpp" -o "$out/test_crossfeed_dsp"
"$out/test_crossfeed_dsp"
