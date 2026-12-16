#!/bin/sh
# Builds and runs the Headphone Speaker Emulation node tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_speaker_emulation_node.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Plugins/SpeakerEmulationNode.cpp" -o "$out/node.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/node.o" $objects $frameworks -o "$out/test_speaker_emulation_node"
"$out/test_speaker_emulation_node"
