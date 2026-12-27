#!/bin/sh
# Builds and runs the track player tests against JUCE's audio modules: with the address and
# undefined behaviour sanitizers, then with the thread sanitizer, as three threads share it.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

for sanitize in ${CURVE_TEST_SANITIZERS:-address,undefined thread}; do
    export CURVE_TEST_SANITIZE="$sanitize"
    objects="$(sh "$here/../common/juce_modules.sh")"
    flags="$(sh "$here/../common/juce_modules.sh" --flags)"
    frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

    echo "With -fsanitize=$sanitize:"
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$here/test_track_player.cpp" -o "$out/test.o"
    # shellcheck disable=SC2086
    clang++ -fsanitize="$sanitize" "$out/test.o" $objects $frameworks -o "$out/test_track_player"
    TSAN_OPTIONS="halt_on_error=1" "$out/test_track_player"
done
