#!/bin/sh
# Builds and runs the Rotary and De-Esser node tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

for file in Rotary DeEsser; do
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$src/Plugins/${file}Node.cpp" -o "$out/$file.o" &
done
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_live_effect_nodes.cpp" -o "$out/test.o"
wait
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out"/*.o $objects $frameworks -o "$out/test_live_effect_nodes"
"$out/test_live_effect_nodes"
