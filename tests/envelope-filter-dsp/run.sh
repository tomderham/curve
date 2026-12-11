#!/bin/sh
# Builds and runs the Envelope Filter node's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_envelope_filter_dsp.cpp" -o "$out/test_envelope_filter_dsp"
"$out/test_envelope_filter_dsp"
