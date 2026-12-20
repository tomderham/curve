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

#include "PreviewSpectrum.h"

//==============================================================================
/**
    A harmonic exciter: a copy of the signal is high-passed at Tune, driven into a shaper that makes
    harmonics, high-passed again (which takes out the DC and the low difference tones the shaper
    makes), and mixed back under the dry signal. The dry passes untouched, so the effect adds
    brightness and presence above Tune without boosting the treble the way an EQ does.

    The shaper blends an odd-harmonic curve (tanh) with an even-harmonic one (a softened |x|,
    which makes the octave above and no fundamental). Drive sets how hard the band hits it, and the
    band's level is divided by the same gain afterwards, so Drive changes how much harmonic there
    is, not how loud the band is. Mix sets how much of the band is added.

    What the shaper adds on top of the band's linear part runs at twice the host rate, through a
    linear-phase half-band pair, and with first-order antiderivative antialiasing (ADAA) there, so
    the harmonics that would fold back past Nyquist as inharmonic tones are kept well down. The
    pair delays it by exactly latencySamples, and the dry signal and the band's linear part are
    delayed by the same, so all three stay aligned. Bypass (Controls::active) fades out what's
    added over 15 ms and keeps the delay, so the timing doesn't shift. Each channel has its own
    state.
*/
namespace ExciterDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr double minTuneHz = 1000.0, maxTuneHz = 10000.0;
constexpr double driveRangeDb = 30.0;   // Drive at 100%
constexpr double evenKnee = 0.5;        // the softened |x|: sqrt (x^2 + c^2) - c, about x^2 below c

/** The half-band pair's delay, there and back: the whole effect's latency, in host samples. */
constexpr int latencySamples = 15;

struct Controls
{
    bool active = true;       // false: bypassed, the dry passing through (delayed)
    double tuneHz = 3000.0;
    double drive = 0.5;       // 0-1
    double harmonics = 0.3;   // 0 odd, 1 even
    double mix = 0.3;         // 0-1: the band added at up to its own level
    bool solo = false;        // only what's added
};

inline double driveGain (double drive) noexcept
{
    return std::pow (10.0, std::clamp (drive, 0.0, 1.0) * driveRangeDb / 20.0);
}

//==============================================================================
/** The shaper's nonlinear part, without its linear slope at 0: the odd curve's tanh x - x, and the
    even curve, blended by h. Its antiderivative is the ADAA's. */
struct Shaper
{
    static double logCosh (double x) noexcept
    {
        const double a = std::abs (x);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994530942;
    }

    static double even (double x) noexcept
    {
        return std::sqrt (x * x + evenKnee * evenKnee) - evenKnee;
    }

    static double evenIntegral (double x) noexcept
    {
        const double c = evenKnee, s = std::sqrt (x * x + c * c);
        return 0.5 * (x * s + c * c * std::asinh (x / c)) - c * x;
    }

    /** The residual, f(x) - (1 - h) x. */
    static double residual (double x, double h) noexcept
    {
        return (1.0 - h) * (std::tanh (x) - x) + h * even (x);
    }

    static double residualIntegral (double x, double h) noexcept
    {
        return (1.0 - h) * (logCosh (x) - 0.5 * x * x) + h * evenIntegral (x);
    }

    /** First-order ADAA of the residual from the last input to this one. */
    static double antialiased (double x, double previous, double h) noexcept
    {
        const double dx = x - previous;
        if (std::abs (dx) < 1e-6)
            return residual (0.5 * (x + previous), h);
        return (residualIntegral (x, h) - residualIntegral (previous, h)) / dx;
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
/** A two-pole Butterworth high-pass as a state-variable filter (topology-preserving), which
    stays well behaved as its frequency moves. */
struct HighPass
{
    double a1 = 1.0, a2 = 0.0, a3 = 0.0, k = 1.41421356237309505;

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
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        halfBandCoefficients();   // made here, rather than on the audio thread's first block
        reset();
    }

    void setControls (const Controls& c) noexcept { target = c; }

    void reset() noexcept
    {
        current = target;
        current.tuneHz = std::clamp (target.tuneHz, minTuneHz, maxTuneHz);
        dry = target.solo && target.active ? 0.0 : 1.0;
        active = target.active ? 1.0 : 0.0;
        updateFilters();
        for (auto& ch : channels)
            ch = Channel {};
        countdown = 0;
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        const int count = std::min (numChannels, (int) channels.size());
        const double tuneTarget = std::clamp (target.tuneHz, minTuneHz, maxTuneHz);
        const double driveTarget = std::clamp (target.drive, 0.0, 1.0);
        const double harmonicsTarget = std::clamp (target.harmonics, 0.0, 1.0);
        const double mixTarget = std::clamp (target.mix, 0.0, 1.0);
        for (int n = 0; n < numSamples; ++n)
        {
            current.drive += smoothing * (driveTarget - current.drive);
            current.harmonics += smoothing * (harmonicsTarget - current.harmonics);
            current.mix += smoothing * (mixTarget - current.mix);
            dry += smoothing * ((target.solo && target.active ? 0.0 : 1.0) - dry);
            active = target.active ? std::min (1.0, active + activeStep) : std::max (0.0, active - activeStep);
            if (--countdown <= 0)
            {
                countdown = updateInterval;
                if (std::abs (current.tuneHz - tuneTarget) > 1e-6 * tuneTarget)
                {
                    // In log frequency, as the knob moves
                    const double step = 1.0 - std::pow (1.0 - smoothing, updateInterval);
                    current.tuneHz = std::exp (std::log (current.tuneHz) + step * (std::log (tuneTarget) - std::log (current.tuneHz)));
                    updateFilters();
                }
            }
            const double gain = driveGain (current.drive), h = current.harmonics;
            const double linear = 1.0 - h, amount = current.mix * active / gain;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                const double x = std::isfinite (data[c][n]) ? (double) data[c][n] : 0.0;
                ch.delay[(size_t) ch.position] = x;
                const auto delayed = [&ch] (double v)
                {
                    // Written at position, read latencySamples back: the ring is one longer
                    ch.bandDelay[(size_t) ch.position] = v;
                    return ch.bandDelay[(size_t) ((ch.position + 1) % ringLength)];
                };
                const double dryOut = ch.delay[(size_t) ((ch.position + 1) % ringLength)];
                double added = 0.0;
                if (active > 0.0 && ! ch.running)
                {
                    // Back from bypass: the wet path starts afresh, fading in
                    ch.before = ch.after = HighPass::State {};
                    ch.twice = TwiceRate {};
                    ch.previous = 0.0;
                    ch.bandDelay.fill (0.0);
                }
                if (active > 0.0 || ch.running)
                {
                    const double band = gain * before.process (x, ch.before);
                    const double residual = ch.twice.process (band, [&ch, h] (double u)
                    {
                        const double r = Shaper::antialiased (u, ch.previous, h);
                        ch.previous = u;
                        return r;
                    });
                    added = amount * after.process (linear * delayed (band) + residual, ch.after);
                    // Faded out, it carries on until the filters' tails have gone
                    ch.running = active > 0.0 || std::abs (added) > 1e-9 * gain;
                }
                else
                    delayed (0.0);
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

    /** The band added, as a gain at hz relative to the dry, at small signals (the shaper's linear
        part): what the window draws. */
    static double smallSignalGain (const Controls& c, double hz, double rate) noexcept
    {
        // |H(jw)| of the two Butterworth high-passes, by the bilinear transform's warp
        const double fc = std::clamp (c.tuneHz, minTuneHz, maxTuneHz);
        const double warped = std::tan (pi * std::min (hz, 0.49 * rate) / rate) / std::tan (pi * fc / rate);
        const double w4 = std::pow (warped, 4.0);
        const double hp = w4 / (1.0 + w4);   // |HP|^2 once, so |HP| twice
        return std::clamp (c.mix, 0.0, 1.0) * (1.0 - std::clamp (c.harmonics, 0.0, 1.0)) * hp;
    }

private:
    static constexpr int updateInterval = 16;

    static constexpr int ringLength = latencySamples + 1;

    struct Channel
    {
        HighPass::State before, after;
        TwiceRate twice;
        double previous = 0.0;   // the 2x shaper's last input, for the ADAA
        std::array<double, ringLength> delay {}, bandDelay {};
        int position = 0;
        bool running = true;     // the wet path runs (it stops once faded out and quiet)
    };

    void updateFilters() noexcept
    {
        before.set (current.tuneHz, rate);
        after.set (current.tuneHz, rate);
    }

    double rate = 48000.0, smoothing = 0.001;
    double dry = 1.0;      // 0 with Solo on, faded
    double active = 1.0, activeStep = 0.001;   // 0 bypassed, faded over 15 ms
    Controls target, current;
    HighPass before, after;
    std::vector<Channel> channels;
    int countdown = 0;
};
//==============================================================================
/** For a picture of what it does: pink noise at -18 dBFS through the exciter as set (not
    bypassed), at 48 kHz. Returns the noise's levels and what the exciter adds to it (as Solo
    plays it), in `points` bands from PreviewSpectrum::lowHz to highHz, in dB, the noise's average
    at 0. */
struct Spectrum
{
    std::vector<float> in, added;
};

inline Spectrum previewSpectrum (Controls controls, int points)
{
    constexpr double rate = 48000.0;
    controls.active = true;
    controls.solo = true;
    const int settle = 4800, length = settle + PreviewSpectrum::frameLength * 4;
    const auto input = PreviewSpectrum::pinkNoise (length, -18.0);
    auto output = input;

    Exciter exciter;
    exciter.prepare (rate, 1);
    exciter.setControls (controls);
    exciter.reset();
    constexpr int block = 256;
    for (int at = 0; at < length; at += block)
    {
        float* channel[] = { output.data() + at };
        exciter.process (channel, 1, std::min (block, length - at));
    }

    Spectrum s { PreviewSpectrum::bandLevels (input, settle, rate, points),
                 PreviewSpectrum::bandLevels (output, settle, rate, points) };
    const auto reference = s.in;
    PreviewSpectrum::relativeTo (reference, { &s.in, &s.added });
    return s;
}
} // namespace ExciterDsp
