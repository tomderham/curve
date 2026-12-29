#!/bin/sh
# Builds and runs the tests of what marks a preset as edited against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_edit_watcher.cpp" -o "$out/test.o"
# The node without its window, which needs JUCE's GUI modules
sed -e '/#include "ScalingEditor.h"/d' -e '/^class GainEditor/,/^};/d' -e '/GainNode::createEditor/,/^}/d' \
    "$src/Plugins/GainNode.cpp" > "$out/node.cpp"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -I "$src/Plugins" -c "$out/node.cpp" -o "$out/node.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/node.o" $objects $frameworks -o "$out/test_edit_watcher"
"$out/test_edit_watcher"
