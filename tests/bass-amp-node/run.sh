#!/bin/sh
# Builds and runs the Bass Amp node tests against JUCE's audio modules, sanitized: its parts side by side,
# each printed whole once they're all done.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

for file in BassAmp; do
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$src/Plugins/${file}Node.cpp" -o "$out/$file.o" &
done
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_bass_amp_node.cpp" -o "$out/test.o"
wait
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out"/*.o $objects $frameworks -o "$out/test_bass_amp_node"

parts="presets-1/4 presets-2/4 presets-3/4 presets-4/4 sound tube solidstate"
for part in $parts; do
    name="$(echo "$part" | tr / _)"
    # shellcheck disable=SC2046
    { "$out/test_bass_amp_node" $(echo "$part" | tr - ' ') > "$out/$name.log" 2>&1 || touch "$out/failed"; } &
done
wait
for part in $parts; do cat "$out/$(echo "$part" | tr / _).log"; done

# The presets' levels, over all the shares
cat "$out"/presets-*.log | sed -n 's/.*plays at \(-*[0-9.]*\) dBFS.*/\1/p' | awk '
    NR == 1 { low = high = $1 }
    { if ($1 < low) low = $1; if ($1 > high) high = $1 }
    END { ok = NR >= 12 && high - low < 7.0
          printf "%s The %d presets are within 7 dB of each other: %.1f\n", ok ? "  ok  " : "FAILED", NR, high - low
          exit ! ok }' || touch "$out/failed"
[ ! -e "$out/failed" ] || { echo "FAILED"; exit 1; }
echo "All parts passed"
