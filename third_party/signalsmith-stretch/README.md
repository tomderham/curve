# Signalsmith Stretch

Polyphonic pitch shifting for the Pitch plug-in's High quality, by Geraint Luff / Signalsmith Audio, MIT licence
(LICENSE.txt). Copies of:

- `signalsmith-stretch.h` from https://github.com/Signalsmith-Audio/signalsmith-stretch, version 1.3.2,
  commit 88061fd4eda56a2353c5d65c74aa3f4ccf76f9da
- `signalsmith-linear/fft.h` and `signalsmith-linear/stft.h` from https://github.com/Signalsmith-Audio/linear,
  commit 7bb1c8f36794d6980080ce817c91f8da8fe56a66, MIT licence (signalsmith-linear/LICENSE.txt)

To update, replace these files with the same ones from newer commits, apply the changes below again, and run
tests/pitch-dsp/run.sh.

## Changes for Curve

`signalsmith-stretch.h` has five changes, each marked "Curve change". The first three make a steady partial come out at
exactly the shifted frequency. As published, a pure tone shifted by +1 semitone came out 10 cents sharp, and by
an octave down 8 cents sharp (up to 30 cents with other block sizes), which matters for small tuning shifts.
After them it's within 0.05 cents at every shift and block size tried.

1. `findPeaks()`: a peak's frequency comes from the phase advance at its loudest bin, not the energy centroid
   of its bins. The map puts each peak at exactly the multiplied frequency, so an error in the estimate became
   an error in the output, scaled by (multiplier - 1).
2. The horizontal phase prediction: the phase advance is taken from the nearer whole bin and moved to the
   fractional input position, instead of interpolating two bins' complex values, which carry different phase
   advances and gave an amplitude-weighted mixture of them.
3. `updateOutputMap()`: the map between peaks holds a pure shift for `peakHoldBins` (3) bins on each side of a
   peak and makes the smooth step only in between, so all the bins of a partial's main lobe move together.
4. `configure()`: room for as many peaks as there can be with an odd number of bands, one more than was reserved,
   so none is ever allocated while processing.
5. `configure()` and `outputSeek()`: buffer sizes (bands or samples, times channels) are multiplied as `size_t`, not `int`,
   which CodeQL warns could overflow. The results are the same.

`signalsmith-linear/stft.h` has one, marked the same way: `forcePerfectReconstruction()` squares the window as `double`,
as it adds the squares up, again for CodeQL.
