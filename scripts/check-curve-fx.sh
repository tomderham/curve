#!/bin/bash
# Checks built Curve FX plug-ins (scripts/build-curve-fx.sh): each VST3 with pluginval, where it was
# built, and with --au each installed AU with auval. Several at a time.
#
#   PLUGINVAL=/path/to/pluginval scripts/check-curve-fx.sh [--au] [--jobs 4] ["Guitar Amp" Drive ...]
#
# Without names, every one that's built. pluginval: https://github.com/Tracktion/pluginval

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-fx"
PLUGINVAL="${PLUGINVAL:-/Applications/pluginval.app/Contents/MacOS/pluginval}"
LOGS="$BUILD/checks"
JOBS=4
AU=0
NAMES=()

while [ $# -gt 0 ]; do
    case "$1" in
        --au)   AU=1 ;;
        --jobs) JOBS="${2:?--jobs needs a number}"; shift ;;
        *)      NAMES+=("$1") ;;
    esac
    shift
done

[ -x "$PLUGINVAL" ] || { echo "No pluginval at $PLUGINVAL (set PLUGINVAL)" >&2; exit 1; }
mkdir -p "$LOGS"

# Awake until it's done: asleep, a check runs out of time and counts as failed
caffeinate -i -w $$ &

TABLE="$(sed -nE 's/^curve_fx\("?([^"]+)"? [A-Za-z]+Node ([A-Za-z]{4}) .*/\1|\2/p' "$ROOT/fx/CMakeLists.txt")"

check() {
    local name="$1" subtype="$2" plain
    plain="$(tr -cd 'A-Za-z0-9' <<< "$name")"
    local vst3="$BUILD/CurveFX_${plain}_artefacts/Release/VST3/Curve $name.vst3"
    local failed=0

    if "$PLUGINVAL" --strictness-level 10 --timeout-ms 120000 --validate-in-process --validate "$vst3" > "$LOGS/$plain-vst3.log" 2>&1; then
        echo "passed  $name VST3"
    else
        # Kept under a name of its own: the next run writes over the other
        local kept="$LOGS/$plain-vst3-failed-$(date +%H%M%S).log"
        cp "$LOGS/$plain-vst3.log" "$kept"
        echo "FAILED  $name VST3 ($kept)"; failed=1
    fi

    if [ "$AU" = 1 ]; then
        if auval -strict -v aufx "$subtype" Crve > "$LOGS/$plain-au.log" 2>&1; then
            echo "passed  $name AU"
        else
            echo "FAILED  $name AU ($LOGS/$plain-au.log)"; failed=1
        fi
    fi
    return $failed
}
export -f check
export BUILD LOGS PLUGINVAL AU

LIST="$(while IFS='|' read -r name subtype; do
    if [ ${#NAMES[@]} -gt 0 ]; then
        printf '%s\n' "${NAMES[@]}" | grep -qxF "$name" || continue
    else
        plain="$(tr -cd 'A-Za-z0-9' <<< "$name")"
        [ -f "$BUILD/CurveFX_${plain}_artefacts/Release/VST3/Curve $name.vst3/Contents/MacOS/Curve $name" ] || continue
    fi
    printf '%s\0%s\0' "$name" "$subtype"
done <<< "$TABLE" | base64)"

[ -n "$LIST" ] || { echo "Nothing to check" >&2; exit 1; }
base64 -d <<< "$LIST" | xargs -0 -n 2 -P "$JOBS" bash -c 'check "$1" "$2"' _
