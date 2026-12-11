#!/bin/sh
# Builds and runs the Tape Echo node's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_tape_echo_dsp.cpp" -o "$out/test_tape_echo_dsp"
"$out/test_tape_echo_dsp"
