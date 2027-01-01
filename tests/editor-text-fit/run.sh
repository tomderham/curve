#!/bin/sh
# Checks that no text in the effects' windows is cut short: every value a knob can show, in every
# model and mode; that a window that stretches is filled at any size; and that the
# plug-ins for other hosts can be resized by their handle. Builds fx/'s snapshot tool, for this Mac only, kept between runs.
set -e

root="$(cd "$(dirname "$0")/../.." && pwd)"
build="$root/build-dev/tests/editor-text-fit"

cmake -S "$root/fx" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" > /dev/null
cmake --build "$build" --target CurveFX_Snapshots -j "$(sysctl -n hw.ncpu)" > "$build/build.log" 2>&1 || { grep -E "error|Error" "$build/build.log" | head -20; exit 1; }

# The effects side by side, mostly waiting for their windows, each printed whole once it's done
tool="$build/CurveFX_Snapshots_artefacts/Release/CurveFX_Snapshots"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
"$tool" --list > "$out/effects"
status=0
"$tool" --window-stretch || status=1
"$tool" --resize-handle || status=1
xargs -P "$(sysctl -n hw.ncpu)" -I {} sh -c '"$1" --text-fit "$2" > "$3/$2.log" 2>&1' _ "$tool" {} "$out" < "$out/effects" || status=1

while read -r effect; do cat "$out/$effect.log"; done < "$out/effects"
[ "$status" = 0 ] || { echo "Text is cut short, or a check failed"; exit 1; }
echo "All text fits in $(wc -l < "$out/effects" | tr -d ' ') effects' windows"
