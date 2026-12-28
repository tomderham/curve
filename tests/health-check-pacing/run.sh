#!/bin/sh
# Builds and runs the health check pacing tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_health_check_pacing.cpp" -o "$out/test_health_check_pacing"
"$out/test_health_check_pacing"
