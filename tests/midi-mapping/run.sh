#!/bin/sh
# Builds and runs the MIDI mapping tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_midi_mapping.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Plugins/MetronomeNode.cpp" -o "$out/metronome.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Midi/MidiMapping.cpp" -o "$out/mapping.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/metronome.o" "$out/mapping.o" $objects $frameworks -o "$out/test_midi_mapping"
"$out/test_midi_mapping"
