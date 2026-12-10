#!/bin/sh
# Scores the Tuner's pitch detection on public recordings with pitch labels: NSynth's test set
# and GuitarSet's microphone recordings (both CC BY 4.0, downloaded separately; see evaluate.py).
# Run by hand; not one of the automated suites.
#
# Usage: sh tests/tuner-reference/evaluate.sh [--nsynth DIR] [--guitarset DIR] [--limit N]
#   --nsynth DIR      the unpacked nsynth-test folder (examples.json and audio/)
#   --guitarset DIR   a folder holding GuitarSet's annotation/ and audio_mono-mic/ unpacked
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra "$here/tuner_timeline.cpp" -o "$out/tuner_timeline"
python3 -I "$here/evaluate.py" "$out/tuner_timeline" "$@"
