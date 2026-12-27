#!/bin/sh
# Builds and runs the audio stall watch tests, sanitized.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_audio_stall_watch.cpp" -o "$out/test_audio_stall_watch"
"$out/test_audio_stall_watch"
