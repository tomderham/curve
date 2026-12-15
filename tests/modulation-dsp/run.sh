#!/bin/sh
# Builds and runs the Modulation node's model tests (flanger, chorus, analog delay, vibrato, bass chorus), sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_modulation_dsp.cpp" -o "$out/test_modulation_dsp"
"$out/test_modulation_dsp"
