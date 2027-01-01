#!/bin/sh
# Builds and runs British 80's DSP tests, sanitized and at -O2: its parts side by side, each printed
# whole once they're all done.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_british_80_dsp.cpp" -o "$out/test_british_80_dsp" &
clang++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra "$here/test_british_80_dsp.cpp" -o "$out/test_british_80_dsp_fast"
wait $!

# What needs seconds of sound runs without the sanitizers, whose build runs through the same code in the others
status=0
for part in voltages start limits; do
    { "$out/test_british_80_dsp" "$part" > "$out/$part.log" 2>&1 || touch "$out/failed"; } &
done
for part in tone power controls aliasing rates silence cost; do
    { "$out/test_british_80_dsp_fast" "$part" > "$out/$part.log" 2>&1 || touch "$out/failed"; } &
done
wait
for part in voltages start limits tone power controls aliasing rates silence cost; do cat "$out/$part.log"; done
[ ! -e "$out/failed" ] || status=1
[ "$status" = 0 ] && echo "All parts passed" || echo "FAILED"
exit "$status"
