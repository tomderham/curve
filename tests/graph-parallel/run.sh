#!/bin/sh
# Builds and runs the parallel graph rendering tests against JUCE's audio modules: with the
# address and undefined behaviour sanitizers, then with the thread sanitizer, which checks the
# workers and the rendering thread share nothing they shouldn't.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

# CURVE_TEST_ARCH=x86_64 builds the Intel version, to run under Rosetta
arch="${CURVE_TEST_ARCH:+-arch $CURVE_TEST_ARCH}"
sanitizers="${CURVE_TEST_SANITIZERS:-address,undefined thread}"

for sanitize in $sanitizers; do
    export CURVE_TEST_SANITIZE="$sanitize"
    objects="$(sh "$here/../common/juce_modules.sh")"
    flags="$(sh "$here/../common/juce_modules.sh" --flags)"
    frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

    echo "With -fsanitize=$sanitize${CURVE_TEST_ARCH:+, for $CURVE_TEST_ARCH}:"
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$here/test_graph_parallel.cpp" -o "$out/test.o"
    # shellcheck disable=SC2086
    clang++ $arch -fsanitize="$sanitize" "$out/test.o" $objects $frameworks -o "$out/test_graph_parallel"
    TSAN_OPTIONS="halt_on_error=1 second_deadlock_stack=1" "$out/test_graph_parallel"
done
