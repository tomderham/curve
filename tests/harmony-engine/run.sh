#!/bin/sh
# Builds and runs the tests of Harmony Ideas' engine, loop finder, typed chords and player, which don't need JUCE.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O1 -Wall -Wextra -Wshadow -fsanitize=address,undefined "$here/test_harmony_engine.cpp" -o "$out/test"

# Its parts side by side, each one's results shown whole
parts="1 2 3 4 5 6"
pids=""
for part in $parts; do
    "$out/test" "$here/../../Source/Assets/HarmonyIdeas.txt" "$part" > "$out/$part.txt" 2>&1 &
    pids="$pids $!"
done
failed=0
for pid in $pids; do wait "$pid" || failed=1; done
for part in $parts; do cat "$out/$part.txt"; done
exit $failed
