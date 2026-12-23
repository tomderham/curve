#!/bin/sh
# Builds and runs the chord detection's DSP tests, sanitized; and its cost, at -O2 without.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra "$here/test_chord_dsp.cpp" -o "$out/cost_chord_dsp"
"$out/cost_chord_dsp" cost
clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_chord_dsp.cpp" -o "$out/test_chord_dsp"
"$out/test_chord_dsp"
