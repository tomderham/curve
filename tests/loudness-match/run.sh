#!/bin/sh
# Builds and runs the tests of how two or more inputs' loudness is compared, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_loudness_match.cpp" -o "$out/test_loudness_match"
"$out/test_loudness_match"
