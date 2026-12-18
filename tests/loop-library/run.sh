#!/bin/sh
# Builds and runs the Loop Player's library tests (reader, names, sources, grouping, a DAW's
# analysis, the index, detection, the library) against JUCE's modules, sanitized. Without the
# system's music analysis (a Swift bridge, built with the app): detection uses Curve's own.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_loop_library.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Loops/LoopIndex.cpp" -o "$out/index.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Loops/DawLoopDatabase.cpp" -o "$out/daw.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Loops/LoopLibrary.cpp" -o "$out/library.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Loops/LoopDetector.cpp" -o "$out/detector.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Loops/SystemMusicAnalysis.cpp" -o "$out/system.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/index.o" "$out/daw.o" "$out/library.o" "$out/detector.o" "$out/system.o" \
    $objects $frameworks -lz -lsqlite3 -o "$out/test_loop_library"
"$out/test_loop_library"
