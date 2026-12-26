#!/bin/sh
# Builds and runs the de-esser's tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -Wshadow -Wfloat-equal -fsanitize=address,undefined "$here/test_de_esser_dsp.cpp" -o "$out/test_de_esser_dsp"
"$out/test_de_esser_dsp"
