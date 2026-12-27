#!/bin/sh
# Builds and runs the tests of NamModel, the NAM Loader's engine, without JUCE: against the NAM core
# itself, and for allocations while it plays. The core is built as nam-loader-node builds it, and
# shared with it.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../.."
src="$root/Source"
core="$root/third_party/NeuralAmpModelerCore"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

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
        clang++ $nam_flags -c "$source" -o "$object.$$.part"
        mv "$object.$$.part" "$object"
    fi
    nam_objects="$nam_objects $object"
done

# The address sanitizer, for its allocation hooks
# shellcheck disable=SC2086
clang++ $nam_flags -c "$here/test_nam_model.cpp" -I "$src/Plugins" -o "$out/test.o"
# shellcheck disable=SC2086
clang++ -fsanitize=address $arch "$out/test.o" $nam_objects -o "$out/test_nam_model"
"$out/test_nam_model" "$core/example_models" "$out"
