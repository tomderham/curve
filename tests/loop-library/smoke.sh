#!/bin/sh
# Builds and runs the Loop Player library's manual check on a real loop folder, which it only
# reads. Not run by run_all.sh, as it needs the folder. Built optimized and without sanitizers,
# so its times are near the app's: JUCE's core modules are built for it once and kept.
#
# Usage: sh tests/loop-library/smoke.sh "/path/to/loops" [index folder]
set -e

if [ -z "$1" ]; then
    echo "usage: sh tests/loop-library/smoke.sh <loop folder> [index folder]"
    exit 2
fi

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../Source"
juce="$here/../../JUCE/modules"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

flags="-std=c++17 -O2 -DNDEBUG=1 -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1 -DJUCE_USE_CURL=0 \
-DJUCE_WEB_BROWSER=0 -DJUCE_PLUGINHOST_AU=0 -DJUCE_PLUGINHOST_VST3=0 -DJUCE_PLUGINHOST_LV2=0 -DJUCE_PLUGINHOST_ARA=0 \
-I$juce -I$here/../common"

version="$(git -C "$here/../../JUCE" rev-parse --short HEAD 2>/dev/null || echo unknown)"
cache="${TMPDIR:-/tmp}/curve-smoke-juce/$version-$(echo "$flags" | shasum | cut -c1-8)"
mkdir -p "$cache"
objects=""

for module in juce_core juce_events juce_data_structures juce_audio_basics juce_audio_formats juce_audio_processors_headless; do
    if [ ! -f "$cache/$module.o" ]; then
        # shellcheck disable=SC2086
        clang++ $flags -w -c "$juce/$module/$module.mm" -o "$cache/$module.o.part" >&2
        mv "$cache/$module.o.part" "$cache/$module.o"
    fi
    objects="$objects $cache/$module.o"
done

if [ ! -f "$cache/juce_time.o" ]; then
    # shellcheck disable=SC2086
    clang++ $flags -w -c "$juce/juce_core/juce_core_CompilationTime.cpp" -o "$cache/juce_time.o"
fi

frameworks="$(sh "$here/../common/juce_modules.sh" --frameworks)"

# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$here/smoke.cpp" -o "$out/smoke.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Loops/LoopIndex.cpp" -o "$out/index.o"
# shellcheck disable=SC2086
clang++ $flags -Wall -Wextra -c "$src/Loops/DawLoopDatabase.cpp" -o "$out/daw.o"
# shellcheck disable=SC2086
clang++ "$out/smoke.o" "$out/index.o" "$out/daw.o" $objects "$cache/juce_time.o" $frameworks -lz -lsqlite3 -o "$out/smoke"
"$out/smoke" "$@"
