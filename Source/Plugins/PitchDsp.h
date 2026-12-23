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

#include "PitchLowDelay.h"
#include "TunerDsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

/**
    The Pitch plug-in's engines, free of JUCE so tests/pitch-dsp can check them on their own. Shift's Live
    quality and Bend's Chords engine are the low-delay spectral shifter in PitchLowDelay.h.

    GrainShifter: a delay line read by overlapping, Hann-windowed grains, each read at the pitch ratio. Every
    grain's start is placed so the mean delay is a fixed latency, then moved to where the waveform lines up with
    the grain before it, so the splices don't beat:
    - by whole periods of the detected pitch (Splice::period), for single notes, with grains one or two periods
      long: Bend's Classic engine. Without a pitch (chords, noise) the splices fall where they fall, which is
      the classic glitch;
    - by correlation (Splice::correlation), for any signal. Clean on single notes, but on chords each splice
      moves every note's phase at once, which warbles: not used by the plug-in now.
    Grains get shorter as the shift gets bigger, so the read heads stay behind the write head within the
    latency: delay = N |r - 1| / 2 for a grain of N samples at ratio r. Small shifts get long grains and are
    nearly transparent. At a ratio of exactly 1 the output is the input delayed by the latency, bit-exact.

    PeriodTracker: the pitch the Classic engine splices by, from the Tuner's YIN on a short window: down to
    60 Hz, or for bass down to 28 Hz (a five-string's low B), on a window twice as long.

    Bend: the expression-pedal effect: settings (bends, two-voice harmonies, detune), the treadle and its
    smoothing, the momentary switch with rise and fall times, Blend, and the dry path.

    TuningEstimator: how far a recording is from A4 = 440 Hz, from the frequencies of its spectral peaks.
*/
namespace PitchDsp
{
using TunerDsp::pi;

inline double semitonesToRatio (double semitones) noexcept { return std::exp2 (semitones / 12.0); }

/** Smallest power of two at least n. */
inline int nextPowerOfTwo (int n) noexcept
{
    int p = 1;
    while (p < n) p <<= 1;
    return p;
}

/** Four-point cubic Hermite interpolation in a ring of power-of-two size. Exact at whole positions. */
inline float readRing (const float* ring, int mask, double position) noexcept
{
    const double whole = std::floor (position);
    const auto i = (int64_t) whole;
    const auto f = (float) (position - whole);
    const float y0 = ring[(i - 1) & mask], y1 = ring[i & mask], y2 = ring[(i + 1) & mask], y3 = ring[(i + 2) & mask];
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

//==============================================================================
/** A transposed-direct-form-II biquad, RBJ low-pass. */
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    void setLowPass (double hz, double q, double rate) noexcept
    {
        const double w = 2.0 * pi * std::min (hz, 0.49 * rate) / rate;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * q), a0 = 1.0 + alpha;
        b0 = 0.5 * (1.0 - cw) / a0;
        b1 = (1.0 - cw) / a0;
        b2 = b0;
        a1 = -2.0 * cw / a0;
        a2 = (1.0 - alpha) / a0;
    }

    double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void reset() noexcept { z1 = z2 = 0.0; }
};

//==============================================================================
class GrainShifter
{
public:
    enum class Splice { correlation, period };

    struct Config
    {
        Splice splice = Splice::correlation;
        double latencyMs = 18.0;     // the mean delay of every grain
        double maxGrainMs = 60.0;    // grain length for small shifts
        double minGrainMs = 6.0;     // the shortest grain, for large shifts
        double searchMs = 6.0;       // how far a correlation splice may move (covers a period down to 83 Hz)
        double compareMs = 10.0;     // the length of waveform compared at a splice
        double periodsPerGrain = 2.0;    // Splice::period: grain length in periods
    };

    static constexpr int maxGrains = 8;

    void prepare (double newRate, int newChannels, const Config& newConfig)
    {
        rate = newRate;
        channels = std::max (1, newChannels);
        config = newConfig;

        const auto ms = [this] (double m) { return (int) std::lround (m * 0.001 * rate); };
        latency = std::max (8, ms (config.latencyMs));
        maxGrain = std::max (16, ms (config.maxGrainMs) & ~1);
        minGrain = std::max (16, ms (config.minGrainMs) & ~1);
        search = config.splice == Splice::correlation ? ms (config.searchMs) : 0;
        compare = std::max (8, ms (config.compareMs));

        const int span = 2 * (latency + maxGrain + compare + search) + 64;
        size = nextPowerOfTwo (span);
        mask = size - 1;
        rings.assign ((size_t) channels, std::vector<float> ((size_t) size, 0.0f));
        mono.assign ((size_t) size, 0.0f);
        antiAlias.assign ((size_t) channels, {});
        reset();
    }

    void reset()
    {
        for (auto& r : rings) std::fill (r.begin(), r.end(), 0.0f);
        std::fill (mono.begin(), mono.end(), 0.0f);
        for (auto& g : grains) g = {};
        for (auto& a : antiAlias) a = {};
        monoFilter.reset();
        monoFilter.setLowPass (rate / 8.0, 0.7071, rate);
        now = -1;
        untilNextGrain = 0;
        newest = -1;
        ratio = targetRatio;
        antiAliasMix = 0.0;
        antiAliasRatio = 0.0;
        updateAntiAlias (true);
    }

    int latencySamples() const noexcept { return latency; }
    double sampleRate() const noexcept { return rate; }

    /** The ratio Shift sets; followed with a one-pole of about 30 ms in log frequency, landing exactly. */
    void setRatio (double r) noexcept { targetRatio = r; }

    /** The pitch period for Splice::period, in samples, or 0 when there's none. */
    void setPeriod (double samples) noexcept { period = samples; }

    /** Processes in place or out of place. ratios, if given, holds a ratio per sample and overrides setRatio. */
    void process (const float* const* in, float* const* out, int numChannels, int numSamples, const float* ratios = nullptr)
    {
        numChannels = std::min (numChannels, channels);
        const double smoothing = 1.0 - std::exp (-1.0 / (0.03 * rate));

        for (int n = 0; n < numSamples; ++n)
        {
            if (ratios != nullptr)
                ratio = ratios[n];
            else if (std::abs (ratio - targetRatio) > 0.0)
            {
                const double l = std::log2 (ratio), t = std::log2 (targetRatio);
                const double next = l + (t - l) * smoothing;
                ratio = std::abs (t - next) < 1.0e-4 ? targetRatio : std::exp2 (next);   // lands within 0.12 cents
            }

            if ((n & 31) == 0)
                updateAntiAlias (false);

            ++now;
            double sum = 0.0;
            for (int c = 0; c < channels; ++c)
            {
                const float x = c < numChannels ? in[c][n] : 0.0f;
                sum += x;
                rings[(size_t) c][(size_t) (now & mask)] = antiAliasMix > 0.0 ? filtered (c, x) : x;
            }
            mono[(size_t) (now & mask)] = (float) monoFilter.process (sum);

            if (untilNextGrain <= 0)
                untilNextGrain = launchGrain();
            --untilNextGrain;

            renderSample (out, numChannels, n);
        }
    }

private:
    struct Grain
    {
        bool active = false, unity = false;
        double position = 0.0;     // where it reads now, in the input's time
        int length = 0, age = 0;
        double cosStep = 1.0, sinStep = 0.0, c = 1.0, s = 0.0;     // the window's phase, as a rotation
    };

    double rate = 48000.0;
    int channels = 1;
    Config config;
    int latency = 0, maxGrain = 0, minGrain = 0, search = 0, compare = 0;
    int size = 0, mask = 0;
    std::vector<std::vector<float>> rings;
    std::vector<float> mono;
    Biquad monoFilter;
    std::array<Grain, maxGrains> grains {};
    int newest = -1;
    int64_t now = -1;
    int untilNextGrain = 0;
    double ratio = 1.0, targetRatio = 1.0, period = 0.0;

    // Anti-aliasing on the input for upward shifts, which read faster than the input was written: a
    // 4th-order Butterworth at 0.45 of the output's Nyquist, blended in and out so it never steps. Off below a
    // semitone up, so small shifts and no shift pass the input untouched.
    struct AntiAlias { Biquad a, b; };
    std::vector<AntiAlias> antiAlias;
    double antiAliasMix = 0.0, antiAliasRatio = 0.0;
    static constexpr double antiAliasFrom = 1.0594;

    void updateAntiAlias (bool force) noexcept
    {
        const bool on = ratio > antiAliasFrom;
        const double step = 32.0 / (0.005 * rate);
        antiAliasMix = on ? std::min (1.0, antiAliasMix + (force ? 1.0 : step))
                          : std::max (0.0, antiAliasMix - (force ? 1.0 : step));

        const double r = std::max (ratio, antiAliasFrom);
        if (force || std::abs (r / antiAliasRatio - 1.0) > 0.002)
        {
            antiAliasRatio = r;
            const double hz = 0.45 * rate / r;
            for (auto& f : antiAlias)
            {
                f.a.setLowPass (hz, 0.5412, rate);
                f.b.setLowPass (hz, 1.3066, rate);
            }
        }
    }

    float filtered (int c, float x) noexcept
    {
        auto& f = antiAlias[(size_t) c];
        const double y = f.b.process (f.a.process (x));
        return (float) (antiAliasMix * y + (1.0 - antiAliasMix) * x);
    }

    int grainLength (double r) const noexcept
    {
        int n = maxGrain;
        if (config.splice == Splice::period && period > 0.0)
            n = (int) std::lround (config.periodsPerGrain * period);

        const double deviation = std::abs (r - 1.0);
        const double budget = (double) (latency - search - 3);
        if (deviation > 1.0e-9)
            n = (int) std::min ((double) n, 2.0 * budget / deviation);

        return std::clamp (n, minGrain, maxGrain) & ~1;
    }

    /** Normalised correlation of the compare-length waveform before two positions in the mono ring. */
    double similarity (int64_t a, int64_t b, int length, int stride) const noexcept
    {
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (int i = 1; i <= length; i += stride)
        {
            const double x = mono[(size_t) ((a - i) & mask)], y = mono[(size_t) ((b - i) & mask)];
            ab += x * y;
            aa += x * x;
            bb += y * y;
        }
        return aa > 1.0e-20 && bb > 1.0e-20 ? ab / std::sqrt (aa * bb) : 0.0;
    }

    /** The best start between low and high (inclusive) for a grain continuing from 'from', to a fraction of a
        sample (a parabola through the scores around the best whole lag). */
    double bestStart (int64_t from, int64_t low, int64_t high, int length) const noexcept
    {
        if (high <= low)
            return (double) high;

        // Coarse on every fourth lag and sample, then the whole lags around the best
        int64_t best = high;
        double bestScore = -2.0;
        for (int64_t s = high; s >= low; s -= 4)
        {
            const double score = similarity (from, s, length, 4);
            if (score > bestScore) { bestScore = score; best = s; }
        }

        const int64_t centre = best;
        bestScore = -2.0;
        for (int64_t s = std::min (high, centre + 3); s >= std::max (low, centre - 3); --s)
        {
            const double score = similarity (from, s, length, 1);
            if (score > bestScore) { bestScore = score; best = s; }
        }

        if (best - 1 < low || best + 1 > high)
            return (double) best;
        const double below = similarity (from, best - 1, length, 1), above = similarity (from, best + 1, length, 1);
        const double curve = below - 2.0 * bestScore + above;
        const double offset = curve < 0.0 ? std::clamp (0.5 * (below - above) / curve, -0.5, 0.5) : 0.0;
        return (double) best + offset;
    }

    /** Starts a grain now; returns the samples until the next. */
    int launchGrain() noexcept
    {
        const double r = ratio;
        const int length = grainLength (r);
        const auto t = (double) now;

        // Mean delay over the grain = latency; the read head must stay behind the write head throughout
        const double nominal = t - latency + 0.5 * length * (1.0 - r);
        const double latest = t - 3.0 - std::max (0.0, length * (r - 1.0));
        const double earliest = t - (size - 2 * maxGrain - compare - 8);

        const bool unity = r == 1.0;
        double start = std::min (nominal, latest);

        const Grain* previous = newest >= 0 && grains[(size_t) newest].active ? &grains[(size_t) newest] : nullptr;
        if (unity)
            start = t - latency;
        else if (previous != nullptr)
        {
            // Compared at whole samples; the fraction of the last grain's position carries over, so the splice
            // keeps the waveform's phase to a fraction of a sample
            const auto from = (int64_t) std::llround (previous->position);
            const double fraction = previous->position - (double) from;
            if (config.splice == Splice::correlation)
            {
                const double low = std::max (nominal - search, earliest), high = std::min (nominal + search, latest - 1.0);
                if (previous->position >= low && previous->position <= high)
                {
                    // The last grain can go on: no splice at all
                    start = previous->position;
                }
                else
                {
                    // A jump of at least half the search, away from where the last grain is. A small jump always
                    // correlates well on smooth material, and one the size of the drift since the last grain
                    // undoes the shift: on a chord a few cents up, the splices would put the pitch back
                    const double minimumJump = 0.5 * search;
                    double from_ = low, to = high;
                    if (previous->position > high) to = std::min (high, previous->position - minimumJump);
                    else from_ = std::max (low, previous->position + minimumJump);
                    if (to < from_) { from_ = low; to = high; }
                    start = bestStart (from, (int64_t) std::ceil (from_), (int64_t) std::floor (to),
                                       std::min (compare, length / 2)) + fraction;
                }
            }
            else if (period > 0.0)
            {
                // Whole periods from where the last grain is, as near the nominal start as the write head
                // allows, then a little correlation to absorb the period's error
                const double k = std::floor ((latest - 1.0 - previous->position) / period);
                double candidate = previous->position + k * period;
                while (candidate - period >= nominal) candidate -= period;
                const int slack = std::max (2, (int) (period / 16.0));
                const auto centre = (int64_t) std::llround (std::max (candidate, earliest)) - (int64_t) std::llround (fraction);
                const int compareLength = std::min ((int) period, compare);
                start = bestStart (from, centre - slack, std::min (centre + slack, (int64_t) std::floor (latest - 1.0)),
                                   compareLength) + fraction;
            }
        }
        start = std::clamp (start, earliest, latest);

        int slot = 0;
        for (int i = 0; i < maxGrains; ++i)
            if (! grains[(size_t) i].active) { slot = i; break; }
            else if (grains[(size_t) i].age > grains[(size_t) slot].age) slot = i;    // none free: the oldest

        auto& g = grains[(size_t) slot];
        g.active = true;
        g.unity = unity;
        g.position = start;
        g.length = length;
        g.age = 0;
        const double w = 2.0 * pi / length;
        g.cosStep = std::cos (w);
        g.sinStep = std::sin (w);
        g.c = 1.0;
        g.s = 0.0;
        newest = slot;

        return std::max (1, length / 2);
    }

    void renderSample (float* const* out, int numChannels, int n) noexcept
    {
        bool allUnity = true, any = false;
        double weightSum = 0.0;
        std::array<double, 8> acc {};
        const int accChannels = std::min (numChannels, 8);
        const auto latestReadable = (double) (now - 3);

        for (auto& g : grains)
        {
            if (! g.active)
                continue;
            any = true;
            allUnity = allUnity && g.unity;

            const double w = 0.5 - 0.5 * g.c;
            weightSum += w;
            const double position = std::min (g.position, latestReadable);
            for (int c = 0; c < accChannels; ++c)
                acc[(size_t) c] += w * readRing (rings[(size_t) c].data(), mask, position);

            g.position = position + (g.unity ? 1.0 : ratio);
            const double c = g.c * g.cosStep - g.s * g.sinStep;
            g.s = g.s * g.cosStep + g.c * g.sinStep;
            g.c = c;
            if (++g.age >= g.length)
                g.active = false;
        }

        if (any && allUnity)
        {
            for (int c = 0; c < numChannels; ++c)
                out[c][n] = rings[(size_t) c][(size_t) ((now - latency) & mask)];
            return;
        }

        const double norm = weightSum > 1.0e-3 ? 1.0 / weightSum : 0.0;
        for (int c = 0; c < numChannels; ++c)
            out[c][n] = c < accChannels ? (float) (acc[(size_t) c] * norm) : 0.0f;
    }
};

//==============================================================================
/** The pitch period of a single note, for the Classic engine: YIN on the last two periods of the lowest note
    (33 ms for guitar, 71 ms for bass), every 4 ms. */
class PeriodTracker
{
public:
    static constexpr double guitarHz = 60.0, bassHz = 28.0, maxHz = 1600.0;

    void prepare (double newRate, double lowestHz = guitarHz)
    {
        rate = newRate;
        minHz = lowestHz;
        decimation = std::max (1, (int) std::lround (rate / 24000.0));
        const double low = rate / decimation;
        antiAlias.setLowPass (0.4 * low, 0.7071, rate);
        maxLag = (int) std::ceil (low / minHz);
        minLag = std::max (2, (int) std::floor (low / maxHz));
        yin.prepare (maxLag, minLag, maxLag);
        history.assign ((size_t) nextPowerOfTwo (yin.span() + 1), 0.0);
        frame.assign ((size_t) yin.span(), 0.0);
        hop = std::max (1, (int) std::lround (0.004 * low));
        reset();
    }

    void reset()
    {
        std::fill (history.begin(), history.end(), 0.0);
        antiAlias.reset();
        written = 0;
        phase = 0;
        untilAnalysis = hop;
        periodSamples = 0.0;
        unvoicedFor = 0;
    }

    /** Feeds mono input. */
    void push (const float* x, int numSamples) noexcept
    {
        const int hmask = (int) history.size() - 1;
        for (int i = 0; i < numSamples; ++i)
        {
            const double y = antiAlias.process (x[i]);
            if (++phase < decimation)
                continue;
            phase = 0;
            history[(size_t) (written & hmask)] = y;
            ++written;
            if (--untilAnalysis <= 0)
            {
                untilAnalysis = hop;
                analyse();
            }
        }
    }

    /** The period in input samples, or 0 when there's no single pitch. */
    double getPeriod() const noexcept { return periodSamples; }

private:
    double rate = 48000.0, minHz = guitarHz;
    int decimation = 1, minLag = 2, maxLag = 400, hop = 96;
    Biquad antiAlias;
    TunerDsp::Yin yin;
    std::vector<double> history, frame;
    int64_t written = 0;
    int phase = 0, untilAnalysis = 0, unvoicedFor = 0;
    double periodSamples = 0.0;

    void analyse() noexcept
    {
        const int span = yin.span();
        if (written < span)
            return;

        const int hmask = (int) history.size() - 1;
        double energy = 0.0;
        for (int i = 0; i < span; ++i)
        {
            const double v = history[(size_t) ((written - span + i) & hmask)];
            frame[(size_t) i] = v;
            energy += v * v;
        }

        const bool loud = energy / span > 1.0e-7;    // about -70 dBFS
        yin.analyse (frame.data());
        const auto* dip = loud ? yin.firstBelow (0.2) : nullptr;

        if (dip != nullptr)
        {
            double lag = dip->lag * decimation;
            // An octave flip on one analysis is more likely a misreading than the note
            if (periodSamples > 0.0)
            {
                const double change = lag / periodSamples;
                if ((std::abs (change - 2.0) < 0.06 || std::abs (change - 0.5) < 0.03) && dip->value > 0.08)
                    lag = periodSamples;
            }
            periodSamples = lag;
            unvoicedFor = 0;
        }
        else if (++unvoicedFor >= 3)
            periodSamples = 0.0;
    }
};

//==============================================================================
/** The expression-pedal pitch effect. */
class Bend
{
public:
    enum class Engine { classic, chords };

    struct Setting
    {
        const char* name;
        double heel, toe;   // semitones
        bool dry;
    };

    static constexpr int detuneShallow = 14, detuneDeep = 15;

    /** Bends (wet, or with the dry as Blend sets), two-voice harmonies (dry plus a voice that moves from one
        interval to another), and detune (dry plus a slightly flat copy; the treadle has no effect). The
        harmonies and detune are always half and half. */
    static const std::array<Setting, 16>& settings()
    {
        static const std::array<Setting, 16> s { {
            { "2 Oct Up",         0.0,  24.0, false },
            { "1 Oct Up",         0.0,  12.0, false },
            { "1 Oct Down",       0.0, -12.0, false },
            { "2 Oct Down",       0.0, -24.0, false },
            { "Dive Bomb",        0.0, -36.0, false },
            { "2nd to 3rd Up",    2.0,   4.0, true },
            { "m3 to M3 Up",      3.0,   4.0, true },
            { "3rd to 4th Up",    4.0,   5.0, true },
            { "4th to 5th Up",    5.0,   7.0, true },
            { "5th to 6th Up",    7.0,   9.0, true },
            { "5th to Oct Up",    7.0,  12.0, true },
            { "4th to 3rd Down", -5.0,  -4.0, true },
            { "5th to 4th Down", -7.0,  -5.0, true },
            { "Oct Down to Up", -12.0,  12.0, true },
            { "Detune Shallow",  -0.10, -0.10, true },
            { "Detune Deep",     -0.25, -0.25, true },
        } };
        return s;
    }

    void prepare (double newRate, int newChannels, int maxBlockSize)
    {
        rate = newRate;
        channels = std::min (8, std::max (1, newChannels));
        maxBlock = std::max (1, maxBlockSize);

        GrainShifter::Config classicConfig;
        classicConfig.splice = GrainShifter::Splice::period;
        classicConfig.latencyMs = 10.0;
        classicConfig.maxGrainMs = 40.0;
        classicConfig.minGrainMs = 4.0;
        classicConfig.compareMs = 8.0;
        classic.prepare (rate, channels, classicConfig);

        // For bass: twice the latency, so an octave up still gets grains of one and a half periods of a low E,
        // and grains long enough for two periods of a low B
        classicConfig.latencyMs = 20.0;
        classicConfig.maxGrainMs = 80.0;
        classicBass.prepare (rate, channels, classicConfig);

        chordsShort.prepare (rate, channels, LowDelayShifter::Delay::short5);
        chordsLong.prepare (rate, channels, LowDelayShifter::Delay::long10);
        chordsBass.prepare (rate, channels, LowDelayShifter::Delay::long20);

        tracker.prepare (rate, PeriodTracker::guitarHz);
        bassTracker.prepare (rate, PeriodTracker::bassHz);

        const int maxLatency = std::max ({ classic.latencySamples(), classicBass.latencySamples(), chordsShort.latencySamples(),
                                           chordsLong.latencySamples(), chordsBass.latencySamples() });
        drySize = nextPowerOfTwo (maxLatency + maxBlock + 4);
        dry.assign ((size_t) channels, std::vector<float> ((size_t) drySize, 0.0f));
        ratios.assign ((size_t) maxBlock, 1.0f);
        monoScratch.assign ((size_t) maxBlock, 0.0f);
        wet.assign ((size_t) channels, std::vector<float> ((size_t) maxBlock, 0.0f));
        reset();
    }

    void reset()
    {
        classic.reset();
        classicBass.reset();
        chordsShort.reset();
        chordsLong.reset();
        chordsBass.reset();
        tracker.reset();
        bassTracker.reset();
        for (auto& d : dry) std::fill (d.begin(), d.end(), 0.0f);
        dryWrite = 0;
        smoothedTreadle = treadle;
        momentaryPhase = momentary && momentaryEngaged ? 1.0 : 0.0;
        activeSetting = setting;
        switchOffset = 0.0;
        dryLevel = dryLevelFor (settings()[(size_t) setting], blend);
        wetLevel = wetLevelFor (settings()[(size_t) setting], blend);
    }

    void setSetting (int index) noexcept       { setting = std::clamp (index, 0, (int) settings().size() - 1); }
    void setTreadle (double position) noexcept { treadle = std::clamp (position, 0.0, 1.0); }
    void setEngine (Engine e) noexcept         { engine = e; }
    void setDelay (LowDelayShifter::Delay d) noexcept { delay = d; }
    void setMomentary (bool on) noexcept       { momentary = on; }
    void setMomentaryOn (bool on) noexcept     { momentaryEngaged = on; }
    void setRiseFall (double riseSeconds, double fallSeconds) noexcept { rise = riseSeconds; fall = fallSeconds; }

    /** For the bend settings: 0 is the dry alone, 1 the bent voice alone (equal power between). */
    void setBlend (double amount) noexcept     { blend = std::clamp (amount, 0.0, 1.0); }

    int latencySamples() const noexcept { return latencySamples (engine, delay); }

    int latencySamples (Engine e, LowDelayShifter::Delay d) const noexcept
    {
        if (e == Engine::classic)
            return classicFor (d).latencySamples();
        return chordsFor (d).latencySamples();
    }

    /** The interval the wet voice is at now, in semitones. */
    double currentSemitones() const noexcept { return lastSemitones; }

    /** The pedal position now, after smoothing or the momentary ramp. */
    double currentPosition() const noexcept { return lastPosition; }

    double detectedPeriod() const noexcept { return trackerFor (delay).getPeriod(); }

    void process (const float* const* in, float* const* out, int numChannels, int numSamples)
    {
        numChannels = std::min (numChannels, channels);
        for (int offset = 0; offset < numSamples; offset += maxBlock)
        {
            std::array<const float*, 8> inAt {};
            std::array<float*, 8> outAt {};
            for (int c = 0; c < std::min (numChannels, 8); ++c)
            {
                inAt[(size_t) c] = in[c] + offset;
                outAt[(size_t) c] = out[c] + offset;
            }
            processBlock (inAt.data(), outAt.data(), std::min (numChannels, 8), std::min (maxBlock, numSamples - offset));
        }
    }

    // Exactly 0 and 1 at the ends, so the bend alone has no trace of the dry; the picture uses these too
    static float dryLevelFor (const Setting& s, double blend) noexcept
    {
        return s.dry ? 0.7071f : blend >= 1.0 ? 0.0f : blend <= 0.0 ? 1.0f : (float) std::cos (0.5 * pi * blend);
    }
    static float wetLevelFor (const Setting& s, double blend) noexcept
    {
        return s.dry ? 0.7071f : blend >= 1.0 ? 1.0f : blend <= 0.0 ? 0.0f : (float) std::sin (0.5 * pi * blend);
    }

private:
    // Classic at 5 ms is Classic at 10 ms: its grains need the room
    GrainShifter& classicFor (LowDelayShifter::Delay d) noexcept { return d == LowDelayShifter::Delay::long20 ? classicBass : classic; }
    const GrainShifter& classicFor (LowDelayShifter::Delay d) const noexcept { return d == LowDelayShifter::Delay::long20 ? classicBass : classic; }
    PeriodTracker& trackerFor (LowDelayShifter::Delay d) noexcept { return d == LowDelayShifter::Delay::long20 ? bassTracker : tracker; }
    const PeriodTracker& trackerFor (LowDelayShifter::Delay d) const noexcept { return d == LowDelayShifter::Delay::long20 ? bassTracker : tracker; }

    LowDelayShifter& chordsFor (LowDelayShifter::Delay d) noexcept
    {
        return d == LowDelayShifter::Delay::short5 ? chordsShort : d == LowDelayShifter::Delay::long10 ? chordsLong : chordsBass;
    }
    const LowDelayShifter& chordsFor (LowDelayShifter::Delay d) const noexcept
    {
        return d == LowDelayShifter::Delay::short5 ? chordsShort : d == LowDelayShifter::Delay::long10 ? chordsLong : chordsBass;
    }

    void processBlock (const float* const* in, float* const* out, int numChannels, int numSamples)
    {
        // Another setting: its interval glides in from where the last one was, over a few ms, and the
        // dry and wet levels move across, rather than stepping (a click)
        if (setting != activeSetting)
        {
            const auto& next = settings()[(size_t) setting];
            switchOffset = lastSemitones - (next.heel + (next.toe - next.heel) * lastPosition);
            activeSetting = setting;
        }
        const auto& s = settings()[(size_t) activeSetting];
        const double switchDecay = std::exp (-1.0 / (0.005 * rate));
        const double treadleSmoothing = 1.0 - std::exp (-1.0 / (0.008 * rate));
        const double riseStep = 1.0 / std::max (1.0, rise * rate), fallStep = 1.0 / std::max (1.0, fall * rate);

        for (int n = 0; n < numSamples; ++n)
        {
            double position;
            if (momentary)
            {
                momentaryPhase = momentaryEngaged ? std::min (1.0, momentaryPhase + riseStep)
                                                  : std::max (0.0, momentaryPhase - fallStep);
                position = 0.5 - 0.5 * std::cos (pi * momentaryPhase);
                smoothedTreadle = position;
            }
            else
            {
                smoothedTreadle += (treadle - smoothedTreadle) * treadleSmoothing;
                if (std::abs (treadle - smoothedTreadle) < 1.0e-6)
                    smoothedTreadle = treadle;
                position = smoothedTreadle;
            }

            switchOffset = std::abs (switchOffset) < 1.0e-6 ? 0.0 : switchOffset * switchDecay;
            const double semitones = s.heel + (s.toe - s.heel) * position + switchOffset;
            ratios[(size_t) n] = (float) (semitones == 0.0 ? 1.0 : semitonesToRatio (semitones));
            lastSemitones = semitones;
            lastPosition = position;
        }

        auto& chords = chordsFor (delay);
        auto& grains = classicFor (delay);
        if (engine == Engine::classic)
        {
            for (int n = 0; n < numSamples; ++n)
            {
                float sum = 0.0f;
                for (int c = 0; c < numChannels; ++c) sum += in[c][n];
                monoScratch[(size_t) n] = sum;
            }
            auto& t = trackerFor (delay);
            t.push (monoScratch.data(), numSamples);
            grains.setPeriod (t.getPeriod());
        }

        std::array<float*, 8> wetPointers {};
        for (int c = 0; c < std::min (numChannels, 8); ++c)
            wetPointers[(size_t) c] = wet[(size_t) c].data();

        // The dry path, delayed by the latency so both voices line up; written before the shifter, which may
        // process in place
        const int latency = latencySamples();
        const int dmask = drySize - 1;
        for (int n = 0; n < numSamples; ++n)
        {
            for (int c = 0; c < numChannels; ++c)
                dry[(size_t) c][(size_t) ((dryWrite + n) & dmask)] = in[c][n];
        }

        if (engine == Engine::classic)
            grains.process (in, wetPointers.data(), numChannels, numSamples, ratios.data());
        else
            chords.process (in, wetPointers.data(), numChannels, numSamples, ratios.data());

        const float dryTarget = dryLevelFor (s, blend), wetTarget = wetLevelFor (s, blend);
        const float levelStep = (float) (1.0 / (0.005 * rate));
        for (int n = 0; n < numSamples; ++n)
        {
            dryLevel = dryTarget > dryLevel ? std::min (dryTarget, dryLevel + levelStep) : std::max (dryTarget, dryLevel - levelStep);
            wetLevel = wetTarget > wetLevel ? std::min (wetTarget, wetLevel + levelStep) : std::max (wetTarget, wetLevel - levelStep);
            const int64_t read = dryWrite + n - latency;
            for (int c = 0; c < numChannels; ++c)
            {
                const float d = dry[(size_t) c][(size_t) (read & dmask)];
                out[c][n] = dryLevel > 0.0f ? dryLevel * d + wetLevel * wet[(size_t) c][(size_t) n]
                                            : wetLevel * wet[(size_t) c][(size_t) n];
            }
        }
        dryWrite += numSamples;
    }

    double rate = 48000.0;
    int channels = 1, maxBlock = 512;
    GrainShifter classic, classicBass;
    LowDelayShifter chordsShort, chordsLong, chordsBass;
    PeriodTracker tracker, bassTracker;
    std::vector<std::vector<float>> dry, wet;
    std::vector<float> ratios, monoScratch;
    int drySize = 0;
    int64_t dryWrite = 0;

    int setting = 1, activeSetting = 1;
    double switchOffset = 0.0;            // semitones still gliding from the last setting's interval
    float dryLevel = 0.0f, wetLevel = 1.0f;
    double blend = 1.0;
    double treadle = 0.0, smoothedTreadle = 0.0;
    Engine engine = Engine::classic;
    LowDelayShifter::Delay delay = LowDelayShifter::Delay::long10;
    bool momentary = false, momentaryEngaged = false;
    double momentaryPhase = 0.0, rise = 0.1, fall = 0.3;
    double lastSemitones = 0.0, lastPosition = 0.0;
};

//==============================================================================
/**
    How far a recording is from A4 = 440 Hz, in cents (-50 to +50).

    Every 2048 samples, two Hann-windowed 8192-sample frames 256 samples apart; each spectral peak's frequency
    from the phase advance between them (accurate to a fraction of a cent on a steady partial, where the bin
    spacing alone is 50 cents at 200 Hz). Each peak's deviation from equal temperament (cents modulo 100) goes
    into a circular histogram weighted by its amplitude. The answer is the circular mean around the histogram's
    peak: the mode, not the mean of everything, so the 5th and 7th harmonics (14 and 31 cents flat of the
    tempered notes they fall near) and vibrato don't pull it.
*/
class TuningEstimator
{
public:
    struct Result
    {
        double cents = 0.0;          // the recording's offset from A440
        double confidence = 0.0;     // the share of the weight within 12 cents of the answer
        int frames = 0;              // frames with enough peaks
    };

    void prepare (double newRate)
    {
        rate = newRate;
        fft.prepare (frameSize);
        buffer.assign ((size_t) frameSize, {});
        window.resize ((size_t) frameSize);
        for (int i = 0; i < frameSize; ++i)
            window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * pi * i / frameSize);
        history.assign ((size_t) nextPowerOfTwo (frameSize + lag + 1), 0.0f);
        magnitudes.assign ((size_t) frameSize / 2, 0.0);
        reset();
    }

    void reset()
    {
        std::fill (history.begin(), history.end(), 0.0f);
        histogram.fill (0.0);
        written = 0;
        untilAnalysis = hop;
        frames = 0;
    }

    void push (const float* x, int numSamples) noexcept
    {
        const int hmask = (int) history.size() - 1;
        for (int i = 0; i < numSamples; ++i)
        {
            history[(size_t) (written & hmask)] = x[i];
            ++written;
            if (--untilAnalysis <= 0)
            {
                untilAnalysis = hop;
                if (written >= frameSize + lag)
                    analyse();
            }
        }
    }

    Result result() const noexcept
    {
        Result r;
        r.frames = frames;
        double total = 0.0;
        for (double h : histogram) total += h;
        if (total <= 0.0)
            return r;

        // The mode of the histogram smoothed over +-3 cents
        int mode = 0;
        double best = -1.0;
        for (int b = 0; b < bins; ++b)
        {
            double v = 0.0;
            for (int d = -3; d <= 3; ++d) v += histogram[(size_t) ((b + d + bins) % bins)];
            if (v > best) { best = v; mode = b; }
        }

        // The circular mean within 12 cents of it
        std::complex<double> sum;
        double near = 0.0;
        for (int d = -12; d <= 12; ++d)
        {
            const int b = (mode + d + bins) % bins;
            const double cents = b - 50 + 0.5;   // bin b covers [b - 50, b - 49) cents
            sum += histogram[(size_t) b] * std::polar (1.0, 2.0 * pi * cents / 100.0);
            near += histogram[(size_t) b];
        }
        r.cents = std::arg (sum) / (2.0 * pi) * 100.0;
        r.confidence = near / total;
        return r;
    }

private:
    static constexpr int frameSize = 8192, lag = 256, hop = 2048, bins = 100;
    double rate = 48000.0;
    TunerDsp::Fft fft;
    std::vector<std::complex<double>> buffer;
    std::vector<double> window, magnitudes;
    std::vector<float> history;
    std::array<double, bins> histogram {};
    int64_t written = 0;
    int untilAnalysis = 0, frames = 0;

    void analyse() noexcept
    {
        // Both frames in one complex transform: the earlier as the real part, the later as the imaginary
        const int hmask = (int) history.size() - 1;
        const int64_t start = written - frameSize - lag;
        for (int i = 0; i < frameSize; ++i)
        {
            const double w = window[(size_t) i];
            buffer[(size_t) i] = { w * history[(size_t) ((start + i) & hmask)], w * history[(size_t) ((start + lag + i) & hmask)] };
        }
        fft.forward (buffer.data());

        const int half = frameSize / 2;
        double loudest = 0.0;
        for (int k = 1; k < half; ++k)
        {
            const auto zk = buffer[(size_t) k], zn = std::conj (buffer[(size_t) (frameSize - k)]);
            const auto b = std::complex<double> (0.0, -0.5) * (zk - zn);
            magnitudes[(size_t) k] = std::abs (b);
            loudest = std::max (loudest, magnitudes[(size_t) k]);
        }
        if (loudest < 1.0e-3 * frameSize * 0.25)     // quieter than about -60 dBFS
            return;

        const int lowBin = (int) std::ceil (100.0 * frameSize / rate);
        const int highBin = std::min (half - 3, (int) (5000.0 * frameSize / rate));
        const double floor = loudest * 0.003;    // 50 dB down
        int peaks = 0;

        for (int k = std::max (3, lowBin); k <= highBin; ++k)
        {
            const double m = magnitudes[(size_t) k];
            if (m < floor || m < magnitudes[(size_t) k - 1] || m <= magnitudes[(size_t) k + 1]
                || m < magnitudes[(size_t) k - 2] || m <= magnitudes[(size_t) k + 2])
                continue;

            const auto zk = buffer[(size_t) k], zn = std::conj (buffer[(size_t) (frameSize - k)]);
            const auto earlier = 0.5 * (zk + zn);
            const auto later = std::complex<double> (0.0, -0.5) * (zk - zn);
            const double expected = 2.0 * pi * k * lag / frameSize;
            double advance = std::arg (later) - std::arg (earlier) - expected;
            advance -= 2.0 * pi * std::round (advance / (2.0 * pi));
            const double hz = (k + advance * frameSize / (2.0 * pi * lag)) * rate / frameSize;
            if (hz <= 0.0)
                continue;

            const double cents = 1200.0 * std::log2 (hz / 440.0);
            const double deviation = cents - 100.0 * std::round (cents / 100.0);   // -50 to 50
            const int b = std::clamp ((int) std::floor (deviation + 50.0), 0, bins - 1);
            histogram[(size_t) b] += m / loudest;
            ++peaks;
        }

        if (peaks >= 2)
            ++frames;
    }
};

} // namespace PitchDsp
