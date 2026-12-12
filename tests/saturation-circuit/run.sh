#!/bin/sh
# Builds and runs the circuit solver's and the circuit pedals' tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_saturation_circuit.cpp" -o "$out/test_saturation_circuit"
"$out/test_saturation_circuit"
