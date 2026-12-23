/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   SPDX-License-Identifier: MIT

   This file doesn't depend on JUCE, so unlike the rest of Curve (AGPLv3) it
   is licensed under the MIT license:

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to
   deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
   sell copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
   IN THE SOFTWARE.
==============================================================================
*/

#pragma once

// The Headphone Speaker Emulation's processing, with no JUCE, so the tests build it on its own.
//
// Two speakers in a room, heard on headphones: each speaker reaches each ear (true stereo, four
// paths: left speaker to left ear, left to right, right to left, right to right), and the four
// impulse responses are made here, then played by ConvolutionDsp::Engine (no latency). Each is:
//
//   - the direct sound: the Headphone Crossfeed's Classic paths (CrossfeedDsp.h), D to the speaker's
//     own side, C to the other ear, a little quieter than in the crossfeed;
//   - a few discrete reflections, each a source to one side, rendered through D and C the same way;
//   - the room's ambience: noise, generated band by band (third-octaves, 20 Hz to 20 kHz), each band
//     with its own level, a plateau from the start, then an exponential decay at its RT60, separately
//     for same-ear and opposite-ear paths; within a band, the four paths are correlated as the table
//     says (mixed through its Cholesky factor). A fixed seed, so it's the same every time.
//
// That's Classic, a control room's response. Natural makes a room from its dimensions instead: a
// rectangular room, each surface's absorption from its materials and the treatment on it, the
// speakers (flush in the front wall, or standing free) where Distance and Angle put them, heard
// through a measured dummy head, scaled to the listener's by Head and Pinna. Its direct sound is
// the head's response from each speaker's direction; then
//
//   - the first three orders of reflections off the walls, floor and ceiling (image sources), each
//     from its own direction through the head, the walls' absorption, the speakers' directivity and
//     the air;
//   - below the room's Schroeder frequency, every reflection to the end, each at each ear with the
//     head's delay and level from its direction: the room's modes and its walls' effect on the bass;
//   - above that, a diffuse tail made like Classic's ambience, decaying at Eyring's time, at the level
//     the room's critical distance gives, the ears as alike as the head's are in a diffuse field.
//
// All of it goes through the head's reference, which makes the direct sound flat on headphones.
//
// The ambience is made at 96 kHz (it has nothing above 25 kHz) and resampled to the session's rate;
// the direct sound and Classic's reflections are made at the session's rate.

#include "ConvolutionDsp.h"
#include "CrossfeedDsp.h"
#include "SpeakerEmulationHeadData.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <future>
#include <vector>

namespace SpeakerEmulationDsp
{
/** Asked now and then as responses are made, from more than one thread: true gives up on them. */
using ShouldStop = std::function<bool()>;

constexpr double pi = 3.14159265358979323846;

/** How long the impulse responses are. */
constexpr double lengthSeconds = 0.256;

/** The last part of the ambience fades out over this long. */
constexpr double fadeSeconds = 0.005;

/** The rate the ambience is made at. */
constexpr double ambienceRate = 96000.0;

/** A band's envelope. level: the band's level at the start, in dB re a response of 1 for each
    millisecond of impulse response at that level. Then it holds for plateauSeconds and decays at
    rt60Seconds. With a fade-in, it's silent until fadeInStartSeconds and rises to its envelope by
    fadeInEndSeconds. With scattering too, a room's walls scatter that share of what meets them at
    each bounce, bouncesPerSecond times a second: the scattered part joins the envelope from
    fadeInStartSeconds on, ahead of the fade-in. */
struct Envelope
{
    double levelDb, plateauSeconds, rt60Seconds;
    double fadeInStartSeconds = 0.0, fadeInEndSeconds = 0.0;
    double scattering = 0.0, bouncesPerSecond = 0.0;
};

/** A band this quiet or quieter isn't made at all. */
constexpr double silentDb = -250.0;

/** One band of the ambience: its center, the envelope of the same-ear paths (left to left, right to
    right) and of the opposite-ear paths, and the correlations between the four paths, in the order
    LL-LR, LL-RL, LL-RR, LR-RL, LR-RR, RL-RR. */
struct Band
{
    double hz;
    Envelope sameEar, oppositeEar;
    double correlation[6];
};

/** A discrete reflection: when, from which side (the speaker's own, or the other), and how loud. */
struct Reflection { double seconds; bool fromOtherSide; double gain; };

/** Classic: a control room's response at the mix position. The table below is fitted offline: each band's
    level, plateau and decay, and its correlations, set so that what the generator makes measures as the
    target does (the bands overlap, so a band's measured correlation also takes in its neighbours'). Below
    about 250 Hz the targets vary a lot from band to band: there the room has few modes, and they're
    what the table follows. tests/speaker-emulation-dsp checks the whole response against a reference. */
namespace Classic
{
constexpr double sameEarGain = 0.97779;       // -0.20 dB
constexpr double oppositeEarGain = 0.96600;   // -0.30 dB

constexpr Reflection reflections[] = {
    {  6.21e-3, false, 0.0191 },   // -34.4 dB
    { 12.81e-3, true,  0.0201 },   // -33.9 dB
    { 38.00e-3, false, 0.0081 },   // -41.8 dB
};

/** The ambience falls to nothing from the top band's center to here. */
constexpr double topHz = 25398.0;

/** The noise's seed: of the first 2000, the one whose whole response (third-octaves, at each ear, for
    each speaker and for a centered source) comes closest to Classic's reference. */
constexpr std::uint64_t seed = 350;

// BEGIN CLASSIC BANDS (fitted offline)
constexpr Band bands[] = {
    {    19.7, { -41.67, 0.0295, 1.4355 }, { -40.21, 0.0243, 0.9769 }, { -0.616, -0.683, +0.936, +0.938, -0.680, -0.641 } },
    {    24.8, { -48.06, 0.0295, 1.3891 }, { -43.04, 0.0243, 0.7698 }, { +0.740, +0.296, +0.006, +0.299, +0.465, +0.756 } },
    {    31.2, { -37.61, 0.0295, 1.4835 }, { -37.28, 0.0243, 1.2267 }, { +0.989, +0.989, +0.986, +0.990, +0.989, +0.989 } },
    {    39.4, { -56.55, 0.0295, 0.7889 }, { -49.38, 0.0243, 0.8249 }, { +0.982, +0.920, +0.585, +0.869, +0.477, +0.795 } },
    {    49.6, { -44.57, 0.0295, 0.7889 }, { -52.12, 0.0243, 0.8249 }, { +0.547, +0.691, +0.902, +0.844, +0.232, +0.564 } },
    {    62.5, { -46.38, 0.0295, 0.5880 }, { -46.74, 0.0243, 0.5182 }, { +0.990, +0.990, +0.990, +0.990, +0.990, +0.990 } },
    {    78.7, { -40.40, 0.0295, 0.5880 }, { -46.74, 0.0243, 0.5182 }, { +0.635, -0.225, +0.660, -0.061, +0.615, +0.550 } },
    {    99.2, { -34.03, 0.0295, 0.5071 }, { -32.84, 0.0243, 0.5418 }, { +0.294, +0.205, +0.655, +0.715, -0.284, +0.168 } },
    {   125.0, { -37.15, 0.0295, 0.5071 }, { -31.83, 0.0243, 0.5418 }, { +0.073, -0.618, -0.169, +0.600, -0.638, +0.015 } },
    {   157.5, { -28.72, 0.0295, 0.4993 }, { -30.02, 0.0243, 0.2916 }, { -0.063, +0.312, +0.927, +0.869, -0.158, +0.304 } },
    {   198.4, { -38.38, 0.0295, 0.2372 }, { -34.14, 0.0243, 0.2321 }, { +0.300, -0.205, +0.431, +0.716, -0.183, +0.074 } },
    {   250.0, { -37.51, 0.0295, 0.2496 }, { -37.36, 0.0243, 0.2658 }, { +0.718, +0.896, +0.649, +0.628, +0.517, +0.901 } },
    {   315.0, { -27.49, 0.0295, 0.2496 }, { -30.61, 0.0243, 0.2658 }, { -0.310, -0.532, +0.865, +0.818, -0.201, -0.253 } },
    {   396.9, { -31.45, 0.0295, 0.2496 }, { -31.41, 0.0243, 0.2658 }, { +0.258, -0.040, +0.863, +0.739, -0.064, -0.033 } },
    {   500.0, { -32.73, 0.0295, 0.2554 }, { -28.67, 0.0243, 0.3032 }, { -0.466, -0.594, +0.781, +0.833, -0.285, -0.190 } },
    {   630.0, { -32.36, 0.0295, 0.2059 }, { -32.96, 0.0243, 0.1585 }, { -0.712, -0.886, +0.592, +0.872, -0.939, -0.866 } },
    {   793.7, { -28.22, 0.0295, 0.2493 }, { -26.56, 0.0243, 0.2166 }, { -0.406, -0.486, +0.801, +0.739, -0.369, -0.232 } },
    {  1000.0, { -34.24, 0.0295, 0.2493 }, { -32.34, 0.0243, 0.2166 }, { +0.401, +0.255, +0.588, +0.817, -0.123, -0.079 } },
    {  1259.9, { -34.29, 0.0295, 0.2171 }, { -33.53, 0.0243, 0.2923 }, { +0.003, -0.571, +0.403, +0.408, +0.078, +0.089 } },
    {  1587.4, { -30.72, 0.0295, 0.3195 }, { -31.80, 0.0243, 0.2847 }, { -0.270, -0.506, +0.727, +0.520, -0.585, -0.437 } },
    {  2000.0, { -29.99, 0.0295, 0.2456 }, { -29.41, 0.0243, 0.2496 }, { -0.253, -0.597, +0.578, +0.674, -0.236, -0.144 } },
    {  2519.8, { -30.59, 0.0295, 0.2921 }, { -29.66, 0.0243, 0.2604 }, { -0.263, -0.336, +0.548, +0.474, -0.502, -0.250 } },
    {  3174.8, { -29.60, 0.0295, 0.2936 }, { -29.84, 0.0243, 0.2863 }, { -0.410, -0.378, +0.384, +0.378, -0.578, -0.236 } },
    {  4000.0, { -32.32, 0.0295, 0.2698 }, { -31.10, 0.0243, 0.2466 }, { +0.006, -0.369, +0.360, +0.329, -0.443, -0.119 } },
    {  5039.7, { -36.22, 0.0295, 0.3366 }, { -34.01, 0.0243, 0.2719 }, { +0.074, -0.253, -0.083, -0.464, -0.431, +0.195 } },
    {  6349.6, { -33.48, 0.0295, 0.2970 }, { -33.16, 0.0243, 0.2781 }, { -0.141, -0.535, +0.021, +0.064, -0.553, -0.036 } },
    {  8000.0, { -31.82, 0.0295, 0.2447 }, { -31.73, 0.0243, 0.2337 }, { -0.037, -0.436, +0.052, +0.119, -0.418, -0.018 } },
    { 10079.4, { -33.86, 0.0295, 0.2492 }, { -32.60, 0.0243, 0.2221 }, { +0.046, -0.516, -0.085, -0.291, -0.404, +0.097 } },
    { 12699.2, { -32.25, 0.0295, 0.1319 }, { -31.43, 0.0243, 0.1903 }, { -0.024, -0.398, -0.134, +0.239, -0.537, -0.093 } },
    { 16000.0, { -32.47, 0.0295, 0.1637 }, { -32.85, 0.0243, 0.1720 }, { -0.071, -0.209, -0.200, +0.068, -0.351, +0.021 } },
    { 20158.7, { -35.50, 0.0295, 0.1607 }, { -35.08, 0.0243, 0.1961 }, { +0.078, -0.515, +0.080, -0.379, -0.556, +0.169 } },
};
// END CLASSIC BANDS
} // namespace Classic

//==============================================================================
/** Gaussian noise from a seed, the same on every machine: SplitMix64, then Box-Muller. */
class Random
{
public:
    explicit Random (std::uint64_t seed) noexcept : state (seed) {}

    std::uint64_t next() noexcept
    {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    /** In (0, 1). */
    double uniform() noexcept { return ((double) (next() >> 11) + 0.5) * (1.0 / 9007199254740992.0); }

    double normal() noexcept
    {
        if (hasSpare)
        {
            hasSpare = false;
            return spare;
        }

        const double r = std::sqrt (-2.0 * std::log (uniform()));
        const double a = 2.0 * pi * uniform();
        spare = r * std::sin (a);
        hasSpare = true;
        return r * std::cos (a);
    }

private:
    std::uint64_t state;
    double spare = 0.0;
    bool hasSpare = false;
};

/** The lower-triangular L with L L^T = the band's correlation matrix (paths LL, LR, RL, RR). A
    matrix that isn't quite positive definite still gives a usable factor. */
inline std::array<std::array<double, 4>, 4> cholesky (const double (&c)[6]) noexcept
{
    const double r[4][4] = { { 1.0,  c[0], c[1], c[2] },
                             { c[0], 1.0,  c[3], c[4] },
                             { c[1], c[3], 1.0,  c[5] },
                             { c[2], c[4], c[5], 1.0  } };
    std::array<std::array<double, 4>, 4> l {};

    for (int i = 0; i < 4; ++i)
        for (int j = 0; j <= i; ++j)
        {
            double s = r[i][j];
            for (int k = 0; k < j; ++k)
                s -= l[(size_t) i][(size_t) k] * l[(size_t) j][(size_t) k];

            if (i == j)
                l[(size_t) i][(size_t) i] = std::sqrt (std::max (s, 1.0e-6));
            else
                l[(size_t) i][(size_t) j] = s / l[(size_t) j][(size_t) j];
        }

    return l;
}

/** A band's power mask at f: raised cosines in log frequency between neighbouring centers, so the
    bands' masks add up to 1. Below the first center the first band is 1; the last band falls to 0
    at top. */
inline double bandMask (const Band* bands, int numBands, int b, double f, double top) noexcept
{
    if (f <= 0.0)
        return b == 0 ? 1.0 : 0.0;

    const double lf = std::log2 (f);
    const double here = std::log2 (bands[b].hz);

    if (lf < here)
    {
        if (b == 0)
            return 1.0;
        const double below = std::log2 (bands[b - 1].hz);
        if (lf < below)
            return 0.0;
        const double s = std::sin (0.5 * pi * (lf - below) / (here - below));
        return s * s;
    }

    const double above = std::log2 (b + 1 < numBands ? bands[b + 1].hz : top);
    if (lf >= above)
        return 0.0;
    const double co = std::cos (0.5 * pi * (lf - here) / (above - here));
    return co * co;
}

//==============================================================================
/** The ambience at 96 kHz: four paths (LL, LR, RL, RR) of lengthSeconds, from the bands. Each band:
    four independent noises, mixed to the band's correlations, each scaled by its envelope, then
    band-limited by the band's mask (in the frequency domain) and summed. */
inline std::array<std::vector<float>, 4> makeAmbience (const Band* bands, int numBands, double top, std::uint64_t seed,
                                                      double seconds = lengthSeconds)
{
    const int n = (int) std::lround (seconds * ambienceRate);
    int log2k = 1;
    while ((1 << log2k) < 2 * n)
        ++log2k;
    const int k = 1 << log2k, bins = k / 2;

    ConvolutionDsp::Fft fft (log2k);
    std::vector<float> time ((size_t) k), re ((size_t) bins), im ((size_t) bins), mask ((size_t) bins + 1);
    std::array<std::vector<float>, 4> accRe, accIm;
    for (int p = 0; p < 4; ++p)
    {
        accRe[(size_t) p].assign ((size_t) bins, 0.0f);
        accIm[(size_t) p].assign ((size_t) bins, 0.0f);
    }

    std::vector<double> noise[4];
    for (auto& v : noise)
        v.resize ((size_t) n);

    // The end fades out before the band masks
    std::vector<double> fadeOut ((size_t) n, 1.0);
    const int fade = (int) std::lround (fadeSeconds * ambienceRate);
    for (int i = 0; i < fade; ++i)
        fadeOut[(size_t) (n - fade + i)] = 0.5 * (1.0 + std::cos (pi * (double) (i + 1) / (double) (fade + 1)));

    for (int b = 0; b < numBands; ++b)
    {
        const auto& band = bands[b];
        if (band.sameEar.levelDb <= silentDb && band.oppositeEar.levelDb <= silentDb)
            continue;   // each band has its own noise, so the others' don't change

        for (int i = 0; i <= bins; ++i)
            mask[(size_t) i] = (float) std::sqrt (bandMask (bands, numBands, b, (double) i * ambienceRate / k, top));   // amplitude

        // Four independent noises, mixed to the band's correlations
        Random random (seed * 0x2545F4914F6CDD1Dull + (std::uint64_t) (b + 1) * 0x9E3779B97F4A7C15ull);
        const auto l = cholesky (band.correlation);
        for (int i = 0; i < n; ++i)
        {
            const double w[4] = { random.normal(), random.normal(), random.normal(), random.normal() };
            for (int p = 0; p < 4; ++p)
            {
                double s = 0.0;
                for (int j = 0; j <= p; ++j)
                    s += l[(size_t) p][(size_t) j] * w[j];
                noise[p][(size_t) i] = s;
            }
        }

        for (int p = 0; p < 4; ++p)
        {
            const auto& env = (p == 0 || p == 3) ? band.sameEar : band.oppositeEar;
            if (env.levelDb <= silentDb)
                continue;

            // White noise of per-sample variance s2 has a power response of s2 * rate per second
            const double sigma = std::sqrt (std::pow (10.0, env.levelDb / 10.0) * 1000.0 / ambienceRate);
            const double decayPerSample = std::pow (10.0, -3.0 / (env.rt60Seconds * ambienceRate));
            const int plateau = (int) std::lround (env.plateauSeconds * ambienceRate);
            const double fadeStart = env.fadeInStartSeconds * ambienceRate, fadeEnd = env.fadeInEndSeconds * ambienceRate;

            const double kept = 1.0 - std::clamp (env.scattering, 0.0, 1.0);
            double g = sigma;
            for (int i = 0; i < n; ++i)
            {
                double fadeIn = 1.0;
                if (i < fadeEnd)
                {
                    const double x = std::clamp ((i - fadeStart) / std::max (1.0, fadeEnd - fadeStart), 0.0, 1.0);
                    const double ramp = std::sin (0.5 * pi * x);
                    if (kept < 1.0 && i >= fadeStart)
                    {
                        // In energy: all but what's still unscattered, which the ramp brings in
                        const double bounces = env.bouncesPerSecond * (double) i / ambienceRate;
                        fadeIn = std::sqrt (1.0 - std::pow (kept, bounces) * (1.0 - ramp * ramp));
                    }
                    else
                        fadeIn = ramp;
                }
                time[(size_t) i] = (float) (noise[p][(size_t) i] * g * fadeOut[(size_t) i] * fadeIn);
                if (i >= plateau)
                    g *= decayPerSample;
            }
            std::fill (time.begin() + n, time.end(), 0.0f);

            fft.forward (time.data(), re.data(), im.data());
            auto& ar = accRe[(size_t) p];
            auto& ai = accIm[(size_t) p];
            ar[0] += re[0] * mask[0];
            ai[0] += im[0] * mask[(size_t) bins];
            for (int i = 1; i < bins; ++i)
            {
                ar[(size_t) i] += re[(size_t) i] * mask[(size_t) i];
                ai[(size_t) i] += im[(size_t) i] * mask[(size_t) i];
            }
        }
    }

    std::array<std::vector<float>, 4> out;
    const float scale = 1.0f / (2.0f * (float) k);   // forward then inverse scales by 2k
    for (int p = 0; p < 4; ++p)
    {
        fft.inverse (accRe[(size_t) p].data(), accIm[(size_t) p].data(), time.data());
        auto& o = out[(size_t) p];
        o.assign (time.begin(), time.begin() + n);
        for (auto& v : o)
            v *= scale;
    }

    return out;
}

/** The direct sound's two paths at a rate: what the Headphone Crossfeed does to an impulse on one side,
    D (same ear) and C (other ear), n samples each. */
inline void crossfeedPaths (double rate, int n, std::vector<float>& d, std::vector<float>& c,
                            const CrossfeedDsp::Settings& model = {})
{
    d.assign ((size_t) n, 0.0f);
    c.assign ((size_t) n, 0.0f);
    d[0] = 1.0f;

    CrossfeedDsp::Crossfeed crossfeed;
    crossfeed.setSettingsImmediately (model);
    crossfeed.prepare (rate);
    crossfeed.setAmountImmediately (1.0);
    crossfeed.process (d.data(), c.data(), n);
}

//==============================================================================
/** The models: Classic, a control room's response; Natural, a room made from its dimensions. */
enum class Model { classic, natural };

/** Natural's speakers. Mains: large monitors set flush into the front wall, above the window, aimed
    down at the listener. The others stand free in the room at ear height. They differ in how
    narrowly they send their sound out and how deep their bass goes. */
enum class Monitors { mains, midfield, coaxial, nearfield };
constexpr int numMonitors = 4;

/** Natural's room's finish: Panels, porous panels and carpet, which absorb the treble at least as
    much as the mids, so the room's sound darkens as it decays; or Wood, slatted wood and a wooden
    floor, which absorb the mids more than the treble, so it brightens. */
enum class Finish { panels, wood };
constexpr int numFinishes = 2;

/** Where each kind is usually listened to from, m: mains from as far as they are apart (the
    listening guides' equilateral triangle, 2-3 m), the smaller ones closer. Distance starts here. */
constexpr double defaultDistanceMeters[numMonitors] = { 2.5, 2.0, 1.5, 1.2 };

/** The controls, on top of the model's own figures. The defaults are Classic as it is. */
struct Settings
{
    Model model = Model::classic;

    /** The room (reflections and ambience) against the direct sound, in dB; at or below
        ambienceOffDb, no room at all: just the direct sound, the crossfeed. */
    double ambienceDb = 0.0;

    // Classic's

    /** The room's times (reflections, plateau, decay, and the response's length), as a share: 0.5 to 2. */
    double size = 1.0;

    /** How much shorter the treble decays, 0 to 1: nothing below 1 kHz, rising to a quarter of the
        decay time at 16 kHz and above. */
    double damping = 0.0;

    // Natural's

    /** The room, in meters: side to side, front to back, floor to ceiling. */
    double widthMeters = 5.3, lengthMeters = 7.5, heightMeters = 2.8;

    /** The speakers: how far from the listener, and how far to each side of center, in degrees. */
    double distanceMeters = defaultDistanceMeters[(int) Monitors::mains], angleDegrees = 30.0;

    /** How much the walls absorb, 0 (bare) to 1 (heavily treated). */
    double treatment = 0.65;

    /** How much of what meets a wall comes back as a clear reflection, 0 to 1: the rest the walls
        scatter into the room's diffuse sound. */
    double reflections = 0.05;

    /** What the treatment and the floor are made of. */
    Finish finish = Finish::panels;

    Monitors monitors = Monitors::mains;

    /** The listener's head and pinnae, as a share of the measured head's: 0.85 to 1.15. */
    double headSize = 1.0, pinnaSize = 1.0;

    /** A mixing console in front of the listener: its top reflects some of the speakers' sound up to
        the ears, and stands in the way of what comes off the floor. */
    bool console = false;

    /** Room EQ: how far the bass of a centered sound is corrected toward the direct sound's, 0 to 1. */
    double roomEq = 0.0;

    /** Whether the direct sound's level stays the same at any distance. If not, the whole output falls
        as the speakers move away and rises as they come closer (see outputGain). */
    bool holdLevel = true;

    bool operator== (const Settings& o) const noexcept
    {
        const auto same = [] (double a, double b) { return std::abs (a - b) < 1.0e-9; };
        if (model != o.model || ! same (ambienceDb, o.ambienceDb))
            return false;
        if (model == Model::classic)
            return same (size, o.size) && same (damping, o.damping);
        return same (widthMeters, o.widthMeters) && same (lengthMeters, o.lengthMeters) && same (heightMeters, o.heightMeters)
            && same (distanceMeters, o.distanceMeters) && same (angleDegrees, o.angleDegrees) && same (treatment, o.treatment)
            && same (reflections, o.reflections) && finish == o.finish && monitors == o.monitors
            && same (headSize, o.headSize) && same (pinnaSize, o.pinnaSize) && console == o.console && same (roomEq, o.roomEq)
            && holdLevel == o.holdLevel;
    }
    bool operator!= (const Settings& o) const noexcept { return ! (*this == o); }
};

constexpr double ambienceOffDb = -30.0;
constexpr double minSize = 0.5, maxSize = 2.0;

//==============================================================================
/** Natural's room: a rectangular room, the listener on its center line facing the front wall, the
    speakers either side of center, pointing at the listener: mains flush in the front wall above
    ear height, the others free-standing at ear height. Each surface absorbs, by frequency, as its
    finish's materials do, between a bare room's figures and a treated one's. */
namespace Natural
{
constexpr double speedOfSound = CrossfeedDsp::Natural::speedOfSound;
constexpr double minWidth = 2.5, maxWidth = 12.0, minLength = 3.0, maxLength = 15.0, minHeight = 2.2, maxHeight = 6.0;
constexpr double minDistance = 0.8, maxDistance = 10.0;
constexpr double earHeight = 1.2;         // the ears and the speakers' centers, m
constexpr double wallGap = 0.3;           // the least room between a speaker or the listener and a wall, m
constexpr double listenerShare = 0.38;    // of the length, from the front wall, where there's room
constexpr double mainsHeight = 1.5;       // mains' acoustic centers, m: above the window, aimed down at the head
constexpr double flushDepth = 0.04;       // and how far in front of the front wall

/** Below the room's Schroeder frequency the room is every reflection to the end, at two points
    (bassRate), all of them clear (walls don't scatter what's so much longer than their roughness);
    an octave above it, the first three reflections through the head model, then a diffuse tail. */
constexpr double bassRate = 4000.0;
constexpr int earlyOrder = 3;

/** The bass's bands, each with its own walls and head. */
constexpr int numBassBands = 5;
constexpr double bassBandHz[numBassBands] = { 31.5, 63.0, 125.0, 250.0, 500.0 };

/** The room is a mirror image of itself about the listener's center line, so the left speaker's
    sound at the left ear would be the right speaker's at the right ear, mirrored. What keeps them
    apart in the diffuse tail: the listener's head off the line, and each speaker off its mirror
    image's place, by a hand's width at most, as a setup by ear and tape measure leaves them (the
    mirrored ear and speaker then twice that far from the real ones); and a room that isn't quite
    symmetric (its furniture, its door), at most this alike. */
constexpr double listenerOffsetMeters = 0.05, speakerOffsetMeters = 0.05, roomSymmetry = 0.85;


constexpr double minSeconds = 0.25, maxSeconds = 3.0, endFadeSeconds = 0.02;
constexpr std::uint64_t seed = 1;

constexpr int numOctaves = 9;
constexpr double octaveHz[numOctaves]          = { 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 };

/** The walls' materials: random-incidence absorption by octave, 31.5 Hz to 16 kHz (above 4 kHz as at
    4 kHz). Bare: 12 mm plasterboard on studs, its panel's resonance absorbing around 60 Hz (Cox and
    D'Antonio, Acoustic Absorbers and Diffusers; Bies and Hansen, Engineering Noise Control), and a
    concrete floor. Treatment: 100 mm mineral fiber over a 100 mm gap (ceiling cloud, front wall);
    a deep rear-wall bass trap with slats; 50 mm mineral fiber at the side walls' first reflections;
    heavy carpet on the floor (Bies and Hansen). Below 125 Hz, from the panels' and the porous
    layers' theory, since measuring rooms don't go that low. Wood's: slats (15 mm thick, 23% open)
    over the front wall's mineral fiber, from 500 Hz the mean of Riionheimo, Naveri, Lokki and Moller's
    reverberation-room measurements ("Sound absorption of slat structures for practical
    applications", Proc. IOA 40(3), 2018), below it the fiber's own, as they found; and parquet
    set in asphalt on concrete (the handbooks' tables, as in Everest, Master Handbook of Acoustics,
    appendix A). */
constexpr int numAbsorptionBands = 10;
enum Material { plasterboard, concrete, cloud, bassTrap, frontPanels, sidePanels, carpet, slats, parquet, numMaterials };
constexpr double materialAbsorption[numMaterials][numAbsorptionBands] = {
    { 0.15, 0.35, 0.29, 0.10, 0.05, 0.04, 0.07, 0.09, 0.09, 0.09 },   // plasterboard on studs
    { 0.01, 0.01, 0.01, 0.01, 0.02, 0.02, 0.02, 0.03, 0.03, 0.03 },   // concrete
    { 0.08, 0.32, 0.84, 0.95, 0.98, 0.98, 0.96, 0.95, 0.95, 0.95 },   // ceiling cloud
    { 0.25, 0.55, 0.85, 0.90, 0.80, 0.70, 0.60, 0.55, 0.55, 0.55 },   // rear-wall bass trap and slats
    { 0.08, 0.30, 0.84, 0.95, 0.98, 0.98, 0.96, 0.95, 0.95, 0.95 },   // front-wall panels
    { 0.02, 0.05, 0.17, 0.86, 0.98, 0.98, 0.98, 0.98, 0.98, 0.98 },   // side-wall panels
    { 0.01, 0.01, 0.02, 0.06, 0.14, 0.37, 0.60, 0.65, 0.65, 0.65 },   // carpet
    { 0.08, 0.30, 0.84, 0.95, 0.87, 0.66, 0.48, 0.41, 0.39, 0.39 },   // slats over porous absorber
    { 0.01, 0.02, 0.04, 0.04, 0.07, 0.06, 0.06, 0.07, 0.07, 0.07 },   // parquet on concrete
};

/** The six surfaces: the walls at x = 0 (the listener's right) and x = width, the front wall
    (y = 0) and the rear, the floor and the ceiling. Each is its bare material, and over a share of
    it (a well-treated control room's, at Treatment 100%) its treatment, which absorbs on top of
    what the surface behind it still does. Wood's side walls are mostly slats, where the mids go;
    its ceiling cloud is a little smaller, so more treble comes back; its floor is parquet, with a
    rug under the listening chair. */
enum Wall { rightWall, leftWall, frontWall, rearWall, floorWall, ceilingWall, numWalls };
struct Surface { Material bare, treatment; double coverage; };
constexpr Surface surfaces[numFinishes][numWalls] = {
    {   // panels
        { plasterboard, sidePanels, 0.55 },
        { plasterboard, sidePanels, 0.55 },
        { plasterboard, frontPanels, 0.65 },
        { plasterboard, bassTrap, 0.85 },
        { concrete, carpet, 0.60 },
        { plasterboard, cloud, 0.75 },
    },
    {   // wood
        { plasterboard, slats, 0.85 },
        { plasterboard, slats, 0.85 },
        { plasterboard, frontPanels, 0.65 },
        { plasterboard, bassTrap, 0.85 },
        { parquet, carpet, 0.15 },
        { plasterboard, cloud, 0.70 },
    },
};

/** Mains' baffles: the hard front wall the speakers are set in, both together, m^2, and theirs. */
constexpr double baffleArea = 2.0 * 0.9 * 1.1, baffleAbsorption = 0.02;
/** The speakers' directivity index, dB: how much more they send forward than they would if they
    spread the same power every way. Mains, flush in the wall, send nothing behind it (3 dB even in
    the bass), and their horns narrow them most; a small two-way nearly omni in the bass, narrowing
    through the midrange and the treble; the others between. Midfield's agree within 1-2 dB, 125 Hz
    to 8 kHz, with one published three-way's vertical directivity, read as if the same all round. */
constexpr double directivityIndexDb[numMonitors][numOctaves] = {
    { 3.0, 3.5, 4.5, 6.8, 9.5, 10.5, 11.0, 11.5, 12.2 },   // mains
    { 0.5, 1.0, 2.0, 3.5, 6.0,  7.0,  8.0,  8.8,  9.5 },   // midfield
    { 0.3, 0.8, 1.5, 3.0, 5.5,  7.0,  8.5,  9.5, 10.5 },   // coaxial
    { 0.2, 0.5, 1.0, 2.0, 4.0,  5.0,  6.0,  7.5,  9.0 },   // nearfield
};

/** Where each one's bass rolls off, -3 dB, fourth order: the speaker's own limit, so the room's
    lowest modes get only what a real speaker gives them. */
constexpr double rollOffHz[numMonitors] = { 35.0, 42.0, 48.0, 50.0 };

/** Mains are flush in the front wall: they and the wall around them are one radiator. */
inline bool flush (Monitors m) noexcept { return m == Monitors::mains; }
constexpr double airAttenuation[numOctaves]    = { 0.0001, 0.0002, 0.0003, 0.0006, 0.001, 0.0024, 0.0072, 0.024, 0.08 };   // per m, in intensity

/** A table's value at a frequency: linear in log frequency between octaves, held beyond. */
inline double fromTable (const double (&table)[numOctaves], double hz) noexcept
{
    if (hz <= octaveHz[0])
        return table[0];
    if (hz >= octaveHz[numOctaves - 1])
        return table[numOctaves - 1];
    const double x = std::log2 (hz / octaveHz[0]);
    const int i = std::min (numOctaves - 2, (int) x);
    return table[i] + (x - i) * (table[i + 1] - table[i]);
}

/** The speakers' directivity factor at a frequency (the index as a power ratio), and the order m of
    the pattern that has it: an amplitude of ((1 + cos) / 2)^m at an angle off the speaker's axis
    has a factor of 2m + 1, sent every way; flush in a wall, only forward, (2m + 1) / (1 - 2^-(2m + 1)). */
inline double directivityFactor (Monitors m, double hz) noexcept
{
    return std::pow (10.0, fromTable (directivityIndexDb[(int) m], hz) / 10.0);
}
inline double patternOrder (Monitors m, double hz) noexcept
{
    const double q = directivityFactor (m, hz);
    if (! flush (m))
        return 0.5 * (q - 1.0);
    const auto factor = [] (double order) { return (2.0 * order + 1.0) / (1.0 - std::pow (2.0, -(2.0 * order + 1.0))); };
    double lo = 0.0, hi = 0.5 * q;   // factor (lo) = 2 <= q; factor (hi) > q
    for (int i = 0; i < 40; ++i)
        (factor (0.5 * (lo + hi)) < q ? lo : hi) = 0.5 * (lo + hi);
    return 0.5 * (lo + hi);
}
inline double pattern (double order, double cosine) noexcept { return std::pow (0.5 * (1.0 + cosine), order); }

/** The speaker's bass roll-off: a fourth-order Butterworth high-pass. */
inline std::complex<double> rollOff (Monitors m, double hz) noexcept
{
    const std::complex<double> s (0.0, hz / rollOffHz[(int) m]);
    const auto s2 = s * s;
    return s2 * s2 / ((s2 + 0.76536686 * s + 1.0) * (s2 + 1.84775907 * s + 1.0));
}

/** Scattering against frequency, as room acoustics programs model it (Christensen and Rindel,
    "A new scattering method that combines roughness and diffraction effects", Forum Acusticum
    2005): one curve for every surface, at octave steps 0.1, 0.4, 0.7 and then 0.9, and below 0.1 a
    quarter each octave down (a rough surface's scattering goes with the frequency squared). A
    rougher surface has the same curve at lower frequencies. Here at u octaves along it. */
constexpr double maxScattering = 0.9;
inline double scatteringCurve (double u) noexcept
{
    if (u <= 0.0)
        return 0.1 * std::pow (4.0, u);
    constexpr double steps[] = { 0.1, 0.4, 0.7, maxScattering };
    if (u >= 3.0)
        return maxScattering;
    const int i = (int) u;
    return steps[i] + (u - i) * (steps[i + 1] - steps[i]);
}

/** How much of what meets a wall it scatters, at a frequency, for a Reflections setting:
    Reflections sets the walls' scattering at 707 Hz (the mean of the 500 Hz and 1 kHz octaves'),
    from none (100%) to the most (0%), and the curve the rest. */
inline double scattering (double reflections, double hz) noexcept
{
    const double mid = maxScattering * (1.0 - std::clamp (reflections, 0.0, 1.0));
    if (mid <= 0.0)
        return 0.0;
    const auto at707 = [] (double u) { return 0.5 * (scatteringCurve (u - 0.5) + scatteringCurve (u + 0.5)); };
    double lo = -30.0, hi = 3.5;   // where 707 Hz sits on the curve
    for (int i = 0; i < 60; ++i)
    {
        const double u = 0.5 * (lo + hi);
        (at707 (u) < mid ? lo : hi) = u;
    }
    return scatteringCurve (0.5 * (lo + hi) + std::log2 (hz / 707.0));
}

/** A material's absorption at a frequency: linear in log frequency between octaves, held beyond. */
inline double materialAt (Material m, double hz) noexcept
{
    const double x = std::clamp (std::log2 (hz / 31.5), 0.0, (double) (numAbsorptionBands - 1));
    const int i = std::min (numAbsorptionBands - 2, (int) x);
    return materialAbsorption[m][i] + (x - i) * (materialAbsorption[m][i + 1] - materialAbsorption[m][i]);
}

struct Point
{
    double x = 0.0, y = 0.0, z = 0.0;
    Point operator- (const Point& o) const noexcept { return { x - o.x, y - o.y, z - o.z }; }
    Point operator+ (const Point& o) const noexcept { return { x + o.x, y + o.y, z + o.z }; }
    Point operator* (double k) const noexcept { return { x * k, y * k, z * k }; }
    double dot (const Point& o) const noexcept { return x * o.x + y * o.y + z * o.z; }
    double length() const noexcept { return std::sqrt (dot (*this)); }
};

/** Where everything is. The front wall is y = 0 and the listener faces it, so their right is -x.
    Speakers: [0] left, [1] right. Distance and angle may come out less than set, where the room
    is too small for them. */
struct Layout
{
    double width, length, height;
    Point listener, speakers[2];
    Point rightward { -1.0, 0.0, 0.0 };
    double distance, angleDegrees;
    bool mains = false;   // the speakers flush in the front wall
    Finish finish = Finish::panels;

    double volume() const noexcept  { return width * length * height; }
    double surface() const noexcept { return 2.0 * (width * length + width * height + length * height); }
    double area (int wall) const noexcept
    {
        return wall < frontWall ? length * height : wall < floorWall ? width * height : width * length;
    }

    /** A wall's absorption: its bare share, its treated share and, with mains, their baffles. */
    double absorption (int wall, double treatment, double hz) const noexcept
    {
        const auto& w = surfaces[(int) finish][wall];
        const double bare = materialAt (w.bare, hz);
        const double treated = 1.0 - (1.0 - bare) * (1.0 - materialAt (w.treatment, hz));
        const double covered = std::clamp (treatment, 0.0, 1.0) * w.coverage;
        const double alpha = bare + covered * (treated - bare);
        if (! mains || wall != frontWall)
            return alpha;
        const double baffle = std::min (1.0, baffleArea / area (frontWall));
        return baffle * baffleAbsorption + (1.0 - baffle) * alpha;
    }

    /** The surfaces' absorption, by their areas. */
    double meanAbsorption (double treatment, double hz) const noexcept
    {
        double sum = 0.0;
        for (int w = 0; w < numWalls; ++w)
            sum += area (w) * absorption (w, treatment, hz);
        return sum / surface();
    }
};

inline Layout layout (const Settings& s) noexcept
{
    Layout l;
    l.width = std::clamp (s.widthMeters, minWidth, maxWidth);
    l.length = std::clamp (s.lengthMeters, minLength, maxLength);
    l.height = std::clamp (s.heightMeters, minHeight, maxHeight);
    l.angleDegrees = std::clamp (s.angleDegrees, CrossfeedDsp::minAngleDegrees, CrossfeedDsp::maxAngleDegrees);
    const double a = l.angleDegrees * pi / 180.0, sine = std::sin (a), cosine = std::cos (a);

    double d = std::clamp (s.distanceMeters, minDistance, maxDistance);
    l.finish = s.finish;
    l.mains = flush (s.monitors);
    if (l.mains)
    {
        // The speakers stay in the front wall: the listener sits where distance and angle put them
        const double z = std::min (earHeight, l.height - wallGap);
        const double sz = std::min (mainsHeight, l.height - wallGap);
        const double across = std::sqrt (std::max (0.16, d * d - (sz - z) * (sz - z)));   // d along the floor
        const double y = std::clamp (flushDepth + across * cosine, flushDepth + 0.4, l.length - 0.6);
        const double side = std::min ((y - flushDepth) * sine / cosine, 0.5 * l.width - 0.35);
        l.listener = { 0.5 * l.width, y, z };
        l.speakers[0] = { 0.5 * l.width + side, flushDepth, sz };
        l.speakers[1] = { 0.5 * l.width - side, flushDepth, sz };
        l.distance = (l.speakers[0] - l.listener).length();
        l.angleDegrees = std::atan2 (side, y - flushDepth) * 180.0 / pi;
        return l;
    }
    // The width's limit first: a distance it doesn't allow mustn't move the listener back either
    d = std::min (d, (0.5 * l.width - wallGap) / sine);
    const double y = std::min (l.length - wallGap, std::max (listenerShare * l.length, d * cosine + wallGap));
    d = std::min (d, (y - wallGap) / cosine);
    l.distance = d;

    const double z = std::min (earHeight, l.height - wallGap);
    l.listener = { 0.5 * l.width, y, z };
    l.speakers[0] = { 0.5 * l.width + d * sine, y - d * cosine, z };
    l.speakers[1] = { 0.5 * l.width - d * sine, y - d * cosine, z };
    return l;
}

/** The decay time at a frequency: Eyring's, with the air's absorption. */
inline double reverbTime (const Layout& l, double treatment, double hz) noexcept
{
    const double alpha = std::clamp (l.meanAbsorption (treatment, hz), 0.0, 0.99);
    const double absorbed = -l.surface() * std::log (1.0 - alpha) + 4.0 * fromTable (airAttenuation, hz) * l.volume();
    return 0.161 * l.volume() / absorbed;
}

inline double longestReverbTime (const Layout& l, double treatment) noexcept
{
    double longest = reverbTime (l, treatment, 31.5);
    for (double hz : octaveHz)
        longest = std::max (longest, reverbTime (l, treatment, hz));
    return longest;
}

/** How long the lowest mode between the two walls furthest apart rings: it meets only those two,
    so it outlasts the room's decay time. */
inline double axialReverbTime (const Layout& l, double treatment) noexcept
{
    const double span = std::max ({ l.width, l.length, l.height });
    const int wall = l.length >= l.width && l.length >= l.height ? frontWall : l.width >= l.height ? rightWall : floorWall;
    const double kept = (1.0 - std::clamp (l.absorption (wall, treatment, 31.5), 0.0, 0.99))
                      * (1.0 - std::clamp (l.absorption (wall + 1, treatment, 31.5), 0.0, 0.99));
    const double perTrip = -10.0 * std::log10 (kept);   // dB, there and back
    return 60.0 / perTrip * 2.0 * span / speedOfSound;
}

/** The room's Schroeder frequency, where its modes start to overlap (three to a mode's width): from
    its decay time around there. Above it the sound is a diffuse field's; an octave on, the
    reflections' paths stand for it. */
inline double schroederHz (const Layout& l, double treatment) noexcept
{
    double rt = 0.0;
    for (double hz : { 100.0, 160.0, 250.0, 400.0 })
        rt += 0.25 * reverbTime (l, treatment, hz);
    return 2000.0 * std::sqrt (rt / l.volume());
}

/** The bass's share at a frequency, in amplitude, the room's Schroeder frequency given: all of it
    below that, none an octave above. The rest's is 1 minus it. */
inline double bassShare (double schroeder, double hz) noexcept
{
    if (hz <= schroeder)
        return 1.0;
    if (hz >= 2.0 * schroeder)
        return 0.0;
    const double c = std::cos (0.5 * pi * std::log2 (hz / schroeder));
    return c * c;
}

/** The reflections roll off smoothly above the audio band, rather than stopping at Nyquist, where
    each one's delay would ring on. */
constexpr double topFromHz = 20000.0, topToHz = 30000.0;
inline double topShare (double hz) noexcept
{
    if (hz <= topFromHz)
        return 1.0;
    if (hz >= topToHz)
        return 0.0;
    const double c = std::cos (0.5 * pi * (hz - topFromHz) / (topToHz - topFromHz));
    return c * c;
}

inline double sinc (double x) noexcept { return std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x; }

/** How alike the late, diffuse sound of the two speakers' mirrored paths is, at a frequency: a
    diffuse field's transfer functions are alike, for a source and a receiver each moved, as the
    product of a diffuse field's pressures at the two places of each (Kuttruff, Room Acoustics,
    5th ed., 2009, sec. 3.7), here the real and the mirrored ears, the real and the mirrored speakers. */
inline double mirrorCoherence (double hz) noexcept
{
    const double k = 2.0 * pi * hz / speedOfSound;
    return roomSymmetry * sinc (k * 2.0 * listenerOffsetMeters) * sinc (k * 2.0 * speakerOffsetMeters);
}

//==============================================================================
/** The head: a dummy head's, as measured (SpeakerEmulationHeadData.h). Each ear's response by
    direction, as levels in bands one ERB apart, re a diffuse field's, so a diffuse field's power at
    each ear is 1; each ear as measured, so a sound from straight ahead isn't quite the same at
    the two, as at a real head. The delay between the ears below 1.5 kHz, by direction (the same
    either way round), and a diffuse field's coherence between them. Head and Pinna
    scale it to a listener's own: the delay as the head's width (Woodworth's and Kuhn's delays are
    in proportion to the radius), the pinnae's features in frequency as their size (Middlebrooks,
    JASA 106, 1999), from 1 kHz, where those begin, to all of it from 3 kHz. */
namespace Head
{
constexpr double minSize = 0.85, maxSize = 1.15;

/** A direction from the head: ahead, to the left, up (a unit vector). */
struct Direction
{
    double ahead, left, up;
    Direction mirrored() const noexcept { return { ahead, -left, up }; }
};

/** From the listener toward a point in the room (the listener faces the front wall, -y; their left is +x). */
inline Direction toward (const Point& from, const Point& to) noexcept
{
    const auto v = to - from;
    const double r = std::max (1.0e-9, v.length());
    return { -v.y / r, v.x / r, v.z / r };
}

inline double erbNumber (double hz) noexcept { return 21.4 * std::log10 (1.0 + 0.00437 * hz); }

/** Where a frequency falls among the bands (a fractional index), the pinnae's size given: larger
    pinnae have their features lower, so their response at hz is the measured one's higher up. */
inline double bandPosition (double hz, double pinna) noexcept
{
    double scale = 1.0;
    if (hz > 1000.0)
    {
        const double x = std::min (1.0, std::log2 (hz / 1000.0) / std::log2 (3.0));
        scale = 1.0 + (pinna - 1.0) * 0.5 * (1.0 - std::cos (pi * x));
    }
    return std::clamp (erbNumber (hz * scale) - erbNumber (HeadData::bandHz[0]), 0.0, HeadData::numBands - 1.0);
}

/** A table by band, at a band position. */
template <typename T>
inline double atPosition (const T* table, double position) noexcept
{
    const int i = std::min (HeadData::numBands - 2, (int) position);
    const double t = position - i;
    return (1.0 - t) * table[i] + t * table[i + 1];
}

/** Real spherical harmonics, orthonormal over the sphere, to an order, at a direction: index n * n + n + m. */
inline void harmonics (int order, const Direction& d, double* out) noexcept
{
    const double ct = d.up, st = std::sqrt (std::max (0.0, 1.0 - ct * ct)), phi = std::atan2 (d.left, d.ahead);
    const auto put = [&] (int n, int m, double p)
    {
        if (m == 0)
            out[n * n + n] = p;
        else
        {
            out[n * n + n + m] = std::sqrt (2.0) * p * std::cos (m * phi);
            out[n * n + n - m] = std::sqrt (2.0) * p * std::sin (m * phi);
        }
    };
    double pmm = std::sqrt (0.25 / pi);
    for (int m = 0; m <= order; ++m)
    {
        if (m > 0)
            pmm *= -std::sqrt ((2.0 * m + 1.0) / (2.0 * m)) * st;
        put (m, m, pmm);
        if (m == order)
            break;
        double a = pmm, b = std::sqrt (2.0 * m + 3.0) * ct * pmm;
        put (m + 1, m, b);
        for (int n = m + 2; n <= order; ++n)
        {
            const double an = std::sqrt ((4.0 * n * n - 1.0) / (double) (n * n - m * m));
            const double bn = std::sqrt (((n - 1.0) * (n - 1.0) - m * m) / (4.0 * (n - 1.0) * (n - 1.0) - 1.0));
            const double c = an * (ct * b - bn * a);
            put (n, m, c);
            a = b;
            b = c;
        }
    }
}

constexpr int numHarmonics = (HeadData::shOrder + 1) * (HeadData::shOrder + 1);
static_assert (HeadData::itdOrder <= HeadData::shOrder);

/** An ear's levels (dB, by band; 0 left, 1 right) from a direction's harmonics, to an order. */
inline void levels (int ear, const double* harmonics, int order, double* dB) noexcept
{
    const int count = (order + 1) * (order + 1);
    for (int b = 0; b < HeadData::numBands; ++b)
    {
        double sum = 0.0;
        for (int i = 0; i < count; ++i)
            sum += HeadData::sh[ear][b][i] * harmonics[i];
        dB[b] = sum;
    }
}

/** An ear's levels (dB, by band; 0 left, 1 right) for the direct sound, from the directions
    measured around it: an azimuth (to the left) and an elevation, in degrees. */
inline void directLevels (int ear, double azimuth, double elevation, double* dB) noexcept
{
    using namespace HeadData;
    const double a = std::clamp ((azimuth - directAzimuthFirst) / directAzimuthStep, 0.0, numDirectAzimuths - 1.0);
    const int i = std::min (numDirectAzimuths - 2, (int) a);
    const double t = a - i;
    int j = 0;
    while (j + 2 < numDirectElevations && elevation > directElevations[j + 1])
        ++j;
    const double u = std::clamp ((elevation - directElevations[j]) / (directElevations[j + 1] - directElevations[j]), 0.0, 1.0);
    for (int b = 0; b < numBands; ++b)
        dB[b] = (1.0 - u) * ((1.0 - t) * direct[ear][j][i][b] + t * direct[ear][j][i + 1][b])
              + u * ((1.0 - t) * direct[ear][j + 1][i][b] + t * direct[ear][j + 1][i + 1][b]);
}

/** The left ear's lead on the right (s) from a direction's harmonics, the head's size given. */
inline double leftLead (const double* harmonics, double size) noexcept
{
    double sum = 0.0;
    int k = 0;
    for (int n = 1; n <= HeadData::itdOrder; ++n)
        for (int m = -n; m < 0; ++m)
            sum += HeadData::itd[k++] * harmonics[n * n + n + m];
    return size * sum;
}

/** When a sound reaches an ear (0 left, 1 right) re the head's center, the left ear's lead given. */
inline double earDelay (int ear, double lead) noexcept { return ear == 0 ? -0.5 * lead : 0.5 * lead; }

/** A diffuse field's coherence between the ears, the head's size given (a larger head is a smaller one higher up). */
inline double diffuseCoherence (double hz, double size) noexcept
{
    if (hz <= HeadData::bandHz[0])
        return HeadData::coherence[0];
    return atPosition (HeadData::coherence, bandPosition (hz * size, 1.0));
}

/** A minimum-phase response from its levels: logs, the natural log of its magnitude at bins 0 to
    k/2 of the transform, gives back ln magnitude + j phase (unwrapped) there. */
inline std::vector<std::complex<double>> minimumPhase (const ConvolutionDsp::Fft& fft, const std::vector<double>& logs)
{
    const int k = fft.size(), bins = k / 2;
    std::vector<float> re ((size_t) bins), im ((size_t) bins), t ((size_t) k);
    re[0] = (float) logs[0];
    im[0] = (float) logs[(size_t) bins];
    for (int i = 1; i < bins; ++i)
    {
        re[(size_t) i] = (float) logs[(size_t) i];
        im[(size_t) i] = 0.0f;
    }
    fft.inverse (re.data(), im.data(), t.data());   // k times the cepstrum

    // Folded onto the positive times: the minimum-phase response's cepstrum
    t[0] /= (float) k;
    t[(size_t) bins] /= (float) k;
    for (int i = 1; i < bins; ++i)
        t[(size_t) i] *= 2.0f / (float) k;
    std::fill (t.begin() + bins + 1, t.end(), 0.0f);
    fft.forward (t.data(), re.data(), im.data());   // twice its spectrum

    std::vector<std::complex<double>> out ((size_t) bins + 1);
    out[0] = 0.5 * re[0];
    out[(size_t) bins] = 0.5 * im[0];
    for (int i = 1; i < bins; ++i)
        out[(size_t) i] = { 0.5 * re[(size_t) i], 0.5 * im[(size_t) i] };
    return out;
}

/** A log spectrum (bins 0 to k/2 at a rate) at a frequency, between its bins; past the top, the top's. */
inline std::complex<double> logAt (const std::vector<std::complex<double>>& logs, double rate, double hz) noexcept
{
    const int bins = (int) logs.size() - 1;
    const double x = std::clamp (hz / rate * 2.0 * bins, 0.0, (double) bins);
    const int i = std::min (bins - 1, (int) x);
    const double t = x - i;
    return (1.0 - t) * logs[(size_t) i] + t * logs[(size_t) i + 1];
}

/** The direct sound at the head, at a rate, on a 2^log2k-point transform's bins (0 to k/2): each
    speaker's to each ear ([speaker][ear], 0 left, 1 right; the far ear's delay included), and the
    head's reference (as a log spectrum) that the four paths, the room's too, all go through. The
    reference makes the direct sound flat on headphones tuned as a pair of speakers sound in a good
    room: below 300 Hz, what reaches both ears from a centered source, in phase; above 1 kHz, the
    paths' power (so a source panned anywhere stays flat, and the dip at the center between the
    two speakers' arrivals stays); between, a blend; the two ears' averaged, so what tells them
    apart stays; smoothed over a third of an octave. Then, as
    the headphones are taken to be tuned to the published over-ear target (Olive, Welti and
    McMullin), whose bass shelf stands for what a room adds to the bass, which this room now
    adds itself, that shelf comes off (roomShelf). */
struct DirectSound
{
    double rate = 0.0, lead = 0.0;
    std::vector<std::complex<double>> paths[2][2], logReference;
};

/** The headphone target's room shelf, taken off: a low shelf (minimum phase, analog), its gain
    at the bottom, corner and Q as published. */
constexpr double roomShelfDb = -3.8, roomShelfHz = 105.0, roomShelfQ = 0.71;
inline std::complex<double> roomShelf (double hz) noexcept
{
    const double a = std::pow (10.0, roomShelfDb / 40.0);
    const std::complex<double> s (0.0, hz / roomShelfHz);
    return a * (s * s + std::sqrt (a) / roomShelfQ * s + a) / (a * s * s + std::sqrt (a) / roomShelfQ * s + 1.0);
}

inline DirectSound directSound (const Layout& l, const Settings& s, double rate, int log2k)
{
    const int k = 1 << log2k, bins = k / 2;
    ConvolutionDsp::Fft fft (log2k);
    const double size = std::clamp (s.headSize, minSize, maxSize), pinna = std::clamp (s.pinnaSize, minSize, maxSize);

    const auto d = toward (l.listener, l.speakers[0]);
    const double azimuth = std::atan2 (d.left, d.ahead) * 180.0 / pi, elevation = std::asin (std::clamp (d.up, -1.0, 1.0)) * 180.0 / pi;
    double h[numHarmonics];
    harmonics (HeadData::itdOrder, d, h);

    DirectSound out;
    out.rate = rate;
    out.lead = leftLead (h, size);

    // Each speaker to each ear: the left speaker is at the azimuth, the right at its mirror image
    constexpr double ln10over20 = 2.302585092994046 / 20.0;
    for (int sp = 0; sp < 2; ++sp)
        for (int e = 0; e < 2; ++e)
        {
            double dB[HeadData::numBands];
            directLevels (e, sp == 0 ? azimuth : -azimuth, elevation, dB);
            std::vector<double> logs ((size_t) bins + 1);
            for (int i = 0; i <= bins; ++i)
                logs[(size_t) i] = ln10over20 * atPosition (dB, bandPosition ((double) i * rate / k, pinna));
            const auto phase = minimumPhase (fft, logs);
            auto& path = out.paths[sp][e];
            path.resize ((size_t) bins + 1);
            for (int i = 0; i <= bins; ++i)
                path[(size_t) i] = std::exp (phase[(size_t) i]) * (sp == e ? 1.0 : std::polar (1.0, -2.0 * pi * (double) i * rate / k * out.lead));
        }

    std::vector<double> power ((size_t) bins + 1);
    for (int i = 0; i <= bins; ++i)
    {
        const double hz = (double) i * rate / k;
        double together = 0.0;   // the share that's the centered source's
        if (hz <= 300.0)
            together = 1.0;
        else if (hz < 1000.0)
        {
            const double c = std::cos (0.5 * pi * std::log2 (hz / 300.0) / std::log2 (1000.0 / 300.0));
            together = c * c;
        }
        for (int e = 0; e < 2; ++e)
        {
            const auto n = out.paths[e][e][(size_t) i], f = out.paths[1 - e][e][(size_t) i];
            power[(size_t) i] += 0.5 * (together * std::norm (n + f) + (1.0 - together) * (std::norm (n) + std::norm (f)));
        }
    }

    // Smoothed over a third of an octave, in power
    std::vector<double> sums ((size_t) bins + 2, 0.0);
    for (int i = 0; i <= bins; ++i)
        sums[(size_t) i + 1] = sums[(size_t) i] + power[(size_t) i];
    std::vector<double> logs ((size_t) bins + 1);
    for (int i = 0; i <= bins; ++i)
    {
        const int lo = std::max (0, (int) std::floor (i * std::pow (2.0, -1.0 / 6.0)));
        const int hi = std::min (bins, std::max (lo, (int) std::ceil (i * std::pow (2.0, 1.0 / 6.0))));
        logs[(size_t) i] = -0.5 * std::log ((sums[(size_t) hi + 1] - sums[(size_t) lo]) / (hi - lo + 1));
    }
    out.logReference = minimumPhase (fft, logs);
    for (int i = 0; i <= bins; ++i)
        out.logReference[(size_t) i] += std::log (roomShelf ((double) i * rate / k));
    for (int i = 0; i <= bins; ++i)
    {
        const auto r = std::exp (out.logReference[(size_t) i]);
        for (auto& speaker : out.paths)
            for (auto& path : speaker)
                path[(size_t) i] *= r;
    }
    return out;
}
/** The head in the bass, for the bass's every reflection: by direction, each ear's gain in each of
    the bass's bands, and the left ear's lead (at 100% Head), between the points of a grid over the
    sphere (an octahedron unfolded onto a square: no trigonometry to find a direction's place).
    Below 500 Hz Pinna changes nothing, and Head only scales the lead, so it's the same for every
    room: made once. */
class BassHead
{
public:
    static const BassHead& get()
    {
        static const BassHead table;
        return table;
    }

    struct Entry { float gains[2][numBassBands]; float lead; };

    /** At a direction (unit), between the grid's points. */
    Entry at (const Direction& d) const noexcept
    {
        const auto [u, v] = place (d);
        const double x = (u + 1.0) * 0.5 * (size - 1), y = (v + 1.0) * 0.5 * (size - 1);
        const int i = std::clamp ((int) x, 0, size - 2), j = std::clamp ((int) y, 0, size - 2);
        const float tx = (float) (x - i), ty = (float) (y - j);
        const Entry* e[4] = { &grid[(size_t) (j * size + i)], &grid[(size_t) (j * size + i + 1)],
                              &grid[(size_t) ((j + 1) * size + i)], &grid[(size_t) ((j + 1) * size + i + 1)] };
        const float w[4] = { (1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty };
        Entry out {};
        for (int k = 0; k < 4; ++k)
        {
            for (int ear = 0; ear < 2; ++ear)
                for (int b = 0; b < numBassBands; ++b)
                    out.gains[ear][b] += w[k] * e[k]->gains[ear][b];
            out.lead += w[k] * e[k]->lead;
        }
        return out;
    }

private:
    static constexpr int size = 129, order = 6;
    std::vector<Entry> grid;

    static std::pair<double, double> place (const Direction& d) noexcept
    {
        const double n = std::abs (d.ahead) + std::abs (d.left) + std::abs (d.up);
        double u = d.ahead / n, v = d.left / n;
        if (d.up < 0.0)
        {
            const double pu = (1.0 - std::abs (v)) * (u >= 0.0 ? 1.0 : -1.0), pv = (1.0 - std::abs (u)) * (v >= 0.0 ? 1.0 : -1.0);
            u = pu;
            v = pv;
        }
        return { u, v };
    }

    static Direction direction (double u, double v) noexcept
    {
        double up = 1.0 - std::abs (u) - std::abs (v);
        if (up < 0.0)
        {
            const double pu = (1.0 - std::abs (v)) * (u >= 0.0 ? 1.0 : -1.0), pv = (1.0 - std::abs (u)) * (v >= 0.0 ? 1.0 : -1.0);
            u = pu;
            v = pv;
        }
        const double r = std::sqrt (u * u + v * v + up * up);
        return { u / r, v / r, up / r };
    }

    BassHead() : grid ((size_t) (size * size))
    {
        static_assert (order <= HeadData::itdOrder);
        constexpr int count = (order + 1) * (order + 1);
        double sh[2][numBassBands][count];
        for (int ear = 0; ear < 2; ++ear)
            for (int b = 0; b < numBassBands; ++b)
            {
                const double p = bandPosition (bassBandHz[b], 1.0);
                const int j = std::min (HeadData::numBands - 2, (int) p);
                for (int i = 0; i < count; ++i)
                    sh[ear][b][i] = (1.0 - (p - j)) * HeadData::sh[ear][j][i] + (p - j) * HeadData::sh[ear][j + 1][i];
            }
        for (int j = 0; j < size; ++j)
            for (int i = 0; i < size; ++i)
            {
                double y[(HeadData::itdOrder + 1) * (HeadData::itdOrder + 1)];
                harmonics (HeadData::itdOrder, direction (2.0 * i / (size - 1) - 1.0, 2.0 * j / (size - 1) - 1.0), y);
                auto& e = grid[(size_t) (j * size + i)];
                e.lead = (float) leftLead (y, 1.0);
                for (int ear = 0; ear < 2; ++ear)
                    for (int b = 0; b < numBassBands; ++b)
                    {
                        double sum = 0.0;
                        for (int c = 0; c < count; ++c)
                            sum += sh[ear][b][c] * y[c];
                        e.gains[ear][b] = (float) std::pow (10.0, sum / 20.0);
                    }
            }
    }
};
} // namespace Head
} // namespace Natural

/** How long the responses are, and so the tail after the input stops, for these settings. */
inline double responseSeconds (const Settings& settings) noexcept
{
    if (settings.ambienceDb <= ambienceOffDb)
        return CrossfeedDsp::tailSeconds;
    if (settings.model == Model::natural)
    {
        // Long enough for the room to fall about 50 dB, or its lowest mode about 35
        const auto l = Natural::layout (settings);
        return std::clamp (std::max (0.8 * Natural::longestReverbTime (l, settings.treatment),
                                     0.6 * Natural::axialReverbTime (l, settings.treatment)) + 0.05,
                           Natural::minSeconds, Natural::maxSeconds);
    }
    return lengthSeconds * std::clamp (settings.size, minSize, maxSize);
}

/** The decay time's factor for Damping, at a band's center. */
inline double dampingFactor (double damping, double hz) noexcept
{
    const double w = std::clamp (std::log2 (hz / 1000.0) / 4.0, 0.0, 1.0);
    return std::pow (0.25, std::clamp (damping, 0.0, 1.0) * w);
}

/** Classic's four impulse responses at a rate, for ConvolutionDsp::Engine: ir[speaker][ear]. With
    ambience false, only the direct sound and the reflections (for the tests). */
inline ConvolutionDsp::Matrix makeClassic (double rate, const Settings& settings = {}, bool ambience = true,
                                           std::uint64_t seed = Classic::seed)
{
    const bool room = settings.ambienceDb > ambienceOffDb;
    const double size = std::clamp (settings.size, minSize, maxSize);
    const double roomGain = std::pow (10.0, settings.ambienceDb / 20.0);
    const double seconds = responseSeconds (settings);
    const int n = std::max (1, (int) std::lround (seconds * rate));
    std::vector<float> d, c;
    crossfeedPaths (rate, n, d, c);

    ConvolutionDsp::Matrix m;
    for (auto& row : m)
        for (auto& h : row)
            h.assign ((size_t) n, 0.0f);

    // Speaker s, ear e: the same side gets D, the other C; a reflection from the other side swaps them
    const auto add = [&] (double gainSame, double gainOpposite, int offset, bool swap)
    {
        for (int s = 0; s < 2; ++s)
            for (int e = 0; e < 2; ++e)
            {
                const bool sameSide = (s == e) != swap;
                const auto& h = sameSide ? d : c;
                const double g = (s == e) ? gainSame : gainOpposite;
                auto& out = m[(size_t) s][(size_t) e];
                for (int i = 0; i + offset < n; ++i)
                    out[(size_t) (i + offset)] += (float) (g * h[(size_t) i]);
            }
    };

    add (Classic::sameEarGain, Classic::oppositeEarGain, 0, false);
    if (! room)
        return m;

    for (const auto& r : Classic::reflections)
        add (r.gain * roomGain, r.gain * roomGain, (int) std::lround (r.seconds * size * rate), r.fromOtherSide);

    if (ambience)
    {
        // The table, with the settings: level, times, the treble's decay
        constexpr int numBands = (int) std::size (Classic::bands);
        std::array<Band, numBands> bands;
        for (int b = 0; b < numBands; ++b)
        {
            bands[(size_t) b] = Classic::bands[b];
            const double damp = dampingFactor (settings.damping, Classic::bands[b].hz);
            for (auto* env : { &bands[(size_t) b].sameEar, &bands[(size_t) b].oppositeEar })
            {
                env->levelDb += settings.ambienceDb;
                env->plateauSeconds *= size;
                env->rt60Seconds *= size * damp;
            }
        }

        auto amb = makeAmbience (bands.data(), numBands, Classic::topHz, seed, seconds);
        const int path[2][2] = { { 0, 1 }, { 2, 3 } };   // LL, LR, RL, RR
        for (int s = 0; s < 2; ++s)
            for (int e = 0; e < 2; ++e)
            {
                const auto& a = amb[(size_t) path[s][e]];
                const auto r = std::abs (rate - ambienceRate) < 1.0e-6 ? a
                             : ConvolutionDsp::resample (a, ambienceRate, rate, [] { return false; });
                auto& out = m[(size_t) s][(size_t) e];
                for (size_t i = 0; i < std::min (out.size(), r.size()); ++i)
                    out[i] += r[i];
            }
    }

    return m;
}

//==============================================================================
namespace Natural
{
/** A reflection: where it seems to come from (an image of a speaker in the walls), off how many
    walls, and which way it left the speaker. */
struct Image
{
    Point position;
    int bounces;
    Point leaving;   // unit, in the room
    std::array<int, numWalls> hits;   // bounces off each wall
    double consoleHz = 0.0;           // off the console: below this frequency, the console too small to reflect it whole
    double shadeHz[2] { 0.0, 0.0 };   // through the console, leaving and arriving: above these, the console in its way
};

/** The console: a top this wide and deep, its near edge this far in front of the ears and this
    far below them, rising this steeply away from the listener (a large console's work surface). A
    reflector this small sends back only what's short enough against it: above its limiting
    frequency all of it, below it falling 6 dB an octave (Rindel, "Attenuation of sound reflections
    due to diffraction", Nordic Acoustical Meeting 1986). Its faders, knobs and gear scatter much of
    what reaches it: the walls' scattering curve, half at mid frequencies (the middle of what room
    acoustics programs give irregular surfaces), and what's left reflects off a hard top. */
constexpr double consoleWidth = 2.0, consoleDepth = 0.9, consoleInFront = 0.25, consoleBelowEars = 0.4, consoleSlopeDegrees = 10.0;
constexpr double consoleReflection = 0.8, consoleScatteringAt707Hz = 0.5;

/** How much the console's top scatters at a frequency (the walls' curve, placed by its value at 707 Hz). */
inline double consoleScattering (double hz) noexcept
{
    return scattering (1.0 - consoleScatteringAt707Hz / maxScattering, hz);
}

/** The console's top: a corner point (the near edge's middle), its two directions (across, and
    away from the listener, rising) and its normal (up, tilted toward the listener). */
struct ConsoleTop
{
    Point corner, across { 1.0, 0.0, 0.0 }, away, normal;

    explicit ConsoleTop (const Layout& l) noexcept
    {
        const double t = consoleSlopeDegrees * pi / 180.0;
        corner = { 0.5 * l.width, l.listener.y - consoleInFront, l.listener.z - consoleBelowEars };
        away = { 0.0, -std::cos (t), std::sin (t) };
        normal = { 0.0, std::sin (t), std::cos (t) };
    }

    bool contains (const Point& p) const noexcept
    {
        const auto q = p - corner;
        const double a = q.dot (away);
        return std::abs (q.dot (across)) <= 0.5 * consoleWidth && a >= 0.0 && a <= consoleDepth;
    }

    /** Along a ray from a point, how far to the top, or 0 if it misses it. */
    double hit (const Point& from, const Point& direction) const noexcept
    {
        const double along = direction.dot (normal);
        if (std::abs (along) < 1.0e-9)
            return 0.0;
        const double d = (corner - from).dot (normal) / along;
        return d > 0.0 && contains (from + direction * d) ? d : 0.0;
    }

    /** The reflector's limiting frequency: the paths to it and from it, and the cosine of the angle from its normal. */
    static double limitHz (double a1, double a2, double cosine) noexcept
    {
        const double a = 2.0 * a1 * a2 / (a1 + a2);
        return speedOfSound * a / (2.0 * consoleWidth * consoleDepth * std::max (0.05, cosine));
    }
};

/** The speaker's reflection off the console's top to the listener, if it meets the top. */
inline bool consoleImage (const Layout& l, const Point& speaker, Image& out) noexcept
{
    const ConsoleTop top (l);
    const double height = (speaker - top.corner).dot (top.normal);
    if (height <= 0.0 || (l.listener - top.corner).dot (top.normal) <= 0.0)
        return false;
    const Point image = speaker - top.normal * (2.0 * height);
    const Point toward = l.listener - image;
    const double reach = toward.length();
    const double d = top.hit (image, toward * (1.0 / reach));
    if (d <= 0.0 || d >= reach)
        return false;
    const Point at = image + toward * (d / reach);   // where it meets the top

    const double a1 = (at - speaker).length(), a2 = (l.listener - at).length();
    out = Image { image, 0, (at - speaker) * (1.0 / a1), {} };
    out.consoleHz = ConsoleTop::limitHz (a1, a2, height / a1);
    return true;
}

/** Where a reflection's path leaves the speaker, and where it arrives at the listener, it may pass
    through the console. What the console lets by is, by Babinet's principle, what it doesn't
    reflect: below its limiting frequency all of it, above it falling 6 dB an octave. The paths'
    middles aren't followed. */
inline void shadeByConsole (const Layout& l, const Point& speaker, Image& image) noexcept
{
    const ConsoleTop top (l);
    const double r = (image.position - l.listener).length();
    if (const double a1 = top.hit (speaker, image.leaving); a1 > 0.0 && a1 < r)
        image.shadeHz[0] = ConsoleTop::limitHz (a1, r - a1, std::abs (image.leaving.dot (top.normal)));
    const auto back = (image.position - l.listener) * (1.0 / r);
    if (const double a2 = top.hit (l.listener, back); a2 > 0.0 && a2 < r)
        image.shadeHz[1] = ConsoleTop::limitHz (r - a2, a2, std::abs (back.dot (top.normal)));
}

/** Calls f (image) for each image of the speaker with 1 to maxOrder bounces (maxOrder < 0: any)
    within reach of the listener. With flushFront, the speaker is flush in the front wall: a path
    that meets that wall first is the speaker's own sound off the wall around it, which is part of
    the speaker (it's what makes its sound twice as strong as in free air, its direct sound too, and
    that is set flat), so it's left out; every other image stands for both. */
template <typename F>
inline void forEachImage (const Layout& l, const Point& speaker, int maxOrder, double reach, bool flushFront, F&& f)
{
    const int mx = (int) std::ceil (reach / (2.0 * l.width)) + 1;
    const int my = (int) std::ceil (reach / (2.0 * l.length)) + 1;
    const int mz = (int) std::ceil (reach / (2.0 * l.height)) + 1;
    const double limit2 = reach * reach;

    // Along one axis, image i of parity p meets the low wall and the high one this often
    const auto low = [] (int p, int i) { return p == 1 ? (i <= 0 ? 1 - i : i - 1) : std::abs (i); };
    const auto high = [] (int p, int i) { return p == 1 ? (i <= 0 ? -i : i) : std::abs (i); };

    for (int px = 0; px < 2; ++px)
        for (int ix = -mx; ix <= mx; ++ix)
        {
            const int nx = std::abs (ix - px) + std::abs (ix);
            const double x = (1 - 2 * px) * speaker.x + 2.0 * ix * l.width - l.listener.x;
            if (x * x > limit2 || (maxOrder >= 0 && nx > maxOrder))
                continue;
            for (int py = 0; py < 2; ++py)
                for (int iy = -my; iy <= my; ++iy)
                {
                    const int ny = std::abs (iy - py) + std::abs (iy);
                    const double y = (1 - 2 * py) * speaker.y + 2.0 * iy * l.length - l.listener.y;
                    if (x * x + y * y > limit2 || (maxOrder >= 0 && nx + ny > maxOrder))
                        continue;
                    if (flushFront && (py == 1 ? iy <= 0 : iy > 0))   // the front wall first
                        continue;
                    for (int pz = 0; pz < 2; ++pz)
                        for (int iz = -mz; iz <= mz; ++iz)
                        {
                            const int nz = std::abs (iz - pz) + std::abs (iz);
                            const int n = nx + ny + nz;
                            const double z = (1 - 2 * pz) * speaker.z + 2.0 * iz * l.height - l.listener.z;
                            if (n == 0 || x * x + y * y + z * z > limit2 || (maxOrder >= 0 && n > maxOrder))
                                continue;

                            // It arrives along -(x, y, z); each bounce off a wall flipped that axis on the way
                            const double r = std::sqrt (x * x + y * y + z * z);
                            const Point leaving { (nx % 2 ? x : -x) / r, (ny % 2 ? y : -y) / r, (nz % 2 ? z : -z) / r };
                            f (Image { l.listener + Point { x, y, z }, n, leaving,
                                       { low (px, ix), high (px, ix), low (py, iy), high (py, iy), low (pz, iz), high (pz, iz) } });
                        }
                }
        }
}

/** The room's parts, to make some only (for the tests and the tools). */
enum Parts { earlyPart = 1, bassPart = 2, tailPart = 4, allParts = 7 };

/** The room's four paths at ambienceRate (LL, LR, RL, RR), without the direct sound, n samples. Stopped
    on the way, what it returns isn't the room. */
inline std::array<std::vector<float>, 4> makeRoom (const Settings& settings, const Layout& l, double seconds, std::uint64_t noiseSeed,
                                                   int parts = allParts, const ShouldStop& shouldStop = {})
{
    const int n = (int) std::lround (seconds * ambienceRate);
    const double roomGain = std::pow (10.0, settings.ambienceDb / 20.0);
    const auto keptAt = [&settings] (double hz) { return 1.0 - scattering (settings.reflections, hz); };
    const double headSize = std::clamp (settings.headSize, Head::minSize, Head::maxSize);
    const double pinnaSize = std::clamp (settings.pinnaSize, Head::minSize, Head::maxSize);
    const auto direct = Head::directSound (l, settings, ambienceRate, 15);
    const auto reference = [&direct] (double hz) { return std::exp (Head::logAt (direct.logReference, ambienceRate, hz)); };
    const Point axis[2] = { (l.listener - l.speakers[0]) * (1.0 / l.distance), (l.listener - l.speakers[1]) * (1.0 / l.distance) };
    const double schroeder = schroederHz (l, settings.treatment);

    // The direct sound reaches its own ear at time 0
    double start[2];
    for (int s = 0; s < 2; ++s)
    {
        double h[Head::numHarmonics];
        Head::harmonics (HeadData::itdOrder, Head::toward (l.listener, l.speakers[s]), h);
        start[s] = (l.speakers[s] - l.listener).length() / speedOfSound + Head::earDelay (s, Head::leftLead (h, headSize));
    }

    std::array<std::vector<float>, 4> out;
    for (auto& o : out)
        o.assign ((size_t) n, 0.0f);

    //==========================================================================
    // The first reflections, above the Schroeder frequency, through the head model
    double firstArrival = 1.0e9, lastEarly = 0.0;
    std::vector<Image> early[2];
    for (int s = 0; s < 2; ++s)
        forEachImage (l, l.speakers[s], earlyOrder, speedOfSound * seconds, flush (settings.monitors), [&] (const Image& image)
        {
            early[s].push_back (image);
            const double t = (image.position - l.listener).length() / speedOfSound - start[s];
            firstArrival = std::min (firstArrival, t);
            lastEarly = std::max (lastEarly, t);
        });
    if (settings.console)
        for (int s = 0; s < 2; ++s)
        {
            for (auto& image : early[s])
                shadeByConsole (l, l.speakers[s], image);
            if (Image image {}; consoleImage (l, l.speakers[s], image))
                early[s].push_back (image);
        }

    if ((parts & earlyPart) != 0)
    {
        constexpr double guard = 0.04;
        int log2k = 1;
        while ((1 << log2k) < (int) ((lastEarly + 3.0 * guard) * ambienceRate))
            ++log2k;
        const int k = 1 << log2k, bins = k / 2;
        ConvolutionDsp::Fft fft (log2k);

        std::vector<std::complex<double>> head ((size_t) bins);   // the head's reference, and the speaker's roll-off
        std::vector<double> share ((size_t) bins), logKept ((size_t) bins), order ((size_t) bins), air ((size_t) bins), hz ((size_t) bins);
        std::array<std::vector<double>, numWalls> logBounce;   // each wall's reflection, in level
        for (auto& w : logBounce)
            w.resize ((size_t) bins);
        for (int i = 1; i < bins; ++i)
        {
            const double f = (double) i * ambienceRate / k;
            hz[(size_t) i] = f;
            head[(size_t) i] = reference (f) * rollOff (settings.monitors, f);
            share[(size_t) i] = (1.0 - bassShare (schroeder, f)) * topShare (f);
            for (int w = 0; w < numWalls; ++w)
                logBounce[(size_t) w][(size_t) i] = 0.5 * std::log (1.0 - std::clamp (l.absorption (w, settings.treatment, f), 0.0, 0.99));
            logKept[(size_t) i] = 0.5 * std::log (keptAt (f));
            order[(size_t) i] = patternOrder (settings.monitors, f);
            air[(size_t) i] = 0.5 * fromTable (airAttenuation, f);
        }

        // Each reflection at each ear: its direction's response, minimum phase, made on a coarser
        // transform (its levels are smooth), then read between that one's bins
        constexpr int earLog2k = 11;
        const int earK = 1 << earLog2k, earBins = earK / 2;
        ConvolutionDsp::Fft earFft (earLog2k);
        std::vector<double> earPosition ((size_t) earBins + 1), earLogs ((size_t) earBins + 1);
        for (int i = 0; i <= earBins; ++i)
            earPosition[(size_t) i] = Head::bandPosition ((double) i * ambienceRate / earK, pinnaSize);

        std::vector<float> re ((size_t) bins), im ((size_t) bins), time ((size_t) k);
        for (int s = 0; s < 2; ++s)
            for (int e = 0; e < 2; ++e)
            {
                std::vector<std::complex<double>> sum ((size_t) bins);
                for (const auto& image : early[s])
                {
                    const Point arriving = image.position - l.listener;
                    const double r = arriving.length();
                    const auto toward = Head::toward (l.listener, image.position);
                    double h[Head::numHarmonics], db[HeadData::numBands];
                    Head::harmonics (HeadData::shOrder, toward, h);
                    Head::levels (e, h, HeadData::shOrder, db);
                    for (int i = 0; i <= earBins; ++i)
                        earLogs[(size_t) i] = 2.302585092994046 / 20.0 * Head::atPosition (db, earPosition[(size_t) i]);
                    const auto ear = Head::minimumPhase (earFft, earLogs);
                    const double t = r / speedOfSound - (e == 0 ? 0.5 : -0.5) * Head::leftLead (h, headSize) - start[s];
                    const double cosine = image.leaving.dot (axis[s]);
                    const double spread = l.distance / r;

                    for (int i = 1; i < bins; ++i)
                    {
                        const double directivity = pattern (order[(size_t) i], cosine);
                        double walls = image.bounces * logKept[(size_t) i];
                        for (int w = 0; w < numWalls; ++w)
                            if (image.hits[(size_t) w] != 0)
                                walls += image.hits[(size_t) w] * logBounce[(size_t) w][(size_t) i];
                        const double level = spread * directivity * share[(size_t) i]
                                           * std::exp (walls - air[(size_t) i] * (r - l.distance));
                        auto v = level * head[(size_t) i] * std::exp (Head::logAt (ear, ambienceRate, hz[(size_t) i]))
                               * std::polar (1.0, -2.0 * pi * hz[(size_t) i] * t);
                        if (image.consoleHz > 0.0)
                        {
                            const std::complex<double> jf (0.0, hz[(size_t) i] / image.consoleHz);
                            v *= consoleReflection * std::sqrt (1.0 - consoleScattering (hz[(size_t) i])) * jf / (1.0 + jf);
                        }
                        for (double shade : image.shadeHz)
                            if (shade > 0.0)
                                v /= 1.0 + std::complex<double> (0.0, hz[(size_t) i] / shade);
                        sum[(size_t) i] += v;
                    }
                }

                // To the packed format: a spectrum X gives k x back through the inverse
                re[0] = im[0] = 0.0f;
                for (int i = 1; i < bins; ++i)
                {
                    re[(size_t) i] = (float) (sum[(size_t) i].real() * roomGain / k);
                    im[(size_t) i] = (float) (sum[(size_t) i].imag() * roomGain / k);
                }
                fft.inverse (re.data(), im.data(), time.data());

                // What's past k - guard is the start's ringing, wrapped around: left out
                auto& o = out[(size_t) (2 * s + e)];
                const int keep = std::min (n, k - (int) (guard * ambienceRate));
                for (int i = 0; i < keep; ++i)
                    o[(size_t) i] += time[(size_t) i];
            }
    }

    //==========================================================================
    // The bass: every reflection to the end, at the two ear points, a few bands with their own walls,
    // all of them clear: below the Schroeder frequency walls scatter nothing, and above it this
    // fades out
    const auto bassMask = [] (int b, double f)   // amplitude masks that add up to 1
    {
        if (f <= 0.0)
            return b == 0 ? 1.0 : 0.0;
        const double lf = std::log2 (f), here = std::log2 (bassBandHz[b]);
        if (lf < here)
        {
            if (b == 0)
                return 1.0;
            const double below = std::log2 (bassBandHz[b - 1]);
            const double x = std::sin (0.5 * pi * std::clamp ((lf - below) / (here - below), 0.0, 1.0));
            return x * x;
        }
        if (b + 1 == numBassBands)
            return 1.0;
        const double x = std::cos (0.5 * pi * std::clamp ((lf - here) / (std::log2 (bassBandHz[b + 1]) - here), 0.0, 1.0));
        return x * x;
    };
    if ((parts & bassPart) != 0)
    {
        constexpr int numBands = numBassBands;
        const auto& bandHz = bassBandHz;
        constexpr int pre = 16, halfWidth = 8;
        constexpr double guard = 0.1;
        const int length = (int) std::ceil (seconds * bassRate) + 1;
        int log2k = 1;
        while ((1 << log2k) < length + pre + (int) (guard * bassRate))
            ++log2k;
        const int k = 1 << log2k, bins = k / 2;

        const auto& bassHead = Head::BassHead::get();

        double bounce[numWalls][numBands], orders[numBands];
        for (int b = 0; b < numBands; ++b)
        {
            for (int w = 0; w < numWalls; ++w)
                bounce[w][b] = std::sqrt (1.0 - std::clamp (l.absorption (w, settings.treatment, bandHz[b]), 0.0, 0.99));
            orders[b] = patternOrder (settings.monitors, bandHz[b]);
        }
        // Each image's impulse: a Kaiser-windowed sinc
        const auto kaiser = [] (double x)
        {
            const auto i0 = [] (double v)
            {
                double sum = 1.0, term = 1.0;
                for (int j = 1; j < 30; ++j)
                {
                    term *= (v / (2.0 * j)) * (v / (2.0 * j));
                    sum += term;
                }
                return sum;
            };
            constexpr double beta = 8.0;
            return x * x < 1.0 ? i0 (beta * std::sqrt (1.0 - x * x)) / i0 (beta) : 0.0;
        };
        constexpr int tableSteps = 256;
        std::vector<double> kernel ((size_t) (halfWidth * tableSteps + 2));
        for (size_t j = 0; j < kernel.size(); ++j)
        {
            const double x = (double) j / tableSteps;
            kernel[j] = 0.9 * sinc (0.9 * pi * x) * kaiser (x / halfWidth);
        }

        // Each path's, the bands side by side
        std::vector<std::vector<double>> buffers (4, std::vector<double> ((size_t) (k * numBands), 0.0));

        // A bare room's many reflections take a while: the speakers' at the same time
        const auto addSpeaker = [&] (int s)
        {
            std::array<std::vector<std::array<double, numBands>>, numWalls> wallPowers;   // each wall's, n bounces
            int untilAsked = 0;
            bool stopped = false;

            const auto addImage = [&] (const Image& image)
            {
                if (stopped)
                    return;
                if (++untilAsked >= 4096)
                {
                    untilAsked = 0;
                    stopped = shouldStop && shouldStop();
                }

                // Where it comes from: its delay to each ear, and each ear's level in each band
                const auto head = bassHead.at (Head::toward (l.listener, image.position));
                const double lead = headSize * head.lead;

                const double logToward = std::log (std::max (1.0e-300, 0.5 * (1.0 + image.leaving.dot (axis[s]))));
                double gains[numBands];
                for (int b = 0; b < numBands; ++b)
                    gains[b] = std::exp (orders[b] * logToward);   // the speaker's pattern
                for (int w = 0; w < numWalls; ++w)
                {
                    const int hits = image.hits[(size_t) w];
                    if (hits == 0)
                        continue;
                    auto& powers = wallPowers[(size_t) w];
                    while ((int) powers.size() <= hits)
                    {
                        std::array<double, numBands> next {};
                        for (int b = 0; b < numBands; ++b)
                            next[(size_t) b] = powers.empty() ? 1.0 : powers.back()[(size_t) b] * bounce[w][b];
                        powers.push_back (next);
                    }
                    for (int b = 0; b < numBands; ++b)
                        gains[b] *= powers[(size_t) hits][(size_t) b];
                }

                // The console, as in the first reflections, by its magnitude in each band
                if (image.consoleHz > 0.0)
                    for (int b = 0; b < numBands; ++b)
                    {
                        const double x = bandHz[b] / image.consoleHz;
                        gains[b] *= consoleReflection * std::sqrt ((1.0 - consoleScattering (bandHz[b])) * x * x / (1.0 + x * x));
                    }
                if (settings.console)
                {
                    Image shaded = image;
                    shadeByConsole (l, l.speakers[s], shaded);
                    for (double shade : shaded.shadeHz)
                        if (shade > 0.0)
                            for (int b = 0; b < numBands; ++b)
                                gains[b] /= std::sqrt (1.0 + (bandHz[b] / shade) * (bandHz[b] / shade));
                }

                const double r = (image.position - l.listener).length();
                for (int e = 0; e < 2; ++e)
                {
                    const double t = r / speedOfSound + Head::earDelay (e, lead) - start[s];
                    if (t < 0.0 || t >= seconds)
                        continue;
                    const double at = t * bassRate + pre;
                    const int centre = (int) std::floor (at);
                    const double spread = l.distance / r;
                    double heard[numBands];
                    for (int b = 0; b < numBands; ++b)
                        heard[b] = gains[b] * head.gains[e][b];
                    auto* buffer = buffers[(size_t) (2 * s + e)].data();
                    for (int j = centre - halfWidth + 1; j <= centre + halfWidth; ++j)
                    {
                        const double x = std::abs ((double) j - at) * tableSteps;
                        const size_t m = (size_t) x;
                        if (m + 1 >= kernel.size() || j < 0 || j >= k)
                            continue;
                        const double h = spread * (kernel[m] + (x - (double) m) * (kernel[m + 1] - kernel[m]));
                        auto* at0 = buffer + j * numBands;
                        for (int b = 0; b < numBands; ++b)
                            at0[b] += h * heard[b];
                    }
                }
            };
            forEachImage (l, l.speakers[s], -1, speedOfSound * (seconds + start[s] + 0.001), flush (settings.monitors), addImage);
            if (Image image {}; settings.console && consoleImage (l, l.speakers[s], image))
                addImage (image);
        };
        auto right = std::async (std::launch::async, addSpeaker, 1);
        addSpeaker (0);
        right.get();
        if (shouldStop && shouldStop())
            return out;

        ConvolutionDsp::Fft fft (log2k);
        std::vector<float> time ((size_t) k), re ((size_t) bins), im ((size_t) bins), accRe ((size_t) bins), accIm ((size_t) bins);
        for (int p = 0; p < 4; ++p)
        {
            std::fill (accRe.begin(), accRe.end(), 0.0f);
            std::fill (accIm.begin(), accIm.end(), 0.0f);
            for (int b = 0; b < numBands; ++b)
            {
                const auto& buffer = buffers[(size_t) p];
                for (int i = 0; i < k; ++i)
                    time[(size_t) i] = (float) buffer[(size_t) (i * numBands + b)];
                fft.forward (time.data(), re.data(), im.data());

                // The band, below the crossover's top, through the head's reference and the speaker's roll-off
                for (int i = 1; i < bins; ++i)
                {
                    const double f = (double) i * bassRate / k;
                    const auto h = bassMask (b, f) * bassShare (schroeder, f) * reference (f) * rollOff (settings.monitors, f);
                    const std::complex<double> v (re[(size_t) i], im[(size_t) i]);
                    const auto y = v * h;
                    accRe[(size_t) i] += (float) y.real();
                    accIm[(size_t) i] += (float) y.imag();
                }
            }
            accRe[0] = accIm[0] = 0.0f;
            fft.inverse (accRe.data(), accIm.data(), time.data());

            // forward then inverse scales by 2k; from time 0 on
            std::vector<float> bass ((size_t) length);
            for (int i = 0; i < length; ++i)
                bass[(size_t) i] = time[(size_t) (i + pre)] * (float) (roomGain / (2.0 * k));
            auto up = ConvolutionDsp::resample (bass, bassRate, ambienceRate);
            up.resize ((size_t) n, 0.0f);
            for (int i = 0; i < n; ++i)
                out[(size_t) p][(size_t) i] += up[(size_t) i];
        }

    }

    //==========================================================================
    // The diffuse tail. Above the crossover: level from the room's critical distance, less what the
    // first bounce absorbs before the sound is part of the room's (Vorlander, Acustica 81, 1995), and
    // through the speaker's bass roll-off; decay from Eyring, the ears as alike as a diffuse field's,
    // the two speakers' paths mirror images of each other as far as the room and the listener are
    // symmetric, rising in from the first reflection to the last of the early ones, and ahead of
    // that as the walls scatter what the early reflections lose. Below the crossover, nothing: the
    // bass's reflections carry it all.
    if ((parts & tailPart) != 0)
    {
        constexpr int numBands = (int) std::size (Classic::bands);
        const double bouncesPerSecond = speedOfSound * l.surface() / (4.0 * l.volume());

        {
            std::array<Band, numBands> bands;
            bool any = false;

            for (int b = 0; b < numBands; ++b)
            {
                const double hz = Classic::bands[b].hz;
                auto& band = bands[(size_t) b];
                band.hz = hz;

                const double rt = reverbTime (l, settings.treatment, hz);
                const double area = 0.161 * l.volume() / rt;
                const double reverberant = 16.0 * pi * l.distance * l.distance / (directivityFactor (settings.monitors, hz) * area)
                                         * std::norm (rollOff (settings.monitors, hz))
                                         * (1.0 - std::clamp (l.meanAbsorption (settings.treatment, hz), 0.0, 0.99));   // the first bounce's loss

                // The head: a diffuse field's power at each ear is 1 (through the head's reference);
                // the coherences, averaged over the band
                double ears = 0.0, mirrored = 0.0;
                constexpr int points = 16;
                for (int j = 0; j < points; ++j)
                {
                    const double f = hz * std::pow (2.0, ((j + 0.5) / points - 0.5) / 3.0);
                    ears += Head::diffuseCoherence (f, headSize) / points;
                    mirrored += mirrorCoherence (f) / points;
                }
                const double share = 1.0 - bassShare (schroeder, hz) * bassShare (schroeder, hz);
                const double scattered = scattering (settings.reflections, hz);

                const double decay = 3.0 * std::log (10.0) * 2.0 / rt;   // energy, per second
                const double perMs = reverberant * std::norm (reference (hz)) * share * decay * 1.0e-3
                                   * std::exp (-decay * l.distance / speedOfSound);

                Envelope env;
                env.levelDb = perMs > 0.0 ? 10.0 * std::log10 (perMs) + settings.ambienceDb : silentDb;
                env.plateauSeconds = 0.0;
                env.rt60Seconds = rt;
                env.fadeInStartSeconds = firstArrival;
                env.fadeInEndSeconds = std::max (lastEarly, firstArrival + 0.01);
                env.scattering = scattered;
                env.bouncesPerSecond = bouncesPerSecond;
                band.sameEar = band.oppositeEar = env;
                any = any || env.levelDb > silentDb;

                // Each speaker's two paths alike by ears; the other speaker's its mirror image, alike by
                // mirrored: RR = mirrored LL + the rest, RL = mirrored LR + the rest
                const double c[6] = { ears, mirrored * ears, mirrored, mirrored, mirrored * ears, ears };
                std::copy (std::begin (c), std::end (c), band.correlation);
            }

            if (any)
            {
                const auto tail = makeAmbience (bands.data(), numBands, Classic::topHz, noiseSeed, seconds);
                for (int p = 0; p < 4; ++p)
                    for (int i = 0; i < n; ++i)
                        out[(size_t) p][(size_t) i] += tail[(size_t) p][(size_t) i];
            }
        }
    }

    // The end fades out
    const int fade = std::min (n, (int) std::lround (endFadeSeconds * ambienceRate));
    for (auto& o : out)
        for (int i = 0; i < fade; ++i)
            o[(size_t) (n - fade + i)] *= (float) (0.5 * (1.0 + std::cos (pi * (double) (i + 1) / (double) (fade + 1))));

    return out;
}
} // namespace Natural

namespace Natural
{
/** Room EQ, as a room correction does it: a centered sound's response at the ear (both speakers),
    smoothed over a sixth of an octave, brought toward its direct sound's by amount (0 to 1), from
    20 to 250 Hz, fading out by 10 Hz and by 500 Hz, cutting at most 12 dB and boosting at most 6;
    minimum phase, on all four paths. */
constexpr double roomEqTopHz = 250.0, roomEqMaxCutDb = 12.0, roomEqMaxBoostDb = 6.0;

inline void correctRoom (ConvolutionDsp::Matrix& m, double rate, double amount, const std::vector<float>& centeredDirect)
{
    const int n = (int) m[0][0].size();
    int log2k = 4;
    while ((1 << log2k) < 2 * n)
        ++log2k;
    const int k = 1 << log2k, bins = k / 2;
    ConvolutionDsp::Fft fft (log2k);
    std::vector<float> t ((size_t) k), re ((size_t) bins), im ((size_t) bins);

    const auto smoothedPower = [&] (const std::vector<float>& x)
    {
        std::fill (t.begin(), t.end(), 0.0f);
        std::copy (x.begin(), x.begin() + std::min ((int) x.size(), k), t.begin());
        fft.forward (t.data(), re.data(), im.data());
        std::vector<double> sums ((size_t) bins + 2, 0.0);
        for (int i = 0; i <= bins; ++i)
        {
            const double p = i == 0 ? (double) re[0] * re[0] : i == bins ? (double) im[0] * im[0]
                                    : (double) re[(size_t) i] * re[(size_t) i] + (double) im[(size_t) i] * im[(size_t) i];
            sums[(size_t) i + 1] = sums[(size_t) i] + p;
        }
        std::vector<double> out ((size_t) bins + 1);
        for (int i = 0; i <= bins; ++i)
        {
            const int lo = std::max (0, (int) std::floor (i * std::pow (2.0, -1.0 / 12.0)));
            const int hi = std::min (bins, std::max (lo, (int) std::ceil (i * std::pow (2.0, 1.0 / 12.0))));
            out[(size_t) i] = (sums[(size_t) hi + 1] - sums[(size_t) lo]) / (hi - lo + 1);
        }
        return out;
    };
    std::vector<float> centered ((size_t) n);
    for (int i = 0; i < n; ++i)
        centered[(size_t) i] = m[0][0][(size_t) i] + m[1][0][(size_t) i];
    const auto whole = smoothedPower (centered), direct = smoothedPower (centeredDirect);

    std::vector<double> logs ((size_t) bins + 1, 0.0);
    for (int i = 1; i <= bins; ++i)
    {
        const double hz = (double) i * rate / k;
        double share = 0.0;
        if (hz > 10.0 && hz < 2.0 * roomEqTopHz)
        {
            const double below = std::cos (0.5 * pi * std::clamp (std::log2 (20.0 / hz), 0.0, 1.0));
            const double above = std::cos (0.5 * pi * std::clamp (std::log2 (hz / roomEqTopHz), 0.0, 1.0));
            share = below * below * above * above;
        }
        if (share <= 0.0 || whole[(size_t) i] <= 0.0 || direct[(size_t) i] <= 0.0)
            continue;
        const double db = std::clamp (amount * 10.0 * std::log10 (direct[(size_t) i] / whole[(size_t) i]), -roomEqMaxCutDb, roomEqMaxBoostDb);
        logs[(size_t) i] = share * db * 2.302585092994046 / 20.0;
    }
    const auto eq = Head::minimumPhase (fft, logs);

    for (auto& row : m)
        for (auto& path : row)
        {
            std::fill (t.begin(), t.end(), 0.0f);
            std::copy (path.begin(), path.end(), t.begin());
            fft.forward (t.data(), re.data(), im.data());   // twice the spectrum
            re[0] *= (float) std::exp (eq[0].real());
            im[0] *= (float) std::exp (eq[(size_t) bins].real());
            for (int i = 1; i < bins; ++i)
            {
                const auto y = std::complex<double> (re[(size_t) i], im[(size_t) i]) * std::exp (eq[(size_t) i]);
                re[(size_t) i] = (float) y.real();
                im[(size_t) i] = (float) y.imag();
            }
            fft.inverse (re.data(), im.data(), t.data());
            for (int i = 0; i < n; ++i)
                path[(size_t) i] = t[(size_t) i] / (float) (2 * k);
        }
}
} // namespace Natural

/** Natural's four impulse responses at a rate, for ConvolutionDsp::Engine: ir[speaker][ear]. With
    room false, only the direct sound (for the tests). */
inline ConvolutionDsp::Matrix makeNatural (double rate, const Settings& settings, bool room = true,
                                           std::uint64_t seed = Natural::seed, int parts = Natural::allParts,
                                           const ShouldStop& shouldStop = {})
{
    const auto l = Natural::layout (settings);
    const double seconds = responseSeconds (settings);
    const int n = std::max (1, (int) std::lround (seconds * rate));

    // The direct sound, through the head, on bins about 10 Hz apart
    int log2k = 12;
    while ((1 << log2k) < (int) (0.1 * rate))
        ++log2k;
    const int k = 1 << log2k, bins = k / 2;
    const auto direct = Natural::Head::directSound (l, settings, rate, log2k);
    ConvolutionDsp::Fft fft (log2k);
    const auto toTime = [&] (const std::vector<std::complex<double>>& x)
    {
        std::vector<float> re ((size_t) bins), im ((size_t) bins), t ((size_t) k);
        re[0] = (float) (x[0].real() / k);
        im[0] = (float) (x[(size_t) bins].real() / k);
        for (int i = 1; i < bins; ++i)
        {
            re[(size_t) i] = (float) (x[(size_t) i].real() / k);
            im[(size_t) i] = (float) (x[(size_t) i].imag() / k);
        }
        fft.inverse (re.data(), im.data(), t.data());
        t.resize ((size_t) std::min (n, bins));   // what's past half way is the far ear's delay ringing ahead, wrapped round
        t.resize ((size_t) n, 0.0f);
        return t;
    };
    ConvolutionDsp::Matrix m;
    for (int s = 0; s < 2; ++s)
        for (int e = 0; e < 2; ++e)
            m[(size_t) s][(size_t) e] = toTime (direct.paths[s][e]);

    if (! room || settings.ambienceDb <= ambienceOffDb)
        return m;

    std::vector<float> centered ((size_t) n);   // the direct sound of a centered source, at the left ear
    for (int i = 0; i < n; ++i)
        centered[(size_t) i] = m[0][0][(size_t) i] + m[1][0][(size_t) i];

    const auto r = Natural::makeRoom (settings, l, seconds, seed, parts, shouldStop);
    if (shouldStop && shouldStop())
        return {};
    for (int s = 0; s < 2; ++s)
        for (int e = 0; e < 2; ++e)
        {
            const auto& a = r[(size_t) (2 * s + e)];
            const auto at = std::abs (rate - ambienceRate) < 1.0e-6 ? a : ConvolutionDsp::resample (a, ambienceRate, rate);
            auto& out = m[(size_t) s][(size_t) e];
            for (size_t i = 0; i < std::min (out.size(), at.size()); ++i)
                out[i] += at[i];
        }

    if (settings.roomEq > 0.0)
        Natural::correctRoom (m, rate, std::clamp (settings.roomEq, 0.0, 1.0), centered);
    return m;
}

/** The gain for the speakers' distance: 1 with Hold Level (and in Classic, which has no distance).
    Without, a real speaker's: 6 dB down for each doubling, 1 at the distance its kind is usually listened
    to from. The distance is the one the room allows, which may be less than set. */
inline double outputGain (const Settings& settings)
{
    if (settings.model != Model::natural || settings.holdLevel)
        return 1.0;
    return defaultDistanceMeters[(int) settings.monitors] / Natural::layout (settings).distance;
}

/** The model's four impulse responses at a rate, before outputGain: a few tens of ms for most rooms, but
    seconds for a bare one. Empty if shouldStop said to. */
inline ConvolutionDsp::Matrix makeResponses (double rate, const Settings& settings, const ShouldStop& shouldStop = {})
{
    return settings.model == Model::natural ? makeNatural (rate, settings, true, Natural::seed, Natural::allParts, shouldStop)
                                            : makeClassic (rate, settings);
}

inline void applyGain (ConvolutionDsp::Matrix& responses, double gain)
{
    for (auto& row : responses)
        for (auto& path : row)
            for (auto& v : path)
                v = (float) (v * gain);
}

/** The responses' envelope for the window's picture: a sound from both speakers at each ear, in equal
    slices over a round number of seconds, against the loudest (1); and how bright each slice is, 0 to 1. */
struct Tail
{
    double seconds = 0.0;   // 0: none yet
    std::vector<float> left, right, bright;
};

inline Tail previewTail (const ConvolutionDsp::Matrix& responses, double rate, int points)
{
    // As dull as a guitar, as the ear would weigh it
    const double pole = std::exp (-2.0 * pi * 600.0 / rate);
    std::array<std::vector<double>, 2> ears;
    for (size_t ear = 0; ear < 2; ++ear)
    {
        const auto& a = responses[0][ear];
        const auto& b = responses[1][ear];
        auto& x = ears[ear];
        x.assign (std::max (a.size(), b.size()), 0.0);
        double dull = 0.0;
        for (size_t n = 0; n < x.size(); ++n)
        {
            const double in = (n < a.size() ? (double) a[n] : 0.0) + (n < b.size() ? (double) b[n] : 0.0);
            dull = pole * dull + (1.0 - pole) * in;
            x[n] = dull;
        }
    }

    // The shortest round time that holds it down to 60 dB under its start
    const auto sliceLength = (size_t) std::max (1, (int) std::lround (0.003 * rate));
    double loudest = 0.0;
    size_t last = 0;
    std::vector<double> slices;
    for (size_t n = 0; n < std::max (ears[0].size(), ears[1].size()); ++n)
    {
        if (n % sliceLength == 0)
            slices.push_back (0.0);
        for (const auto& x : ears)
            if (n < x.size())
                slices.back() += x[n] * x[n];
    }
    for (auto v : slices)
        loudest = std::max (loudest, v);
    for (size_t k = 0; k < slices.size(); ++k)
        if (slices[k] > 1.0e-6 * loudest)
            last = k;

    Tail tail;
    if (loudest <= 0.0 || points <= 0)
        return tail;
    tail.seconds = 0.125;
    while (tail.seconds < 0.003 * (double) (last + 1) && tail.seconds < 8.0)
        tail.seconds *= 2.0;

    const auto count = (size_t) points;
    std::array<std::vector<double>, 3> sums;   // the ears' power, and both's slope
    for (auto& v : sums)
        v.assign (count, 0.0);
    const double perSample = (double) count / (tail.seconds * rate);
    for (size_t ear = 0; ear < 2; ++ear)
        for (size_t n = 1; n < ears[ear].size(); ++n)
        {
            const auto k = (size_t) ((double) n * perSample);
            if (k >= count)
                break;
            const double x = ears[ear][n], slope = x - ears[ear][n - 1];
            sums[ear][k] += x * x;
            sums[2][k] += slope * slope;
        }

    double top = 0.0, reference = 0.0;
    for (size_t k = 0; k < count; ++k)
        if (const double both = sums[0][k] + sums[1][k]; both > top)
        {
            top = both;
            reference = 0.5 * std::log2 (sums[2][k] / both + 1.0e-12);
        }
    for (size_t k = 0; k < count; ++k)
    {
        const double both = sums[0][k] + sums[1][k];
        tail.left.push_back ((float) std::sqrt (2.0 * sums[0][k] / top));
        tail.right.push_back ((float) std::sqrt (2.0 * sums[1][k] / top));
        const double octaves = both > 1.0e-9 * top ? 0.5 * std::log2 (sums[2][k] / both + 1.0e-12) - reference : -3.0;
        tail.bright.push_back ((float) std::clamp (0.75 + 0.25 * octaves, 0.0, 1.0));
    }
    return tail;
}

} // namespace SpeakerEmulationDsp
