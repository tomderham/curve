#!/bin/sh
# Run by hand, not by run_all.sh: the long stability checks of rendering on several threads.
#   1. Everything about a graph changing at random while it renders, for SOAK_SECONDS (default
#      300) with the address and undefined behaviour sanitizers, then again with the thread
#      sanitizer
#   2. A heavy graph rendered in real time, block by block, for REALTIME_SECONDS (default 30), on
#      one thread and with Automatic, counting late blocks. Without the address or thread
#      sanitizers, whose overhead would make the timing meaningless
#
# Usage: sh tests/graph-parallel/soak.sh
# Quit other heavy apps first: the real-time check measures this Mac's spare cores.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

soak="${SOAK_SECONDS:-300}"
realtime="${REALTIME_SECONDS:-30}"

build() {
    export CURVE_TEST_SANITIZE="$1"
    objects="$(sh "$here/../common/juce_modules.sh")"
    flags="$(sh "$here/../common/juce_modules.sh" --flags)"
    frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$here/test_graph_parallel.cpp" -o "$out/test.o"
    # shellcheck disable=SC2086
    clang++ -fsanitize="$1" "$out/test.o" $objects $frameworks -o "$out/test_graph_parallel"
}

for sanitize in "address,undefined" thread; do
    echo "Everything changing while it renders, for $soak s, with -fsanitize=$sanitize:"
    build "$sanitize"
    TSAN_OPTIONS="halt_on_error=1 second_deadlock_stack=1" "$out/test_graph_parallel" --soak "$soak"
done

echo "Rendering in real time, for $realtime s each way:"
build undefined
"$out/test_graph_parallel" --realtime "$realtime"
