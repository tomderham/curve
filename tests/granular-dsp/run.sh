#!/bin/sh
# Builds and runs the Granular plug-in's DSP tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_granular_dsp.cpp" -o "$out/test_granular_dsp"
# In parts, side by side; the cost last, on its own
status=0
printf '%s\n' basics reach clicks bounds hold output | xargs -P 6 -I {} sh -c '"$1" "$2" > "$3/$2.log" 2>&1 || touch "$3/failed"' _ "$out/test_granular_dsp" {} "$out"
"$out/test_granular_dsp" cost > "$out/cost.log" 2>&1 || touch "$out/failed"
for part in basics reach clicks bounds hold output cost; do cat "$out/$part.log"; done
if [ -e "$out/failed" ]; then echo "A part FAILED"; status=1; else echo "Every part passed"; fi
exit $status
