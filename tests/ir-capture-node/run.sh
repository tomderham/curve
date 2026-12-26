#!/bin/sh
# Builds and runs the IR Capture node tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# At the same time, as they don't depend on each other
pids=""
for source in "$here/test_ir_capture_node.cpp" "$src/Plugins/IRCaptureNode.cpp" "$src/Plugins/IRLoaderNode.cpp"; do
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$source" -o "$out/$(basename "$source").o" &
    pids="$pids $!"
done
ok=0; for pid in $pids; do wait "$pid" || ok=1; done; [ "$ok" = 0 ]

# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out"/*.o $objects $frameworks -o "$out/test_ir_capture_node"
"$out/test_ir_capture_node"
