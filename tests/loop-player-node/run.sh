#!/bin/sh
# Builds and runs the Loop Player node tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
juce="$here/../../JUCE/modules"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# This folder first, for its JuceHeader.h with the audio devices module
flags="-I$here $flags"

# The audio devices module (the node plays through an AudioTransportSource), kept with the others
devices="$(dirname "$(echo "$objects" | awk '{ print $1 }')")/juce_audio_devices.o"

if [ ! -f "$devices" ]; then
    # shellcheck disable=SC2086
    clang++ $flags -w -c "$juce/juce_audio_devices/juce_audio_devices.mm" -o "$devices.part"
    mv "$devices.part" "$devices"
fi

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_loop_player_node.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Plugins/LoopPlayerNode.cpp" -o "$out/node.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/node.o" $objects "$devices" $frameworks -o "$out/test_loop_player_node"
"$out/test_loop_player_node"
