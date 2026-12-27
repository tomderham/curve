#!/bin/sh
# Tests the NAM Capture's test sound, then builds its trainer and trains for a few epochs on this Mac's GPU: that
# the error falls, the model written is as good as it said, and it stops when it's told to. How close whole
# trainings come was measured by hand.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../.."
sounds="$root/third_party/nam-capture"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/make_sounds.cpp" -o "$out/make_sounds" &
making=$!
afconvert -f WAVE -d LEI16 "$sounds/playing.flac" "$out/playing.wav"
wait "$making"
"$out/make_sounds" "$out/playing.wav" "$out"

if [ "$(uname -m)" != arm64 ] || [ -n "$CI" ]; then
    echo "The test sound's tests passed (no training here: it needs Apple silicon's graphics processor)"
    exit 0
fi

clang++ -std=c++20 -O2 -fobjc-arc -Wall -Wextra -mmacosx-version-min=14.2 "$root/Source/NamTrainer/NamTrainer.mm" -o "$out/trainer" \
    -framework Foundation -framework AudioToolbox -framework Metal -framework MetalPerformanceShaders -framework MetalPerformanceShadersGraph
cd "$out"
failed=0
check() { if [ "$2" = 0 ]; then echo "  ok   $1"; else echo "FAILED $1"; failed=1; fi; }

./trainer input.wav target.wav a.nam --epochs 2 --delay -1 --name "Tëst 1" --loudness "$sounds/loudness.wav" < /dev/null > a.log 2>&1 && status=0 || status=$?
cat a.log
check "it trains, and with no standard input, unless told to stop with it" "$status"
awk 'NF == 4 && $1 == 1 { first = $4 } NF == 4 { last = $4 } END { exit ! (last < first && last < 0.02) }' a.log && r=0 || r=1
check "the error falls, below 2% in two epochs" $r
python3 - a.nam <<'P' && r=0 || r=1
import json, math, sys
m = json.load(open(sys.argv[1], encoding="utf-8"))
assert m["architecture"] == "SlimmableContainer" and m["sample_rate"] == 48000
assert m["metadata"]["name"] == "Tëst 1" and -40 < m["metadata"]["loudness"] < 0
sizes = [len(s["model"]["weights"]) for s in m["config"]["submodels"]]
assert sizes == [1871, 12146], sizes
assert all(math.isfinite(w) for s in m["config"]["submodels"] for w in s["model"]["weights"])
P
check "the file has both sizes, its name and its loudness" $r
said="$(sed -n 's/^done.*best small \([0-9.]*\) full \([0-9.]*\),.*/small \1 full \2/p' a.log)"
again="$(./trainer input.wav target.wav unused.nam --delay -1 --check a.nam 2>&1)"
echo "$said / $again" | awk '{ exit ! (($2 - $7) ^ 2 < 1e-9 && ($4 - $9) ^ 2 < 1e-9) }' && r=0 || r=1
check "and is as good as it said: $said, read again: $again" $r

# These don't depend on each other. The last has its input held open for a while, as by Curve, then closed
run() { log="$1"; shift; "$@" > "$log.log" 2>&1 && echo 0 > "$log.status" || echo $? > "$log.status"; }
run silent ./trainer input.wav silent.wav silent.nam &
run short ./trainer input.wav short.wav short.nam &
sleep 4 | run closed ./trainer input.wav target.wav closed.nam --stop-with-stdin &
wait
[ "$(cat silent.status)" = 1 ] && grep -q "^error: the target is silent" silent.log && r=0 || r=1
check "a silent target: said" $r
[ "$(cat short.status)" = 1 ] && grep -q "^error: the files aren't" short.log && r=0 || r=1
check "a target of another length: said" $r
[ "$(cat closed.status)" = 2 ] && [ ! -e closed.nam ] && r=0 || r=1
check "it stops when its input closes, with no file" $r

[ "$failed" = 0 ] || exit 1
echo "All NAM trainer tests passed"
