#!/bin/sh
# Builds and runs the Harmony Ideas node tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_harmony_ideas_node.cpp" -o "$out/test.o" & test=$!
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Plugins/HarmonyIdeasNode.cpp" -o "$out/node.o" & node=$!
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Plugins/ChordListener.cpp" -o "$out/listener.o" & listener=$!
wait $test; wait $node; wait $listener
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/node.o" "$out/listener.o" $objects $frameworks -o "$out/test_harmony_ideas_node"
"$out/test_harmony_ideas_node" "$src/Assets/HarmonyIdeas.txt"
