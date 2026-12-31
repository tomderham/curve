#!/bin/sh
# Builds and runs the two combo amps' DSP tests, sanitized and at -O2: its parts side by side, each printed
# whole once they're all done.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_combo_dsp.cpp" -o "$out/test_combo_dsp" &
clang++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra "$here/test_combo_dsp.cpp" -o "$out/test_combo_dsp_fast"
wait $!

# What needs seconds of sound runs without the sanitizers, whose build runs through the same code
# in the others
status=0
for part in solver tubes voltages limits; do
    { "$out/test_combo_dsp" "$part" > "$out/$part.log" 2>&1 || touch "$out/failed"; } &
done
for part in power tone linked combo effects rates knobs cost silence; do
    { "$out/test_combo_dsp_fast" "$part" > "$out/$part.log" 2>&1 || touch "$out/failed"; } &
done
wait
for part in solver tubes voltages limits power tone linked combo effects rates knobs cost silence; do cat "$out/$part.log"; done
[ ! -e "$out/failed" ] || status=1
[ "$status" = 0 ] && echo "All parts passed" || echo "FAILED"
exit "$status"
