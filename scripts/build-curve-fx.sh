#!/bin/bash
# Builds the Curve FX plug-ins (Curve's built-in effects as AU and VST3), from fx/.
#
#   scripts/build-curve-fx.sh            build Release into build-fx/
#   scripts/build-curve-fx.sh --install  also copy them to ~/Library/Audio/Plug-Ins and
#                                        validate each AU with auval
#   scripts/build-curve-fx.sh --only "Guitar Amp" --only Drive
#                                        only those, named as in fx/CMakeLists.txt
#   scripts/build-curve-fx.sh --jobs 4   compile that many files at once, to leave the Mac responsive
#
# scripts/package-curve-fx.sh then signs, packs and notarizes them for a release.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-fx"
CONFIG=Release
INSTALL=0
JOBS="$(sysctl -n hw.ncpu)"
NAMES=()

while [ $# -gt 0 ]; do
    case "$1" in
        --install) INSTALL=1 ;;
        --debug)   CONFIG=Debug ;;
        --only)    NAMES+=("${2:?--only needs a name}"); shift ;;
        --jobs)    JOBS="${2:?--jobs needs a number}"; shift ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
    shift
done

# Every plug-in's name and AU subtype, from the table in fx/CMakeLists.txt
TABLE="$(sed -nE 's/^curve_fx\("?([^"]+)"? [A-Za-z]+Node ([A-Za-z]{4}) .*/\1|\2/p' "$ROOT/fx/CMakeLists.txt")"
if [ ${#NAMES[@]} -eq 0 ]; then
    while IFS='|' read -r name _; do NAMES+=("$name"); done <<< "$TABLE"
fi

subtype_of() { awk -F'|' -v name="$1" '$1 == name { print $2 }' <<< "$TABLE"; }
target_of()  { echo "CurveFX_$(tr -cd 'A-Za-z0-9' <<< "$1")"; }

TARGETS=()
for name in "${NAMES[@]}"; do
    [ -n "$(subtype_of "$name")" ] || { echo "No plug-in called $name in fx/CMakeLists.txt" >&2; exit 1; }
    TARGETS+=("$(target_of "$name")_AU" "$(target_of "$name")_VST3")
done

cmake -S "$ROOT/fx" -B "$BUILD" -DCMAKE_BUILD_TYPE="$CONFIG" -DCURVE_FX_SELECTED="$(IFS=';'; echo "${TARGETS[*]}")"
# Awake until it's done
caffeinate -i cmake --build "$BUILD" --target CurveFX_Selected -j "$JOBS"

echo
echo "Built:"
for name in "${NAMES[@]}"; do
    dir="$BUILD/$(target_of "$name")_artefacts/$CONFIG"
    echo "  $dir/AU/Curve $name.component"
    echo "  $dir/VST3/Curve $name.vst3"
done

[ "$INSTALL" = 1 ] || exit 0

COMPONENTS="$HOME/Library/Audio/Plug-Ins/Components"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$COMPONENTS" "$VST3"

for name in "${NAMES[@]}"; do
    dir="$BUILD/$(target_of "$name")_artefacts/$CONFIG"
    rm -rf "$COMPONENTS/Curve $name.component" "$VST3/Curve $name.vst3"
    cp -R "$dir/AU/Curve $name.component" "$COMPONENTS/"
    cp -R "$dir/VST3/Curve $name.vst3" "$VST3/"
done

# Make macOS notice the new components before validating them
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo
FAILED=0
for name in "${NAMES[@]}"; do
    subtype="$(subtype_of "$name")"
    if auval -strict -v aufx "$subtype" Crve > "$BUILD/auval-$subtype.log" 2>&1; then
        echo "auval passed: $name"
    else
        echo "auval FAILED: $name (see $BUILD/auval-$subtype.log)"
        FAILED=1
    fi
done

exit $FAILED
