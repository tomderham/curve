#!/bin/sh
# Builds and runs the overload watch tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_overload_watch.cpp" -o "$out/test_overload_watch"
"$out/test_overload_watch"
