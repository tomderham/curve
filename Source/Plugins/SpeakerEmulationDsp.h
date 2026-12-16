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
// The ambience is made at 96 kHz (it has nothing above 25 kHz) and resampled to the session's rate;
// the direct sound and the reflections are made at the session's rate.

#include "ConvolutionDsp.h"
#include "CrossfeedDsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace SpeakerEmulationDsp
{
constexpr double pi = 3.14159265358979323846;

/** How long the impulse responses are. */
constexpr double lengthSeconds = 0.256;

/** The last part of the ambience fades out over this long. */
constexpr double fadeSeconds = 0.005;

/** The rate the ambience is made at. */
constexpr double ambienceRate = 96000.0;

/** A band's envelope. level: the band's level at the start, in dB re a response of 1 for each
    millisecond of impulse response at that level. Then it holds for plateauSeconds and decays at
    rt60Seconds. */
struct Envelope { double levelDb, plateauSeconds, rt60Seconds; };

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
            // White noise of per-sample variance s2 has a power response of s2 * rate per second
            const double sigma = std::sqrt (std::pow (10.0, env.levelDb / 10.0) * 1000.0 / ambienceRate);
            const double decayPerSample = std::pow (10.0, -3.0 / (env.rt60Seconds * ambienceRate));
            const int plateau = (int) std::lround (env.plateauSeconds * ambienceRate);

            double g = sigma;
            for (int i = 0; i < n; ++i)
            {
                time[(size_t) i] = (float) (noise[p][(size_t) i] * g * fadeOut[(size_t) i]);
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

/** The direct sound's two paths at a rate: what the Headphone Crossfeed's Classic does to an impulse
    on one side, D (same ear) and C (other ear), n samples each. */
inline void crossfeedPaths (double rate, int n, std::vector<float>& d, std::vector<float>& c)
{
    d.assign ((size_t) n, 0.0f);
    c.assign ((size_t) n, 0.0f);
    d[0] = 1.0f;

    CrossfeedDsp::Crossfeed crossfeed;
    crossfeed.prepare (rate);
    crossfeed.setAmountImmediately (1.0);
    crossfeed.process (d.data(), c.data(), n);
}

//==============================================================================
/** The controls, on top of the model's own figures. The defaults are the model as it is. */
struct Settings
{
    /** The room (reflections and ambience) against the direct sound, in dB; at or below
        ambienceOffDb, no room at all: just the direct sound, the crossfeed. */
    double ambienceDb = 0.0;

    /** The room's times (reflections, plateau, decay, and the response's length), as a share: 0.5 to 2. */
    double size = 1.0;

    /** How much shorter the treble decays, 0 to 1: nothing below 1 kHz, rising to a quarter of the
        decay time at 16 kHz and above. */
    double damping = 0.0;

    bool operator== (const Settings& o) const noexcept
    {
        return std::abs (ambienceDb - o.ambienceDb) < 1.0e-9 && std::abs (size - o.size) < 1.0e-9 && std::abs (damping - o.damping) < 1.0e-9;
    }
    bool operator!= (const Settings& o) const noexcept { return ! (*this == o); }
};

constexpr double ambienceOffDb = -30.0;
constexpr double minSize = 0.5, maxSize = 2.0;

/** How long the responses are, and so the tail after the input stops, for these settings. */
inline double responseSeconds (const Settings& settings) noexcept
{
    if (settings.ambienceDb <= ambienceOffDb)
        return CrossfeedDsp::tailSeconds;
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

} // namespace SpeakerEmulationDsp
