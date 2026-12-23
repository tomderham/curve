#!/bin/sh
# Scores the chord detection, run as it would run live: on a made-up band whose chords are known, or on
# your own songs. A song with a .lab file beside it (lines of start, end and chord, such as "0.0 2.1
# C:min7") is scored; without one, its chords are printed. Run by hand.
#
# Usage: sh tests/chord-reference/evaluate.sh [--model DIR] [--lookahead S] [--change-cost C]
#                                             [--seventh-in-bass B] [--no-tuning] [--cpu] [--names] [SONG...]
#   --names   chords as on a chart (F#m7), for reading rather than scoring
set -e

here="$(cd "$(dirname "$0")" && pwd)"
model="$here/../../third_party/chord-model"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

[ "$1" = "--model" ] && { model="$2"; shift 2; }

clang++ -std=c++17 -O2 -Wall -Wextra "$here/chord_timeline.mm" "$here/../../Source/Plugins/ChordModel.mm" \
    -framework Foundation -framework CoreML -framework AVFoundation -o "$out/chord_timeline"

options=""
while [ $# -gt 0 ]; do
    case "$1" in
        --lookahead|--change-cost|--seventh-in-bass) options="$options $1 $2"; shift 2 ;;
        --*) options="$options $1"; shift ;;
        *) break ;;
    esac
done

if [ $# -eq 0 ]; then
    clang++ -std=c++17 -O2 -Wall -Wextra "$here/render_events.cpp" -framework AudioToolbox -framework CoreFoundation -o "$out/render_events"
    for songs in roots bass check; do
        python3 -I "$here/make_band.py" "$out/render_events" "$out/band" $songs
    done
    set -- "$out"/band/*.wav
fi

python3 -I "$here/evaluate.py" "$out/chord_timeline" "$model" $options -- "$@"
