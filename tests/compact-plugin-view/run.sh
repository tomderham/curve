#!/bin/sh
# Builds and runs the compact plug-in view tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_compact_plugin_view.cpp" -o "$out/test_compact_plugin_view"
"$out/test_compact_plugin_view"
