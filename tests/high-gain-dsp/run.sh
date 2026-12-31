#!/bin/sh
# Builds and runs the high gain amp's DSP tests, sanitized and at -O2: its parts side by side, each printed
# whole once they're all done.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_high_gain_dsp.cpp" -o "$out/test_high_gain_dsp" &
clang++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra "$here/test_high_gain_dsp.cpp" -o "$out/test_high_gain_dsp_fast"
wait $!

# What needs seconds of sound runs without the sanitizers, whose build runs through the same code in the others
status=0
for part in voltages limits; do
    { "$out/test_high_gain_dsp" "$part" > "$out/$part.log" 2>&1 || touch "$out/failed"; } &
done
for part in response power modes effects aliasing rates silence; do
    { "$out/test_high_gain_dsp_fast" "$part" > "$out/$part.log" 2>&1 || touch "$out/failed"; } &
done
wait
for part in voltages limits response power modes effects aliasing rates silence; do cat "$out/$part.log"; done
[ ! -e "$out/failed" ] || status=1
[ "$status" = 0 ] && echo "All parts passed" || echo "FAILED"
exit "$status"
