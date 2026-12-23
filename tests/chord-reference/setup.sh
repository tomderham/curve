#!/bin/sh
# Makes the Chords plug-in's model again, in build/chords/model. Building Curve doesn't need this: the one
# it uses is in third_party/chord-model. It's ChordMini's weights (Phan et al. 2026, MIT), as Core ML models,
# by way of a Python environment of its own with PyTorch and coremltools (about 1 GB, which can be deleted
# afterwards: build/chords/venv). Run by hand.
#
# Usage: sh tests/chord-reference/setup.sh [PYTHON]    (Python 3.10 to 3.13; python3.13 by default)
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$here/../../build/chords"
commit=aa6e3a8d7b017f082fd2aaff9329d5c26af49c03
sha=e0a12ca6d881f81e01dfb459b4836ec7dac8d8f87b0170a412b5807256b3a1fc

mkdir -p "$out"
[ -f "$out/weights.pth" ] || curl -fL "https://raw.githubusercontent.com/ptnghia-j/ChordMini/$commit/checkpoints/btc_model_best.pth" -o "$out/weights.pth"
echo "$sha  $out/weights.pth" | shasum -a 256 -c -

[ -d "$out/venv" ] || "${1:-python3.13}" -m venv "$out/venv"
"$out/venv/bin/pip" install -q torch==2.15.0 coremltools==9.0 "numpy<3"
"$out/venv/bin/python" -I "$here/make_model.py" "$out/weights.pth" "$out/model"
