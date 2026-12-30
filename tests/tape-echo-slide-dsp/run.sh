#!/bin/sh
# Builds and runs the sliding-head tape echo's DSP tests, sanitized and at -O2. Its parts don't
# depend on each other, so they run side by side.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_tape_echo_slide_dsp.cpp" -o "$out/test"

pids=""
for part in circuit echo transport robust; do
    "$out/test" "$part" > "$out/$part.txt" 2>&1 &
    pids="$pids $!"
done
failed=0
for pid in $pids; do wait "$pid" || failed=1; done
for part in circuit echo transport robust; do cat "$out/$part.txt"; done
# The cost is measured on its own
"$out/test" cost || failed=1
[ "$failed" = 0 ] && echo "All passed"
exit "$failed"
