#!/bin/sh
# Builds and runs the Chords node tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_chords_node.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Plugins/ChordsNode.cpp" -o "$out/node.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Plugins/ChordListener.cpp" -o "$out/listener.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/node.o" "$out/listener.o" $objects $frameworks -o "$out/test_chords_node"
"$out/test_chords_node"
