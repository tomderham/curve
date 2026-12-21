#!/bin/sh
# Builds and runs the spectrum analysis tests: with the address and undefined behaviour
# sanitizers, then with the thread sanitizer, which checks the FIFO between the two threads.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

for sanitize in "address,undefined" thread; do
    echo "With -fsanitize=$sanitize:"
    clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize="$sanitize" "$here/test_spectrum_dsp.cpp" -framework Accelerate -o "$out/test_spectrum_dsp"
    TSAN_OPTIONS="halt_on_error=1" "$out/test_spectrum_dsp"
done
