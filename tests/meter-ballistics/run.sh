#!/bin/sh
# Builds and runs the MeterBallistics tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_meter_ballistics.cpp" -o "$out/test_meter_ballistics"
"$out/test_meter_ballistics"
