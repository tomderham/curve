#!/bin/sh
# Builds and runs the audio diagnostics tests: with the address and undefined behaviour sanitizers,
# then with the thread sanitizer, as records come from several threads.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

for sanitize in address,undefined thread; do
    clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize="$sanitize" "$here/test_audio_diagnostics.cpp" -o "$out/test_audio_diagnostics"
    "$out/test_audio_diagnostics"
done

# The recorder, against JUCE's modules, with a home folder of its own to log to
objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"
mkdir "$out/home"
echo 'namespace ProjectInfo { inline constexpr const char* versionString = "test"; }' > "$out/project_info.h"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -include "$out/project_info.h" -c "$here/../../Source/AudioDiagnostics.mm" -o "$out/diagnostics.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_recorder.cpp" -o "$out/recorder.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/diagnostics.o" "$out/recorder.o" $objects $frameworks -o "$out/test_recorder"
HOME="$out/home" CFFIXED_USER_HOME="$out/home" CURVE_TEST_HOME="$out/home" "$out/test_recorder"
