#!/bin/sh
# Compiles JUCE's core, events, data structures, audio basics, audio formats and headless processor modules once,
# sanitized as the tests are, and prints the objects to link. Kept between runs, by JUCE's commit,
# so each test that needs them doesn't build them again.
#
# Usage: objects="$(sh tests/common/juce_modules.sh)"
# With CURVE_TEST_SANITIZE=thread, built with ThreadSanitizer instead, kept apart by its flags
# Then compile with: $JUCE_TEST_FLAGS (printed by: sh tests/common/juce_modules.sh --flags)
set -e

here="$(cd "$(dirname "$0")" && pwd)"
juce="$here/../../JUCE/modules"

# CURVE_TEST_SANITIZE picks the sanitizers, e.g. thread for the tests of threads (see graph-parallel)
sanitize="${CURVE_TEST_SANITIZE:-address,undefined}"

# CURVE_TEST_ARCH builds for another architecture, e.g. x86_64 to run under Rosetta
arch="${CURVE_TEST_ARCH:+-arch $CURVE_TEST_ARCH}"

flags="$arch -std=c++17 -O1 -fsanitize=$sanitize -DDEBUG=1 -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 \
-DJUCE_STANDALONE_APPLICATION=1 -DJUCE_USE_CURL=0 -DJUCE_WEB_BROWSER=0 -DJUCE_MODAL_LOOPS_PERMITTED=1 \
-DJUCE_PLUGINHOST_AU=0 -DJUCE_PLUGINHOST_VST3=0 -DJUCE_PLUGINHOST_LV2=0 -DJUCE_PLUGINHOST_ARA=0 \
-I$juce -I$here"

if [ "$1" = "--flags" ]; then
    echo "$flags"
    exit 0
fi

if [ "$1" = "--frameworks" ]; then
    echo "-framework Foundation -framework AppKit -framework IOKit -framework Security -framework CoreServices \
-framework CoreAudio -framework CoreMIDI -framework AudioToolbox -framework Accelerate -framework CoreFoundation"
    exit 0
fi

# JUCE's commit, and any changes to it not committed yet, so a change being tried is built
version="$(git -C "$here/../../JUCE" rev-parse --short HEAD 2>/dev/null || echo unknown)"
changes="$(git -C "$here/../../JUCE" diff HEAD -- modules 2>/dev/null | shasum | cut -c1-8)"
version="$version-$changes"
cache="${TMPDIR:-/tmp}/curve-test-juce/$version-$(echo "$flags" | shasum | cut -c1-8)"
mkdir -p "$cache"

objects=""

for module in juce_core juce_events juce_data_structures juce_audio_basics juce_audio_formats juce_audio_processors_headless; do
    object="$cache/$module.o"

    if [ ! -f "$object" ]; then
        # Its own name, then moved, so a run stopped part way never leaves half an object
        # shellcheck disable=SC2086
        clang++ $flags -w -c "$juce/$module/$module.mm" -o "$object.part" >&2
        mv "$object.part" "$object"
    fi

    objects="$objects $object"
done

# The compilation time, which juce_core needs defined once
time_object="$cache/juce_time.o"

if [ ! -f "$time_object" ]; then
    # shellcheck disable=SC2086
    clang++ $flags -w -c "$juce/juce_core/juce_core_CompilationTime.cpp" -o "$time_object.part" >&2
    mv "$time_object.part" "$time_object"
fi

echo "$objects $time_object"
