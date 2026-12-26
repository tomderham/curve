#!/bin/sh
# Builds and runs the tests of when the audio input is opened, and of the Audio Input node while
# it's closed, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_audio_input_need.cpp" -o "$out/test_audio_input_need"
"$out/test_audio_input_need"

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_audio_input_channels.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" $objects $frameworks -o "$out/test_audio_input_channels"
"$out/test_audio_input_channels"
