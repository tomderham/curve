#!/bin/sh
# Builds and runs the buffered reading tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_buffered_reading.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" $objects $frameworks -o "$out/test_buffered_reading"
"$out/test_buffered_reading"
