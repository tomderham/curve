#!/bin/sh
# Builds and runs the Headphone Speaker Emulation's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_speaker_emulation_dsp.cpp" -framework Accelerate -o "$out/test_speaker_emulation_dsp"
"$out/test_speaker_emulation_dsp"
