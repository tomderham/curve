#!/bin/bash
# Builds the Curve app.
#
#   scripts/build.sh             development build into build-dev/: this Mac's architecture only,
#                                no link-time optimization, so a small change builds in seconds
#   scripts/build.sh --release   release build into build-release/: universal, with LTO, as
#                                shipped. For performance testing and releases
#
# Only one build runs in a build folder at a time: another started meanwhile (from another
# terminal or session) waits for it, then builds only what's still out of date.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-dev"
DEV=ON

for arg in "$@"; do
    case "$arg" in
        --release) BUILD="$ROOT/build-release"; DEV=OFF ;;
        *) echo "Unknown option: $arg" >&2; exit 1 ;;
    esac
done

mkdir -p "$BUILD"
LOCK="$BUILD/.build-lock"
touch "$LOCK"

# Waiting is said once, so a build that seems stuck is seen to be queued
if ! lockf -s -t 0 "$LOCK" true 2>/dev/null; then
    echo "Another build is running in $(basename "$BUILD"); waiting for it to finish..."
fi

lockf -s "$LOCK" /bin/bash -c '
    set -euo pipefail
    build="$1"; root="$2"; dev="$3"
    # Configured the first time, and again only if it was configured otherwise
    if ! grep -q "^CURVE_DEV:BOOL=$dev\$" "$build/CMakeCache.txt" 2>/dev/null; then
        cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCURVE_DEV="$dev"
    fi
    cmake --build "$build" --target Curve -j "$(sysctl -n hw.ncpu)"
' _ "$BUILD" "$ROOT" "$DEV"

echo
echo "Built: $BUILD/Curve_artefacts/Release/Curve.app"
