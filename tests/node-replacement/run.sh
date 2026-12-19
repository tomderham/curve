#!/bin/sh
# Builds and runs the node replacement tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined "$here/test_node_replacement.cpp" -o "$out/test_node_replacement"
"$out/test_node_replacement"
