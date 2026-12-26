#!/bin/sh
# Builds and runs the rotary's tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -Wshadow -Wfloat-equal -fsanitize=address,undefined "$here/test_rotary_dsp.cpp" -o "$out/test_rotary_dsp"
"$out/test_rotary_dsp"
