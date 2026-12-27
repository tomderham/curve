#!/bin/sh
# Builds and runs the NAM Capture node tests against JUCE's audio modules, sanitized.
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
for source in "$here/test_nam_capture_node.cpp" "$src/Plugins/NamCapture.cpp" "$src/Plugins/NamCaptureNode.cpp"; do
    # shellcheck disable=SC2086
    clang++ $flags -Wall -Wextra -c "$source" -o "$out/$(basename "$source").o" &
    pids="$pids $!"
done
ok=0; for pid in $pids; do wait "$pid" || ok=1; done; [ "$ok" = 0 ]

# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out"/*.o $objects $frameworks -o "$out/test_nam_capture_node"

# Temporary files of its own, so what it checks is gone isn't a running Curve's
mkdir "$out/tmp"
TMPDIR="$out/tmp" "$out/test_nam_capture_node" "$here" "$here/../../third_party/nam-capture"
