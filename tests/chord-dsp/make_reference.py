"""Writes cqt_reference.h: librosa's constant-Q transform, which the chord network was trained on, of
the signal test_chord_dsp.cpp makes. Run by hand (needs librosa) if the signal changes.

Usage: python make_reference.py > cqt_reference.h
"""
import librosa
import numpy as np

RATE = 22050
t = np.arange(RATE * 4) / RATE
# Must match signal() in test_chord_dsp.cpp
x = sum(a * np.sin(2 * np.pi * f * t + p) * np.exp(-t * d)
        for f, a, p, d in [(41.2, .3, 0, .2), (110, .25, 1, .3), (164.81, .2, 2, .1), (277.18, .15, 3, .5),
                           (440, .2, 4, 0), (659.26, .1, 5, .4), (987.77, .08, 6, .2), (1760, .05, 7, 0)])
c = np.abs(librosa.cqt(x, sr=RATE, n_bins=144, bins_per_octave=24, hop_length=2048))
print("// Written by make_reference.py: librosa", librosa.__version__, "magnitudes, for frames 0, 10, 20 and 30")
print("static const int referenceFrames[] { 0, 10, 20, 30 };")
print("static const double reference[4][144] {")
for f in (0, 10, 20, 30):
    print("    { " + ", ".join(f"{v:.6g}" for v in c[:, f]) + " },")
print("};")
