#!/bin/sh
# Builds and runs the tests of how Curve tells which plug-ins were installed, updated or removed.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined -I "$here/../../Source/UI" "$here/test_plugin_changes.cpp" -o "$out/test_plugin_changes"
"$out/test_plugin_changes"
