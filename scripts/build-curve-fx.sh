#!/bin/bash
# Builds the Curve FX plug-ins (Curve's built-in effects as AU and VST3), from fx/.
#
#   scripts/build-curve-fx.sh            build Release into build-fx/
#   scripts/build-curve-fx.sh --install  also copy them to ~/Library/Audio/Plug-Ins and
#                                        validate each AU with auval
#
# Signing, notarization and packaging for release come later.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-fx"
CONFIG=Release
INSTALL=0

for arg in "$@"; do
    case "$arg" in
        --install) INSTALL=1 ;;
        --debug)   CONFIG=Debug ;;
        *) echo "Unknown option: $arg" >&2; exit 1 ;;
    esac
done

cmake -S "$ROOT/fx" -B "$BUILD" -DCMAKE_BUILD_TYPE="$CONFIG"
cmake --build "$BUILD" --target CurveFX_All -j "$(sysctl -n hw.ncpu)"

# The plug-ins' build folders, not the snapshot tool's
ARTEFACTS=()
for dir in "$BUILD"/CurveFX_*_artefacts/"$CONFIG"; do
    [ -d "$dir/AU" ] || [ -d "$dir/VST3" ] && ARTEFACTS+=("$dir")
done
echo
echo "Built:"
for dir in "${ARTEFACTS[@]}"; do
    for bundle in "$dir"/AU/*.component "$dir"/VST3/*.vst3; do
        [ ! -e "$bundle" ] || echo "  $bundle"
    done
done

[ "$INSTALL" = 1 ] || exit 0

COMPONENTS="$HOME/Library/Audio/Plug-Ins/Components"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$COMPONENTS" "$VST3"

for dir in "${ARTEFACTS[@]}"; do
    for bundle in "$dir"/AU/*.component; do
        [ -e "$bundle" ] || continue
        rm -rf "$COMPONENTS/$(basename "$bundle")"
        cp -R "$bundle" "$COMPONENTS/"
    done
    for bundle in "$dir"/VST3/*.vst3; do
        [ -e "$bundle" ] || continue
        rm -rf "$VST3/$(basename "$bundle")"
        cp -R "$bundle" "$VST3/"
    done
done

# Make macOS notice the new components before validating them
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo
FAILED=0
for subtype in $(grep -oE '^curve_fx\([A-Za-z]+ [A-Za-z]+ [A-Za-z]{4}' "$ROOT/fx/CMakeLists.txt" | awk '{print $3}'); do
    if auval -strict -v aufx "$subtype" Crve > "$BUILD/auval-$subtype.log" 2>&1; then
        echo "auval passed: $subtype"
    else
        echo "auval FAILED: $subtype (see $BUILD/auval-$subtype.log)"
        FAILED=1
    fi
done

exit $FAILED
