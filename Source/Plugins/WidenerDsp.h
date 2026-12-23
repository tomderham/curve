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

// The Widener's processing, with no JUCE, so the tests build it on its own. Four models: Spread (below), Width
// (stereo width with a correlation guard), Double (another take of the part, see Double) and Micro-Pitch (the
// classic studio doubler, see MicroPitch).
//
// Why it's built in mid and side: with L = M + S and R = M - S, the mono sum L + R is 2M whatever S is,
// so anything the Widener adds to the side is gone in mono, and the mono sum is the dry sound. No fixed
// filter can also leave each side uncolored: with S = D M, |1 + D| = |1 - D| = 1 has only D = 0. So the
// side is made of a copy of the mid that is uncorrelated with it within each critical band: then each
// side's spectrum, smoothed as the ear hears it, is the mid's raised by the same amount at every
// frequency, and only fine ripple, finer than the ear resolves, differs between the sides.
//
// Spread (mono to stereo):
//
//   mid -> decorrelator (gated by the transient guard) -> Bass Mono high-pass -> x Amount -> + input side -> side
//   L = mid + side, R = mid - side
//
// The decorrelator (see Decorrelator) splits the mid into three bands and gives each a velvet-noise filter:
// sparse taps of +-1 under a decaying envelope, cheap, and spread over the delays the band needs to be
// uncorrelated, from 1.5-12 ms for the highs to 6-50 ms for the lows. prepare() designs the taps so that, in
// every third octave, the copy has the mid's level and hardly any correlation with it.
//
// The transient guard turns the decorrelator's input down on an attack (a fast envelope over a slow one,
// looking 1.5 ms ahead), so a pick or a consonant barely reaches the side: the attack stays in the center,
// sharp, and the side fills in behind it.
//
// Sample-rate independent, no latency, no allocation after prepare(). Sleeps when the input and the
// decorrelator's tail are silent.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <utility>
#include <memory>
#include <vector>

namespace WidenerDsp
{
constexpr double pi = 3.14159265358979323846;

constexpr double minBassMonoHz = 20.0, maxBassMonoHz = 500.0;

//==============================================================================
/** Small, deterministic random numbers (the same sequence on every platform). */
class Random
{
public:
    explicit Random (uint32_t seed = 1) noexcept : state (seed * 2654435761u + 0x9e3779b9u) {}

    uint32_t next() noexcept
    {
        // xorshift32
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    /** Uniform in [0, 1). */
    double uniform() noexcept    { return (next() >> 8) * (1.0 / 16777216.0); }

private:
    uint32_t state;
};

//==============================================================================
/** A second-order section, transposed direct form II, with its coefficients in double. */
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double s1 = 0.0, s2 = 0.0;

    static Biquad highPass (double hz, double q, double sampleRate) noexcept
    {
        const double w = 2.0 * pi * std::min (hz, 0.45 * sampleRate) / sampleRate;
        const double cosw = std::cos (w), alpha = std::sin (w) / (2.0 * q), a0 = 1.0 + alpha;
        Biquad f;
        f.b0 = (1.0 + cosw) * 0.5 / a0;
        f.b1 = -(1.0 + cosw) / a0;
        f.b2 = f.b0;
        f.a1 = -2.0 * cosw / a0;
        f.a2 = (1.0 - alpha) / a0;
        return f;
    }

    static Biquad lowPass (double hz, double q, double sampleRate) noexcept
    {
        const double w = 2.0 * pi * std::min (hz, 0.45 * sampleRate) / sampleRate;
        const double cosw = std::cos (w), alpha = std::sin (w) / (2.0 * q), a0 = 1.0 + alpha;
        Biquad f;
        f.b0 = (1.0 - cosw) * 0.5 / a0;
        f.b1 = (1.0 - cosw) / a0;
        f.b2 = f.b0;
        f.a1 = -2.0 * cosw / a0;
        f.a2 = (1.0 - alpha) / a0;
        return f;
    }

    std::complex<double> response (double hz, double sampleRate) const noexcept
    {
        const auto z1 = std::polar (1.0, -2.0 * pi * hz / sampleRate), z2 = z1 * z1;
        return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
    }

    void setCoefficientsFrom (const Biquad& o) noexcept    { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    void clear() noexcept                                    { s1 = s2 = 0.0; }

    double process (double x) noexcept
    {
        const double y = b0 * x + s1;
        s1 = b1 * x - a1 * y + s2;
        s2 = b2 * x - a2 * y;
        return y;
    }

    void flushDenormals() noexcept
    {
        if (std::abs (s1) < 1e-25) s1 = 0.0;
        if (std::abs (s2) < 1e-25) s2 = 0.0;
    }
};

//==============================================================================
/** A sparse velvet-noise sequence: one tap of +-1 at a random place in each cell of a regular grid, from a
    start delay to an end delay, under an exponential envelope. */
struct Velvet
{
    struct Tap { int delay; float gain; };

    double startSeconds, endSeconds, tapsPerSecond, endLevelDb;

    void make (std::vector<Tap>& out, double sampleRate, Random& random) const
    {
        const double cell = sampleRate / tapsPerSecond;
        const double start = startSeconds * sampleRate;
        const int count = std::max (1, (int) std::lround ((endSeconds - startSeconds) * tapsPerSecond));
        const double decay = std::log (std::pow (10.0, endLevelDb / 20.0)) / ((endSeconds - startSeconds) * sampleRate);
        out.clear();
        double energy = 0.0;
        for (int k = 0; k < count; ++k)
        {
            const double offset = (k + random.uniform()) * cell;
            const int delay = (int) std::floor (start + offset);
            const double gain = std::exp (decay * offset) * ((random.next() & 0x10000u) != 0 ? 1.0 : -1.0);
            out.push_back ({ delay, (float) gain });
            energy += gain * gain;
        }
        const double norm = 1.0 / std::sqrt (energy);
        for (auto& t : out) t.gain = (float) (t.gain * norm);
    }
};

//==============================================================================
/** The decorrelator: makes a copy of a sound that, within each critical band, is uncorrelated with it, at
    the same level.

    A filter's output is uncorrelated with its input in a band of width B only if its energy lies at delays
    well over 1 / B: a third octave is about 60 Hz wide at 250 Hz (17 ms) but 2 kHz wide at 8 kHz (0.5 ms). So
    one short filter can't serve every band: long enough for the lows, it smears the highs, where attacks
    are; short enough for the highs, the lows stay correlated. The input is split into three bands by
    power-complementary crossovers (second-order Butterworth low- and high-passes, whose squared magnitudes sum
    to 1, so uncorrelated bands add up to the input's level at every frequency), and each band gets its own
    velvet-noise sequence, with taps over the delays its frequencies need: the lows from 6 to 50 ms, the mids
    from 3 to 24 ms, the highs from 1.5 to 12 ms. A sharp attack's highs reach the side within a few
    milliseconds and are gone soon after; only the lows linger, as they would in a small room.

    Of a set of candidate sequences, design() keeps the one whose response, averaged over each third octave,
    is closest to ideal: power 1 (each side keeps the input's tone) and an average near 0 (uncorrelated).
    No tap is earlier than earliestSeconds, which leaves the transient guard that long to look ahead. */
class Decorrelator
{
public:
    using Tap = Velvet::Tap;

    static constexpr double lowCrossoverHz = 700.0, highCrossoverHz = 2800.0;
    static constexpr double earliestSeconds = 0.0015;
    static constexpr int candidates = 16;
    static constexpr int refinementPasses = 8;
    static constexpr int bands = 3;

    static constexpr std::array<Velvet, bands> sequences {{
        { 0.0060, 0.050,  800.0, -12.0 },
        { 0.0030, 0.024, 1200.0, -15.0 },
        { earliestSeconds, 0.012, 2000.0, -18.0 },
    }};

    /** Picks the best of the candidate sequences for this sample rate. 'seedBase' chooses a different family
        of candidates (for a second, independent decorrelator). */
    void design (double sampleRate, uint32_t seedBase = 1)
    {
        // The design takes tens of milliseconds, and is the same for every instance at a rate and seed: the
        // first to need one makes it, and the rest copy it.
        static std::mutex cacheLock;
        static std::vector<std::pair<std::pair<double, uint32_t>, std::array<std::vector<Tap>, bands>>> cache;
        static std::vector<double> cachedScores;
        {
            const std::lock_guard<std::mutex> lock (cacheLock);
            for (size_t i = 0; i < cache.size(); ++i)
                if (cache[i].first == std::make_pair (sampleRate, seedBase))
                {
                    setUp (sampleRate);
                    taps = cache[i].second;
                    designScore = cachedScores[i];
                    allocate (sampleRate);
                    return;
                }
        }
        setUp (sampleRate);
        search (sampleRate, seedBase);
        allocate (sampleRate);
        const std::lock_guard<std::mutex> lock (cacheLock);
        cache.push_back ({ { sampleRate, seedBase }, taps });
        cachedScores.push_back (designScore);
    }

private:
    void setUp (double sampleRate)
    {
        rate = sampleRate;
        lowSplit[0] = lowSplit[1] = Biquad::lowPass (lowCrossoverHz, std::sqrt (0.5), sampleRate);
        highSplit[0] = highSplit[1] = Biquad::highPass (lowCrossoverHz, std::sqrt (0.5), sampleRate);
        upperLow = Biquad::lowPass (highCrossoverHz, std::sqrt (0.5), sampleRate);
        upperHigh = Biquad::highPass (highCrossoverHz, std::sqrt (0.5), sampleRate);
    }

    void search (double sampleRate, uint32_t seedBase)
    {
        // A few random candidates; then the best is refined one tap at a time: flipping its sign, or moving it
        // within its cell, kept whenever that brings the response closer to ideal. Neither changes the
        // envelope's energy.
        Grid grid (sampleRate, *this);
        double bestScore = 1e30;
        std::array<std::vector<Tap>, bands> candidate;
        for (int c = 0; c < candidates; ++c)
        {
            Random random (seedBase * 1000u + (uint32_t) c);
            for (size_t b = 0; b < (size_t) bands; ++b)
                sequences[b].make (candidate[b], sampleRate, random);
            const double score = grid.evaluate (grid.response (candidate)).objective;
            if (score < bestScore)
            {
                bestScore = score;
                taps = candidate;
            }
        }

        Random random (seedBase * 7919u + 17u);
        auto h = grid.response (taps);
        auto current = grid.evaluate (h);
        std::vector<std::complex<double>> trial (h.size());
        for (int pass = 0; pass < refinementPasses; ++pass)
        {
            for (size_t b = 0; b < (size_t) bands; ++b)
            {
                const double cell = sampleRate / sequences[b].tapsPerSecond, start = sequences[b].startSeconds * sampleRate;
                for (size_t k = 0; k < taps[b].size(); ++k)
                {
                    for (int move = 0; move < 3; ++move)
                    {
                        Tap next = taps[b][k];
                        if (move == 0)
                            next.gain = -next.gain;
                        else
                            next.delay = (int) std::floor (start + ((double) k + random.uniform()) * cell);
                        if (move > 0 && next.delay == taps[b][k].delay)   // the same place: nothing to try
                            continue;

                        grid.swapTap (h, trial, b, taps[b][k], next);
                        const auto score = grid.evaluate (trial);
                        if (score.objective < current.objective)
                        {
                            h.swap (trial);
                            current = score;
                            taps[b][k] = next;
                        }
                    }
                }
            }
        }
        designScore = current.worst;
    }

    void allocate (double sampleRate)
    {
        int longest = 0;
        for (const auto& band : taps)
            for (const auto& t : band) longest = std::max (longest, t.delay);
        size_t size = 1;
        while (size < (size_t) longest + 1) size <<= 1;
        for (auto& b : buffers) b.assign (size, 0.0f);
        mask = size - 1;
        write = 0;
        tailSamples = longest + 1;
        lookahead = (size_t) std::floor (earliestSeconds * sampleRate);
        clear();
    }

public:
    void clear() noexcept
    {
        for (auto& b : buffers) std::fill (b.begin(), b.end(), 0.0f);
        for (auto* f : { &lowSplit[0], &lowSplit[1], &highSplit[0], &highSplit[1], &upperLow, &upperHigh }) f->clear();
    }

    /** 'gate' is the transient guard's gain, applied to the input of lookahead samples ago, just before the
        earliest tap reads it. */
    float process (float x, float gate) noexcept
    {
        // The band inputs. lowSplit and highSplit hold two copies of the same filter; the second, for the
        // upper bands' split, is fed from the first's high-pass output.
        const double low = lowSplit[0].process (x);
        const double upper = highSplit[0].process (x);
        const double mid = upperLow.process (upper);
        const double high = upperHigh.process (upper);
        buffers[0][write] = (float) low;
        buffers[1][write] = (float) mid;
        buffers[2][write] = (float) high;
        const size_t gated = (write - lookahead) & mask;
        for (auto& b : buffers) b[gated] *= gate;

        float y = 0.0f;
        for (size_t b = 0; b < (size_t) bands; ++b)
        {
            const auto& buffer = buffers[b];
            for (const auto& t : taps[b])
                y += t.gain * buffer[(write - (size_t) t.delay) & mask];
        }
        write = (write + 1) & mask;
        return y;
    }

    void flushDenormals() noexcept
    {
        for (auto* f : { &lowSplit[0], &highSplit[0], &upperLow, &upperHigh }) f->flushDenormals();
    }

    const std::array<std::vector<Tap>, bands>& getTaps() const noexcept    { return taps; }
    int getTailSamples() const noexcept                                    { return tailSamples; }
    double getDesignScore() const noexcept                                 { return designScore; }

    /** The whole response at a frequency, crossovers included, for the tests. */
    std::complex<double> response (double hz) const
    {
        const auto split = bandResponses (hz);
        std::complex<double> sum;
        for (size_t b = 0; b < (size_t) bands; ++b)
            sum += split[b] * sequenceResponse (taps[b], hz, rate);
        return sum;
    }

private:
    std::array<std::vector<Tap>, bands> taps;
    std::array<std::vector<float>, bands> buffers;
    std::array<Biquad, 2> lowSplit, highSplit;
    Biquad upperLow, upperHigh;
    size_t mask = 0, write = 0, lookahead = 0;
    int tailSamples = 0;
    double rate = 48000.0, designScore = 0.0;

    std::array<std::complex<double>, bands> bandResponses (double hz) const
    {
        const auto upper = highSplit[0].response (hz, rate);
        return { lowSplit[0].response (hz, rate), upper * upperLow.response (hz, rate), upper * upperHigh.response (hz, rate) };
    }

    static std::complex<double> sequenceResponse (const std::vector<Tap>& taps, double hz, double sampleRate)
    {
        std::complex<double> sum;
        for (const auto& t : taps)
            sum += (double) t.gain * std::polar (1.0, -2.0 * pi * hz * t.delay / sampleRate);
        return sum;
    }

    /** The crossovers' responses on a frequency grid, and the scoring of candidate sequences against them. */
    struct Grid
    {
        static constexpr double step = 4.0;   // Hz: well under the finest ripple's spacing, 1 / 50 ms
        double sampleRate, top;
        size_t points;
        std::array<std::vector<std::complex<double>>, bands> split;

        Grid (double gridRate, const Decorrelator& d)
            : sampleRate (gridRate), top (std::min (16000.0 * 1.13, 0.45 * gridRate)), points ((size_t) (top / step) + 1)
        {
            for (auto& s : split) s.resize (points);
            for (size_t i = 0; i < points; ++i)
            {
                const auto r = d.bandResponses ((double) i * step);
                for (size_t b = 0; b < (size_t) bands; ++b) split[b][i] = r[b];
            }
        }

        /** The whole response of a set of sequences on the grid. */
        std::vector<std::complex<double>> response (const std::array<std::vector<Tap>, bands>& candidate) const
        {
            std::vector<std::complex<double>> h (points);
            for (size_t b = 0; b < (size_t) bands; ++b)
                for (const auto& t : candidate[b])
                    addTap (h, b, t, 1.0);
            return h;
        }

        /** trial = h with one tap of band b changed from 'from' to 'to'. */
        void swapTap (const std::vector<std::complex<double>>& h, std::vector<std::complex<double>>& trial,
                      size_t b, const Tap& from, const Tap& to) const
        {
            trial = h;
            addTap (trial, b, from, -1.0);
            addTap (trial, b, to, 1.0);
        }

        struct Score { double objective, worst; };

        /** How far from ideal, in third-octave bands from 250 Hz to 16 kHz: in each, the power's deviation
            from 1 (in dB, over 1 dB) and the size of the band's average response (its correlation with the
            input, over the bound below). The real part of that average colors each side (|1 +- a D|), and
            with the imaginary part it sets the coherence between the sides. 'worst' is the largest of these;
            'objective', which the design minimizes, is their sum of squares plus the worst, so that every
            band counts but the worst most. */
        Score evaluate (const std::vector<std::complex<double>>& h) const
        {
            double worst = 0.0, sum = 0.0;
            for (double centre = 250.0; centre <= 16000.0 * 1.01 && centre * 1.1225 <= top; centre *= std::pow (2.0, 1.0 / 3.0))
            {
                const auto lo = (size_t) (centre / 1.1225 / step), hi = (size_t) (centre * 1.1225 / step);
                double power = 0.0;
                std::complex<double> mean;
                for (size_t i = lo; i <= hi; ++i)
                {
                    power += std::norm (h[i]);
                    mean += h[i];
                }
                const double n = (double) (hi - lo + 1);
                const double tone = std::abs (10.0 * std::log10 (power / n)) / 1.0;
                const double correlation = std::abs (mean / n) / correlationBound (centre);
                worst = std::max ({ worst, tone, correlation });
                sum += tone * tone + correlation * correlation;
            }
            return { sum + worst, worst };
        }

        void addTap (std::vector<std::complex<double>>& h, size_t b, const Tap& t, double sign) const
        {
            const auto rotate = std::polar (1.0, -2.0 * pi * step * t.delay / sampleRate);
            std::complex<double> p (sign * t.gain, 0.0);
            for (size_t i = 0; i < points; ++i)
            {
                h[i] += split[b][i] * p;
                p *= rotate;
            }
        }

        /** What a band's average can reach with the sequence's length: looser at the bottom, where a third
            octave spans only a couple of the response's ripples. */
        static double correlationBound (double hz)    { return hz < 400.0 ? 0.25 : hz < 800.0 ? 0.15 : 0.1; }
    };
};

//==============================================================================
/** The transient guard's gain, for the decorrelator's input. It listens to the mid's upper frequencies, where
    an attack stands out (a pick, a consonant, a drum hit), and compares a fast power envelope (1.5 ms) with
    a slow one (40 ms). While the fast stays within about 4 dB of the slow (a steady sound, a chord ringing,
    noise), the gain is 1; when it jumps over (an attack), the gain falls by the excess to the power of the
    amount, and comes back over about 15 ms as the slow one catches up. Its input is delayed by the
    decorrelator's earliest tap, so the gain is down before the attack reaches the side. */
class TransientGuard
{
public:
    static constexpr double detectorHz = 1000.0;
    static constexpr float thresholdRatio = 2.5f;   // power: about 4 dB

    void prepare (double sampleRate) noexcept
    {
        const auto coefficient = [sampleRate] (double seconds) { return (float) std::exp (-1.0 / (seconds * sampleRate)); };
        fastCoefficient = coefficient (0.0015);
        slowCoefficient = coefficient (0.040);
        downCoefficient = coefficient (0.0003);
        upCoefficient = coefficient (0.015);
        detector[0] = Biquad::highPass (detectorHz, std::sqrt (0.5), sampleRate);
        clear();
    }

    void clear() noexcept    { fast = slow = 0.0f; gain = 1.0f; detector[0].clear(); }

    float process (float x, float amount) noexcept
    {
        const auto h = (float) detector[0].process (x);
        const float p = h * h;
        fast = p + fastCoefficient * (fast - p);
        slow = p + slowCoefficient * (slow - p);
        if (slow < 1e-24f) { slow = 0.0f; fast = std::max (fast, 0.0f); }

        float target = 1.0f;
        const float limit = thresholdRatio * slow;
        if (amount > 0.0f && fast > limit && fast > 1e-12f)
            target = std::pow ((limit + 1e-12f) / fast, amount);
        gain = target + (target < gain ? downCoefficient : upCoefficient) * (gain - target);
        return gain;
    }

    void flushDenormals() noexcept    { detector[0].flushDenormals(); }

private:
    float fastCoefficient = 0.0f, slowCoefficient = 0.0f, downCoefficient = 0.0f, upCoefficient = 0.0f;
    float fast = 0.0f, slow = 0.0f, gain = 1.0f;
    std::array<Biquad, 1> detector;
};

//==============================================================================
struct SpreadControls
{
    double amount = 0.7;          // 0 .. 1: the added side against the mid; the bands' coherence is (1 - a^2) / (1 + a^2)
    double bassMonoHz = 150.0;    // nothing is added below this
    double guard = 0.5;           // 0 .. 1: how far attacks are kept out of the side. Not a control in the plug-in,
                                  // which leaves it at 0.5 (decided 2026-12-13: on real material it changes only the
                                  // side's peaks, by 1-2 dB, so it stays on as insurance for very percussive sounds)
};

/** Spread: makes stereo from a mono sound (or widens a stereo one) by adding a decorrelated copy of the mid
    to the side. The mono sum is the input's. */
class Spread
{
public:
    void setControls (const SpreadControls& c) noexcept
    {
        controls = c;
        if (sampleRate > 0.0)
            updateFilters();
    }

    const SpreadControls& getControls() const noexcept    { return controls; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        decorrelator.design (sampleRate);
        guard.prepare (sampleRate);
        glide = (float) (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
        updateFilters();
        reset();
    }

    void reset() noexcept
    {
        decorrelator.clear();
        guard.clear();
        for (auto& f : highPass) f.clear();
        amount = (float) clampAmount (controls.amount);
        quietSamples = 0;
        asleep = true;
    }

    /** In place. With monoInput, 'left' holds the input and 'right' is written; otherwise both hold a stereo
        input. Either way they hold the stereo output after. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        const auto target = (float) clampAmount (controls.amount);
        const auto guardAmount = (float) std::clamp (controls.guard, 0.0, 1.0);

        if (asleep && std::abs (target - amount) <= 0.0f)
        {
            if (! anyAbove (left, right, monoInput, numSamples))
            {
                if (monoInput)
                    std::copy (left, left + numSamples, right);
                return;
            }
            asleep = false;
        }

        bool loud = false;
        for (int n = 0; n < numSamples; ++n)
        {
            const float l = left[n];
            const float r = monoInput ? l : right[n];
            const float mid = monoInput ? l : 0.5f * (l + r);
            const float inSide = monoInput ? 0.0f : 0.5f * (l - r);
            loud = loud || std::abs (l) > silence || std::abs (r) > silence;

            double s = decorrelator.process (mid, guard.process (mid, guardAmount));
            for (auto& f : highPass) s = f.process (s);

            amount += glide * (target - amount);
            const float side = inSide + amount * (float) s;
            left[n] = mid + side;
            right[n] = mid - side;
        }

        for (auto& f : highPass) f.flushDenormals();
        decorrelator.flushDenormals();
        guard.flushDenormals();
        amount = std::abs (amount - target) < 1e-6f ? target : amount;

        quietSamples = loud ? 0 : quietSamples + numSamples;
        if (quietSamples > decorrelator.getTailSamples() + (int) (0.2 * sampleRate))
        {
            reset();   // the tail has died away: start from clean state, and sleep
        }
    }

    bool isAsleep() const noexcept                       { return asleep; }
    const Decorrelator& getDecorrelator() const noexcept { return decorrelator; }

private:
    static constexpr float silence = 1e-6f;   // -120 dBFS

    SpreadControls controls;
    double sampleRate = 0.0;
    Decorrelator decorrelator;
    TransientGuard guard;
    std::array<Biquad, 2> highPass;   // fourth-order Butterworth
    float amount = 0.0f, glide = 0.0f;
    int quietSamples = 0;
    bool asleep = true;

    static double clampAmount (double a) noexcept    { return std::clamp (a, 0.0, 1.0); }

    void updateFilters() noexcept
    {
        const double hz = std::clamp (controls.bassMonoHz, minBassMonoHz, maxBassMonoHz);
        highPass[0].setCoefficientsFrom (Biquad::highPass (hz, 0.54119610, sampleRate));
        highPass[1].setCoefficientsFrom (Biquad::highPass (hz, 1.30656296, sampleRate));
    }

    static bool anyAbove (const float* left, const float* right, bool monoInput, int numSamples) noexcept
    {
        for (int n = 0; n < numSamples; ++n)
            if (std::abs (left[n]) > silence || (! monoInput && std::abs (right[n]) > silence))
                return true;
        return false;
    }
};
//==============================================================================
struct WidthControls
{
    double width = 1.0;           // 0 (mono) .. 2: the side's gain
    double bassMonoHz = 0.0;      // 0 is off; otherwise the side is high-passed here (minBassMonoHz .. maxBassMonoHz)
    bool guard = true;            // the correlation guard
};

/** Width: stereo width for a stereo input, 0 to 200%. In mid and side, only the side changes, so the mono sum is
    always the input's.

    Over 100%, the sides grow less alike, and where the side outweighs the mid they turn out of phase with each
    other (correlation below 0): the sound goes vague and phasey on speakers and comes from no place. The
    correlation guard keeps every band's correlation at 0 or above: it measures the mid's and the side's power in
    three bands (below 700 Hz, to 2.8 kHz, above), and since the sides' correlation is (Pm - Ps) / (Pm + Ps),
    limits that band's width to sqrt (Pm / Ps). It only holds back widening: it never narrows below 100%, so at
    100% or less the input passes as it is, even a band that's already out of phase.

    The bands' widths are applied as shelves on the side, side x wHigh + (wMid - wHigh) x LP2800 (side) + (wLow -
    wMid) x LP700 (side), so when the three agree the side is just scaled, with no filter in the path. Bass Mono
    high-passes the side (fourth-order Butterworth). The output is written as the input plus the change in the
    side, so at 100% with Bass Mono off it's the input, bit for bit. No latency. */
class Width
{
public:
    void setControls (const WidthControls& c) noexcept
    {
        controls = c;
        if (sampleRate > 0.0)
            updateFilters();
    }

    const WidthControls& getControls() const noexcept    { return controls; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const double q = std::sqrt (0.5);
        shelfLow = Biquad::lowPass (Decorrelator::lowCrossoverHz, q, sampleRate);
        shelfHigh = Biquad::lowPass (Decorrelator::highCrossoverHz, q, sampleRate);
        for (auto* m : { &midBands, &sideBands })
        {
            (*m)[0] = Biquad::lowPass (Decorrelator::lowCrossoverHz, q, sampleRate);
            (*m)[1] = Biquad::highPass (Decorrelator::lowCrossoverHz, q, sampleRate);
            (*m)[2] = Biquad::lowPass (Decorrelator::highCrossoverHz, q, sampleRate);
            (*m)[3] = Biquad::highPass (Decorrelator::highCrossoverHz, q, sampleRate);
        }
        powerCoefficient = (float) std::exp (-1.0 / (0.2 * sampleRate));
        limitDown = (float) (1.0 - std::exp (-1.0 / (0.03 * sampleRate)));
        limitUp = (float) (1.0 - std::exp (-1.0 / (0.5 * sampleRate)));
        glide = (float) (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
        updateFilters();
        reset();
    }

    void reset() noexcept
    {
        for (auto* f : { &shelfLow, &shelfHigh }) f->clear();
        for (auto& f : midBands) f.clear();
        for (auto& f : sideBands) f.clear();
        for (auto& f : bassMono) f.clear();
        midPower.fill (0.0f);
        sidePower.fill (0.0f);
        width = (float) clampWidth (controls.width);
        bandWidth.fill (width);
    }

    /** In place, on a stereo input. */
    void process (float* left, float* right, int numSamples) noexcept
    {
        const auto target = (float) clampWidth (controls.width);
        const bool bass = controls.bassMonoHz > 0.0;

        for (int n = 0; n < numSamples; ++n)
        {
            const float l = left[n], r = right[n];
            const float mid = 0.5f * (l + r), side = 0.5f * (l - r);
            width += glide * (target - width);
            if (std::abs (width - target) < 1e-6f)
                width = target;

            // The guard's limits, per band.
            std::array<float, 3> wanted { width, width, width };
            if (controls.guard)
            {
                const std::array<float, 3> m = split (midBands, mid), sd = split (sideBands, side);
                for (size_t b = 0; b < 3; ++b)
                {
                    midPower[b] = m[b] * m[b] + powerCoefficient * (midPower[b] - m[b] * m[b]);
                    sidePower[b] = sd[b] * sd[b] + powerCoefficient * (sidePower[b] - sd[b] * sd[b]);
                    if (width > 1.0f && sidePower[b] > 1e-12f)
                        wanted[b] = std::min (width, std::max (1.0f, std::sqrt (midPower[b] / sidePower[b])));
                }
            }
            for (size_t b = 0; b < 3; ++b)
            {
                bandWidth[b] += (wanted[b] < bandWidth[b] ? limitDown : limitUp) * (wanted[b] - bandWidth[b]);
                if (std::abs (bandWidth[b] - wanted[b]) < 1e-6f)
                    bandWidth[b] = wanted[b];
            }

            double s = side;
            if (bass)
                for (auto& f : bassMono) s = f.process (s);

            const double low = shelfLow.process (s), lowMid = shelfHigh.process (s);
            const double newSide = bandWidth[2] * s + (bandWidth[1] - bandWidth[2]) * lowMid + (bandWidth[0] - bandWidth[1]) * low;
            const auto change = (float) (newSide - side);
            left[n] = l + change;
            right[n] = r - change;
        }

        for (auto* f : { &shelfLow, &shelfHigh }) f->flushDenormals();
        for (auto& f : midBands) f.flushDenormals();
        for (auto& f : sideBands) f.flushDenormals();
        for (auto& f : bassMono) f.flushDenormals();
        for (auto* p : { &midPower, &sidePower })
            for (auto& v : *p) if (v < 1e-24f) v = 0.0f;
    }

    /** The guard's current width in each band (low, mid, high), for the editor and the tests. */
    const std::array<float, 3>& getBandWidths() const noexcept    { return bandWidth; }

private:
    WidthControls controls;
    double sampleRate = 0.0;
    Biquad shelfLow, shelfHigh;
    std::array<Biquad, 4> midBands, sideBands;   // low-pass 700; high-pass 700, then low- and high-pass 2800
    std::array<Biquad, 2> bassMono;
    std::array<float, 3> midPower {}, sidePower {}, bandWidth {};
    float width = 1.0f, glide = 0.0f, powerCoefficient = 0.0f, limitDown = 0.0f, limitUp = 0.0f;

    static double clampWidth (double w) noexcept    { return std::clamp (w, 0.0, 2.0); }

    static std::array<float, 3> split (std::array<Biquad, 4>& f, float x) noexcept
    {
        const double low = f[0].process (x), upper = f[1].process (x);
        return { (float) low, (float) f[2].process (upper), (float) f[3].process (upper) };
    }

    void updateFilters() noexcept
    {
        const double hz = std::clamp (controls.bassMonoHz, minBassMonoHz, maxBassMonoHz);
        bassMono[0].setCoefficientsFrom (Biquad::highPass (hz, 0.54119610, sampleRate));
        bassMono[1].setCoefficientsFrom (Biquad::highPass (hz, 1.30656296, sampleRate));
    }
};
//==============================================================================
/** A delay line read at a fractional, moving delay, with 4-point Hermite interpolation. */
class DelayLine
{
public:
    void allocate (int maxSamples)
    {
        size_t size = 1;
        while (size < (size_t) maxSamples + 4) size <<= 1;
        buffer.assign (size, 0.0f);
        mask = size - 1;
        write = 0;
    }

    void clear() noexcept    { std::fill (buffer.begin(), buffer.end(), 0.0f); }
    void push (float x) noexcept    { buffer[write] = x; write = (write + 1) & mask; }

    /** The sample 'delay' samples before the last one pushed (delay >= 1). */
    float read (double delay) const noexcept
    {
        const double position = (double) write - 1.0 - delay;
        const auto whole = (long long) std::floor (position);
        const auto f = (float) (position - (double) whole);
        const auto at = [this, whole] (long long k) { return buffer[(size_t) (whole + k) & mask]; };
        const float xm1 = at (-1), x0 = at (0), x1 = at (1), x2 = at (2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    /** The nearest sample, for control signals. */
    float readNearest (double delay) const noexcept
    {
        return buffer[(size_t) ((long long) write - 1 - (long long) std::lround (delay)) & mask];
    }

private:
    std::vector<float> buffer;
    size_t mask = 0, write = 0;
};

//==============================================================================
/** After a reset, a delay line holds silence: a read at a lag would bring the input in abruptly once the lag
    has passed, mid-note, a click. This counts the samples since the reset and gives the gain for a read at a
    lag: 0 until the input reaches it, then up to 1 over 5 ms. */
class WarmUp
{
public:
    void prepare (double sampleRate) noexcept    { fade = std::max (1.0, 0.005 * sampleRate); }
    void reset() noexcept                        { samples = 0.0; }
    void tick() noexcept                         { samples = std::min (samples + 1.0, 1e9); }
    bool done (double longestLag) const noexcept { return samples > longestLag + fade; }

    float gain (double lag) const noexcept
    {
        return (float) std::clamp ((samples - lag - 1.0) / fade, 0.0, 1.0);
    }

private:
    double samples = 1e9, fade = 240.0;
};

//==============================================================================
enum class Source { guitar = 0, vocal = 1 };
enum class Layout { side = 0, center = 1 };
enum class Quality { live = 0, studio = 1 };

/** Studio's latency: the dry sound is held back this long, so that the double can come before it as well
    as after. */
constexpr double studioLatencySeconds = 0.030;

struct DoubleControls
{
    Source source = Source::guitar;
    Layout layout = Layout::side;
    Quality quality = Quality::live;
    double tightness = 0.5;       // 0 loose .. 1 tight: how far the double's timing, pitch, level and tone stray
    double levelDb = 0.0;         // the double(s) against the dry sound
    double monoFold = 0.0;        // 0 Natural (each take on its own side) .. 1 Complementary (mono is the dry sound)
    double bassMonoHz = 0.0;      // 0 is off
    double attackDuckScale = 1.0; // for listening comparisons only; the plug-in leaves it at 1
};

/** How a source's takes differ, at the loosest and the tightest. */
struct Feel
{
    double minDelayMs, maxDelayMsLoose, maxDelayMsTight;    // the double's lag behind the dry sound, per note
    double pitchCentsLoose, pitchCentsTight;                // spread (standard deviation) of each note's tuning
    double levelDbLoose, levelDbTight;                      // spread of each note's level
    double toneDbLoose, toneDbTight;                        // spread of each note's brightness (a shelf above 1.5 kHz)
    double onsetRatio;                                      // power: how far over the slow envelope a note starts
    double fastSeconds, slowSeconds, refractorySeconds;     // the onset detector's envelopes, and its dead time
    double attackDuckDb;                                    // how far the double's attacks are turned down
    double sibilanceDuckDb;                                 // how far the double's sibilants are turned down
    double crossfadeMs;                                     // the splice from one note's lag to the next's
    double sideBalanceDb;                                   // Side layout, Live: the double's lift, so that it sounds as loud as the dry sound
    double studioSpreadMsLoose, studioSpreadMsTight;        // Studio: how far before or after the dry sound the double may come
};

inline const Feel& feelOf (Source s) noexcept
{
    static const Feel guitar { 9.0, 32.0, 16.0,   5.0, 1.5,   1.5, 0.5,   1.0, 0.3,   2.0, 0.006, 0.050, 0.070,   3.0,  0.0,   6.0,  2.0,  18.0,  9.0 };
    static const Feel vocal  { 12.0, 40.0, 22.0,  8.0, 2.5,   2.0, 0.7,   1.0, 0.3,   1.6, 0.005, 0.080, 0.120,   0.0, 10.0,  10.0,  1.5,  18.0, 10.0 };
    return s == Source::vocal ? vocal : guitar;
}

//==============================================================================
/** Finds where notes (or syllables) start. In each of four bands (around 300 Hz, 1, 3 and 8 kHz) it compares a
    fast power envelope with a slow one; a note starts when the fast one jumps over the slow one in at least two
    bands at once, above a floor, with a dead time after each. A pick or a consonant is broadband and rises in
    every band together; notes ringing together beat, but each beat rises in one band, not across them, so it
    isn't taken for a note. The fast envelope has to be slow enough for that: at 2 ms it follows the ripple
    between a held chord's strings, and finds notes that aren't there, each one a jump in the double. Its delay
    is the fast envelope's, a few milliseconds, within the double's shortest lag. */
class OnsetDetector
{
public:
    static constexpr int bands = 4;

    void prepare (const Feel& feel, double sampleRate) noexcept
    {
        const auto coefficient = [sampleRate] (double seconds) { return (float) std::exp (-1.0 / (seconds * sampleRate)); };
        fastCoefficient = coefficient (feel.fastSeconds);
        slowCoefficient = coefficient (feel.slowSeconds);
        ratio = (float) feel.onsetRatio;
        refractory = (int) (feel.refractorySeconds * sampleRate);
        const std::array<double, bands> centres { 300.0, 1000.0, 3000.0, 8000.0 };
        for (size_t b = 0; b < (size_t) bands; ++b)
        {
            const double hz = std::min (centres[b], 0.4 * sampleRate);
            filters[b][0] = Biquad::highPass (hz / 1.6, std::sqrt (0.5), sampleRate);
            filters[b][1] = Biquad::lowPass (hz * 1.6, std::sqrt (0.5), sampleRate);
        }
        clear();
    }

    void clear() noexcept
    {
        fast.fill (0.0f);
        slow.fill (0.0f);
        wait = 0;
        for (auto& f : filters) { f[0].clear(); f[1].clear(); }
    }

    bool process (float x) noexcept
    {
        int rising = 0;
        float total = 0.0f;
        for (size_t b = 0; b < (size_t) bands; ++b)
        {
            const auto h = (float) filters[b][1].process (filters[b][0].process (x));
            const float p = h * h;
            fast[b] = p + fastCoefficient * (fast[b] - p);
            slow[b] = p + slowCoefficient * (slow[b] - p);
            total += fast[b];
            if (fast[b] > ratio * slow[b] && fast[b] > bandFloor)
                ++rising;
        }
        if (wait > 0)
        {
            --wait;
            return false;
        }
        if (rising >= 2 && total > floorPower)
        {
            wait = refractory;
            return true;
        }
        return false;
    }

    void flushDenormals() noexcept
    {
        for (size_t b = 0; b < (size_t) bands; ++b)
        {
            filters[b][0].flushDenormals();
            filters[b][1].flushDenormals();
            if (fast[b] < 1e-24f) fast[b] = 0.0f;
            if (slow[b] < 1e-24f) slow[b] = 0.0f;
        }
    }

private:
    static constexpr float floorPower = 1e-6f;   // -60 dBFS, all bands together
    static constexpr float bandFloor = 1e-9f;    // -90 dBFS in a band
    float fastCoefficient = 0.0f, slowCoefficient = 0.0f, ratio = 2.0f;
    std::array<float, bands> fast {}, slow {};
    std::array<std::array<Biquad, 2>, bands> filters;
    int refractory = 0, wait = 0;
};

/** A Gaussian-ish random number (the sum of three uniforms), mean 0, standard deviation 1, within +-3. */
inline double gaussian (Random& r) noexcept
{
    return (r.uniform() + r.uniform() + r.uniform() - 1.5) * 2.0;
}

//==============================================================================
/** A splice search's spacing, in samples, for its window and the lags it tries: 1 up to 48 kHz, and in
    proportion above, so a search costs about the same at any rate. */
inline int spliceStride (double sampleRate) noexcept
{
    return std::max (1, (int) std::lround (sampleRate / 48000.0));
}

/** One double: the dry sound replayed as another take.

    It reads the dry sound from a delay line. On each note's start (from the onset detector), it picks the new
    note's lag, tuning, level and brightness at random, within the source's feel. The lag doesn't glide there:
    a second read head starts at the new lag and the two crossfade (6 ms for guitar, 10 for vocals), right as
    the dry note starts. The heads are still reading the dry sound from before the note (the lag is longer than
    the crossfade), the previous note's tail; the new note then arrives in the double whole, at its own time,
    with its own pitch. A guitar's tail is masked by the new pick, but a voice runs on, pitched, from one
    syllable into the next, and two heads reading a pitched sound out of phase partly cancel. So the new lag is
    placed, within 5 ms of the random one, where the two heads' next few milliseconds match best (the highest
    correlation): on a pitched sound that's a whole number of periods from the old lag, and the splice is
    seamless. During the note, the head's lag creeps at the rate that gives its tuning (a few cents: a
    fraction of a millisecond per second), turning back smoothly at the ends of the lag's range.

    The control gains (the duck on its attacks and sibilants, worked out on the dry sound) go through a delay
    line beside the audio and are read at the same lag, so they line up with the double exactly. */
class DoubleVoice
{
public:
    void prepare (double sampleRate, uint32_t seed)
    {
        rate = sampleRate;
        audio.allocate ((int) (0.08 * sampleRate));
        gains.allocate ((int) (0.08 * sampleRate));
        random = Random (seed);
        levelGlide = (float) (1.0 - std::exp (-1.0 / (0.010 * sampleRate)));
        toneGlide = (float) (1.0 - std::exp (-1.0 / (0.050 * sampleRate)));
        turnGlide = 1.0 / (0.3 * sampleRate);
        gainLookahead = 0.0015 * sampleRate;
        warmUp.prepare (sampleRate);
        const double w = std::exp (-2.0 * pi * 1500.0 / sampleRate);
        tiltPole = (float) w;
        reset();
    }

    void reset() noexcept
    {
        audio.clear();
        gains.clear();
        warmUp.reset();
        heads[0] = heads[1] = Head { 0.5 * (minDelay + maxDelay), 0.0, 1.0, 1.0 };
        active = 0;
        fade = 1.0f;
        level = targetLevel = 1.0f;
        tilt = targetTilt = 0.0f;
        lowState = 0.0f;
    }

    /** 'studioLag' is the dry sound's own lag in Studio (in samples), or 0 in Live. */
    void setFeel (const Feel& f, double tightness, double studioLag = 0.0) noexcept
    {
        feel = f;
        const double t = std::clamp (tightness, 0.0, 1.0);
        const auto mix = [t] (double loose, double tight) { return loose + (tight - loose) * t; };
        minDelay = feel.minDelayMs * 1e-3 * rate;
        fadeSamples = std::max (1, (int) (feel.crossfadeMs * 1e-3 * rate));
        fadeStep = 1.0f / (float) fadeSamples;
        maxDelay = mix (feel.maxDelayMsLoose, feel.maxDelayMsTight) * 1e-3 * rate;
        dryLag = studioLag;
        if (studioLag > 0.0)
        {
            // Studio: the double comes up to the spread before or after the dry sound, but never within
            // avoidSeconds of it, where the two would flange
            const double spreadSamples = mix (feel.studioSpreadMsLoose, feel.studioSpreadMsTight) * 1e-3 * rate;
            minDelay = studioLag - spreadSamples;
            maxDelay = studioLag + spreadSamples;
        }
        pitchCents = mix (feel.pitchCentsLoose, feel.pitchCentsTight);
        levelDb = mix (feel.levelDbLoose, feel.levelDbTight);
        toneDb = mix (feel.toneDbLoose, feel.toneDbTight);
    }

    /** A new note in the dry sound: the next take's note. */
    void onset() noexcept
    {
        const int next = 1 - active;
        // Lags are spread evenly over the range, so a tight take stays close and a loose one roams.
        auto& head = heads[(size_t) next];
        double target = minDelay + (maxDelay - minDelay) * random.uniform();
        if (dryLag > 0.0)
        {
            // Studio: early or late at random, by avoidSeconds to the spread
            const double avoid = avoidSeconds * rate, reach = 0.5 * (maxDelay - minDelay);
            const double offset = avoid + (reach - avoid) * random.uniform();
            target = dryLag + ((random.next() & 0x10000u) != 0 ? offset : -offset);
        }
        head.delay = splice (target, heads[(size_t) active].delay);
        head.rate = clampRate (centsToRate (pitchCents * gaussian (random)));
        head.direction = head.turn = 1.0;
        active = next;
        fade = 0.0f;
        targetLevel = (float) std::pow (10.0, levelDb * gaussian (random) / 20.0);
        targetTilt = (float) (std::pow (10.0, toneDb * gaussian (random) / 20.0) - 1.0);
    }

    /** Pushes one dry sample (and its control gain) and returns the double's. */
    float process (float dry, float gain) noexcept
    {
        audio.push (dry);
        gains.push (gain);
        warmUp.tick();

        float y = 0.0f;
        if (fade < 1.0f)
        {
            fade = std::min (1.0f, fade + fadeStep);
            const float in = 0.5f - 0.5f * std::cos ((float) pi * fade);
            y = in * readHead (heads[(size_t) active]) + (1.0f - in) * readHead (heads[(size_t) (1 - active)]);
            advance (heads[(size_t) (1 - active)]);
        }
        else
        {
            y = readHead (heads[(size_t) active]);
        }
        advance (heads[(size_t) active]);

        if (! warmUp.done (maxDelay * 1.5))
            y *= warmUp.gain (std::max (heads[0].delay, heads[1].delay));

        level += levelGlide * (targetLevel - level);
        tilt += toneGlide * (targetTilt - tilt);
        // A high shelf above about 1.5 kHz: y + tilt x (y - its one-pole low-pass).
        lowState = y + tiltPole * (lowState - y);
        return level * (y + tilt * (y - lowState));
    }

    void flushDenormals() noexcept    { if (std::abs (lowState) < 1e-20f) lowState = 0.0f; }

    double currentDelay() const noexcept    { return heads[(size_t) active].delay; }

    /** Where the note playing now sits against the dry sound: its lag (negative is early, in Studio), its tuning
        and its level. Straight after onset(), as the note was dealt. */
    struct Take { double ms = 0.0, cents = 0.0, gain = 1.0; };
    Take currentTake() const noexcept
    {
        const auto& head = heads[(size_t) active];
        return { 1000.0 * (head.delay - dryLag) / rate, 1200.0 * std::log2 (1.0 + head.rate), targetLevel };
    }

private:
    // rate: how much the lag shrinks per sample (the pitch ratio's excess over 1); direction: +-1, which way it
    // goes now; turn: follows direction smoothly, so the pitch eases through the turn rather than jumping.
    struct Head { double delay, rate, direction, turn; };

    DelayLine audio, gains;
    WarmUp warmUp;
    Feel feel = feelOf (Source::guitar);
    Random random;
    double rate = 48000.0, minDelay = 400.0, maxDelay = 800.0, pitchCents = 3.0, levelDb = 1.0, toneDb = 0.5;
    double dryLag = 0.0;   // Studio: the dry sound's lag; 0 in Live
    static constexpr double avoidSeconds = 0.004;
    std::array<Head, 2> heads {};
    int active = 0;
    float fade = 1.0f, fadeStep = 0.01f;
    int fadeSamples = 100;
    std::array<float, 2048> spliceWindow {};
    float level = 1.0f, targetLevel = 1.0f, levelGlide = 0.0f;
    float tilt = 0.0f, targetTilt = 0.0f, toneGlide = 0.0f, tiltPole = 0.0f, lowState = 0.0f;
    double turnGlide = 0.0, gainLookahead = 0.0;

    /** The lag within 5 ms of 'target' (and within the range), and at least 1.5 ms from the current lag, where
        the dry sound read over the next crossfade best matches what the current head will read: the highest
        normalized correlation, every 2nd sample. Above 48 kHz the samples and the lags tried are spaced out in
        proportion, and the best lag is then refined, so the search, done all in one sample, costs about the
        same at any rate. */
    double splice (double target, double current) noexcept
    {
        const int q = spliceStride (rate);
        const int length = std::min ((int) spliceWindow.size(), fadeSamples / (2 * q));
        double currentEnergy = 0.0;
        for (int k = 0; k < length; ++k)
        {
            spliceWindow[(size_t) k] = audio.read (std::max (1.0, current - 2.0 * q * k));
            currentEnergy += (double) spliceWindow[(size_t) k] * spliceWindow[(size_t) k];
        }
        if (currentEnergy < 1e-12)
            return target;   // silence: nothing to match

        const double reach = 0.005 * rate;
        const auto lo = (int) std::ceil (std::max (minDelay, target - reach));
        const auto hi = (int) std::floor (std::min (maxDelay, target + reach));
        // The current lag itself would always match best; a new note needs a new lag.
        const double apart = 0.0015 * rate;
        double best = -2.0, bestLag = target;
        const auto tryLag = [&] (int d)
        {
            if (std::abs ((double) d - current) < apart)
                return;
            if (dryLag > 0.0 && std::abs ((double) d - dryLag) < avoidSeconds * rate)
                return;   // Studio: too close to the dry sound
            double cross = 0.0, energy = 0.0;
            for (int k = 0; k < length; ++k)
            {
                const float b = audio.readNearest (std::max (1.0, (double) d - 2.0 * q * k));
                cross += (double) spliceWindow[(size_t) k] * b;
                energy += (double) b * b;
            }
            const double score = cross / std::sqrt (currentEnergy * energy + 1e-24);
            if (score > best)
            {
                best = score;
                bestLag = d;
            }
        };
        for (int d = lo; d <= hi; d += q)
            tryLag (d);
        if (q > 1 && best > -2.0)
        {
            const auto coarse = (int) bestLag;
            for (int d = std::max (lo, coarse - q + 1); d <= std::min (hi, coarse + q - 1); ++d)
                if (d != coarse)
                    tryLag (d);
        }
        return bestLag;
    }

    static double centsToRate (double cents) noexcept
    {
        // Reading at a lag that shrinks by r per sample plays (1 + r) times faster.
        return std::pow (2.0, cents / 1200.0) - 1.0;
    }

    static double clampRate (double r) noexcept    { return std::clamp (r, -0.01, 0.01); }

    float readHead (const Head& h) const noexcept
    {
        return audio.read (h.delay) * gains.readNearest (std::max (1.0, h.delay - gainLookahead));
    }

    /** Moves a head's lag for its tuning, turning back smoothly (over about 0.3 s) near the ends of the range. */
    void advance (Head& h) noexcept
    {
        const double margin = 0.1 * (maxDelay - minDelay);
        const bool shrinking = h.rate * h.direction > 0.0;
        if ((shrinking && h.delay < minDelay + margin) || (! shrinking && h.rate != 0.0 && h.delay > maxDelay - margin))
            h.direction = -h.direction;
        h.turn += std::clamp (h.direction - h.turn, -2.0 * turnGlide, 2.0 * turnGlide);
        h.delay = std::clamp (h.delay - h.rate * h.turn, minDelay * 0.5, maxDelay * 1.5);
    }
};

//==============================================================================
/** Double: one or two other takes of a mono part (or of a stereo part's mid), as if it had been played or sung
    again, for a double-tracked sound.

    Layout Side puts the dry sound on the left and the double on the right; Center keeps the dry sound in the
    center, with a double each side. Mono Fold chooses what the mono sum gets. At Natural (0) each take is on its
    own side, as two real takes would be, and in mono they add up like two takes: fuller, and with a little
    movement as their tunings differ. At Complementary (1) the doubles go into the side only (added on one side,
    taken away on the other), decorrelated as Spread does, so the mono sum is the dry sound exactly and neither
    side combs. In between, it's a blend. In Center, where the dry sound and a double share each side, the
    doubles' highs are partly decorrelated. Bass Mono high-passes the side.

    No latency: the dry sound passes untouched. */
class Double
{
public:
    void setControls (const DoubleControls& c) noexcept
    {
        const bool sourceChanged = c.source != controls.source, tightnessChanged = std::abs (c.tightness - controls.tightness) > 0.0,
                   qualityChanged = c.quality != controls.quality;
        controls = c;
        if (sampleRate > 0.0)
        {
            if (sourceChanged || tightnessChanged || qualityChanged)
                applyFeel (sourceChanged);
            updateFilters();
        }
    }

    const DoubleControls& getControls() const noexcept    { return controls; }

    /** Each instance should have its own seed, so two Doubles (on two guitars) don't stray together. Takes
        effect at prepare(). */
    void setSeed (uint32_t s) noexcept    { seed = s; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        for (size_t v = 0; v < voices.size(); ++v)
            voices[v].prepare (sampleRate, seed * 7919u + 101u + 7u * (uint32_t) v);
        // Two decorrelator designs, each used twice: for one double's Complementary side and the other's highs.
        complementary[0].design (sampleRate, 11);
        complementary[1].design (sampleRate, 12);
        highs[0] = complementary[1];
        highs[1] = complementary[0];
        for (auto& f : splitLow) for (auto& b : f) b = Biquad::lowPass (highsCrossoverHz, std::sqrt (0.5), sampleRate);
        for (auto& f : splitHigh) for (auto& b : f) b = Biquad::highPass (highsCrossoverHz, std::sqrt (0.5), sampleRate);
        guard.prepare (sampleRate);
        for (auto& d : dryLines) d.allocate ((int) (studioLatencySeconds * sampleRate) + 4);
        dryWarmUp.prepare (sampleRate);
        sibilanceHigh = Biquad::highPass (5000.0, std::sqrt (0.5), sampleRate);
        const auto coefficient = [this] (double seconds) { return (float) std::exp (-1.0 / (seconds * sampleRate)); };
        sibilanceCoefficient = coefficient (0.005);
        duckAttack = coefficient (0.001);
        duckRelease = coefficient (0.030);
        glide = (float) (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
        applyFeel();
        updateFilters();
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices) v.reset();
        for (auto& d : dryLines) d.clear();
        dryWarmUp.reset();
        for (auto* d : { &complementary[0], &complementary[1], &highs[0], &highs[1] }) d->clear();
        for (auto* f : { &splitLow[0], &splitLow[1], &splitHigh[0], &splitHigh[1] }) for (auto& b : *f) b.clear();
        onsets.clear();
        guard.clear();
        sibilanceHigh.clear();
        highPower = fullPower = 0.0f;
        duck = 1.0f;
        for (auto& f : bassMono) f.clear();
        level = targetLevel();
        fold = (float) std::clamp (controls.monoFold, 0.0, 1.0);
        wasCenter = controls.layout == Layout::center;
    }

    /** In place. With monoInput, 'left' holds the input and 'right' is written. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        const float levelTarget = targetLevel();
        const auto foldTarget = (float) std::clamp (controls.monoFold, 0.0, 1.0);
        const bool center = controls.layout == Layout::center;
        if (center && ! wasCenter)
        {
            // Side runs only the first double, and its filters for Complementary: what Center adds starts
            // afresh, rather than from what it held when Center was last used
            voices[1].reset();
            for (auto* d : { &complementary[1], &highs[0], &highs[1] }) d->clear();
            for (auto* f : { &splitLow[0], &splitLow[1], &splitHigh[0], &splitHigh[1] }) for (auto& b : *f) b.clear();
        }
        wasCenter = center;
        const bool bass = controls.bassMonoHz > 0.0;
        const auto attackAmount = (float) (feel.attackDuckDb * controls.attackDuckScale / 6.0);
        const bool studio = controls.quality == Quality::studio;
        const auto liveBalance = (float) std::pow (10.0, feel.sideBalanceDb / 20.0), sideBalance = studio ? 1.0f : liveBalance;
        const auto lag = (double) latencySamples();
        const auto sibilanceFloor = (float) std::pow (10.0, -feel.sibilanceDuckDb / 20.0);

        for (int n = 0; n < numSamples; ++n)
        {
            const float inLeft = left[n], inRight = monoInput ? inLeft : right[n];
            const float input = monoInput ? inLeft : 0.5f * (inLeft + inRight);

            // Studio holds the dry sound back; the doubles, the detector and the ducks work on the input as it
            // comes, so they see each note 30 ms before the dry sound plays it
            float l = inLeft, r = inRight;
            if (studio)
            {
                dryLines[0].push (inLeft);
                dryLines[1].push (inRight);
                dryWarmUp.tick();
                const float warm = dryWarmUp.done (lag) ? 1.0f : dryWarmUp.gain (lag);
                l = warm * dryLines[0].readNearest (lag);
                r = monoInput ? l : warm * dryLines[1].readNearest (lag);
            }
            const float dry = monoInput ? l : 0.5f * (l + r);

            // The gain for the double's copy of this sample: down on attacks (guitar) or sibilants (vocal).
            float gain = 1.0f;
            if (attackAmount > 0.0f)
                gain = guard.process (input, attackAmount);
            if (feel.sibilanceDuckDb > 0.0)
            {
                const auto h = (float) sibilanceHigh.process (input);
                highPower = h * h + sibilanceCoefficient * (highPower - h * h);
                fullPower = input * input + sibilanceCoefficient * (fullPower - input * input);
                // Sibilants carry most of their power above 5 kHz; voiced sounds very little.
                const float share = fullPower > 1e-10f ? highPower / fullPower : 0.0f;
                const float wanted = share > 0.25f ? std::max (sibilanceFloor, 0.25f / share) : 1.0f;
                duck = wanted + (wanted < duck ? duckAttack : duckRelease) * (duck - wanted);
                gain *= duck;
            }

            if (onsets.process (input))
                for (auto& v : voices) v.onset();

            const float b1 = voices[0].process (input, gain);
            const float b2 = center ? voices[1].process (input, gain) : 0.0f;

            level += glide * (levelTarget - level);
            fold += glide * (foldTarget - fold);

            // Natural and Complementary, blended by Mono Fold.
            const bool folding = fold > 0.0f || foldTarget > 0.0f;
            if (folding && ! wasFolding)   // they stand still without it, holding what's long gone
                for (auto& d : complementary) d.clear();
            wasFolding = folding;
            float outLeft, outRight;
            if (center)
            {
                // Natural: L = dry + double 1, R = dry + double 2, each double's highs partly decorrelated, as two
                // real takes' are, so that the dry sound and a double on one speaker don't comb. Complementary:
                // both doubles, decorrelated, in the side only.
                const float n1 = partlyDecorrelated (0, b1), n2 = partlyDecorrelated (1, b2);
                outLeft = dry + (1.0f - fold) * level * n1;
                outRight = dry + (1.0f - fold) * level * n2;
                if (folding)
                {
                    const float c = level * (complementary[0].process (b1, 1.0f) + complementary[1].process (b2, 1.0f)) * std::sqrt (0.5f);
                    outLeft += fold * c;
                    outRight -= fold * c;
                }
                if (! monoInput)
                {
                    const float inSide = 0.5f * (l - r);   // a stereo input keeps its own width in the center
                    outLeft += inSide;
                    outRight -= inSide;
                }
            }
            else
            {
                // Natural: L = dry, R = double. Complementary: L = dry + D, R = dry - D, with D the double
                // decorrelated (as Spread does), so that each side doesn't comb.
                //
                // At Natural the double is always the later of the two, and the ear gives the earlier sound
                // more weight (the precedence effect): at the same level, the double sounds quieter and the
                // image leans to the dry side. Measured, the double comes out 0.2-0.9 dB below the dry sound
                // (the duck on its attacks), and by ear it balanced at about +2 dB on guitar. So Level 0 dB
                // lifts it by the feel's sideBalanceDb. (Center has the dry sound between two late doubles,
                // and Complementary puts the double in the side only: neither needs it.)
                //
                // In Studio the double comes before the dry sound as often as after, so it needs no lift against
                // it. Instead both sides share what Live's lift adds, about 1 dB on guitar at Level 0 dB, so
                // that the two are as loud. It goes with Mono Fold, whose mono sum is the dry sound as it is.
                const float b = level * b1;
                const float both = ! studio ? 1.0f
                                            : 1.0f + (1.0f - fold) * (std::sqrt ((1.0f + square (level * liveBalance)) / (1.0f + square (level))) - 1.0f);
                outLeft = both * dry;
                outRight = (1.0f - fold) * sideBalance * both * b;
                if (folding)
                {
                    const float c = level * complementary[0].process (b1, 1.0f);
                    outLeft += fold * c;
                    outRight += fold * (dry - c);
                }
            }

            if (bass)
            {
                const float side = 0.5f * (outLeft - outRight);
                double s = side;
                for (auto& f : bassMono) s = f.process (s);
                const auto change = (float) s - side;
                outLeft += change;
                outRight -= change;
            }
            left[n] = outLeft;
            right[n] = outRight;
        }

        for (auto& v : voices) v.flushDenormals();
        onsets.flushDenormals();
        guard.flushDenormals();
        sibilanceHigh.flushDenormals();
        for (auto& f : bassMono) f.flushDenormals();
        for (auto* d : { &complementary[0], &complementary[1], &highs[0], &highs[1] }) d->flushDenormals();
        for (auto* f : { &splitLow[0], &splitLow[1], &splitHigh[0], &splitHigh[1] }) for (auto& b : *f) b.flushDenormals();
        if (highPower < 1e-24f) highPower = 0.0f;
        if (fullPower < 1e-24f) fullPower = 0.0f;
    }

    const DoubleVoice& getVoice (size_t v) const noexcept    { return voices[v]; }

    /** Studio's latency, or 0 in Live. */
    int latencySamples() const noexcept
    {
        return controls.quality == Quality::studio ? (int) std::lround (studioLatencySeconds * sampleRate) : 0;
    }

    static constexpr float square (float x) noexcept    { return x * x; }
    static constexpr double highsCrossoverHz = 1500.0;
    static constexpr float highsDirect = 0.8f, highsDecorrelated = 0.6f;   // power 1 between them

private:
    std::array<Decorrelator, 2> complementary, highs;
    bool wasFolding = false;
    std::array<std::array<Biquad, 2>, 2> splitLow, splitHigh;   // per double: Linkwitz-Riley 4th order, low and high

    /** A double with its highs (over 1.5 kHz) partly decorrelated. The Linkwitz-Riley split adds back up to an
        all-pass, so with no decorrelation it would be the double itself, with only a phase shift. */
    float partlyDecorrelated (size_t v, float x) noexcept
    {
        const double low = splitLow[v][1].process (splitLow[v][0].process (x));
        const auto high = (float) splitHigh[v][1].process (splitHigh[v][0].process (x));
        return (float) low + highsDirect * high + highsDecorrelated * highs[v].process (high, 1.0f);
    }

    DoubleControls controls;
    Feel feel = feelOf (Source::guitar);
    double sampleRate = 0.0;
    uint32_t seed = 1;
    std::array<DoubleVoice, 2> voices;
    std::array<DelayLine, 2> dryLines;   // Studio: the dry sound, held back
    WarmUp dryWarmUp;
    OnsetDetector onsets;
    TransientGuard guard;
    Biquad sibilanceHigh;
    std::array<Biquad, 2> bassMono;
    float highPower = 0.0f, fullPower = 0.0f, duck = 1.0f, sibilanceCoefficient = 0.0f, duckAttack = 0.0f, duckRelease = 0.0f;
    float level = 1.0f, fold = 0.0f, glide = 0.0f;
    bool wasCenter = false;

    float targetLevel() const noexcept    { return (float) std::pow (10.0, std::clamp (controls.levelDb, -60.0, 6.0) / 20.0); }

    void applyFeel (bool newSource = true) noexcept
    {
        feel = feelOf (controls.source);
        if (newSource)
            onsets.prepare (feel, sampleRate);
        for (auto& v : voices) v.setFeel (feel, controls.tightness, (double) latencySamples());
    }

    void updateFilters() noexcept
    {
        const double hz = std::clamp (controls.bassMonoHz, minBassMonoHz, maxBassMonoHz);
        bassMono[0].setCoefficientsFrom (Biquad::highPass (hz, 0.54119610, sampleRate));
        bassMono[1].setCoefficientsFrom (Biquad::highPass (hz, 1.30656296, sampleRate));
    }
};
//==============================================================================
/** For the editor's picture: `notes` notes of each double (one in Side, two in Center) as the voices deal them at
    these controls, the same ones every time, so the picture moves only with the controls. */
inline std::vector<std::vector<DoubleVoice::Take>> previewTakes (const DoubleControls& c, int notes)
{
    constexpr double rate = 48000.0;
    std::vector<std::vector<DoubleVoice::Take>> doubles (c.layout == Layout::center ? 2 : 1);
    const double level = std::pow (10.0, c.levelDb / 20.0);
    auto voice = std::make_unique<DoubleVoice>();
    for (size_t v = 0; v < doubles.size(); ++v)
    {
        voice->prepare (rate, 7919u + 101u + 7u * (uint32_t) v);
        voice->setFeel (feelOf (c.source), c.tightness, c.quality == Quality::studio ? studioLatencySeconds * rate : 0.0);
        for (int n = 0; n < notes; ++n)
        {
            voice->onset();
            auto take = voice->currentTake();
            take.gain *= level;
            doubles[v].push_back (take);
        }
    }
    return doubles;
}

//==============================================================================
struct MicroPitchControls
{
    double detuneCents = 9.0;     // the left voice up and the right voice down by this much
    double leftDelayMs = 11.0;    // each voice's delay behind the dry sound
    double rightDelayMs = 17.0;
    double mix = 0.5;             // 0 dry .. 1 voices only, equal-power
    double bassMonoHz = 0.0;      // 0 is off
};

constexpr double minMicroDelayMs = 6.0, maxMicroDelayMs = 50.0, maxDetuneCents = 50.0;

/** One Micro-Pitch voice: the dry sound a few cents up or down, behind it by about its delay.

    A pitch shifter that reads a delay line faster or slower than it's written: the lag shrinks (up) or grows
    (down) steadily, within 4 ms either side of the delay, and when it reaches the end of that range a second
    read head starts back at the other end and the two crossfade over 15 ms. The classic shifters start it
    exactly a range away, so the two heads read sounds that don't match and the crossfade swirls, every
    second or so. Here it starts, within 3 ms of there, where the two heads have just read the most alike
    sound (the highest correlation over the last 10 ms): on a pitched sound a whole number of periods away,
    and the splice is seamless. */
class MicroPitchVoice
{
public:
    static constexpr double rangeSeconds = 0.004, fadeSeconds = 0.015, searchSeconds = 0.003, windowSeconds = 0.010;

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        audio.allocate ((int) ((maxMicroDelayMs * 1e-3 + rangeSeconds + searchSeconds + windowSeconds) * sampleRate) + 8);
        fadeStep = 1.0f / (float) (fadeSeconds * sampleRate);
        warmUp.prepare (sampleRate);
        reset();
    }

    void reset() noexcept
    {
        audio.clear();
        warmUp.reset();
        heads[0] = heads[1] = centre;
        active = 0;
        fade = 1.0f;
    }

    void set (double cents, double delayMs) noexcept
    {
        shrink = std::pow (2.0, std::clamp (cents, -maxDetuneCents, maxDetuneCents) / 1200.0) - 1.0;
        centre = std::clamp (delayMs, minMicroDelayMs, maxMicroDelayMs) * 1e-3 * rate;
    }

    float process (float x) noexcept
    {
        audio.push (x);
        warmUp.tick();

        const double range = rangeSeconds * rate;
        auto& head = heads[(size_t) active];
        // At the end of the range for the way it's moving, or well outside it (the delay was turned)
        const bool atEnd = (shrink > 0.0 && head < centre - range) || (shrink < 0.0 && head > centre + range)
                           || std::abs (head - centre) > 2.0 * range;
        if (atEnd && fade >= 1.0f)
        {
            const int next = 1 - active;
            const double target = shrink > 0.0 ? centre + range : shrink < 0.0 ? centre - range : centre;
            heads[(size_t) next] = splice (target, head);
            active = next;
            fade = 0.0f;
        }

        float y;
        if (fade < 1.0f)
        {
            fade = std::min (1.0f, fade + fadeStep);
            const float in = 0.5f - 0.5f * std::cos ((float) pi * fade);
            y = in * audio.read (heads[(size_t) active]) + (1.0f - in) * audio.read (heads[(size_t) (1 - active)]);
            heads[(size_t) (1 - active)] -= shrink;
        }
        else
        {
            y = audio.read (heads[(size_t) active]);
        }
        heads[(size_t) active] -= shrink;
        if (! warmUp.done (maxMicroDelayMs * 1e-3 * rate + 3.0 * range))
            y *= warmUp.gain (std::max (heads[0], heads[1]));
        return y;
    }

    double currentDelay() const noexcept    { return heads[(size_t) active]; }

private:
    DelayLine audio;
    WarmUp warmUp;
    double rate = 48000.0, shrink = 0.0, centre = 500.0;
    std::array<double, 2> heads {};
    int active = 0;
    float fade = 1.0f, fadeStep = 0.01f;

    std::array<float, 512> spliceWindow {};

    /** The lag within searchSeconds of 'target' where the last windowSeconds read most like they did at the
        current lag, every 2nd sample. Above 48 kHz the samples and the lags tried are spaced out in proportion,
        and the best lag is then refined, so the search, done all in one sample, costs about the same at any
        rate. */
    double splice (double target, double current) noexcept
    {
        const int q = spliceStride (rate);
        const int length = std::min ((int) spliceWindow.size(), (int) (windowSeconds * rate / (2.0 * q)));
        const double reach = searchSeconds * rate;
        double currentEnergy = 0.0;
        for (int k = 0; k < length; ++k)
        {
            spliceWindow[(size_t) k] = audio.read (current + 2.0 * q * k);
            currentEnergy += (double) spliceWindow[(size_t) k] * spliceWindow[(size_t) k];
        }
        if (currentEnergy < 1e-12)
            return target;

        const auto lo = (int) std::ceil (std::max (1.0, target - reach)), hi = (int) std::floor (target + reach);
        double best = -2.0, bestLag = target;
        const auto tryLag = [&] (int d)
        {
            double cross = 0.0, energy = 0.0;
            for (int k = 0; k < length; ++k)
            {
                const float b = audio.readNearest ((double) d + 2.0 * q * k);
                cross += (double) spliceWindow[(size_t) k] * b;
                energy += (double) b * b;
            }
            const double score = cross / std::sqrt (currentEnergy * energy + 1e-24);
            if (score > best)
            {
                best = score;
                bestLag = d;
            }
        };
        for (int d = lo; d <= hi; d += q)
            tryLag (d);
        if (q > 1 && best > -2.0)
        {
            const auto coarse = (int) bestLag;
            for (int d = std::max (lo, coarse - q + 1); d <= std::min (hi, coarse + q - 1); ++d)
                if (d != coarse)
                    tryLag (d);
        }
        return bestLag;
    }
};

/** Micro-Pitch: the classic studio doubler. Two voices of the dry sound, the left a few cents up and the right
    as far down, each a little behind it; with the dry sound in the center, a thick, wide double that stays a
    plain, slightly chorused sound in mono. A stereo input keeps its own stereo; the voices are made from its
    mid. No latency. */
class MicroPitch
{
public:
    void setControls (const MicroPitchControls& c) noexcept
    {
        controls = c;
        if (sampleRate > 0.0)
            apply();
    }

    const MicroPitchControls& getControls() const noexcept    { return controls; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        for (auto& v : voices) v.prepare (sampleRate);
        glide = (float) (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
        apply();
        reset();
    }

    void reset() noexcept
    {
        apply();
        for (auto& v : voices) v.reset();
        for (auto& f : bassMono) f.clear();
        dryGain = targetDry;
        wetGain = targetWet;
    }

    /** In place. With monoInput, 'left' holds the input and 'right' is written. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        const bool bass = controls.bassMonoHz > 0.0;
        for (int n = 0; n < numSamples; ++n)
        {
            const float l = left[n], r = monoInput ? l : right[n];
            const float mid = monoInput ? l : 0.5f * (l + r);
            const float up = voices[0].process (mid), down = voices[1].process (mid);
            dryGain += glide * (targetDry - dryGain);
            wetGain += glide * (targetWet - wetGain);
            float outLeft = dryGain * l + wetGain * up;
            float outRight = dryGain * r + wetGain * down;
            if (bass)
            {
                const float side = 0.5f * (outLeft - outRight);
                double s = side;
                for (auto& f : bassMono) s = f.process (s);
                const auto change = (float) s - side;
                outLeft += change;
                outRight -= change;
            }
            left[n] = outLeft;
            right[n] = outRight;
        }
        for (auto& f : bassMono) f.flushDenormals();
    }

    const MicroPitchVoice& getVoice (size_t v) const noexcept    { return voices[v]; }

private:
    MicroPitchControls controls;
    double sampleRate = 0.0;
    std::array<MicroPitchVoice, 2> voices;
    std::array<Biquad, 2> bassMono;
    float dryGain = 1.0f, wetGain = 0.0f, targetDry = 1.0f, targetWet = 0.0f, glide = 0.0f;

    void apply() noexcept
    {
        voices[0].set (controls.detuneCents, controls.leftDelayMs);
        voices[1].set (-controls.detuneCents, controls.rightDelayMs);
        const double m = std::clamp (controls.mix, 0.0, 1.0) * 0.5 * pi;
        targetDry = m <= 0.0 ? 1.0f : (float) std::cos (m);
        targetWet = (float) std::sin (m);
        const double hz = std::clamp (controls.bassMonoHz, minBassMonoHz, maxBassMonoHz);
        bassMono[0].setCoefficientsFrom (Biquad::highPass (hz, 0.54119610, sampleRate));
        bassMono[1].setCoefficientsFrom (Biquad::highPass (hz, 1.30656296, sampleRate));
    }
};
} // namespace WidenerDsp
