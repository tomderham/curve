#!/bin/sh
# Builds and runs the master bus and chain tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_master_chain.cpp" -o "$out/test_master_chain"
"$out/test_master_chain"
