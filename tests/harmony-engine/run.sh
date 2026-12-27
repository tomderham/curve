#!/bin/sh
# Builds and runs the tests of Harmony Ideas' engine, loop finder, typed chords and player, which don't need JUCE.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O1 -Wall -Wextra -Wshadow -fsanitize=address,undefined "$here/test_harmony_engine.cpp" -o "$out/test"
"$out/test" "$here/../../Source/Assets/HarmonyIdeas.txt"
