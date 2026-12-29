#!/bin/sh
# Builds and runs the Compressor node tests against JUCE's audio modules, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/test_compressor_node.cpp" -o "$out/test.o"
# The node without its window, which needs JUCE's GUI modules
sed -e '/^class CompressorMeter/,/^};/d' -e '/^class CompressorEditor/,/^};/d' -e '/#include "ScalingEditor.h"/d' -e '/#include "FaceplateGraph.h"/d' -e '/#include "LevelBars.h"/d' \
    -e '/CompressorNode::createEditor/,/^}/d' "${COMPRESSOR_NODE:-$src/Plugins/CompressorNode.cpp}" > "$out/node.cpp"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -Wno-unused-function -I "$src/Plugins" -c "$out/node.cpp" -o "$out/node.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined "$out/test.o" "$out/node.o" $objects $frameworks -o "$out/test_compressor_node"
"$out/test_compressor_node"
