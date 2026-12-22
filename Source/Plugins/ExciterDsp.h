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

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

//==============================================================================
/**
    A harmonic exciter: a copy of the signal is high-passed at Tune and turned into harmonics, and
    only those are mixed back in with the dry signal, which passes untouched. So it adds brightness
    above Tune without boosting the treble that's there, the way an EQ does.

    The band is leveled before the shaper and given its level back after it, so quiet and loud
    playing get the same proportion of harmonics. The leveling takes about 20 ms to catch a note, so
    the start of one drives the shaper harder and gets more of them. Drive sets the level the band
    is leveled to, and comes off again after the shaper: lower gives fewer and softer harmonics,
    higher a harder-edged mix, whatever the level of the signal.

    Harmonics goes from mostly the octave above to a rich mix of even and odd ones. The even curve
    is a softened |x|, whose knee tightens as Harmonics goes up. The odd one is the difference of
    two tanhs, weighted so that the band itself cancels. A second high-pass takes out the DC and
    the low difference tones the shaper makes.

    The shaper runs at twice the host rate, through a linear-phase half-band pair, and with
    first-order antiderivative antialiasing (ADAA) there, so the harmonics that would fold back past
    Nyquist as inharmonic tones are kept well down. The pair delays it by exactly latencySamples,
    and the dry signal is delayed by the same. Bypass (Controls::active) fades out what's added
    over 15 ms and keeps the delay, so the timing doesn't shift. Each channel has its own state.
*/
namespace ExciterDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr double minTuneHz = 800.0, maxTuneHz = 10000.0;
constexpr double minDriveDb = -24.0, maxDriveDb = 12.0;
constexpr double attackSeconds = 0.020, releaseSeconds = 0.050;   // the leveling's
constexpr double levelingBias = 1.283909;    // where that settles on a steady sine's power, against its mean
constexpr double onsetSeconds = 0.001;     // a follower quick enough to tell a note's start by
constexpr double floorLevel = 3.0e-4;   // about -70 dBFS: under it, the harmonics fade out with the sound
constexpr double fullMixGain = 4.0;     // Mix at 100%: more than anyone needs

/** The half-band pair's delay, there and back: the whole effect's latency, in host samples. */
constexpr int latencySamples = 15;

struct Controls
{
    bool active = true;       // false: bypassed, the dry passing through (delayed)
    double tuneHz = 3000.0;
    double driveDb = 0.0;     // -24 to 12: how hard the leveled band drives the shaper
    double harmonics = 0.3;   // 0 mostly the octave, 1 rich
    double mix = 0.3;         // 0-1: how much of the harmonics is added
    bool solo = false;        // only what's added
};

//==============================================================================
/** The leveled band (a steady sine peaks at about 1, times Drive) to harmonics, with none of the band itself.
    Its antiderivative is the ADAA's. */
struct Shaper
{
    double knee = 1.0, evenGain = 1.0, oddGain = 0.0, oddBalance = 0.0;
    double soft = 1.0;   // the steepness of the odd curve's second tanh

    static constexpr double oddSteep = 3.0;

    /** Driven past 0 dB, the odd curve's second tanh stays as soft as it is there: were both to
        harden into the same square, they'd cancel, and the odd harmonics with them. */
    static double softSteepness (double gain) noexcept { return 1.0 / std::max (1.0, gain); }

    /** What takes the fundamental out of the odd curve, for a sine of the peak Drive gives it: the
        ratio of the two tanhs' fundamentals, every dB from minDriveDb to maxDriveDb. */
    static const std::array<double, 37>& balances()
    {
        static_assert (maxDriveDb - minDriveDb == 36.0, "an entry for each dB");
        static const std::array<double, 37> table = []
        {
            std::array<double, 37> t {};
            for (size_t i = 0; i < t.size(); ++i)
            {
                const double peak = std::pow (10.0, (minDriveDb + (double) i) / 20.0);
                const double softer = softSteepness (peak);
                double steep = 0.0, plain = 0.0;
                for (int k = 0; k < 256; ++k)
                {
                    const double s = std::sin (0.5 * pi * (k + 0.5) / 256.0);
                    steep += s * std::tanh (oddSteep * peak * s);
                    plain += s * std::tanh (softer * peak * s);
                }
                t[i] = steep / plain;
            }
            return t;
        }();
        return table;
    }

    void set (double harmonics, double driveDb) noexcept
    {
        const auto& table = balances();
        const double at = std::clamp (driveDb, minDriveDb, maxDriveDb) - minDriveDb;
        const size_t i = std::min ((size_t) at, table.size() - 2);
        oddBalance = table[i] + (at - (double) i) * (table[i + 1] - table[i]);

        const double h = std::clamp (harmonics, 0.0, 1.0);
        knee = std::pow (0.1, h);                          // 1 to 0.1
        evenGain = 1.0 / (std::sqrt (1.0 + knee * knee) - knee) * 0.41421356237309505;   // the same height at 1
        // ...and is made up for Drive's gain, which comes off again after the shaper
        soft = softSteepness (std::pow (10.0, driveDb / 20.0));
        oddGain = 0.6 * h / soft;
    }

    static double logCosh (double x) noexcept
    {
        const double a = std::abs (x);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994530942;
    }

    double value (double x) const noexcept
    {
        return evenGain * (std::sqrt (x * x + knee * knee) - knee)
             + oddGain * (std::tanh (oddSteep * x) - oddBalance * std::tanh (soft * x));
    }

    double integral (double x) const noexcept
    {
        const double c = knee, root = std::sqrt (x * x + c * c);
        return evenGain * (0.5 * (x * root + c * c * std::asinh (x / c)) - c * x)
             + oddGain * (logCosh (oddSteep * x) / oddSteep - oddBalance * logCosh (soft * x) / soft);
    }

    /** First-order ADAA from the last input to this one. */
    double antialiased (double x, double previous) const noexcept
    {
        const double dx = x - previous;
        if (std::abs (dx) < 1e-5 * (1.0 + std::abs (x)))
            return value (0.5 * (x + previous));
        return (integral (x) - integral (previous)) / dx;
    }
};

//==============================================================================
/** A 31-tap linear-phase half-band low-pass (Kaiser window, beta 8): flat within 0.001 dB to
    0.32 of the host rate, and 80 dB down from 0.68. The same design as ModulationDsp's. */
inline const std::array<double, 31>& halfBandCoefficients()
{
    static const std::array<double, 31> h = []
    {
        const auto besselI0 = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 50; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };

        std::array<double, 31> c {};
        const double beta = 8.0;
        double oddSum = 0.0;
        for (int k = 0; k < 31; ++k)
        {
            const int n = k - 15;
            if (n % 2 == 0)
                continue;      // a half-band's taps at even offsets are zero, but the centre's
            const double r = (double) n / 15;
            const double window = besselI0 (beta * std::sqrt (1.0 - r * r)) / besselI0 (beta);
            c[(size_t) k] = std::sin (pi * n / 2.0) / (pi * n) * window;
            oddSum += c[(size_t) k];
        }
        // Exactly half at the centre, and the others summing to half: unity gain, and the odd 2x
        // samples pass the input straight through
        for (auto& v : c)
            v *= 0.5 / oddSum;
        c[15] = 0.5;
        return c;
    }();
    return h;
}

/** A curve at twice the host rate, between two half-band filters: delays by exactly
    latencySamples. The curve is called with each 2x sample in time order, so it may keep state. */
class TwiceRate
{
public:
    static constexpr int taps = 31, centre = 15;
    static_assert (centre == latencySamples, "the pair's delay is the latency");

    template <typename Curve>
    double process (double x, Curve&& curve) noexcept
    {
        const auto& h = halfBandCoefficients();

        // Up: the even 2x sample is the half-band's interpolation; the odd one an input sample
        upHistory[(size_t) upPosition] = x;
        double even = 0.0;
        for (int j = 0; j < upLength; ++j)
            even += 2.0 * h[(size_t) (2 * j)] * upHistory[(size_t) ((upPosition - j + upLength) % upLength)];
        const double odd = upHistory[(size_t) ((upPosition - (centre - 1) / 2 + upLength) % upLength)];
        upPosition = (upPosition + 1) % upLength;

        // The curve at 2x, then down: filter, keeping the even samples
        push (curve (even));
        double y = 0.0;
        for (int k = 0; k < taps; k += 2)   // the odd offsets from the centre: even k
            y += h[(size_t) k] * downHistory[(size_t) ((downPosition - 1 - k + 2 * taps) % taps)];
        y += h[centre] * downHistory[(size_t) ((downPosition - 1 - centre + 2 * taps) % taps)];
        push (curve (odd));
        return y;
    }

private:
    static constexpr int upLength = centre + 1;

    void push (double v) noexcept
    {
        downHistory[(size_t) downPosition] = v;
        downPosition = (downPosition + 1) % taps;
    }

    std::array<double, upLength> upHistory {};
    std::array<double, taps> downHistory {};
    int upPosition = 0, downPosition = 0;
};

//==============================================================================
/** A two-pole high-pass as a state-variable filter (topology-preserving), which stays well behaved
    as its frequency moves. */
struct HighPass
{
    double a1 = 1.0, a2 = 0.0, a3 = 0.0, k = 1.41421356237309505;   // k is 1/Q: Butterworth

    void set (double hz, double rate) noexcept
    {
        const double g = std::tan (pi * std::clamp (hz, 10.0, 0.45 * rate) / rate);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    struct State { double ic1 = 0.0, ic2 = 0.0; };

    double process (double x, State& s) const noexcept
    {
        const double v3 = x - s.ic2;
        const double v1 = a1 * s.ic1 + a2 * v3;
        const double v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
        s.ic1 = 2.0 * v1 - s.ic1;
        s.ic2 = 2.0 * v2 - s.ic2;
        return x - k * v1 - v2;
    }
};

//==============================================================================
class Exciter
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        rate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        smoothing = 1.0 - std::exp (-1.0 / (0.02 * rate));
        activeStep = 1.0 / (0.015 * rate);
        attack = 1.0 - std::exp (-1.0 / (attackSeconds * rate));
        onset = 1.0 - std::exp (-1.0 / (onsetSeconds * rate));
        release = 1.0 - std::exp (-1.0 / (releaseSeconds * rate));
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        halfBandCoefficients();   // made here, rather than on the audio thread's first block
        Shaper::balances();
        reset();
    }

    void setControls (const Controls& c) noexcept { target = c; }

    void reset() noexcept
    {
        current = target;
        current.tuneHz = std::clamp (target.tuneHz, minTuneHz, maxTuneHz);
        current.driveDb = std::clamp (target.driveDb, minDriveDb, maxDriveDb);
        dry = target.solo && target.active ? 0.0 : 1.0;
        active = target.active ? 1.0 : 0.0;
        updateFilters();
        shaper.set (current.harmonics, current.driveDb);
        for (auto& ch : channels)
            ch = Channel {};
        countdown = 0;
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        const int count = std::min (numChannels, (int) channels.size());
        const double tuneTarget = std::clamp (target.tuneHz, minTuneHz, maxTuneHz);
        const double driveTarget = std::clamp (target.driveDb, minDriveDb, maxDriveDb);
        const double harmonicsTarget = std::clamp (target.harmonics, 0.0, 1.0);
        const double mixTarget = std::clamp (target.mix, 0.0, 1.0);
        for (int n = 0; n < numSamples; ++n)
        {
            current.driveDb += smoothing * (driveTarget - current.driveDb);
            current.harmonics += smoothing * (harmonicsTarget - current.harmonics);
            current.mix += smoothing * (mixTarget - current.mix);
            dry += smoothing * ((target.solo && target.active ? 0.0 : 1.0) - dry);
            active = target.active ? std::min (1.0, active + activeStep) : std::max (0.0, active - activeStep);
            if (--countdown <= 0)
            {
                countdown = updateInterval;
                shaper.set (current.harmonics, current.driveDb);
                if (std::abs (current.tuneHz - tuneTarget) > 1e-6 * tuneTarget)
                {
                    // In log frequency, as the knob moves
                    const double step = 1.0 - std::pow (1.0 - smoothing, updateInterval);
                    current.tuneHz = std::exp (std::log (current.tuneHz) + step * (std::log (tuneTarget) - std::log (current.tuneHz)));
                    updateFilters();
                }
            }
            const double gain = std::pow (10.0, current.driveDb / 20.0);
            const double amount = fullMixGain * current.mix * active;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                const double x = std::isfinite (data[c][n]) ? (double) data[c][n] : 0.0;
                ch.delay[(size_t) ch.position] = x;
                const double dryOut = ch.delay[(size_t) ((ch.position + 1) % ringLength)];
                double added = 0.0;
                if (active > 0.0 && ! ch.running)
                {
                    // Back from bypass: the wet path starts afresh, fading in
                    ch.before = ch.after = HighPass::State {};
                    ch.twice = TwiceRate {};
                    ch.previous = 0.0;
                    ch.power = ch.onset = 0.0;
                    ch.levelDelay.fill (floorLevel);
                }
                if (active > 0.0 || ch.running)
                {
                    // The band's level (a steady sine's peak), slow enough to let a note's start through
                    const double band = before.process (x, ch.before), square = 2.0 / levelingBias * band * band;
                    ch.power += (square > ch.power ? attack : release) * (square - ch.power);
                    ch.onset += (square > ch.onset ? onset : release) * (square - ch.onset);
                    const double level = std::max (floorLevel, std::sqrt (ch.power));
                    // The soft even curve gives a note's start more by itself; the hard one needs help
                    const double early = std::clamp (std::sqrt (ch.onset) / level - 1.0, 0.0, 1.0);
                    ch.levelDelay[(size_t) ch.position] = level * (1.0 + current.harmonics * early) / gain;
                    const double harmonics = ch.twice.process (gain * band / level, [&ch, this] (double u)
                    {
                        const double r = shaper.antialiased (u, ch.previous);
                        ch.previous = u;
                        return r;
                    });
                    added = amount * after.process (harmonics * ch.levelDelay[(size_t) ((ch.position + 1) % ringLength)], ch.after);
                    ch.running = active > 0.0;
                }
                if (! std::isfinite (added))   // a state gone wrong: start afresh
                {
                    ch = Channel {};
                    added = 0.0;
                }
                ch.position = (ch.position + 1) % ringLength;
                data[c][n] = (float) (dry * dryOut + added);
            }
        }
    }

private:
    static constexpr int updateInterval = 16;

    static constexpr int ringLength = latencySamples + 1;

    struct Channel
    {
        HighPass::State before, after;
        TwiceRate twice;
        double power = 0.0, onset = 0.0;   // the band's, for its level: leveling, and quick
        double previous = 0.0;   // the 2x shaper's last input, for the ADAA
        std::array<double, ringLength> delay {}, levelDelay {};
        int position = 0;
        bool running = true;     // the wet path runs (it stops once faded out)
    };

    void updateFilters() noexcept
    {
        // A gentle one first (Q 0.5, two equal poles), 3 dB down at Tune
        before.k = 2.0;
        before.set (current.tuneHz / 1.5537739740300374, rate);
        after.set (current.tuneHz, rate);
    }

    double rate = 48000.0, smoothing = 0.001;
    double dry = 1.0;      // 0 with Solo on, faded
    double active = 1.0, activeStep = 0.001;   // 0 bypassed, faded over 15 ms
    Controls target, current;
    HighPass before, after;
    Shaper shaper;
    double attack = 0.001, release = 0.0004, onset = 0.02;
    std::vector<Channel> channels;
    int countdown = 0;
};

//==============================================================================
/** For a picture of what it does: a steady tone at Tune through it, as set but not bypassed, at
    48 kHz, and the harmonics it adds, in dB against the tone, from the 2nd up to the 12th or 20 kHz. */
inline std::vector<double> previewHarmonics (Controls controls)
{
    constexpr double rate = 48000.0;
    constexpr int settle = 14400, length = 4800, highest = 12;   // whole cycles of 10 Hz
    controls.active = true;
    controls.solo = true;
    controls.tuneHz = 10.0 * std::round (std::clamp (controls.tuneHz, minTuneHz, maxTuneHz) / 10.0);

    constexpr double amplitude = 0.125;
    std::vector<float> x ((size_t) (settle + length));
    for (size_t n = 0; n < x.size(); ++n)
        x[n] = (float) (amplitude * std::sin (2.0 * pi * controls.tuneHz * (double) n / rate));

    Exciter exciter;
    exciter.prepare (rate, 1);
    exciter.setControls (controls);
    exciter.reset();
    float* channel[] = { x.data() };
    exciter.process (channel, 1, (int) x.size());

    std::vector<double> levels;
    for (int k = 2; k <= highest && controls.tuneHz * k <= 20000.0; ++k)
    {
        const double step = 2.0 * pi * controls.tuneHz * k / rate;
        double re = 0.0, im = 0.0;
        for (int n = 0; n < length; ++n)
        {
            re += x[(size_t) (settle + n)] * std::cos (step * n);
            im += x[(size_t) (settle + n)] * std::sin (step * n);
        }
        levels.push_back (20.0 * std::log10 (std::max (1e-10, 2.0 * std::hypot (re, im) / length / amplitude)));
    }
    return levels;
}
} // namespace ExciterDsp
