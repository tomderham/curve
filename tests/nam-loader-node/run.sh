#!/bin/sh
# Builds and runs the NAM Loader node tests against JUCE's audio modules, sanitized. The NAM core
# (third_party/NeuralAmpModelerCore) and NamModel are built optimized and unsanitized, once, and
# kept between runs by the core's commit and the contents of NamModel and NamRealTime.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../.."
src="$root/Source"
core="$root/third_party/NeuralAmpModelerCore"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

objects="$(sh "$here/../common/juce_modules.sh")"
flags="$(sh "$here/../common/juce_modules.sh" --flags)"
frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

arch="${CURVE_TEST_ARCH:+-arch $CURVE_TEST_ARCH}"
nam_flags="$arch -std=c++20 -O3 -w -DNAM_ENABLE_A2_FAST -isystem $core -isystem $core/Dependencies/eigen \
-isystem $core/Dependencies/nlohmann -isystem $root/third_party/AudioDSPTools"
version="$(git -C "$core" rev-parse --short HEAD 2>/dev/null || echo unknown)-$(cat "$src/Plugins/NamModel.cpp" "$src/Plugins/NamModel.h" "$src/Plugins/NamRealTime.h" | shasum | cut -c1-8)"
cache="${TMPDIR:-/tmp}/curve-test-nam/$version-$(echo "$nam_flags" | shasum | cut -c1-8)"
mkdir -p "$cache"

nam_objects=""
for source in "$core"/NAM/*.cpp "$core"/NAM/wavenet/*.cpp "$src/Plugins/NamModel.cpp"; do
    object="$cache/$(basename "$(dirname "$source")")_$(basename "$source" .cpp).o"
    if [ ! -f "$object" ]; then
        # shellcheck disable=SC2086
        clang++ $nam_flags -c "$source" -o "$object.part"
        mv "$object.part" "$object"
    fi
    nam_objects="$nam_objects $object"
done

# shellcheck disable=SC2086
clang++ $flags -std=c++20 -Wall -Wextra -c "$here/test_nam_loader_node.cpp" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ $flags -std=c++20 -Wall -Wextra -c "$src/Plugins/NamLoaderNode.cpp" -o "$out/node.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address,undefined $arch "$out/test.o" "$out/node.o" $nam_objects $objects $frameworks -o "$out/test_nam_loader_node"
"$out/test_nam_loader_node" "$core/example_models"
