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
#include <cstdint>
#include <vector>

#include "AveragedTanh.h"
#include "DuckerDsp.h"
#include "ExciterDsp.h"

//==============================================================================
/**
    The Digital Delay's processing: a rack digital delay of the 1980s, or a clean one.

    Models:
    - 12-bit, the early 1980s: 12-bit converters behind a 2:1 compander, so the rounding noise
      follows the level, on a variable clock. The memory holds a fixed 32,768 samples: up to
      1.6 s the clock runs at 20 kHz (an 8 kHz band); longer delays slow it, and the band with
      it (6.5 kHz at 2 s, 3.3 kHz at 4 s), through 4th-order filters that let some of what's
      above alias. Turning Time changes the clock, so the repeats bend in pitch, as on tape.
    - 16-bit, the late 1980s: 16-bit converters at a fixed 32 kHz, with 8th-order filters at
      14 kHz. Turning Time crossfades to the new delay over 30 ms.
    - Clean: no converters, at the host's rate. Turning Time crossfades too.

    Each repeat goes back through the analog side, as on the units: the feedback is mixed with
    the input before the anti-aliasing filter, so the repeats darken and gather the converters'
    grain as they go. High Cut and Low Cut (12 dB/octave) are on the delay's input, in the loop,
    so each repeat is filtered again.

    The analog input stage: Drive turns it up, by up to 30 dB, into a transistor-like stage that
    saturates softly and a little asymmetrically (so even harmonics as well as odd), with its
    level made up so a guitar comes out about as loud (K-weighted, over the guitar's band): the
    more Drive, the more the repeats saturate and sustain, and the quieter parts come up. It
    eases in over the first 6 dB, so at 0 it's out. The feedback is mixed in through a stage that runs smoothly into
    the converters' full scale, so they never clip. The driven stage runs at twice the host rate,
    averaged between samples (AveragedTanh), so that little of what it adds folds back. That takes
    15 samples, which come off the delay whatever Drive is.

    Modes: Mono (the input summed, one delay, to both sides); Stereo (left and right each their
    own, the right at Right times Time); Ping-Pong (the input summed into the left, whose output
    feeds the right, whose output feeds back the left, so the repeats alternate); Multi-Tap (the
    input summed into one delay read at Taps points spread evenly across Time, alternately left
    and right, the last in the center and feeding back; together as loud as Mono's one).

    Hold loops what's in the delay for as long as it's on, inside the memory, so it doesn't
    darken or gather noise; the input is shut off and Time stays as it was. With nothing in the
    delay to loop, the input stays on until there's a loop's worth from the first sound on. Modulation sweeps
    the delay with a sine (the right side's a quarter cycle on). With Filter Sweep, it sweeps a
    band-pass filter on the repeats instead, around 1 kHz, by up to two octaves each way at full
    Depth; the delay stays still.

    Reverse plays each stretch of Time backwards: the read runs back through the memory at the
    rate the write runs forward, so a stretch is heard reversed as the next is recorded, faded in
    and out over 10 ms (a quarter of a short Time) at the joins. What's fed back is reversed
    again, so alternate repeats play forwards. Not in Multi-Tap; switching it clears the repeats.

    The converters take their samples and give them back through a windowed-sinc interpolator,
    so they're flat up to their filters' band, as real ones are; its latency, and the filters',
    come off the delay, so the repeats land on Time.

    Switching Model or Mode clears the repeats (a 10 ms fade). Mix is equal-power. No latency,
    no allocation after prepare(). Sleeps while the input and the repeats are silent.
*/
namespace DigitalDelayDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr double minSeconds = 0.002, maxSeconds = 4.0;
constexpr int minTaps = 2, maxTaps = 6;
constexpr double maxDriveDb = 30.0, maxDepthMs = 5.0;
constexpr double minRight = 0.25, maxRight = 2.0;

enum Model { twelveBit, sixteenBit, clean };
enum Mode { mono, stereo, pingPong, multiTap };

struct Controls
{
    int model = sixteenBit;
    int mode = mono;
    double timeSeconds = 0.375;
    double right = 0.75;            // Stereo: the right's time, as a share of Time
    int taps = 4;                   // Multi-Tap
    double feedback = 0.35;         // 0 .. 1
    bool hold = false;
    double highCutHz = 20000.0, lowCutHz = 20.0;
    double modRateHz = 0.5, modDepthMs = 0.0;
    double driveDb = 0.0;
    double mix = 0.35;              // 0 dry .. 1 wet, equal power
    bool reverse = false;           // not in Multi-Tap
    bool filterSweep = false;       // the modulation sweeps a band-pass on the repeats, not the time
    double duckDb = 0.0;            // how far the repeats are turned down while you play (DuckerDsp)
};

constexpr double sweepCenterHz = 1000.0, sweepOctaves = 2.0, sweepQ = 1.5;
constexpr double reverseFadeSeconds = 0.01;
constexpr float sweepGain = 2.0f;       // makes up some of what the band-pass takes from a guitar

inline bool reversing (const Controls& c) noexcept    { return c.reverse && c.mode != multiTap; }

/** What each model's converters are. */
struct Spec
{
    bool converters = false, variableClock = false, compander = false, steep = false;
    double rateHz = 0.0;            // the clock (the fastest, for a variable one)
    double bandOverRate = 0.4;      // the filters' corner, as a share of the clock
    double steps = 0.0;             // per unit of full scale
    double memory = 0.0;            // samples, for a variable clock
};

inline Spec specFor (int model) noexcept
{
    Spec s;
    if (model == twelveBit)
    {
        s.converters = s.variableClock = s.compander = true;
        s.rateHz = 20000.0; s.bandOverRate = 0.4; s.steps = 2048.0; s.memory = 32768.0;
    }
    else if (model == sixteenBit)
    {
        s.converters = s.steep = true;
        s.rateHz = 32000.0; s.bandOverRate = 14000.0 / 32000.0; s.steps = 32768.0;
    }
    return s;
}

/** The analog stages: straight up to 0.7 of full scale, then bending smoothly toward it. */
inline float saturate (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 0.7f)
        return x;
    return std::copysign (0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f), x);
}

/** The driven input stage: tanh, offset so it bends sooner one way, with a slope of 1 at 0, at
    twice the host rate. It's `delay` samples late. */
class DriveStage
{
public:
    static constexpr int delay = ExciterDsp::latencySamples;

    void reset() noexcept
    {
        twiceRate = {};
        shaper.reset (bias);
    }

    double process (double x, double gain) noexcept
    {
        static const double centre = std::tanh (bias), slope = 1.0 - centre * centre;
        return twiceRate.process (x, [&] (double v) { return (shaper.process (gain * v + bias) - centre) / slope; });
    }

private:
    static constexpr double bias = 0.25;
    ExciterDsp::TwiceRate twiceRate;
    AveragedTanh shaper;
};

/** The driven stage's make-up, in dB, for each 3 dB of Drive: what brings a guitar's notes (A
    strings' 110, 220 and 440 Hz with their harmonics, peaking at -18 dBFS) out as loud as they
    went in, K-weighted, eased in as the stage is. */
inline double driveMakeupDb (double driveDb) noexcept
{
    constexpr std::array<double, 11> table { 0.0, -2.91, -5.88, -8.80, -11.67, -14.45, -17.08, -19.48, -21.57, -23.32, -24.72 };
    const double at = std::clamp (driveDb, 0.0, maxDriveDb) / maxDriveDb * (double) (table.size() - 1);
    const auto i = std::min ((size_t) at, table.size() - 2);
    return table[i] + (at - (double) i) * (table[i + 1] - table[i]);
}

/** A state-variable filter section (trapezoidal), giving low and high. */
struct Svf
{
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 1.41421356f, s1 = 0.0f, s2 = 0.0f;

    void setCutoff (double hz, double sampleRate, double inverseQ) noexcept
    {
        const double g = std::tan (pi * std::min (hz, 0.45 * sampleRate) / sampleRate);
        k = (float) inverseQ;
        a1 = (float) (1.0 / (1.0 + g * (g + inverseQ)));
        a2 = (float) g * a1;
        a3 = (float) g * a2;
    }

    void clear() noexcept    { s1 = s2 = 0.0f; }

    /** The band around the cutoff, at unity gain there. */
    float band (float x) noexcept
    {
        const float v3 = x - s2;
        const float v1 = a1 * s1 + a2 * v3;
        const float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        return k * v1;
    }

    void process (float x, float& low, float& high) noexcept
    {
        const float v3 = x - s2;
        const float v1 = a1 * s1 + a2 * v3;
        const float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        low = v2;
        high = x - k * v1 - v2;
    }
};

/** A converter's anti-aliasing or reconstruction filter: Butterworth, 8th- or 4th-order. */
struct ConverterFilter
{
    static constexpr std::array<double, 4> eighth { 1.9616, 1.6629, 1.1111, 0.3902 };
    static constexpr std::array<double, 2> fourth { 1.8478, 0.7654 };
    std::array<Svf, 4> sections;
    size_t used = 4;

    void setCutoff (double hz, double sampleRate, bool steep) noexcept
    {
        used = steep ? 4 : 2;
        for (size_t i = 0; i < used; ++i)
            sections[i].setCutoff (hz, sampleRate, steep ? eighth[i] : fourth[i]);
    }

    /** The group delay at low frequencies, in seconds, at a corner. */
    static double delaySeconds (double hz, bool steep) noexcept
    {
        double sum = 0.0;
        if (steep) for (double d : eighth) sum += d;
        else       for (double d : fourth) sum += d;
        return sum / (2.0 * pi * hz);
    }

    void clear() noexcept    { for (auto& f : sections) f.clear(); }

    float process (float x) noexcept
    {
        float low, high;
        for (size_t i = 0; i < used; ++i)
        {
            sections[i].process (x, low, high);
            x = low;
        }
        return x;
    }
};
/** A windowed-sinc interpolator (Kaiser), to take a sample between the samples of a signal: the
    converters' ideal sampling and reconstruction, flat to near Nyquist, `half` samples late. */
struct Interpolator
{
    static constexpr int half = 24, taps = 2 * half, phases = 256;
    std::vector<float> kernel;     // (phases + 1) rows of taps

    void build()
    {
        constexpr double beta = 6.0;
        const auto bessel = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };
        kernel.assign ((size_t) ((phases + 1) * taps), 0.0f);
        for (int p = 0; p <= phases; ++p)
        {
            const double f = (double) p / phases;
            double sum = 0.0;
            std::array<double, taps> row {};
            for (int i = 0; i < taps; ++i)
            {
                const double x = (double) (i - (half - 1)) - f;     // from the sample at offset i - (half - 1)
                const double u = x / half;
                if (std::abs (u) >= 1.0)
                    continue;
                const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
                row[(size_t) i] = sinc * bessel (beta * std::sqrt (1.0 - u * u)) / bessel (beta);
                sum += row[(size_t) i];
            }
            for (int i = 0; i < taps; ++i)
                kernel[(size_t) (p * taps + i)] = (float) (row[(size_t) i] / sum);
        }
    }

    /** The signal at j + f (0 <= f < 1), from a ring holding samples j - half + 1 to j + half. */
    float at (const std::array<float, 64>& ring, int j, double f) const noexcept
    {
        const double position = f * phases;
        const int p = std::min ((int) position, phases - 1);
        const float t = (float) (position - p);
        const float* a = kernel.data() + p * taps;
        const float* b = a + taps;
        float sum = 0.0f;
        const int first = j - (half - 1);
        for (int i = 0; i < taps; ++i)
            sum += ring[(size_t) ((first + i) & 63)] * (a[i] + t * (b[i] - a[i]));
        return sum;
    }
};

//==============================================================================
class Delay
{
public:
    void setControls (const Controls& c) noexcept    { controls = c; }
    const Controls& getControls() const noexcept     { return controls; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        // Room for the longest delay at the fastest clock any model uses here: twice it, as
        // Reverse reads back up to two stretches of Time
        const double fastest = std::max (sampleRate, 40000.0);
        const int longest = (int) std::ceil (fastest * (2.0 * maxSeconds + 2.0 * maxDepthMs * 0.001) + 256.0);
        int size = 1024;
        while (size < longest)
            size *= 2;
        for (auto& m : memory)
            m.assign ((size_t) size, 0.0f);
        mask = size - 1;
        driveStage[0].process (0.0, 1.0);   // works out its filter here, rather than on the audio thread's first block
        interpolator.build();
        ducker.prepare (sampleRate);
        smoothing = (float) (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
        timeGlide = 1.0 - std::exp (-1.0 / (0.15 * sampleRate));
        switchStep = (float) (1.0 / (switchSeconds * sampleRate));
        couplingPole = (float) std::exp (-2.0 * pi * 10.0 / sampleRate);
        reset();
    }

    void reset() noexcept
    {
        active = controls;
        spec = specFor (active.model);
        // The memory as empty without clearing it (megabytes, on the audio thread as it goes to
        // sleep or switches model): what's older than what's been written since reads as silence
        write = 0;
        written = 0;
        phase = 1.0;
        lfoPhase = 0.0;
        for (auto& f : antiAlias) f.clear();
        for (auto& f : reconstruction) f.clear();
        for (auto& f : highCut) f.clear();
        for (auto& f : lowCut) f.clear();
        for (auto& r : sentRing) r.fill (0.0f);
        for (auto& r : outRing) r.fill (0.0f);
        sentAt = outAt = 0;
        previous = latest = signals = {};
        compressorEnvelope = {};
        for (auto& e : expanderEnvelope) e.fill (0.0f);
        for (auto& d : driveStage) d.reset();
        for (auto& r : inputRing) r.fill (0.0f);
        for (auto& r : sourceRing) r.fill (0.0f);
        lagAt = 0;
        couplingIn = couplingOut = {};
        reverseAt = {};
        reverseEnd = {};
        for (auto& f : sweep) f.clear();
        sweepAmount = active.filterSweep ? 1.0f : 0.0f;
        updateSweep();
        holding = false;     // nothing to loop yet, if Hold is on (see hasLoop())
        holdAmount = 0.0f;
        snapTime();
        gains = goal = targetGains();
        sinceSound = 1 << 30;
        sinceStart = 0;
        switchGain = 1.0f;
        switching = false;
        quietSamples = 0;
        ducker.reset();
        asleep = true;
    }

    /** Processes in place: left and right are the output; with monoInput, the input is in left only. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        if (mask == 0)   // not yet prepared: the input passes through
            return;

        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int n = 0; n < numSamples; ++n)
        {
            if (! std::isfinite (left[n]))
                left[n] = 0.0f;
            if (! monoInput && ! std::isfinite (right[n]))
                right[n] = 0.0f;
        }

        if (asleep && peak (left, right, monoInput, numSamples) < silence)
        {
            // Nothing in, nothing in the delay: the dry only, at the controls as they are
            if (controls.model != active.model || controls.mode != active.mode)
                reset();
            active = controls;
            gains = targetGains();
            snapTime();
            for (int n = 0; n < numSamples; ++n)
            {
                const float l = left[n], r = monoInput ? l : right[n];
                left[n] = gains.dry * l;
                right[n] = gains.dry * r;
            }
            return;
        }
        asleep = false;
        ducker.setAmount (controls.duckDb);

        float inputPeak = 0.0f, wetPeak = 0.0f;
        for (int n = 0; n < numSamples; ++n)
        {
            if ((n & 31) == 0)
                control();

            // Model, Mode or Taps: the wet fades out, the repeats clear, and it fades back in
            if (switching)
            {
                switchGain -= switchStep;
                if (switchGain <= 0.0f)
                {
                    reset();
                    asleep = false;
                    switchGain = 0.0f;
                }
            }
            else
            {
                switchGain = std::min (1.0f, switchGain + switchStep);
            }

            const float inL = left[n], inR = monoInput ? inL : right[n];
            inputPeak = std::max (inputPeak, std::max (std::abs (inL), std::abs (inR)));

            const auto& g = goal;
            gains.dry += smoothing * (g.dry - gains.dry);
            gains.wet += smoothing * (g.wet - gains.wet);
            gains.feedback += smoothing * (g.feedback - gains.feedback);
            gains.drive += smoothing * (g.drive - gains.drive);
            gains.makeup += smoothing * (g.makeup - gains.makeup);
            gains.driven += smoothing * (g.driven - gains.driven);

            float wetL = 0.0f, wetR = 0.0f;
            tick (inL, inR, wetL, wetR);

            // Filter Sweep, faded in and out as it's switched
            const float sweepTarget = controls.filterSweep ? 1.0f : 0.0f;
            if (std::abs (sweepTarget - sweepAmount) > 0.0f)
            {
                if (sweepAmount <= 0.0f)
                    for (auto& f : sweep) f.clear();
                sweepAmount += smoothing * (sweepTarget - sweepAmount);
                if (std::abs (sweepTarget - sweepAmount) < 1.0e-4f)
                    sweepAmount = sweepTarget;
            }
            if (sweepAmount > 0.0f)
            {
                wetL += sweepAmount * (sweepGain * sweep[0].band (wetL) - wetL);
                wetR += sweepAmount * (sweepGain * sweep[1].band (wetR) - wetR);
            }

            wetL *= switchGain;
            wetR *= switchGain;
            wetPeak = std::max (wetPeak, std::max (std::abs (wetL), std::abs (wetR)));

            // Duck: last, so the repeats go on building up underneath as they would without it
            const float wet = gains.wet * ducker.next (std::max (std::abs (inL), std::abs (inR)));
            left[n] = gains.dry * inL + wet * wetL;
            right[n] = gains.dry * inR + wet * wetR;
        }

        // Reversed, a repeat can come up to two stretches of Time after what made it
        const double longest = std::max (timeNow, timeNow * (active.mode == stereo ? rightNow : 1.0))
                             * (reversing (active) ? 2.0 : 1.0);
        quietSamples = (wetPeak < silence && inputPeak < silence && ! holding) ? quietSamples + numSamples : 0;
        if (quietSamples > (int) ((longest + 0.2) * sampleRate))
            reset();     // asleep, the memory empty
    }

    bool isAsleep() const noexcept    { return asleep; }

    /** The converters' clock now, in Hz (the host's rate for Clean). */
    double clockHz() const noexcept   { return clock; }

private:
    static constexpr float silence = 1.0e-5f;     // -100 dBFS
    static constexpr float audible = 1.0e-3f;     // -60 dBFS: enough to be worth holding, over a guitar's hum
    static constexpr double crossfadeSeconds = 0.03, switchSeconds = 0.01, holdSeconds = 0.02;
    static constexpr double releaseSeconds = 0.03;  // the compander's
    static constexpr float floor = 1.0e-12f;        // its envelope's, below which it's silent

    struct Gains { float dry = 1.0f, wet = 0.0f, feedback = 0.0f, drive = 1.0f, makeup = 1.0f, driven = 0.0f; };
    struct Target { double time = 0.375, right = 0.75; };

    Target target() const noexcept
    {
        return { std::clamp (active.timeSeconds, minSeconds, maxSeconds), std::clamp (active.right, minRight, maxRight) };
    }

    Gains targetGains() const noexcept
    {
        const double m = std::clamp (controls.mix, 0.0, 1.0);
        Gains g;
        g.dry = (float) std::cos (0.5 * pi * m);
        g.wet = (float) std::sin (0.5 * pi * m);
        g.feedback = (float) std::clamp (controls.feedback, 0.0, 1.0);
        const double driveDb = std::clamp (controls.driveDb, 0.0, maxDriveDb);
        g.drive = (float) std::pow (10.0, driveDb / 20.0);
        g.makeup = (float) std::pow (10.0, driveMakeupDb (driveDb) / 20.0);
        g.driven = (float) std::min (1.0, driveDb / 6.0);
        return g;
    }

    int lines() const noexcept           { return active.mode == stereo || active.mode == pingPong ? 2 : 1; }
    int taps() const noexcept            { return active.mode == multiTap ? std::clamp (active.taps, minTaps, maxTaps) : 1; }

    /** The seconds each line's delay spans: its longest read. */
    std::array<double, 2> lineSeconds (double time, double rightShare) const noexcept
    {
        return { time, active.mode == stereo ? std::clamp (time * rightShare, minSeconds, maxSeconds) : time };
    }

    /** The clock for delays of these lengths. */
    double clockFor (const std::array<double, 2>& seconds) const noexcept
    {
        if (! spec.converters)
            return sampleRate;
        double hz = spec.rateHz;
        if (spec.variableClock)
            hz = std::min (hz, spec.memory / std::max (seconds[0], seconds[1]));
        return std::min (hz, sampleRate);
    }

    /** The clock, and each line's delay in converter samples, for the time now. */
    void setClock() noexcept
    {
        const auto s = lineSeconds (timeNow, rightNow);
        clock = clockFor (s);
        step = clock / sampleRate;
        bases = { s[0] * clock, s[1] * clock };
    }

    /** How late the converters make each repeat, in converter samples: the interpolators going in
        (in host samples) and coming out, and the two filters. Clean: one sample. And the drive
        stage's delay, which everything going in waits for. */
    double lateness() const noexcept
    {
        const double drive = DriveStage::delay * step;
        if (! spec.converters)
            return 1.0 + drive;
        return drive + Interpolator::half * (step + 1.0) + 2.0 * ConverterFilter::delaySeconds (bandHz(), spec.steep) * clock;
    }

    double bandHz() const noexcept    { return std::min (spec.bandOverRate * clock, 0.45 * sampleRate); }

    /** Straight to the time set, with no glide or crossfade. */
    void snapTime() noexcept
    {
        timeNow = target().time;
        rightNow = target().right;
        setClock();
        updateFilters();
        baseA = baseB = bases;
        crossfade = 1.0;
    }

    int loopLength (size_t line) const noexcept   { return std::clamp ((int) std::lround (bases[line]), 2, mask - 256); }
    int longestLoop() const noexcept              { return std::max (loopLength (0), loopLength (1)); }

    void latchLoops() noexcept
    {
        for (size_t i = 0; i < 2; ++i)
            loop[i] = loopLength (i);
    }

    /** Whether the memory has a loop's worth to hold: some sound in it, and a loop's length since
        that sound began. */
    bool hasLoop() const noexcept
    {
        const int length = longestLoop();
        return sinceSound < length && sinceStart >= length;
    }

    void updateFilters() noexcept
    {
        if (spec.converters)
        {
            for (auto& f : antiAlias) f.setCutoff (bandHz(), sampleRate, spec.steep);
            for (auto& f : reconstruction) f.setCutoff (bandHz(), sampleRate, spec.steep);
        }
        release = (float) std::exp (-1.0 / (releaseSeconds * clock));
        // At their ends, High Cut and Low Cut are off
        highCutOn = active.highCutHz < 19999.0;
        lowCutOn = active.lowCutHz > 20.001;
        for (auto& f : highCut) f.setCutoff (std::clamp (active.highCutHz, 1000.0, 20000.0), sampleRate, 1.41421356);
        for (auto& f : lowCut) f.setCutoff (std::clamp (active.lowCutHz, 20.0, 1000.0), sampleRate, 1.41421356);
    }

    /** Filter Sweep's band-pass, where the modulation has it now: the right a quarter cycle on,
        but for Mono. */
    void updateSweep() noexcept
    {
        const double depth = std::clamp (controls.modDepthMs, 0.0, maxDepthMs) / maxDepthMs;
        for (size_t c = 0; c < 2; ++c)
        {
            const double offset = active.mode == mono ? 0.0 : 0.25 * (double) c;
            const double lfo = std::sin (2.0 * pi * (lfoPhase + offset));
            sweep[c].setCutoff (sweepCenterHz * std::pow (2.0, sweepOctaves * depth * lfo), sampleRate, 1.0 / sweepQ);
        }
    }

    /** Every 32 samples: Model and Mode switches, Hold, Time's crossfade, the filters. */
    void control() noexcept
    {
        goal = targetGains();
        if (controls.model != active.model || controls.mode != active.mode
            || (controls.mode == multiTap && controls.taps != active.taps)
            || reversing (controls) != reversing (active))
            switching = true;

        // Hold: Time stays as it was while it's on, and the delay heard is the loop
        const bool wasHolding = holding;
        holding = controls.hold && (wasHolding || (! switching && hasLoop()));
        if (holding && ! wasHolding)
        {
            latchLoops();
            for (size_t i = 0; i < 2; ++i)
                baseA[i] = baseB[i] = loop[i];
            crossfade = 1.0;
        }
        const auto heldTime = active.timeSeconds, heldRight = active.right;
        if (! switching)
            active = controls;
        if (holding)
        {
            active.timeSeconds = heldTime;
            active.right = heldRight;
        }
        else if (! spec.variableClock)
        {
            // A fixed clock: crossfade to the new delay
            timeNow = target().time;
            rightNow = target().right;
            setClock();
            if (crossfade >= 1.0 && (std::abs (bases[0] - baseB[0]) > 1e-6 || std::abs (bases[1] - baseB[1]) > 1e-6))
            {
                baseA = baseB;
                baseB = bases;
                crossfade = 0.0;
            }
        }
        updateFilters();
        if (sweepAmount > 0.0f || controls.filterSweep)
            updateSweep();
    }

    /** One host sample through the analog side, the converters and the memory. */
    void tick (float inL, float inR, float& wetL, float& wetR) noexcept
    {
        const int mode = active.mode;
        const int lineCount = lines();

        // A variable clock glides to the time set, so the repeats bend in pitch
        if (spec.variableClock && ! holding)
        {
            const auto t = target();
            timeNow += timeGlide * (t.time - timeNow);
            rightNow += timeGlide * (t.right - rightNow);
            gliding = std::abs (t.time - timeNow) * clock > 0.01 || std::abs (t.right - rightNow) * clock > 0.01;
            if (! gliding)
            {
                timeNow = t.time;
                rightNow = t.right;
            }
            setClock();
            baseA = baseB = bases;
        }

        // The analog side: the input stage, the feedback mixed in, the repeats' filters
        // Switching, the input fades along with the wet, so the first repeats after it don't start
        // abruptly
        std::array<float, 2> in {};
        if (mode == stereo) { in[0] = switchGain * inL; in[1] = switchGain * inR; }
        else                { in[0] = switchGain * 0.5f * (inL + inR); }

        std::array<float, 2> source {};
        switch (mode)
        {
            case stereo:   source = { signals[0], signals[1] }; break;
            case pingPong: source = { signals[1], signals[0] }; break;
            case multiTap: source = { signals[2], 0.0f }; break;
            default:       source = { signals[0], 0.0f }; break;
        }

        sentAt = (sentAt + 1) & 63;
        lagAt = (lagAt + 1) & 15;
        for (int c = 0; c < lineCount; ++c)
        {
            const auto i = (size_t) c;
            // The input and the feedback both wait for the drive stage, in or out, so that every
            // repeat is as late as the first, and lateness() can take it off
            inputRing[i][(size_t) lagAt] = in[i];
            sourceRing[i][(size_t) lagAt] = source[i];
            const auto lagged = (size_t) ((lagAt - DriveStage::delay) & 15);
            float x = inputRing[i][lagged];
            if (gains.driven > 0.0f)
                x += gains.driven * (gains.makeup * (float) driveStage[i].process ((double) in[i], (double) gains.drive) - x);
            // Coupled out through a capacitor: the asymmetry's DC goes no further
            const float coupled = x - couplingIn[i] + couplingPole * couplingOut[i];
            couplingIn[i] = x;
            couplingOut[i] = coupled;
            x = coupled;
            float s = saturate (x + gains.feedback * sourceRing[i][lagged]);
            float low, high;
            if (highCutOn) { highCut[i].process (s, low, high); s = low; }
            if (lowCutOn)  { lowCut[i].process (s, low, high); s = high; }
            if (spec.converters)
                s = antiAlias[i].process (s);
            sentRing[i][(size_t) sentAt] = s;
        }

        // The converters' clock
        phase += step;
        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            converterTick (phase / step);     // its instant: that many host samples back
        }

        // Back at the host's rate: between the converter's samples, then the reconstruction filter
        const int outputs = mode == multiTap ? 3 : lineCount;
        for (int k = 0; k < outputs; ++k)
        {
            const auto i = (size_t) k;
            if (spec.converters)
                signals[i] = reconstruction[i].process (interpolator.at (outRing[i], outAt - Interpolator::half, phase));
            else
                signals[i] = previous[i] + (float) phase * (latest[i] - previous[i]);
        }

        if (mode == mono) { wetL = wetR = signals[0]; }
        else              { wetL = signals[0]; wetR = signals[1]; }
    }

    /** One sample of the converters, taken `since` host samples back. */
    void converterTick (double since) noexcept
    {
        const int mode = active.mode;
        const int lineCount = lines();
        const int tapCount = taps();

        // Hold fades in and out over 20 ms
        const float holdStep = (float) (1.0 / (holdSeconds * clock));
        holdAmount = holding ? std::min (1.0f, holdAmount + holdStep) : std::max (0.0f, holdAmount - holdStep);

        // In: each line's sample, encoded, or the loop's own sample while Hold is on
        std::array<float, 2> code {};
        bool sound = false;
        for (int c = 0; c < lineCount; ++c)
        {
            const auto i = (size_t) c;
            float at = sentRing[i][(size_t) sentAt];
            if (spec.converters)
            {
                // Taken at its instant, half the interpolator's length back
                const double position = (double) (sentAt - Interpolator::half) - since;
                const double whole = std::floor (position);
                at = interpolator.at (sentRing[i], (int) whole, position - whole);
            }
            sound = sound || std::abs (at) > audible;
            code[i] = encode (at, compressorEnvelope[i]);
            if (holdAmount > 0.0f)
            {
                const size_t from = mode == pingPong ? 1 - i : i;
                const float looped = loop[from] <= written ? memory[from][(size_t) ((write - loop[from]) & mask)] : 0.0f;
                code[i] += holdAmount * (looped - code[i]);
            }
        }
        for (int c = 0; c < lineCount; ++c)
            memory[(size_t) c][(size_t) write] = code[(size_t) c];
        write = (write + 1) & mask;
        written = std::min (written + 1, mask + 1);

        // For Hold: how long ago the last sound was, and how long ago the first after a silence
        // as long as the loop
        if (sound && sinceSound >= longestLoop())
            sinceStart = 0;
        sinceSound = sound ? 0 : std::min (sinceSound + 1, 1 << 30);
        sinceStart = std::min (sinceStart + 1, 1 << 30);

        // Out: the reads, crossfaded while Time changes (never for a variable clock)
        if (crossfade < 1.0)
            crossfade = std::min (1.0, crossfade + 1.0 / (crossfadeSeconds * clock));
        lfoPhase += std::clamp (controls.modRateHz, 0.0, 20.0) / clock;
        lfoPhase -= std::floor (lfoPhase);
        // With Filter Sweep, the modulation sweeps the filter and the delay stays still
        const double depth = controls.filterSweep ? 0.0 : std::clamp (controls.modDepthMs, 0.0, maxDepthMs) * 0.001 * clock;
        const double late = lateness();
        const bool reversed = reversing (active);

        // Steady, the memory is read at whole samples, as on the units (between them, it would
        // lose some of the top of the band); swept or gliding, between them
        const bool between = depth > 0.0 || gliding;
        const auto read = [&] (size_t c, double share, size_t envelope)
        {
            const double lfo = std::sin (2.0 * pi * (lfoPhase + 0.25 * (double) c));
            const double a = baseA[c] * share, b = baseB[c] * share;
            const double swing = std::min (depth, 0.45 * std::min (a, b)) * lfo;
            const auto position = [&] (double base)
            {
                const double p = base + swing - late;
                return between ? p : std::round (p);
            };

            // Reversed: back through the last stretch of Time as the next is written, faded at the joins
            if (reversed)
            {
                const double window = std::max (8.0, b);
                const double at = reverseAt[c];
                const double end = reverseEnd[c] > 0.0 ? reverseEnd[c] : window;
                // Backwards, what waits for the drive stage is behind the read, not ahead of it. That
                // can ask for a few samples not yet written, where the fade has it silent
                const double p = late - 2.0 * DriveStage::delay * step + 2.0 * at + std::min (depth, 0.2 * window) * lfo;
                const float v = decode (readAt (c, between ? p : std::round (p)), expanderEnvelope[c][envelope]);
                const double fade = reverseFade (window);
                const double edge = std::max (0.0, std::min (at, end - at));
                return edge >= fade ? v : v * (float) (0.5 - 0.5 * std::cos (pi * edge / fade));
            }

            float v = readAt (c, position (a));
            if (crossfade < 1.0)
                v += (float) crossfade * (readAt (c, position (b)) - v);
            return decode (v, expanderEnvelope[c][envelope]);
        };

        std::array<float, 3> out {};
        if (mode == multiTap)
        {
            for (int t = 1; t <= tapCount; ++t)
            {
                const float v = read (0, (double) t / tapCount, (size_t) (t - 1));
                if (t == tapCount)
                {
                    out[0] += v;
                    out[1] += v;
                    out[2] = v;
                }
                else
                {
                    // Alternately left and right, equal-power, at 1 each side in the center
                    const double position = (t % 2 == 1 ? -0.7 : 0.7);
                    const double angle = 0.25 * pi * (position + 1.0);
                    out[0] += (float) (std::sqrt (2.0) * std::cos (angle)) * v;
                    out[1] += (float) (std::sqrt (2.0) * std::sin (angle)) * v;
                }
            }
            // As loud together as one repeat, however many
            const auto level = (float) (1.0 / std::sqrt ((double) tapCount));
            out[0] *= level;
            out[1] *= level;
        }
        else
        {
            out[0] = read (0, 1.0, 0);
            out[1] = lineCount > 1 ? read (1, 1.0, 0) : out[0];
        }

        if (reversed)
            for (size_t c = 0; c < 2; ++c)
            {
                // This stretch ends at Time, but Time cut short ends it no sooner than it can fade
                // out from where it is: otherwise it would jump back mid-stretch, unfaded
                const double window = std::max (8.0, baseB[c]);
                double& end = reverseEnd[c];
                if (end <= 0.0 || window >= end)
                    end = window;
                else
                    end = std::max (window, std::min (end, reverseAt[c] + reverseFade (window)));
                reverseAt[c] += 1.0;
                if (reverseAt[c] >= end)
                {
                    reverseAt[c] = reverseAt[c] - end < 1.0 ? reverseAt[c] - end : 0.0;
                    end = window;
                }
            }

        previous = latest;
        latest = out;
        outAt = (outAt + 1) & 63;
        for (size_t k = 0; k < 3; ++k)
            outRing[k][(size_t) outAt] = out[k];
    }

    float readAt (size_t c, double delay) const noexcept
    {
        delay = std::clamp (delay, 1.0, (double) mask - 8.0);
        const int whole = (int) delay;
        const float d = (float) (delay - whole);
        const auto& m = memory[c];
        const int newest = write - 1;

        // Further back than has been written since the reset: silence (see reset())
        const auto tap = [&] (int age) { return age < written ? m[(size_t) ((newest - age) & mask)] : 0.0f; };
        const float x0 = tap (whole - 1);
        const float x1 = tap (whole);
        const float x2 = tap (whole + 1);
        const float x3 = tap (whole + 2);
        return x0 * (-d * (d - 1.0f) * (d - 2.0f) / 6.0f)
             + x1 * ((d + 1.0f) * (d - 1.0f) * (d - 2.0f) / 2.0f)
             + x2 * (-(d + 1.0f) * d * (d - 2.0f) / 2.0f)
             + x3 * ((d + 1.0f) * d * (d - 1.0f) / 6.0f);
    }

    /** Into the memory: compressed 2:1 by its envelope (12-bit), then rounded to the word. The
        envelope is a peak follower of the input: instant up, falling over the release. */
    float encode (float x, float& envelope) const noexcept
    {
        if (! spec.converters)
            return x;
        if (spec.compander)
        {
            envelope = std::max (std::abs (x), release * envelope);
            x = envelope < floor ? 0.0f : x / std::sqrt (envelope);     // a level e is stored at sqrt(e)
        }
        const float s = (float) spec.steps;
        return std::clamp (std::round (x * s) / s, -1.0f, 1.0f);
    }

    /** Out of the memory: expanded 1:2 by the same peak follower, of what it puts out, so it
        undoes the compressor exactly, but for the rounding, whose noise then follows the level.
        (Following what it reads instead, its gain would ride each cycle of a low note
        differently from the compressor's, and distort it, more with every repeat.) Solved for
        this sample: below the envelope's fall, the gain is the envelope's; above it, the
        output sets it. */
    float decode (float c, float& envelope) const noexcept
    {
        if (! spec.compander)
            return c;
        const float fallen = release * envelope;
        float y;
        if (c * c > fallen)
            y = std::copysign (c * c, c);
        else
            y = fallen < floor ? 0.0f : c * std::sqrt (fallen);
        envelope = std::max (std::abs (y), fallen);
        return y;
    }

    static float peak (const float* left, const float* right, bool monoInput, int numSamples) noexcept
    {
        float p = 0.0f;
        for (int n = 0; n < numSamples; ++n)
            p = std::max (p, std::max (std::abs (left[n]), monoInput ? 0.0f : std::abs (right[n])));
        return p;
    }

    Controls controls, active;
    Spec spec;
    Interpolator interpolator;
    double sampleRate = 48000.0, clock = 48000.0, step = 1.0, phase = 1.0, lfoPhase = 0.0;
    double timeGlide = 0.0, timeNow = 0.375, rightNow = 0.75, crossfade = 1.0;
    std::array<double, 2> bases {}, baseA {}, baseB {};
    std::array<int, 2> loop { 2, 2 };
    std::array<std::vector<float>, 2> memory;
    int mask = 0, write = 0;
    int written = 0;   // since the reset, up to the memory's size
    std::array<DriveStage, 2> driveStage;
    std::array<std::array<float, 16>, 2> inputRing {}, sourceRing {};
    int lagAt = 0;
    std::array<ConverterFilter, 2> antiAlias;
    std::array<ConverterFilter, 3> reconstruction;
    std::array<Svf, 2> highCut, lowCut, sweep;
    std::array<double, 2> reverseAt {};
    std::array<double, 2> reverseEnd {};   // where this stretch ends: Time, or later while Time's cut short

    double reverseFade (double window) const noexcept { return std::min (reverseFadeSeconds * clock, 0.25 * window); }
    float sweepAmount = 0.0f;
    bool highCutOn = false, lowCutOn = false;
    std::array<std::array<float, 64>, 2> sentRing {};
    std::array<std::array<float, 64>, 3> outRing {};
    int sentAt = 0, outAt = 0;
    std::array<float, 2> compressorEnvelope {}, couplingIn {}, couplingOut {};
    float couplingPole = 0.999f;
    std::array<std::array<float, maxTaps>, 2> expanderEnvelope {};
    std::array<float, 3> previous {}, latest {}, signals {};
    float release = 0.999f, holdAmount = 0.0f, smoothing = 0.01f, switchGain = 1.0f, switchStep = 0.002f;
    bool holding = false, switching = false, asleep = true, gliding = false;
    Gains gains, goal;      // now, and where they're going
    int quietSamples = 0;
    DuckerDsp::Ducker ducker;
    int sinceSound = 1 << 30, sinceStart = 0;    // in converter samples (see hasLoop())
};

//==============================================================================
/** A picture of the repeats of a short burst of noise at -12 dBFS, played at 0, over seconds: when
    each comes, its level each side (1 = 0 dBFS), as Mix sets it, and how bright it is, from 1, as
    the burst, down to 0, 2 octaves duller. */
struct Echo
{
    double at = 0.0;
    float left = 0.0f, right = 0.0f, bright = 1.0f;
};

struct Echoes
{
    double seconds = 1.0, burstSeconds = 0.0;
    float played = 0.0f;                    // the burst's own level, dry
    std::vector<Echo> repeats;              // in order
};

/** How long a picture shows a delay well: 1, 2, 4 or 8 s, to hold about four repeats or more. It
    follows the times alone, so it stays put as the other controls move. */
inline double pictureSeconds (const Controls& c) noexcept
{
    double longest = std::clamp (c.timeSeconds, minSeconds, maxSeconds);
    if (c.mode == stereo)
        longest = std::max (longest, std::min (maxSeconds, longest * std::clamp (c.right, minRight, maxRight)));
    if (reversing (c))
        longest *= 2.0;
    for (double seconds : { 1.0, 2.0, 4.0 })
        if (4.0 * longest <= seconds)
            return seconds;
    return 8.0;
}

/** The delay as set, but not held, after the burst (a hundredth of the picture long), at 32 kHz.
    Each repeat is measured whole, by its energy; ones closer than the burst is long run together,
    and show as a row a burst and a half apart. */
inline Echoes previewEchoes (Controls controls)
{
    constexpr double rate = 32000.0;
    Echoes echoes;
    echoes.seconds = pictureSeconds (controls);
    echoes.burstSeconds = 0.01 * echoes.seconds;
    const double mix = std::clamp (controls.mix, 0.0, 1.0);
    echoes.played = 0.25f * (float) std::cos (0.5 * pi * mix);
    const float wet = (float) std::sin (0.5 * pi * mix);
    controls.mix = 1.0;
    controls.duckDb = 0.0;      // the burst alone, as it would be with nothing played after it
    controls.hold = false;

    // On past the end, to tell the start of a repeat there from one of its own
    const int burst = (int) std::lround (echoes.burstSeconds * rate), length = (int) std::lround (echoes.seconds * rate) + 3 * burst;
    std::vector<float> left ((size_t) length, 0.0f);
    std::uint32_t noise = 0x12345678u;
    for (int n = 0; n < burst; ++n)
    {
        noise = noise * 1664525u + 1013904223u;
        left[(size_t) n] = 0.25f * ((float) (noise >> 8) / 8388608.0f - 1.0f);
    }
    auto right = left;

    // The mean square of the slope over that of the signal goes with frequency squared
    const auto brightness = [] (double slope, double power) { return power > 1.0e-12 ? 0.5 * std::log2 (slope / power + 1.0e-9) : -100.0; };
    double slope = 0.0, power = 0.0;
    for (int n = 1; n < burst; ++n)
    {
        const double x = left[(size_t) n], d = x - left[(size_t) n - 1];
        slope += d * d;
        power += x * x;
    }
    const double reference = brightness (slope, power);

    Delay delay;
    delay.setControls (controls);
    delay.prepare (rate);
    constexpr int block = 256;
    for (int at = 0; at < length; at += block)
        delay.process (left.data() + at, right.data() + at, false, std::min (block, length - at));

    // The energy from each eighth of a burst on, over a burst and a little more, as the filters
    // spread it
    constexpr int hopsPerBurst = 8, span = hopsPerBurst + 2, apart = hopsPerBurst * 3 / 2, near = hopsPerBurst * 5;
    const int hop = burst / hopsPerBurst, hops = length / hop;
    std::vector<double> energy ((size_t) hops, 0.0), from ((size_t) hops, 0.0);
    for (int n = 0; n < hops * hop; ++n)
        energy[(size_t) (n / hop)] += (double) left[(size_t) n] * left[(size_t) n] + (double) right[(size_t) n] * right[(size_t) n];
    for (int i = 0; i < hops; ++i)
        for (int k = i; k < std::min (hops, i + span); ++k)
            from[(size_t) i] += energy[(size_t) k];

    // The strongest first, each clearing what's round it; and what's 20 dB under one nearby is only
    // its filters' ringing
    std::vector<double> least ((size_t) hops, 2.0 * power * 1.0e-6);     // -60 dB re the burst, both sides
    for (;;)
    {
        int best = -1;
        for (int i = 0; i < hops; ++i)
            if (from[(size_t) i] > least[(size_t) i] && (best < 0 || from[(size_t) i] > from[(size_t) best]))
                best = i;
        if (best < 0)
            break;

        const double strength = from[(size_t) best];
        for (int i = std::max (0, best - near); i < std::min (hops, best + near + 1); ++i)
        {
            least[(size_t) i] = std::max (least[(size_t) i], 0.01 * strength);
            if (std::abs (i - best) < apart)
                from[(size_t) i] = 0.0;
        }

        double sides[2] {}, slopes = 0.0;
        for (int n = best * hop; n < std::min (length, (best + span) * hop); ++n)
            for (int side = 0; side < 2; ++side)
            {
                const auto& signal = side == 0 ? left : right;
                const double x = signal[(size_t) n], d = n > 0 ? x - signal[(size_t) n - 1] : 0.0;
                sides[side] += x * x;
                slopes += d * d;
            }
        const auto level = [&] (double e) { return 0.25f * wet * (float) std::sqrt (e / power); };
        echoes.repeats.push_back ({ (double) (best + 1) * hop / rate, level (sides[0]), level (sides[1]),
                                    (float) std::clamp (1.0 + (brightness (slopes, sides[0] + sides[1]) - reference) / 2.0, 0.0, 1.0) });
    }
    const auto past = [&] (const Echo& e) { return e.at > echoes.seconds - echoes.burstSeconds; };
    echoes.repeats.erase (std::remove_if (echoes.repeats.begin(), echoes.repeats.end(), past), echoes.repeats.end());
    std::sort (echoes.repeats.begin(), echoes.repeats.end(), [] (const Echo& a, const Echo& b) { return a.at < b.at; });
    return echoes;
}

} // namespace DigitalDelayDsp
