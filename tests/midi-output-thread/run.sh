#!/bin/sh
# Builds and runs the tests of the thread that sends MIDI, in JUCE's audio devices module: with the
# address and undefined behaviour sanitizers, then with the thread sanitizer.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
juce="$here/../../JUCE/modules"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

for sanitize in ${CURVE_TEST_SANITIZERS:-address,undefined thread}; do
    export CURVE_TEST_SANITIZE="$sanitize"
    objects="$(sh "$here/../common/juce_modules.sh")"
    flags="-I$here $(sh "$here/../common/juce_modules.sh" --flags)"
    frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

    # Kept with the others, as loop-player-node does
    devices="$(dirname "$(echo "$objects" | awk '{ print $1 }')")/juce_audio_devices.o"

    if [ ! -f "$devices" ]; then
        # shellcheck disable=SC2086
        clang++ $flags -w -c "$juce/juce_audio_devices/juce_audio_devices.mm" -o "$devices.$$.part"
        mv "$devices.$$.part" "$devices"
    fi

    echo "With -fsanitize=$sanitize:"
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$here/test_midi_output_thread.cpp" -o "$out/test.o"
    # shellcheck disable=SC2086
    clang++ -fsanitize="$sanitize" "$out/test.o" $objects "$devices" $frameworks -o "$out/test_midi_output_thread"
    TSAN_OPTIONS="halt_on_error=1" "$out/test_midi_output_thread"
done
