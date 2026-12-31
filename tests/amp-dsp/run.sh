#!/bin/sh
# Builds the guitar amp's tests, sanitized and at -O2, and runs its parts side by side.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -Wshadow -Wfloat-equal -fsanitize=address,undefined "$here/test_amp_dsp.cpp" -o "$out/test_amp_dsp" &
sanitized=$!
clang++ -std=c++17 -O2 "$here/test_amp_dsp.cpp" -o "$out/fast_amp_dsp"
wait $sanitized

parts="rest sixties response attenuator power settling rates knobs aliasing"
for part in $parts; do
    ( "$out/test_amp_dsp" "$part" > "$out/$part.txt" 2>&1 && touch "$out/$part.passed" ) &
done
wait
failed=0
for part in $parts; do
    cat "$out/$part.txt"
    [ -f "$out/$part.passed" ] || { echo "The $part part failed"; failed=1; }
done
"$out/fast_amp_dsp" cost || failed=1
exit $failed
