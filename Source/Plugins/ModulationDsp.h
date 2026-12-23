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
#include <complex>
#include <cstdint>
#include <vector>

//==============================================================================
/**
    The Modulation node's processing. Its first model is a flanger built from the
    circuit of a classic BBD flanger pedal, component by component, in volts:
    pre-emphasis, a summing amplifier with a diode limiter, a 512-stage
    bucket-brigade delay with its anti-aliasing and reconstruction filters
    (Holters & Parker's method, DAFx-18), positive resonance feedback and a
    de-emphasized mixer.

    Every channel has its own circuit; one LFO and BBD clock sweep them all.
    No latency, no allocation after prepare().
*/
namespace ModulationDsp
{
using Complex = std::complex<double>;
constexpr double pi = 3.14159265358979323846;

//==============================================================================
/** Component values from the circuit diagram, and the calibration in its documentation. */
namespace Circuit
{
    // Input buffer and pre-emphasis (IC1, pins 5-7)
    constexpr double R2 = 470e3, C1 = 47e-9;
    constexpr double R4 = 47e3, R5 = 10e3, R6 = 47e3, C3 = 6.8e-9, C4 = 100e-12;

    // Summing amplifier and diode limiter (IC2, pins 5-7) and its input network
    constexpr double R8 = 220e3, R9 = 82e3, C5 = 220e-12, C6 = 10e-9;
    constexpr double R11 = 4.7e3, R12 = 47e3;
    constexpr double diodeIs = 2.52e-9, diodeN = 1.752, thermalVoltage = 0.02585;

    // Resonance path
    constexpr double R10 = 22e3, C7 = 15e-9, C21 = 47e-9, resonancePot = 50e3;

    // Wet path coupling
    constexpr double C10 = 33e-9, R17 = 100e3;     // BBD input
    constexpr double C13 = 33e-9, R19 = 330e3;     // BBD output
    constexpr double C17 = 0.22e-6, R24 = 47e3;    // into the MFB filter
    constexpr double C20 = 0.22e-6, R29 = 27e3;    // into the mixer, with VR4 in parallel

    // Output mixer and de-emphasis (IC1, pins 1-3)
    constexpr double R28 = 47e3, R30 = 10e3, R31 = 47e3, C22 = 100e-12, C23 = 6.8e-9;

    // MFB low-pass after the BBD (IC2, pins 1-3)
    constexpr double R25 = 22e3, R26 = 47e3, C18 = 1e-9, C19 = 150e-12;

    // LFO (IC5) and sweep
    constexpr double supply = 9.0, lfoCentre = supply / 2.0;
    constexpr double R36 = 180e3, R37 = 220e3, R39 = 1.5e3, ratePot = 250e3, lfoCapacitor = 16.5e-6;
    constexpr double comparatorSwing = 3.0;    // estimate: TL022 output about 1.5 V from each rail
    constexpr double manualPot = 50e3, R42 = 68e3, R43 = 150e3, R44 = 470e3, Q8InputResistance = 300.0 * 4.7e3;
    constexpr double vbe = 0.6;
    constexpr double sweepLowPassHz = 1.0 / (2.0 * pi * (4.7e3 * 220e3 / (4.7e3 + 220e3)) * 22e-6);   // C32

    // Clock (VR7 calibration): 25 us at Manual 0, 2 us at Manual 1
    constexpr double minClockHz = 40e3, maxClockHz = 500e3;

    // MN3204
    constexpr int bbdStages = 512;
    constexpr double saturationGain = 0.6234;   // tanh(g v)/g: the datasheet's typical 0.4% THD at 0.25 V rms
    constexpr double chargeTransferLoss = 0.05; // N * epsilon
    constexpr double noisePerTick = 40e-6;      // volts rms, at Noise 0 dB

}

/** Log ("A") pots have 15% of their travel at the middle of the knob; reverse-log ("C") pots, 85%. */
constexpr double taperAMidpoint = 0.15;

/** Fraction of a log ("A") pot's travel at a knob position from 0 to 1.
    Carbon pots build the curve from two tracks of different resistivity, joined at the middle, so the
    law is two straight segments rather than a smooth exponential. */
inline double audioTaper (double theta)
{
    theta = std::clamp (theta, 0.0, 1.0);
    return theta < 0.5 ? 2.0 * taperAMidpoint * theta
                       : taperAMidpoint + 2.0 * (1.0 - taperAMidpoint) * (theta - 0.5);
}

/** Fraction of a reverse-log ("C") pot's travel: an audio taper turned the other way. */
inline double reverseLogTaper (double theta)
{
    return 1.0 - audioTaper (1.0 - theta);
}

//==============================================================================
/** 1st-order high-pass by the bilinear transform, with coefficients shared between channels. */
struct HighPassCoefficients
{
    double b = 1.0, a = 0.0;

    void set (double cornerHz, double sampleRate)
    {
        const double k = 2.0 * sampleRate, w = 2.0 * pi * cornerHz;
        b = k / (k + w);
        a = (k - w) / (k + w);
    }
};

struct HighPassState
{
    double x1 = 0.0, y1 = 0.0;

    double process (double x, const HighPassCoefficients& c) noexcept
    {
        const double y = c.b * (x - x1) + c.a * y1;
        x1 = x;
        y1 = y;
        return y;
    }

    void reset() noexcept { x1 = y1 = 0.0; }
};

/** 2nd-order section from an analog prototype (B0 + B1 s + B2 s^2) / (A0 + A1 s + A2 s^2), by the bilinear transform. */
struct BiquadCoefficients
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    void setAnalog (double B0, double B1, double B2, double A0, double A1, double A2, double sampleRate)
    {
        const double k = 2.0 * sampleRate, k2 = k * k;
        const double d = A0 + A1 * k + A2 * k2;
        b0 = (B0 + B1 * k + B2 * k2) / d;
        b1 = (2.0 * B0 - 2.0 * B2 * k2) / d;
        b2 = (B0 - B1 * k + B2 * k2) / d;
        a1 = (2.0 * A0 - 2.0 * A2 * k2) / d;
        a2 = (A0 - A1 * k + A2 * k2) / d;
    }

    Complex response (double hz, double sampleRate) const
    {
        const auto z1 = std::polar (1.0, -2.0 * pi * hz / sampleRate);
        const auto z2 = z1 * z1;
        return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
    }
};

struct BiquadState
{
    double z1 = 0.0, z2 = 0.0;

    double process (double x, const BiquadCoefficients& c) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void reset() noexcept { z1 = z2 = 0.0; }
};

//==============================================================================
/**
    The summing amplifier's anti-parallel diode limiter: R12 in parallel with R11 in
    series with two diodes. Takes the linear-equivalent input x = R12 * (summed current)
    and returns the output's magnitude with x's sign; the amplifier's inversion is the
    caller's. Solved by Newton's method into a table once.
*/
class DiodeLimiter
{
public:
    static constexpr double maxInput = 8.0;
    static constexpr int tableSize = 4097;

    /** The exact solution, for building the table and for tests. */
    static double solve (double x)
    {
        using namespace Circuit;
        const double ax = std::abs (x);
        const double nvt = diodeN * thermalVoltage;
        const double alpha = 1.0 + R11 / R12;

        // f(v) = v/R12 + 2 alpha Is sinh(v/nVt) - |x|/R12 is increasing and convex, so Newton's
        // method from a point where f >= 0 converges from above
        double v = std::min (ax, nvt * std::asinh (ax / (R12 * 2.0 * alpha * diodeIs)));

        for (int i = 0; i < 100; ++i)
        {
            const double f = v / R12 + 2.0 * alpha * diodeIs * std::sinh (v / nvt) - ax / R12;
            const double df = 1.0 / R12 + 2.0 * alpha * diodeIs * std::cosh (v / nvt) / nvt;
            const double change = f / df;
            v -= change;

            if (std::abs (change) < 1e-15)
                break;
        }

        const double out = v + 2.0 * R11 * diodeIs * std::sinh (v / nvt);
        return x < 0.0 ? -out : out;
    }

    static double transfer (double x) noexcept
    {
        const auto& t = table();
        const double ax = std::abs (x);
        double out;

        if (ax >= maxInput)
        {
            out = t.values[tableSize - 1] + t.endSlope * (ax - maxInput);
        }
        else
        {
            const double position = ax / step;
            const int i = (int) position;
            const double frac = position - i;
            out = t.values[(size_t) i] + frac * (t.values[(size_t) i + 1] - t.values[(size_t) i]);
        }

        return x < 0.0 ? -out : out;
    }

    /** Slope at 0, for the loop gain. */
    static double smallSignalGain() noexcept { return table().values[1] / step; }

private:
    static constexpr double step = maxInput / (tableSize - 1);

    struct Table
    {
        std::array<double, tableSize> values {};
        double endSlope = 0.0;
    };

    static const Table& table()
    {
        static const Table t = []
        {
            Table result;
            for (int i = 0; i < tableSize; ++i)
                result.values[(size_t) i] = solve (i * step);

            result.endSlope = (result.values[tableSize - 1] - result.values[tableSize - 2]) / step;
            return result;
        }();

        return t;
    }
};

//==============================================================================
/**
    The 31-tap half-band filter (Kaiser, beta 8) that Oversampled uses both ways, shared by every
    curve. Built once; the models' prepare() calls this, so it's never built on the audio thread.
*/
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
        double evenSum = 0.0;
        for (int k = 0; k < 31; ++k)
        {
            const int n = k - 15;
            if (n == 0 || n % 2 == 0)
                continue;      // a half-band's taps at even offsets are zero, but the centre's

            const double r = (double) n / 15;
            const double window = besselI0 (beta * std::sqrt (1.0 - r * r)) / besselI0 (beta);
            c[(size_t) k] = std::sin (pi * n / 2.0) / (pi * n) * window;
            evenSum += c[(size_t) k];
        }

        // Exactly half at the centre, and the others summing to half: unity gain, and the
        // odd 2x samples pass the input straight through
        for (auto& v : c)
            v *= 0.5 / evenSum;
        c[15] = 0.5;
        return c;
    }();
    return h;
}

//==============================================================================
/**
    A clipping stage (shape, a memoryless curve) at twice the host rate. Clipped hard, it makes
    harmonics far above the audio band, which at the host rate fold back as inharmonic tones: at
    44.1 kHz a 5 kHz tone's 9th harmonic (45 kHz) lands at 900 Hz. Here they fold at 88.2 kHz
    instead, and the way back down removes everything above 30 kHz by 80 dB, so nothing folds below
    14 kHz. Up and down are 31-tap half-band filters (Kaiser, beta 8), flat within 0.001 dB to 14 kHz
    at 44.1 kHz. Being linear-phase, the pair delays the signal by exactly `delay` host samples.
    The models put it just before the BBD, whose input can run behind to absorb the delay (see
    BbdLine::inputLagFits()), so it adds nothing to the delay.
*/
template <double (*shape) (double)>
class Oversampled
{
public:
    static constexpr int taps = 31, centre = 15;
    static constexpr int delay = centre;     // host samples: centre at 2x, there and back

    double process (double x) noexcept
    {
        const auto& h = coefficients();

        // Up: the even 2x sample is the half-band's interpolation; the odd one is an input sample
        upHistory[(size_t) upPosition] = x;
        double even = 0.0;
        for (int j = 0; j < upLength; ++j)
            even += 2.0 * h[(size_t) (2 * j)] * upHistory[(size_t) ((upPosition - j + upLength) % upLength)];
        const double odd = upHistory[(size_t) ((upPosition - (centre - 1) / 2 + upLength) % upLength)];
        upPosition = (upPosition + 1) % upLength;

        // The curve at 2x, then down: filter, keeping the even samples
        push (shape (even));
        double y = 0.0;
        for (int k = 0; k < taps; ++k)
            if (h[(size_t) k] != 0.0)
                y += h[(size_t) k] * downHistory[(size_t) ((downPosition - 1 - k + 2 * taps) % taps)];
        push (shape (odd));
        return y;
    }

    /** The pair's gain at hz (both filters, the curve taken as linear), for the loop gain. */
    static double response (double hz, double sampleRate)
    {
        const auto& h = coefficients();
        const double w = 2.0 * pi * hz / (2.0 * sampleRate);
        Complex sum = 0.0;
        for (int k = 0; k < taps; ++k)
            sum += h[(size_t) k] * std::polar (1.0, -w * (k - centre));
        return std::norm (sum);
    }

private:
    static constexpr int upLength = centre + 1;

    void push (double v) noexcept
    {
        downHistory[(size_t) downPosition] = v;
        downPosition = (downPosition + 1) % taps;
    }

    static const std::array<double, taps>& coefficients() { return halfBandCoefficients(); }

    std::array<double, upLength> upHistory {};
    std::array<double, taps> downHistory {};
    int upPosition = 0, downPosition = 0;
};

/** The flanger's diode limiter, at 2x. */
using OversampledLimiter = Oversampled<DiodeLimiter::transfer>;

//==============================================================================
/** The pre-emphasis and de-emphasis networks, which both pedals share, with the same values. */
namespace Emphasis
{
    // Pre-emphasis: inverting, R4 = R6 = 47k, R5 10k, C3 6.8n, C4 100p (flanger names; chorus R20, R21, C2, R19, C4)
    inline void setPre (BiquadCoefficients& c, double sampleRate)
    {
        constexpr double Rin = 47e3, Rs = 10e3, Cs = 6.8e-9, Rf = 47e3, Cf = 100e-12;
        c.setAnalog (-Rf / Rin, -Rf / Rin * (Rin + Rs) * Cs, 0.0, 1.0, Rs * Cs + Rf * Cf, Rs * Cs * Rf * Cf, sampleRate);
    }

    // De-emphasis mixer, per 47k input: feedback 47k || 100p || (10k + 6.8n) (flanger R31, C22, R30, C23)
    inline void setDe (BiquadCoefficients& c, double sampleRate)
    {
        constexpr double Rin = 47e3, Rf = 47e3, Cf = 100e-12, Rs = 10e3, Cs = 6.8e-9;
        c.setAnalog (-1.0 / Rin, -Rs * Cs / Rin, 0.0, 1.0 / Rf, Rs * Cs / Rf + Cf + Cs, Rs * Cs * Cf, sampleRate);
    }
}

inline double gaussian (uint32_t& state) noexcept
{
    double sum = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        sum += state * (1.0 / 4294967296.0);
    }

    return (sum - 2.0) * std::sqrt (3.0);
}

//==============================================================================
/**
    A bucket-brigade delay chip with its input and output filters, by Holters & Parker's
    method (DAFx-18): the delay line is stepped at its own clock, and the analog filters
    on either side are worked out exactly at each tick, between host samples. Each filter
    is all-pole, given by its poles and DC gain. One clock drives every channel, so the
    ticks and their exponentials are worked out once per sample, in advance().

    Per tick: the input filter is sampled, saturated (tanh(g v)/g), and pushed into a FIFO
    of stages/2 entries; the value leaving it passes the charge-transfer loss (a 1-pole
    low-pass at the clock rate) and optional noise, then excites the output filter.
*/
class BbdLine
{
public:
    static constexpr int maxModes = 3;
    static constexpr int maxFifo = 2048;     // 4096 stages
    static constexpr int maxInputLag = 24;   // host samples the input side may run behind the output

    struct Settings
    {
        int stages = 512;
        std::vector<Complex> inputPoles;     // every pole, conjugates included
        double inputGain = 1.0;
        std::vector<Complex> outputPoles;
        double outputGain = 1.0;
        double saturationGain = 0.6234;
        double transferLoss = 0.05;          // N * epsilon
        double noisePerTick = 40e-6;         // volts rms
    };

    struct Channel
    {
        std::array<Complex, maxModes> input {}, output {};
        double held = 0.0;                   // the input at this host sample
        std::array<double, 3> past {};       // and at the three before (for inputInterpolated())
        double bbdOutput = 0.0, transfer = 0.0;
        std::array<double, maxFifo> fifo {};
        int readPosition = 0, writePosition = 0;
        uint32_t random = 1;
    };

    explicit BbdLine (const Settings& s)
        : fifoLength (std::clamp (s.stages / 2, 1, maxFifo)),
          outputGain (s.outputGain),
          saturationGain (s.saturationGain),
          transferAlpha (1.0 - std::exp (-s.transferLoss)),
          noisePerTick (s.noisePerTick)
    {
        inputCount = partialFractions (s.inputPoles, s.inputGain, inputModes);
        outputCount = partialFractions (s.outputPoles, s.outputGain, outputModes);
    }

    void prepare (double sampleRate)
    {
        period = 1.0 / sampleRate;

        for (int k = 0; k < inputCount; ++k)
            inputModes[(size_t) k].decay = std::exp (inputModes[(size_t) k].pole * period);

        for (int k = 0; k < outputCount; ++k)
            outputModes[(size_t) k].decay = std::exp (outputModes[(size_t) k].pole * period);

        reset();
    }

    void reset() noexcept
    {
        clockPhase = 0.0;
        intervals = {};
        head = 0;
    }

    static void resetChannel (Channel& c, uint32_t seed) noexcept
    {
        c = {};
        c.random = seed;
    }

    /** Works out the ticks during the next host sample, at this clock. */
    void advance (double clockHz) noexcept
    {
        head = (head + 1) % (int) intervals.size();
        auto& now = intervals[(size_t) head];
        now = {};

        const double ticksPerSample = clockHz * period;
        now.ticks = (int) std::floor (clockPhase + ticksPerSample);
        now.firstTick = (1.0 - clockPhase) / ticksPerSample;
        now.tickSpacing = 1.0 / ticksPerSample;
        clockPhase = clockPhase + ticksPerSample - now.ticks;

        if (now.ticks == 0)
            return;

        for (int k = 0; k < inputCount; ++k)
        {
            const auto& p = inputModes[(size_t) k].pole;
            now.inputStart[(size_t) k] = std::exp (p * (now.firstTick * period));
            now.inputStep[(size_t) k] = std::exp (p * (now.tickSpacing * period));
        }

        for (int k = 0; k < outputCount; ++k)
        {
            const auto& p = outputModes[(size_t) k].pole;
            now.outputStart[(size_t) k] = std::exp (p * ((1.0 - now.firstTick) * period));
            now.outputStep[(size_t) k] = std::exp (-p * (now.tickSpacing * period));
        }
    }

    /**
        The output half of a host sample: what leaves the BBD during it, and the output filter's
        value at its end. What leaves went in at least fifoLength ticks earlier, so it doesn't
        depend on the last few samples' input. Use with inputInterpolated().
    */
    double output (Channel& c, double noiseScale) const noexcept
    {
        const auto& now = intervals[(size_t) head];
        std::array<Complex, maxModes> excitation {}, f = now.outputStart;
        const double noise = noisePerTick * noiseScale;

        for (int m = 0; m < now.ticks; ++m)
        {
            double out = c.fifo[(size_t) c.readPosition];
            if (++c.readPosition == fifoLength)
                c.readPosition = 0;

            c.transfer = (1.0 - transferAlpha) * out + transferAlpha * c.transfer;
            out = c.transfer;

            if (noise > 0.0)
                out += noise * gaussian (c.random);

            const double change = out - c.bbdOutput;
            c.bbdOutput = out;

            for (int k = 0; k < outputCount; ++k)
            {
                excitation[(size_t) k] += outputModes[(size_t) k].scale * f[(size_t) k] * change;
                f[(size_t) k] *= now.outputStep[(size_t) k];
            }
        }

        double y = outputGain * c.bbdOutput;
        for (int k = 0; k < outputCount; ++k)
        {
            const auto& mode = outputModes[(size_t) k];
            c.output[(size_t) k] = mode.decay * c.output[(size_t) k] + excitation[(size_t) k];
            y += mode.weight * c.output[(size_t) k].real();
        }

        return y;
    }

    /**
        The input half, behind the output: call it after output(), with held set to the input
        `lag` - 1 host samples ago (feedback included; 0 ago when nothing delays it). It runs the
        input filter over the sample before that one, driven by a Catmull-Rom curve through the
        inputs either side of it, so the BBD
        sees a smooth signal and not steps: the host rate's images, which a clock near the host
        rate would fold into the audio band, are 47 dB down at 39 kHz at 44.1 kHz, against 18 dB
        for a hold, and the treble is within 0.13 dB at 7.5 kHz. The BBD's own delay (at least
        fifoLength ticks) is what makes the lookahead free: nothing goes in late. The ticks in the
        last lag + 1 host samples must be fewer than fifoLength (see inputLagFits()).
    */
    void inputInterpolated (Channel& c, int lag = 1) const noexcept
    {
        const double p0 = c.past[0], p1 = c.past[1], p2 = c.past[2], p3 = c.held;
        const int n = (int) intervals.size();
        integrateInput (c, intervals[(size_t) ((head - std::clamp (lag, 1, maxInputLag) + n) % n)], { p1,
                                     0.5 * (p2 - p0),
                                     p0 - 2.5 * p1 + 2.0 * p2 - 0.5 * p3,
                                     0.5 * (p3 - p0) + 1.5 * (p1 - p2) });
        c.past = { p1, p2, p3 };
    }

    /**
        The gain inputInterpolated()'s curve gives a sine at hz: the integral over one host sample
        of the Catmull-Rom cubic through e^(jw(n-1..n+2)), times e^(-jwx), by 8-point Gauss-Legendre
        (exact for the cubic times a smooth exponential, to double precision here).
    */
    static double interpolatedInputResponse (double hz, double sampleRate)
    {
        static constexpr double nodes[8] = { -0.9602898564975363, -0.7966664774136267, -0.5255324099163290, -0.1834346424956498,
                                              0.1834346424956498,  0.5255324099163290,  0.7966664774136267,  0.9602898564975363 };
        static constexpr double weights[8] = { 0.1012285362903763, 0.2223810344533745, 0.3137066458778873, 0.3626837833783620,
                                               0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763 };
        const double w = 2.0 * pi * hz / sampleRate;
        const Complex p0 = std::polar (1.0, -w), p1 = 1.0, p2 = std::polar (1.0, w), p3 = std::polar (1.0, 2.0 * w);
        const Complex a0 = p1, a1 = 0.5 * (p2 - p0), a2 = p0 - 2.5 * p1 + 2.0 * p2 - 0.5 * p3, a3 = 0.5 * (p3 - p0) + 1.5 * (p1 - p2);

        Complex sum = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            const double x = 0.5 * (nodes[i] + 1.0);
            sum += 0.5 * weights[i] * (a0 + x * (a1 + x * (a2 + x * a3))) * std::polar (1.0, -w * x);
        }

        return std::abs (sum);
    }

    /** Whether the input side can run lag samples behind at this clock, with room to spare. */
    bool inputLagFits (int lag, double maxClockHz) const noexcept
    {
        return lag <= maxInputLag && (lag + 2) * (maxClockHz * period + 1.0) < fifoLength - 2;
    }

    int getFifoLength() const noexcept         { return fifoLength; }
    double getTransferAlpha() const noexcept   { return transferAlpha; }
    Complex inputResponse (double hz) const    { return response (inputModes, inputCount, hz); }
    Complex outputResponse (double hz) const   { return response (outputModes, outputCount, hz); }

private:
    struct Mode
    {
        Complex pole, residue, scale, decay;
        double weight = 1.0;
    };

    /** Partial fractions of gain * prod(-p) / prod(s - p); one of each conjugate pair is kept and counted twice. */
    static int partialFractions (const std::vector<Complex>& poles, double gain, std::array<Mode, maxModes>& modes)
    {
        Complex product = gain;
        for (const auto& p : poles)
            product *= -p;

        int count = 0;
        for (size_t k = 0; k < poles.size() && count < maxModes; ++k)
        {
            if (poles[k].imag() < 0.0)
                continue;

            Complex denominator = 1.0;
            for (size_t i = 0; i < poles.size(); ++i)
                if (i != k)
                    denominator *= poles[k] - poles[i];

            auto& mode = modes[(size_t) count++];
            mode.pole = poles[k];
            mode.residue = product / denominator;
            mode.scale = mode.residue / mode.pole;
            mode.weight = poles[k].imag() > 0.0 ? 2.0 : 1.0;
        }

        return count;
    }

    static Complex response (const std::array<Mode, maxModes>& modes, int count, double hz)
    {
        const Complex s (0.0, 2.0 * pi * hz);
        Complex h = 0.0;
        for (int k = 0; k < count; ++k)
        {
            const auto& m = modes[(size_t) k];
            h += m.residue / (s - m.pole);
            if (m.weight > 1.0)
                h += std::conj (m.residue) / (s - std::conj (m.pole));
        }

        return h;
    }

    const int fifoLength;
    const double outputGain, saturationGain, transferAlpha, noisePerTick;
    std::array<Mode, maxModes> inputModes {}, outputModes {};
    int inputCount = 0, outputCount = 0;

    /** One host sample's ticks: how many, when (in samples from its start), and the modes' steps. */
    struct Interval
    {
        int ticks = 0;
        double firstTick = 0.0, tickSpacing = 0.0;
        std::array<Complex, maxModes> inputStart {}, inputStep {}, outputStart {}, outputStep {};
    };

    /**
        Runs the input filter over one host sample, driven by u(x) = a0 + a1 x + a2 x^2 + a3 x^3 (x
        from 0 to 1 across the sample), and puts the saturated value at each tick into the FIFO.
        Each mode obeys ds/dx = q (s + scale u), q = pole x period; its exact solution is
        e^(q x) (s0 - d0) + d0 + d1 x + d2 x^2 + d3 x^3, with d3 = -scale a3 and, working down,
        d_i = (i + 1) d_(i+1) / q - scale a_i.
    */
    void integrateInput (Channel& c, const Interval& in, const std::array<double, 4>& a) const noexcept
    {
        std::array<std::array<Complex, 4>, maxModes> d {};
        std::array<Complex, maxModes> start {}, e = in.inputStart;

        for (int k = 0; k < inputCount; ++k)
        {
            const auto& mode = inputModes[(size_t) k];
            const Complex q = mode.pole * period;
            auto& dk = d[(size_t) k];
            dk[3] = -mode.scale * a[3];
            dk[2] = 3.0 * dk[3] / q - mode.scale * a[2];
            dk[1] = 2.0 * dk[2] / q - mode.scale * a[1];
            dk[0] = dk[1] / q - mode.scale * a[0];
            start[(size_t) k] = c.input[(size_t) k] - dk[0];
        }

        for (int m = 0; m < in.ticks; ++m)
        {
            const double x = in.firstTick + m * in.tickSpacing;
            double sampled = 0.0;
            for (int k = 0; k < inputCount; ++k)
            {
                const auto& dk = d[(size_t) k];
                const Complex polynomial = dk[0] + x * (dk[1] + x * (dk[2] + x * dk[3]));
                sampled += inputModes[(size_t) k].weight * (e[(size_t) k] * start[(size_t) k] + polynomial).real();
                e[(size_t) k] *= in.inputStep[(size_t) k];
            }

            sampled = std::tanh (saturationGain * sampled) / saturationGain;

            c.fifo[(size_t) c.writePosition] = sampled;
            if (++c.writePosition == fifoLength)
                c.writePosition = 0;
        }

        for (int k = 0; k < inputCount; ++k)
        {
            const auto& dk = d[(size_t) k];
            c.input[(size_t) k] = inputModes[(size_t) k].decay * start[(size_t) k] + dk[0] + dk[1] + dk[2] + dk[3];
        }
    }

    double period = 1.0 / 48000.0, clockPhase = 0.0;
    std::array<Interval, maxInputLag + 1> intervals {};   // the latest at head
    int head = 0;
};

//==============================================================================
/**
    The flanger's control positions, all 0 to 1 except Drive, in dB, and Noise, a gain on the
    pedal's own hiss (0 for none, 1 for the pedal's level).
*/
/**
    For an editor's picture of the sweep: the BBD's delay (seconds) over the first `seconds`
    after the model starts at these controls, at `points` evenly spaced times. It runs the
    model's own sweep (stepSweep(), as process() does) on a copy with no audio channels, at a
    low rate, so it's cheap; not for the audio thread (it allocates).
*/
template <typename Model, typename ModelControls>
std::vector<double> previewDelays (const ModelControls& controls, double seconds, int points)
{
    constexpr double rate = 4000.0;
    std::vector<double> delays ((size_t) std::max (points, 2));
    auto model = std::make_unique<Model>();
    model->setControls (controls);
    model->prepare (rate, 0);
    const double samplesPerPoint = seconds * rate / (double) (delays.size() - 1);
    double done = 0.0;
    for (size_t i = 0; i < delays.size(); ++i)
    {
        for (const double until = (double) i * samplesPerPoint; done < until; done += 1.0)
            model->stepSweep();
        delays[i] = model->getDelaySeconds();
    }
    return delays;
}

struct Controls
{
    double manual = 0.5, depth = 0.5, rate = 0.3, resonance = 0.3;
    double driveDb = 0.0;
    double noise = 0.0;
};

/** 0 dBFS at the input, in volts peak; Drive multiplies it. */
constexpr double voltsAtFullScale = 0.5;

//==============================================================================
class Flanger
{
public:
    static constexpr double voltsAtFullScale = ModulationDsp::voltsAtFullScale;

    Flanger()
    {
        manualVoltsAtMin = manualVolts (0.0);
        manualVoltsAtMax = manualVolts (1.0);
    }

    //==============================================================================
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace Circuit;

        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        period = 1.0 / sampleRate;
        channels.assign ((size_t) std::max (0, numChannels), {});

        inputHighPass.set (1.0 / (2.0 * pi * R2 * C1), sampleRate);
        Emphasis::setPre (preEmphasis, sampleRate);
        summerInput.setAnalog (0.0, R12 * C6, R12 * C6 * (R8 + R9) * C5,
                               1.0, (R8 + R9) * C5 + R9 * C6, R8 * R9 * C5 * C6, sampleRate);
        Emphasis::setDe (deEmphasis, sampleRate);

        const double node = R29 * resonancePot / (R29 + resonancePot);   // C20 drives R29 and VR4 in parallel
        c10.set (1.0 / (2.0 * pi * C10 * R17), sampleRate);
        c13.set (1.0 / (2.0 * pi * C13 * R19), sampleRate);
        c17.set (1.0 / (2.0 * pi * C17 * R24), sampleRate);
        c20.set (1.0 / (2.0 * pi * C20 * node), sampleRate);
        c21.set (1.0 / (2.0 * pi * C21 * resonancePot), sampleRate);

        bbd.prepare (sampleRate);
        halfBandCoefficients();

        // The limiter at 2x needs the BBD's input side to run its delay behind; at very low host
        // rates there isn't room in the BBD's delay, so it runs at the host rate
        oversampleLimiter = bbd.inputLagFits (OversampledLimiter::delay + 1, 1.1 * maxClockHz);
        inputLag = oversampleLimiter ? OversampledLimiter::delay + 1 : 1;

        smoothing = 1.0 - std::exp (-1.0 / (0.02 * sampleRate));
        sweepSmoothing = 1.0 - std::exp (-2.0 * pi * sweepLowPassHz / sampleRate);

        calibrateResonance();
        reset();
    }

    void reset()
    {
        for (size_t i = 0; i < channels.size(); ++i)
        {
            channels[i] = {};
            BbdLine::resetChannel (channels[i].bbd, 0x9E3779B9u * (uint32_t) (i + 1));
        }

        bbd.reset();
        current = target;
        startSweepAtTop();
        clockHz = clockForVolts (sweepVolts);
    }

    /** New control positions; changes are smoothed. Call from the audio thread. */
    void setControls (const Controls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (data[c][n]))
                    data[c][n] = 0.0f;

        using namespace Circuit;
        const int used = std::min (numChannels, (int) channels.size());

        if (used <= 0)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            // Controls, smoothed like a knob's travel
            current.manual    += smoothing * (target.manual - current.manual);
            current.depth     += smoothing * (target.depth - current.depth);
            current.resonance += smoothing * (target.resonance - current.resonance);
            current.driveDb   += smoothing * (target.driveDb - current.driveDb);
            current.rate = target.rate;
            current.noise += smoothing * (target.noise - current.noise);

            stepSweep();
            bbd.advance (clockHz);

            // Resonance: VR4's wiper fraction and source resistance, in series with R10 + VR5 and C7
            const double rho = reverseLogTaper (current.resonance);
            const double loopResistance = seriesResistance + resonancePot * rho * (1.0 - rho);
            const double feedbackGain = R12 / loopResistance;   // VR4's fraction, rho, is applied at its wiper, below
            resonanceHighPass.set (1.0 / (2.0 * pi * loopResistance * C7), sampleRate);

            const double inputVolts = voltsAtFullScale * std::pow (10.0, current.driveDb / 20.0);
            // Scaled with the input, so the output compensation leaves the hiss at a fixed level
            const double noiseScale = std::max (0.0, current.noise) * inputVolts / voltsAtFullScale;

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];

                // 1. What leaves the BBD over this sample; it went in at least 256 ticks ago
                const double reconstructed = bbd.output (s.bbd, noiseScale);
                const double wet = s.c20.process (s.c17.process (s.c13.process (reconstructed, c13), c17), c20);

                // 2. Pre-emphasis, the summing amplifier and its limiter
                const double in = (double) data[ch][n] * inputVolts;
                const double emphasized = s.pre.process (s.inputHighPass.process (in, inputHighPass), preEmphasis);
                const double feedback = s.resonance.process (rho * s.c21.process (wet, c21), resonanceHighPass) * feedbackGain;
                const double summed = s.summer.process (emphasized, summerInput) + feedback;
                const double limited = oversampleLimiter ? s.limiter.process (summed) : DiodeLimiter::transfer (summed);
                s.bbd.held = s.c10.process (-limited, c10);

                // 3. Into the BBD, behind: once this input is known (from the 2x limiter, it's the
                // input OversampledLimiter::delay samples ago), over the sample before it, on a
                // smooth curve through the inputs, not steps. Steps would carry images of the host
                // rate, which a clock near it (Manual low) folds into the audio band. It goes in
                // at the time it belongs to, so nothing is added to the delay
                bbd.inputInterpolated (s.bbd, inputLag);

                // 4. The mixer, with de-emphasis
                const double out = s.de.process (emphasized + (R28 / R29) * wet, deEmphasis);
                data[ch][n] = (float) (out / inputVolts);
            }
        }
    }

    //==============================================================================
    // The circuit's laws, also used by the tests

    /** Q8's emitter voltage at a Manual position. */
    static double manualVolts (double theta)
    {
        using namespace Circuit;
        theta = std::clamp (theta, 0.0, 1.0);
        const double wiper = supply * theta;
        const double source = R42 + manualPot * theta * (1.0 - theta);
        const double base = (wiper / source + supply / R43) / (1.0 / source + 1.0 / R43 + 1.0 / R44 + 1.0 / Q8InputResistance);
        return base - vbe;
    }

    /** The LFO's frequency at a Rate position. */
    static double lfoHz (double rate)
    {
        using namespace Circuit;
        const double resistance = R39 + ratePot * (1.0 - reverseLogTaper (rate));
        return 1.0 / (4.0 * (R36 / R37) * resistance * lfoCapacitor);
    }

    /** One sample of the sweep: the LFO, Depth's crossfade and C32's low-pass give the clock. */
    void stepSweep() noexcept
    {
        lfoPhase += lfoHz (current.rate) * period;
        lfoPhase -= std::floor (lfoPhase);
        sweepVolts += sweepSmoothing * (wiperVolts (current.manual, current.depth, lfoVolts()) - sweepVolts);
        clockHz = clockForVolts (sweepVolts);
    }

    /** The BBD clock for a sweep voltage: log-linear, calibrated at Manual's ends. */
    double clockForVolts (double volts) const
    {
        using namespace Circuit;
        const double position = (volts - manualVoltsAtMin) / (manualVoltsAtMax - manualVoltsAtMin);
        return std::clamp (minClockHz * std::pow (maxClockHz / minClockHz, position), 5e3, 2e6);
    }

    double getClockHz() const noexcept            { return clockHz; }
    double getDelaySeconds() const noexcept       { return bbd.getFifoLength() / clockHz; }
    double getSeriesResistance() const noexcept   { return seriesResistance; }

    /** The resonance loop's gain at a frequency, for a clock and Resonance position (positive feedback). */
    double loopGain (double hz, double clock, double resonance) const
    {
        const double rho = reverseLogTaper (resonance);
        const double loopResistance = seriesResistance + Circuit::resonancePot * rho * (1.0 - rho);
        return Circuit::R12 * rho / loopResistance * loopShape (hz, clock, loopResistance);
    }

    // For the tests: the linear stages' responses
    const BiquadCoefficients& getPreEmphasis() const noexcept { return preEmphasis; }
    const BiquadCoefficients& getDeEmphasis() const noexcept  { return deEmphasis; }
    const BiquadCoefficients& getSummerInput() const noexcept { return summerInput; }

private:
    struct ChannelState
    {
        HighPassState inputHighPass, c10, c13, c17, c20, c21, resonance;
        BiquadState pre, summer, de;
        OversampledLimiter limiter;
        BbdLine::Channel bbd;
    };

    static BbdLine::Settings bbdSettings()
    {
        using namespace Circuit;
        BbdLine::Settings s;
        s.stages = bbdStages;

        // Q2 anti-aliasing: Sallen-Key around an emitter follower
        s.inputPoles = { { -15487.0, 72743.0 }, { -15487.0, -72743.0 } };
        s.inputGain = 0.9842;

        // Q3 3-pole Sallen-Key, then the inverting MFB 2-pole
        const double mfbW0 = 1.0 / std::sqrt (R26 * R25 * C18 * C19);
        const double mfbSigma = 0.5 / C18 * (1.0 / R24 + 1.0 / R26 + 1.0 / R25);
        const Complex mfbPole { -mfbSigma, std::sqrt (mfbW0 * mfbW0 - mfbSigma * mfbSigma) };
        s.outputPoles = { { -28210.9, 0.0 }, { -26965.5, 51341.6 }, { -26965.5, -51341.6 }, mfbPole, std::conj (mfbPole) };
        s.outputGain = 0.9780 * -1.0;

        s.saturationGain = saturationGain;
        s.transferLoss = chargeTransferLoss;
        s.noisePerTick = noisePerTick;
        return s;
    }

    /**
        Starts the sweep at its highest frequency (the shortest delay), moving down. The pedal's
        LFO runs freely, so it has no starting point; this is Curve's choice, for each time the
        node comes out of bypass. C32's low-pass narrows and delays the sweep at fast rates, so the
        LFO and that low-pass are run to their steady state in coarse steps first, and the sweep
        starts where the filtered voltage peaks.
    */
    void startSweepAtTop() noexcept
    {
        // Steps of 0.5 ms, or longer at slow rates (at most 5 ms, against the low-pass's 0.1 s),
        // so a cycle is at most about 2700 steps
        const double hz = lfoHz (current.rate);
        const double step = std::clamp (1.0 / (2000.0 * hz), 0.0005, 0.005);   // seconds
        const double cycle = hz * step;
        const double follow = 1.0 - std::exp (-2.0 * pi * Circuit::sweepLowPassHz * step);
        const int settle = (int) (1.0 / step);   // ten of the low-pass's time constants
        const int stepsPerCycle = (int) std::ceil (1.0 / cycle);

        const double manual = manualVolts (current.manual);
        const double depth = std::clamp (current.depth, 0.0, 1.0);

        lfoPhase = 0.5;
        sweepVolts = manual + depth * (lfoVolts() - manual);
        double peakVolts = sweepVolts, peakPhase = lfoPhase;
        double beforeVolts = sweepVolts, beforePhase = lfoPhase;   // one step before the peak

        for (int i = 0; i < settle + stepsPerCycle; ++i)
        {
            const double lastVolts = sweepVolts, lastPhase = lfoPhase;
            lfoPhase += cycle;
            lfoPhase -= std::floor (lfoPhase);
            sweepVolts += follow * (manual + depth * (lfoVolts() - manual) - sweepVolts);

            if (i == settle || (i > settle && sweepVolts > peakVolts))
            {
                peakVolts = sweepVolts;
                peakPhase = lfoPhase;
                beforeVolts = lastVolts;
                beforePhase = lastPhase;
            }
        }

        // The peak lies within a step either side of the coarse one: search there in steps 100 times finer
        const int fine = 100;
        const double fineCycle = cycle / fine;
        const double fineFollow = 1.0 - std::exp (-2.0 * pi * Circuit::sweepLowPassHz * step / fine);
        lfoPhase = beforePhase;
        sweepVolts = beforeVolts;

        for (int i = 0; i < 2 * fine; ++i)
        {
            lfoPhase += fineCycle;
            lfoPhase -= std::floor (lfoPhase);
            sweepVolts += fineFollow * (manual + depth * (lfoVolts() - manual) - sweepVolts);

            if (sweepVolts > peakVolts)
            {
                peakVolts = sweepVolts;
                peakPhase = lfoPhase;
            }
        }

        lfoPhase = peakPhase;
        sweepVolts = peakVolts;
    }

    double lfoVolts() const noexcept
    {
        using namespace Circuit;
        const double triangle = 1.0 - 4.0 * std::abs (lfoPhase - 0.5);
        return lfoCentre + (R36 / R37) * comparatorSwing * triangle;
    }

    static double wiperVolts (double manual, double depth, double lfo) noexcept
    {
        const double m = manualVolts (manual);
        return m + std::clamp (depth, 0.0, 1.0) * (lfo - m);
    }

    /** Everything in the loop except R12 / (loop resistance) and VR4's fraction. */
    double loopShape (double hz, double clock, double loopResistance) const
    {
        using namespace Circuit;
        const Complex s (0.0, 2.0 * pi * hz);
        const auto highPass = [&s] (double cornerHz) { return std::abs (s / (s + 2.0 * pi * cornerHz)); };
        const auto sinc = [] (double x) { return x == 0.0 ? 1.0 : std::abs (std::sin (x) / x); };

        const double alpha = bbd.getTransferAlpha();
        const Complex transferLoss = (1.0 - alpha) / (1.0 - alpha * std::polar (1.0, -2.0 * pi * hz / clock));
        const double node = R29 * resonancePot / (R29 + resonancePot);

        return DiodeLimiter::smallSignalGain()
             * BbdLine::interpolatedInputResponse (hz, sampleRate)   // the input's curve between host samples
             * (oversampleLimiter ? OversampledLimiter::response (hz, sampleRate) : 1.0)
             * std::abs (bbd.inputResponse (hz)) * sinc (pi * hz / clock) * std::abs (transferLoss) * std::abs (bbd.outputResponse (hz))
             * highPass (1.0 / (2.0 * pi * C10 * R17)) * highPass (1.0 / (2.0 * pi * C13 * R19))
             * highPass (1.0 / (2.0 * pi * C17 * R24)) * highPass (1.0 / (2.0 * pi * C20 * node))
             * highPass (1.0 / (2.0 * pi * C21 * resonancePot)) * highPass (1.0 / (2.0 * pi * C7 * loopResistance));
    }

    /**
        VR5: set where oscillation begins with the input shorted, at Manual 0 and Depth 0
        (the slowest clock) and Resonance fully up, where the loop gain's peak is 1.
    */
    void calibrateResonance()
    {
        using namespace Circuit;
        const double top = std::min (20000.0, 0.45 * sampleRate);
        double resistance = R10 + 22e3;

        for (int iteration = 0; iteration < 8; ++iteration)
        {
            double peak = 0.0;
            for (int i = 0; i <= 2000; ++i)
                peak = std::max (peak, loopShape (50.0 * std::pow (top / 50.0, i / 2000.0), minClockHz, resistance));

            resistance = R12 * peak;
        }

        seriesResistance = resistance;
    }

    //==============================================================================
    double sampleRate = 48000.0, period = 1.0 / 48000.0;
    std::vector<ChannelState> channels;
    BbdLine bbd { bbdSettings() };

    HighPassCoefficients inputHighPass, c10, c13, c17, c20, c21, resonanceHighPass;
    BiquadCoefficients preEmphasis, summerInput, deEmphasis;

    double manualVoltsAtMin = 0.0, manualVoltsAtMax = 1.0;
    double seriesResistance = Circuit::R10 + 22e3;

    Controls target, current;
    double smoothing = 1.0, sweepSmoothing = 1.0;
    double lfoPhase = 0.0, sweepVolts = 0.0, clockHz = Circuit::minClockHz;
    bool oversampleLimiter = true;
    int inputLag = 1;
};

//==============================================================================
/**
    The MN3102's RC oscillator as the chorus and vibrato use it. The timing capacitor (from OX3,
    low while charging, to OX1) charges through a resistor from the supply until the chip's
    inverters switch at half the supply. A transistor and diode then reset it, and OX3 falling
    kicks OX1 below ground, held at a diode drop by the input protection. The LFO doesn't change
    the charging current: it drives a divider that pre-charges the capacitor quickly through a
    diode, so the slow ramp starts higher, and the clock is faster, as the LFO rises. The chip's
    flip-flop gives a two-phase clock at half the oscillator's frequency. The reset transistor's
    switching and the inverters' delays are left out.
*/
struct PrechargeOscillator
{
    double chargeResistance = 150e3, capacitance = 52e-12, supplyVolts = 9.0;
    double dividerSource = 2.35e3;           // the divider's Thevenin resistance
    double startVolts = -0.6;
    static constexpr double diodeIs = 2.52e-9, diodeNVt = 1.752 * 0.02585;   // 1SS133, as a 1N4148

    double switchingVolts() const noexcept { return 0.5 * supplyVolts; }

    /** The ramp time for a divider voltage, by integrating the capacitor's charge. */
    double rampSeconds (double dividerVolts) const
    {
        constexpr int steps = 400;
        const double dv = (switchingVolts() - startVolts) / steps;
        double seconds = 0.0, diodeAmps = 0.0;

        for (int i = 0; i < steps; ++i)
        {
            const double v = startVolts + (i + 0.5) * dv;

            // The diode's current from the divider, by Newton's method from the last step's
            diodeAmps = std::max (0.0, diodeAmps);
            for (int k = 0; k < 30; ++k)
            {
                const double e = std::exp (std::min (80.0, (dividerVolts - diodeAmps * dividerSource - v) / diodeNVt));
                const double f = diodeIs * (e - 1.0) - diodeAmps;
                const double slope = -diodeIs * e * dividerSource / diodeNVt - 1.0;
                const double next = std::max (0.0, diodeAmps - f / slope);
                const bool done = std::abs (next - diodeAmps) < 1e-12;
                diodeAmps = next;
                if (done)
                    break;
            }

            seconds += capacitance * dv / ((supplyVolts - v) / chargeResistance + diodeAmps);
        }

        return seconds;
    }

    double clockHz (double dividerVolts) const { return 0.5 / rampSeconds (dividerVolts); }
};

/** A PrechargeOscillator's clock, tabulated against the divider voltage from 0 to maxVolts. */
class PrechargeClockTable
{
public:
    static constexpr int size = 256;

    PrechargeClockTable (const PrechargeOscillator& oscillator, double maxDividerVolts)
        : maxVolts (maxDividerVolts)
    {
        for (int i = 0; i <= size; ++i)
            clock[(size_t) i] = oscillator.clockHz (maxVolts * i / size);
    }

    double clockForDivider (double volts) const noexcept
    {
        const double x = std::clamp (volts / maxVolts, 0.0, 1.0) * size;
        const int i = std::min ((int) x, size - 1);
        const double t = x - i;
        return clock[(size_t) i] + t * (clock[(size_t) i + 1] - clock[(size_t) i]);
    }

    double highest() const noexcept { return clock[size]; }

private:
    double maxVolts;
    std::array<double, size + 1> clock {};
};

//==============================================================================
/**
    Component values for the chorus, from the circuit diagram of a classic early-1980s
    stereo chorus pedal (CE type), and its documentation.
*/
namespace ChorusCircuit
{
    constexpr double R4 = 1e6, C1 = 47e-9;          // FET input buffer: 3.4 Hz
    constexpr double R14 = 100e3, C10 = 33e-9;      // into the anti-aliasing filter: 48 Hz
    constexpr double R30 = 330e3, C16 = 33e-9;      // after the BBD: 15 Hz
    constexpr double C21 = 0.068e-6;                // into R36 (output A) and R31 (output B's inverter), 47k each
    constexpr double mixerLoad = 47e3 / 2.0;

    // LFO (IC5): RATE (100kB) and R10 (10k) divide the square wave into the integrator, so the
    // frequency is linear in the knob: 3 s at minimum, 270 ms at maximum (documentation)
    constexpr double R10 = 10e3, ratePot = 100e3, slowestLfoHz = 1.0 / 3.0;
    constexpr double sweepLowPassHz = 1.0 / (2.0 * pi * 220e3 * 10e-9);   // R45, C26

    // LFO levels at IC5 pin 7 (documentation: 1.5 to 5.5 V), and the reference DEPTH's far end
    // and the integrator sit at (R46, R50 from 9 V)
    constexpr double lfoLowVolts = 1.5, lfoHighVolts = 5.5, referenceVolts = 4.5;
    constexpr double depthPot = 100e3, R45 = 220e3;

    // Clock oscillator. C25 (from OX3, low while charging, to OX1) charges through R40 from the
    // 9 V rail until the MN3102's inverters flip at half the supply; Q9 (via R41) and D11 then
    // reset it, and the falling OX3 kicks OX1 below ground, held at a diode drop by the input
    // protection. The LFO doesn't change the charging current: Q10 follows DEPTH's wiper (via
    // R45), and the R44/R43 divider pre-charges C25 quickly through D12, so the slow R40 ramp
    // starts higher, and the clock is faster, as the LFO rises
    constexpr double R40 = 150e3, C25 = 47e-12, oscillatorStray = 5e-12;
    constexpr double R43 = 4.7e3, R44 = 4.7e3;
    constexpr double supplyVolts = 9.0, startVolts = -0.6;   // switching at half the supply
    constexpr double q10Beta = 300.0, q10Vbe = 0.62;                        // 2SC945-P

    // The ramp at the centre is about 4.5 us, so (halved by the MN3102's flip-flop) about 112 kHz
    // (4.6 ms); at full depth 89 to 125 kHz (4.1 to 5.8 ms)

    // MN3207
    constexpr int bbdStages = 1024;
    constexpr double noisePerTick = 135e-6;         // at Noise 0 dB: about -95 dBm at the output, as the flanger
}

/** The chorus's control positions. Mode 0 is I (chorus and inverted chorus), 1 is II (wet and dry).
    Width (Curve's addition) blends the odd channels from output B (1, the pedal) to output A (0). */
struct ChorusControls
{
    double rate = 0.3, depth = 0.5, driveDb = 0.0;
    int mode = 0;
    double noise = 0.0;     // as the flanger's
    double width = 1.0;
};

//==============================================================================
/**
    A stereo chorus built from the circuit of a classic BBD chorus pedal: pre-emphasis, a
    1024-stage BBD between two 3-pole Sallen-Key filters, and two de-emphasised mixers.
    Output A is dry + wet; output B is dry - wet (Mode I), or A is wet only and B dry only
    (Mode II). The pedal has one input; here each channel has its own circuit, and even
    channels (left) give output A, odd channels (right) output B. Width narrows the pair by
    blending output B toward the same circuit's output A, down to A on both sides: the pedal
    into one amp. (Narrowing toward the pair's mid instead would lose Mode I's chorus, which is
    all in the side.)
*/
class Chorus
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace ChorusCircuit;

        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        period = 1.0 / sampleRate;
        channels.assign ((size_t) std::max (0, numChannels), {});

        inputHighPass.set (1.0 / (2.0 * pi * R4 * C1), sampleRate);
        Emphasis::setPre (preEmphasis, sampleRate);
        Emphasis::setDe (deEmphasis, sampleRate);
        c10.set (1.0 / (2.0 * pi * C10 * R14), sampleRate);
        c16.set (1.0 / (2.0 * pi * C16 * R30), sampleRate);
        c21.set (1.0 / (2.0 * pi * C21 * mixerLoad), sampleRate);

        bbd.prepare (sampleRate);
        smoothing = 1.0 - std::exp (-1.0 / (0.02 * sampleRate));
        sweepSmoothing = 1.0 - std::exp (-2.0 * pi * sweepLowPassHz / sampleRate);
        reset();
    }

    void reset()
    {
        for (size_t i = 0; i < channels.size(); ++i)
        {
            channels[i] = {};
            BbdLine::resetChannel (channels[i].bbd, 0x85EBCA6Bu * (uint32_t) (i + 1));
        }

        bbd.reset();
        current = target;

        // As with the flanger, the sweep starts at its highest clock, moving down. The 72 Hz
        // low-pass barely delays the LFO, so the triangle's peak is the sweep's.
        lfoPhase = 0.5;
        wiperVolts = wiperForLfo (1.0, current.depth);
        clockHz = clockForWiper (wiperVolts, current.depth);
    }

    void setControls (const ChorusControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (data[c][n]))
                    data[c][n] = 0.0f;

        const int used = std::min (numChannels, (int) channels.size());

        if (used <= 0)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            current.depth   += smoothing * (target.depth - current.depth);
            current.driveDb += smoothing * (target.driveDb - current.driveDb);
            current.rate = target.rate;
            current.mode = target.mode;
            current.noise += smoothing * (target.noise - current.noise);
            current.width += smoothing * (std::clamp (target.width, 0.0, 1.0) - current.width);

            stepSweep();
            bbd.advance (clockHz);

            const double inputVolts = voltsAtFullScale * std::pow (10.0, current.driveDb / 20.0);
            const double noiseScale = std::max (0.0, current.noise) * inputVolts / voltsAtFullScale;
            const bool wetAndDry = current.mode == 1;

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];

                const double wet = s.c21.process (s.c16.process (bbd.output (s.bbd, noiseScale), c16), c21);

                const double in = (double) data[ch][n] * inputVolts;
                const double emphasized = s.pre.process (s.inputHighPass.process (in, inputHighPass), preEmphasis);
                s.bbd.held = s.c10.process (emphasized, c10);

                // Into the BBD over the previous sample, on a smooth curve through the inputs (see
                // BbdLine::inputInterpolated()), so the clock doesn't fold a hold's images of the
                // host rate into the audio band
                bbd.inputInterpolated (s.bbd);

                // Output A: Q3 gates the dry, Q4 the wet. Output B: IC2a inverts the wet, Q5 gates it
                const double outputA = (wetAndDry ? 0.0 : emphasized) + wet;
                double mix = outputA;
                if ((ch % 2) == 1)
                    mix += current.width * (emphasized - (wetAndDry ? 0.0 : wet) - outputA);

                data[ch][n] = (float) (s.de.process (mix, deEmphasis) / inputVolts);
            }
        }
    }

    /** One sample of the sweep: the triangle LFO, DEPTH's wiper between it and the reference,
        R45/C26's low-pass, then the clock oscillator. */
    void stepSweep() noexcept
    {
        lfoPhase += lfoHz (current.rate) * period;
        lfoPhase -= std::floor (lfoPhase);
        const double triangle = 1.0 - 4.0 * std::abs (lfoPhase - 0.5);
        wiperVolts += sweepSmoothing * (wiperForLfo (triangle, current.depth) - wiperVolts);
        clockHz = clockForWiper (wiperVolts, current.depth);
    }

    /** The LFO's frequency at a Rate position: linear, 3 s to 270 ms. */
    static double lfoHz (double rate)
    {
        using namespace ChorusCircuit;
        return slowestLfoHz * (R10 + ratePot * std::clamp (rate, 0.0, 1.0)) / R10;
    }

    /** DEPTH's wiper voltage for an LFO position from -1 (lowest) to 1 (highest). */
    static double wiperForLfo (double triangle, double depth)
    {
        using namespace ChorusCircuit;
        const double lfo = 0.5 * (lfoLowVolts + lfoHighVolts) + 0.5 * (lfoHighVolts - lfoLowVolts) * triangle;
        return referenceVolts + std::clamp (depth, 0.0, 1.0) * (lfo - referenceVolts);
    }

    /** The clock for a DEPTH wiper voltage (the pot's own resistance adds to R45). */
    static double clockForWiper (double wiperVolts, double depth)
    {
        using namespace ChorusCircuit;
        const double d = std::clamp (depth, 0.0, 1.0);
        const double source = R45 + d * (1.0 - d) * depthPot;
        const double emitter = std::max (0.0, (wiperVolts - q10Vbe) / (1.0 + source / (q10Beta * (R43 + R44))));
        return oscillator().clockForDivider (emitter * R43 / (R43 + R44));
    }

    /** The chorus's oscillator: C25 (and strays) charged through R40, pre-charged from R44/R43. */
    static PrechargeOscillator oscillatorCircuit()
    {
        using namespace ChorusCircuit;
        PrechargeOscillator o;
        o.chargeResistance = R40;
        o.capacitance = C25 + oscillatorStray;
        o.supplyVolts = supplyVolts;
        o.dividerSource = R43 * R44 / (R43 + R44);
        o.startVolts = startVolts;
        return o;
    }

    static double rampSeconds (double dividerVolts) { return oscillatorCircuit().rampSeconds (dividerVolts); }

    double getClockHz() const noexcept        { return clockHz; }
    double getDelaySeconds() const noexcept   { return bbd.getFifoLength() / clockHz; }

private:
    static const PrechargeClockTable& oscillator()
    {
        static const PrechargeClockTable table { oscillatorCircuit(), 3.0 };
        return table;
    }

    struct ChannelState
    {
        HighPassState inputHighPass, c10, c16, c21;
        BiquadState pre, de;
        BbdLine::Channel bbd;
    };

public:
    /** The BBD and its filters, which the bass chorus shares. */
    static BbdLine::Settings bbdSettings()
    {
        BbdLine::Settings s;
        s.stages = ChorusCircuit::bbdStages;

        // Q6 and Q8: 3-pole Sallen-Key filters around 2SC732 emitter followers (R 10k each,
        // C 3.3n, 8.2n to the emitter, 470p), with their emitter loads
        s.inputPoles = { { -41072.7, 0.0 }, { -23914.4, 36607.4 }, { -23914.4, -36607.4 } };
        s.inputGain = 0.9818;
        s.outputPoles = { { -40629.7, 0.0 }, { -24599.1, 36569.9 }, { -24599.1, -36569.9 } };
        s.outputGain = 0.9742;

        s.saturationGain = Circuit::saturationGain;    // the MN3207's typical THD is the MN3204's: 0.4% at 0.25 V rms
        s.transferLoss = Circuit::chargeTransferLoss;
        s.noisePerTick = ChorusCircuit::noisePerTick;
        return s;
    }

private:
    double sampleRate = 48000.0, period = 1.0 / 48000.0;
    std::vector<ChannelState> channels;
    BbdLine bbd { bbdSettings() };

    HighPassCoefficients inputHighPass, c10, c16, c21;
    BiquadCoefficients preEmphasis, deEmphasis;

    ChorusControls target, current;
    double smoothing = 1.0, sweepSmoothing = 1.0;
    double lfoPhase = 0.5, wiperVolts = ChorusCircuit::referenceVolts, clockHz = 112e3;
};

//==============================================================================
/**
    Component values for the bass chorus, from the circuit diagram of a classic late-1980s mono
    BBD bass chorus pedal (CE type, bass edition: MN3007 and MN3101) and its documentation, and
    for its Low Filter, from the circuit diagram of a later digital bass chorus pedal.
*/
namespace BassChorusCircuit
{
    constexpr double C1 = 47e-9, R2 = 470e3;        // into the Q1 emitter follower: 7.2 Hz
    constexpr double C2 = 0.47e-6, R4 = 47e3;       // into the pre-emphasis (IC1): 7.2 Hz
    constexpr double C5 = 33e-9, R8 = 100e3;        // into the anti-aliasing filter: 48 Hz
    constexpr double C10 = 33e-9, R15 = 330e3;      // after the BBD: 15 Hz

    // E.LEVEL: C14 from Q3's emitter, R20 to the bias, and VR4 (250kC, as a rheostat) with R22 into
    // the de-emphasized mixer, whose dry input (R21) and feedback are 47k: the wet is 47k / (47k + VR4)
    constexpr double C14 = 12e-9, R20 = 1e6, R22 = 47e3, levelPot = 250e3, mixerInput = 47e3;

    // LFO (IC2): a Schmitt trigger (R29 33k in, R30 47k feedback) and an integrator (R32 1M, C19 0.1u).
    // RATE (100kB) and R31 (10k) divide the square wave into the integrator, both about the 4.5 V
    // reference (R33, R34). The triangle swings by the square's R29/R30 about the reference.
    constexpr double R29 = 33e3, R30 = 47e3, R31 = 10e3, ratePot = 100e3, R32 = 1e6, C19 = 0.1e-6;
    constexpr double referenceVolts = 4.5;
    constexpr double lfoVolts = Circuit::comparatorSwing * R29 / R30;    // about 2.1 V each way

    // DEPTH (100kB) between the integrator and the reference, then R35 (220k) and C21 (0.01u) to Q4,
    // which drives the same pre-charged clock oscillator as the chorus (R36, R37, D1, C22, R38)
    constexpr double depthPot = 100e3, R35 = 220e3, C21 = 0.01e-6;
    constexpr double sweepLowPassHz = 1.0 / (2.0 * pi * R35 * C21);

    // MN3007, 1024 stages, here on 9 V. Its datasheet's typical curves against the supply give a
    // maximum input (2.5% THD) of +1.5 dBm at 9 V: tanh(g v)/g has 2.5% THD at 0.92 V rms
    // (harmonics 3 and 5, solved numerically)
    constexpr double saturationGain = 0.4370;
    constexpr double noisePerTick = 98e-6;    // at Noise 0 dB: the pedal's specified residual noise, -100 dBm (IHF-A)

    // The Low Filter (the later pedal's IC4a): an inverting multiple-feedback high-pass. R71 (1k) and
    // C58 (22n) feed the node, which has C59 (22n) to the output, C60 (22n) to the inverting input,
    // and R72 (2.2k) with VR2b (100kA) to ground; R73 (22k) with VR2a (1MA) is the feedback. The gang's
    // two halves keep their ratio at 10, so Q stays at about 1.05 as it tunes, 1040 Hz with the knob
    // at minimum to 22 Hz at maximum. (R74, R75 and C61 set only the DC level.)
    constexpr double R71 = 1e3, C58 = 22e-9, C59 = 22e-9, C60 = 22e-9;
    constexpr double R72 = 2.2e3, R73 = 22e3, filterPotLow = 100e3, filterPotHigh = 1e6;
}

/** The bass chorus's control positions. Level is E.LEVEL; Low Filter is the later pedal's knob. */
struct BassChorusControls
{
    double rate = 0.3, depth = 0.5, level = 1.0, lowFilter = 1.0, driveDb = 0.0;
    double noise = 0.0;     // as the flanger's
};

//==============================================================================
/**
    A mono bass chorus built from the circuit of a classic BBD bass chorus pedal: the chorus's
    pre-emphasis, 1024-stage BBD and filters and de-emphasized mixer, with its own LFO, and
    E.LEVEL setting the wet's level. Its wet's coupling (C14) also cuts the lows from the wet:
    below 58 Hz at E.LEVEL's minimum, below 295 Hz at its maximum. Every channel has its own
    circuit, swept by one LFO.

    Curve adds the Low Filter of a later bass chorus pedal on the wet, before E.LEVEL: a
    2nd-order high-pass from 1040 Hz down to 22 Hz, so the chorus can leave the bass's
    fundamental alone. At its maximum (22 Hz) it is effectively the pedal, but for R71, which
    with the capacitors takes the wet down by 1.7 dB at 5 kHz. Its circuit inverts; the inversion isn't taken, so the wet keeps the
    pedal's polarity.
*/
class BassChorus
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace BassChorusCircuit;

        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        period = 1.0 / sampleRate;
        channels.assign ((size_t) std::max (0, numChannels), {});

        c1.set (1.0 / (2.0 * pi * R2 * C1), sampleRate);
        c2.set (1.0 / (2.0 * pi * R4 * C2), sampleRate);
        Emphasis::setPre (preEmphasis, sampleRate);
        Emphasis::setDe (deEmphasis, sampleRate);
        c5.set (1.0 / (2.0 * pi * C5 * R8), sampleRate);
        c10.set (1.0 / (2.0 * pi * C10 * R15), sampleRate);

        bbd.prepare (sampleRate);
        smoothing = 1.0 - std::exp (-1.0 / (0.02 * sampleRate));
        sweepSmoothing = 1.0 - std::exp (-2.0 * pi * sweepLowPassHz / sampleRate);
        reset();
    }

    void reset()
    {
        for (size_t i = 0; i < channels.size(); ++i)
        {
            channels[i] = {};
            BbdLine::resetChannel (channels[i].bbd, 0x27D4EB2Fu * (uint32_t) (i + 1));
        }

        bbd.reset();
        current = target;
        setLevel (current.level);
        setLowFilter (current.lowFilter);

        // As the chorus: at the top of the sweep, moving down
        lfoPhase = 0.5;
        wiperVolts = wiperForLfo (1.0, current.depth);
        clockHz = Chorus::clockForWiper (wiperVolts, current.depth);
    }

    void setControls (const BassChorusControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (data[c][n]))
                    data[c][n] = 0.0f;

        const int used = std::min (numChannels, (int) channels.size());

        if (used <= 0)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            current.depth   += smoothing * (target.depth - current.depth);
            current.driveDb += smoothing * (target.driveDb - current.driveDb);
            current.rate = target.rate;
            current.noise += smoothing * (target.noise - current.noise);
            current.level += smoothing * (std::clamp (target.level, 0.0, 1.0) - current.level);
            current.lowFilter += smoothing * (std::clamp (target.lowFilter, 0.0, 1.0) - current.lowFilter);

            if (std::abs (current.level - levelSet) > 1e-5)
                setLevel (current.level);
            if (std::abs (current.lowFilter - lowFilterSet) > 1e-5)
                setLowFilter (current.lowFilter);

            stepSweep();
            bbd.advance (clockHz);

            const double inputVolts = voltsAtFullScale * std::pow (10.0, current.driveDb / 20.0);
            const double noiseScale = std::max (0.0, current.noise) * inputVolts / voltsAtFullScale;

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];

                const double fromBbd = s.c10.process (bbd.output (s.bbd, noiseScale), c10);
                const double filtered = s.highPass.process (s.lowPass.process (fromBbd, lowFilterPole), lowFilterPair);
                const double wet = wetGain * s.c14.process (filtered, c14);

                const double in = (double) data[ch][n] * inputVolts;
                const double emphasized = s.pre.process (s.c2.process (s.c1.process (in, c1), c2), preEmphasis);
                s.bbd.held = s.c5.process (emphasized, c5);
                bbd.inputInterpolated (s.bbd);

                data[ch][n] = (float) (s.de.process (emphasized + wet, deEmphasis) / inputVolts);
            }
        }
    }

    /** One sample of the sweep: the triangle LFO, DEPTH's wiper between it and the reference,
        R35/C21's low-pass, then the clock oscillator. */
    void stepSweep() noexcept
    {
        lfoPhase += lfoHz (current.rate) * period;
        lfoPhase -= std::floor (lfoPhase);
        const double triangle = 1.0 - 4.0 * std::abs (lfoPhase - 0.5);
        wiperVolts += sweepSmoothing * (wiperForLfo (triangle, current.depth) - wiperVolts);
        clockHz = Chorus::clockForWiper (wiperVolts, current.depth);
    }

    /** The LFO's frequency at a Rate position: 0.32 to 3.6 Hz, nearly linear in the knob. */
    static double lfoHz (double rate)
    {
        using namespace BassChorusCircuit;
        const double r = std::clamp (rate, 0.0, 1.0);
        const double lower = R31 + r * ratePot, upper = (1.0 - r) * ratePot;
        const double fraction = lower / (lower + upper);
        const double source = lower * upper / (lower + upper);
        return fraction * R32 / (R32 + source) / (4.0 * (R29 / R30) * R32 * C19);
    }

    /** DEPTH's wiper voltage for an LFO position from -1 (lowest) to 1 (highest). */
    static double wiperForLfo (double triangle, double depth)
    {
        using namespace BassChorusCircuit;
        return referenceVolts + std::clamp (depth, 0.0, 1.0) * lfoVolts * triangle;
    }

    /** E.LEVEL's resistance in the wet's path: a reverse-log pot, all of it at the knob's minimum. */
    static double levelResistance (double level)
    {
        return BassChorusCircuit::levelPot * (1.0 - reverseLogTaper (level));
    }

    /** The wet's level against the dry at an E.LEVEL position: -16 dB to 0 dB. */
    static double wetGainFor (double level)
    {
        using namespace BassChorusCircuit;
        return mixerInput / (R22 + levelResistance (level));
    }

    /** C14's corner at an E.LEVEL position: R20 in parallel with the path into the mixer. */
    static double couplingHz (double level)
    {
        using namespace BassChorusCircuit;
        const double path = R22 + levelResistance (level);
        return 1.0 / (2.0 * pi * C14 * (R20 * path / (R20 + path)));
    }

    /** The Low Filter's two legs (R72 + VR2b, R73 + VR2a) at a knob position; the A-taper pots'
        resistance rises with the knob. */
    static std::pair<double, double> lowFilterResistances (double knob)
    {
        using namespace BassChorusCircuit;
        const double t = audioTaper (knob);
        return { R72 + filterPotLow * t, R73 + filterPotHigh * t };
    }

    /** The Low Filter's corner at a knob position, leaving out R71: 1040 Hz to 22 Hz. */
    static double lowFilterHz (double knob)
    {
        using namespace BassChorusCircuit;
        const auto [toGround, feedback] = lowFilterResistances (knob);
        return 1.0 / (2.0 * pi * std::sqrt (C59 * C60 * toGround * feedback));
    }

    /** The Low Filter's analog response at hz, R71 included, as its sections give it. */
    static Complex lowFilterResponse (double knob, double hz)
    {
        const auto f = lowFilterAnalog (knob);
        const Complex s (0.0, 2.0 * pi * hz);
        return f.gain * s * s / ((s - f.realPole) * (s * s + f.q1 * s + f.q0));
    }

    double getClockHz() const noexcept        { return clockHz; }
    double getDelaySeconds() const noexcept   { return bbd.getFifoLength() / clockHz; }

private:
    /** The Low Filter's transfer function, factored: gain s^2 / ((s - realPole)(s^2 + q1 s + q0)). */
    struct LowFilterAnalog
    {
        double gain = 1.0, realPole = -1.0, q1 = 1.0, q0 = 1.0;
    };

    static LowFilterAnalog lowFilterAnalog (double knob)
    {
        using namespace BassChorusCircuit;
        const auto [toGround, feedback] = lowFilterResistances (knob);

        // Nodal analysis with C58 (and R71) in, C60 to the inverting input, C59 back from the output,
        // and Rg, Rf the two legs: H = -s^2 C58 C60 Rg Rf / (1 + d1 s + d2 s^2 + d3 s^3)
        const double a = (C59 + C60) * toGround, b = C59 * C60 * toGround * feedback, c = C58 * R71;
        const double d1 = C58 * toGround + a + c, d2 = b + c * a, d3 = c * b;

        // The cubic's real root, which lies between -d2/d3 (every root's real part is above the sum)
        // and 0, by bisection: until the two ends are neighbors, which is about 60 halvings
        const auto cubic = [&] (double s) { return 1.0 + s * (d1 + s * (d2 + s * d3)); };
        double low = -d2 / d3, high = 0.0;
        for (int i = 0; i < 200; ++i)
        {
            const double mid = 0.5 * (low + high);

            if (mid <= low || mid >= high)
                break;

            (cubic (mid) < 0.0 ? low : high) = mid;
        }

        LowFilterAnalog f;
        f.realPole = 0.5 * (low + high);
        f.q1 = d2 / d3 + f.realPole;
        f.q0 = d1 / d3 + f.realPole * f.q1;
        f.gain = C58 * C60 * toGround * feedback / d3;
        return f;
    }

    void setLevel (double level)
    {
        levelSet = level;
        wetGain = wetGainFor (level);
        c14.set (couplingHz (level), sampleRate);
    }

    void setLowFilter (double knob)
    {
        lowFilterSet = knob;
        const auto f = lowFilterAnalog (knob);

        // A 1st-order low-pass (unity at DC) for the real pole, and the high-pass pair with the gain
        lowFilterPole.setAnalog (-f.realPole, 0.0, 0.0, -f.realPole, 1.0, 0.0, sampleRate);
        lowFilterPair.setAnalog (0.0, 0.0, f.gain / -f.realPole, f.q0, f.q1, 1.0, sampleRate);
    }

    struct ChannelState
    {
        HighPassState c1, c2, c5, c10, c14;
        BiquadState pre, de, lowPass, highPass;
        BbdLine::Channel bbd;
    };

    double sampleRate = 48000.0, period = 1.0 / 48000.0;
    std::vector<ChannelState> channels;
    static BbdLine::Settings bbdSettings()
    {
        // The chorus's filters, around the MN3007
        auto s = Chorus::bbdSettings();
        s.saturationGain = BassChorusCircuit::saturationGain;
        s.noisePerTick = BassChorusCircuit::noisePerTick;
        return s;
    }

    BbdLine bbd { bbdSettings() };

    HighPassCoefficients c1, c2, c5, c10, c14;
    BiquadCoefficients preEmphasis, deEmphasis, lowFilterPole, lowFilterPair;

    BassChorusControls target, current;
    double smoothing = 1.0, sweepSmoothing = 1.0;
    double levelSet = -1.0, lowFilterSet = -1.0, wetGain = 1.0;
    double lfoPhase = 0.5, wiperVolts = BassChorusCircuit::referenceVolts, clockHz = 112e3;
};

//==============================================================================
/**
    Component values for the analog delay, from the circuit diagram of a classic early-1980s
    BBD delay pedal (DM type, second edition: MN3205 and MN3102), and its documentation.
*/
namespace DelayCircuit
{
    constexpr double R4 = 470e3, C1 = 47e-9;        // Q1's input: 7.2 Hz

    // IC1a, inverting pre-emphasis: R7 in parallel with (R6 + C3) in, R8 with C4 across
    constexpr double R6 = 10e3, R7 = 47e3, C3 = 6.8e-9, R8 = 47e3, C4 = 100e-12;

    // IC1b, the output mixer: dry through R32, echo through R37; R35, C28 and (R36 + C29) across
    constexpr double R32 = 47e3, R37 = 47e3, R35 = 47e3, C28 = 100e-12, R36 = 10e3, C29 = 6.8e-9;

    // NE570: R3 (20k inside) takes the input to the compressor, R13 the feedback. Both
    // rectifiers have 0.22 uF (C10, C12) against 10k inside: 2.2 ms. Unity gain at 0.7 V
    // average (0 dBm); the op-amp outputs swing about 3 V either way on 9 V
    constexpr double ne570R3 = 20e3, R13 = 22e3;
    constexpr double rectifierSeconds = 10e3 * 0.22e-6;
    constexpr double unityVolts = 0.7, floorVolts = 1e-3, swingVolts = 3.0;

    /** The NE570's output stage: its op-amp's swing on 9 V. */
    inline double swing (double v) noexcept { return std::clamp (v, -swingVolts, swingVolts); }

    // INTENSITY and ECHO (VR4, VR5): 50k B, wipers into R13 and R37 at virtual earths
    constexpr double intensityPot = 50e3, echoPot = 50e3;

    // Clock (MN3102's RC oscillator, C39 100p): REPEAT RATE (VR6, 1M B) plus R48 18k, in
    // parallel with R47 100k plus VR3. The documentation sets 146 us (6.8 kHz, 299 ms) at REPEAT
    // RATE minimum; the specification's 20 ms at maximum (102.4 kHz) then puts VR3 at 241k
    constexpr double repeatRatePot = 1e6, R48 = 18e3, R47 = 100e3, VR3 = 241.34e3;
    constexpr double slowestClockHz = 1.0 / 146e-6;

    // MN3205: 4096 stages; 0.36 V rms at 2.5% THD; S/N 67 dB typical
    constexpr int bbdStages = 4096;
    constexpr double saturationGain = 0.8870;       // tanh(g v)/g: the datasheet's typical 0.8% THD at 0.25 V rms
    constexpr double chargeTransferLoss = Circuit::chargeTransferLoss * 8.0;   // as the MN3204's per stage
    constexpr double noisePerTick = 348.5e-6;       // as the datasheet: 67 dB under 0.36 V, A-weighted, at a 100 kHz clock
}

/** The analog delay's control positions, 0 to 1 except Drive, in dB, and Noise, as the flanger's. */
struct DelayControls
{
    double repeatRate = 0.5, echo = 0.5, intensity = 0.3, driveDb = 0.0;
    double noise = 0.0;
    double imageFilter = 0.0;   // 1 = filter out the BBD's images (Curve's addition; 0 is the pedal)
};

//==============================================================================
/**
    An analog delay built from the circuit of a classic BBD delay pedal: pre-emphasis, an
    NE570 compressor, a 4096-stage BBD between a 3-pole and a 5-pole filter, the NE570's
    expander, and a de-emphasised mixer of dry and echo. INTENSITY feeds the echo back into
    the compressor. Each channel has its own circuit; REPEAT RATE sets one clock for all.
*/
class AnalogDelay
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace DelayCircuit;

        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        channels.assign ((size_t) std::max (0, numChannels), {});

        inputHighPass.set (1.0 / (2.0 * pi * R4 * C1), sampleRate);

        // -(R8/R7)(1 + s(R6 + R7)C3) / ((1 + sR6C3)(1 + sR8C4))
        const double a = (R6 + R7) * C3, b = R6 * C3, c = R8 * C4;
        preEmphasis.setAnalog (-R8 / R7, -R8 / R7 * a, 0.0, 1.0, b + c, b * c, sampleRate);

        // -Zf / R32, Zf = R35 || C28 || (R36 + C29)
        deEmphasis.setAnalog (-R35 / R32, -R35 / R32 * R36 * C29, 0.0,
                              1.0, (R36 + R35) * C29 + R35 * C28, R35 * R36 * C28 * C29, sampleRate);

        bbd.prepare (sampleRate);
        halfBandCoefficients();
        oversampleSwing = bbd.inputLagFits (Oversampled<swing>::delay + 1, 1.1 * clockForRate (1.0));
        inputLag = oversampleSwing ? Oversampled<swing>::delay + 1 : 1;
        driveHistory.assign ((size_t) (sampleRate * 1.05 * delaySecondsForRate (0.0)) + 2, voltsAtFullScale);
        rectifier = 1.0 - std::exp (-1.0 / (rectifierSeconds * sampleRate));
        smoothing = 1.0 - std::exp (-1.0 / (0.02 * sampleRate));
        reset();
    }

    void reset()
    {
        for (size_t i = 0; i < channels.size(); ++i)
        {
            channels[i] = {};
            BbdLine::resetChannel (channels[i].bbd, 0x27D4EB2Fu * (uint32_t) (i + 1));
        }

        bbd.reset();
        current = target;
        clockHz = clockForRate (current.repeatRate);
        imageCutoff = 0.0;
        updateImageFilter();
        std::fill (driveHistory.begin(), driveHistory.end(), voltsAtFullScale * std::pow (10.0, current.driveDb / 20.0));
        historyPosition = 0;
    }

    void setControls (const DelayControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (data[c][n]))
                    data[c][n] = 0.0f;

        using namespace DelayCircuit;
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            current.repeatRate += smoothing * (target.repeatRate - current.repeatRate);
            current.echo       += smoothing * (target.echo - current.echo);
            current.intensity  += smoothing * (target.intensity - current.intensity);
            current.driveDb    += smoothing * (target.driveDb - current.driveDb);
            current.noise      += smoothing * (target.noise - current.noise);
            current.imageFilter += smoothing * (target.imageFilter - current.imageFilter);

            stepSweep();
            bbd.advance (clockHz);
            updateImageFilter();

            const double inputVolts = voltsAtFullScale * std::pow (10.0, current.driveDb / 20.0);
            const double feedback = wiperInto (current.intensity, intensityPot, R13) * ne570R3 / R13;
            const double echo = wiperInto (current.echo, echoPot, R37);

            // Drive's level, as it was when what's coming out of the BBD now went in. The echo is
            // compensated by that, not by Drive now, so turning Drive doesn't make the echoes
            // already on their way jump; and the feedback brings them to Drive now as they go round
            const int size = (int) driveHistory.size();
            driveHistory[(size_t) historyPosition] = inputVolts;
            const int back = std::min ((int) std::lround (getDelaySeconds() * sampleRate), size - 1);
            const double wentIn = driveHistory[(size_t) ((historyPosition - back + size) % size)];
            historyPosition = (historyPosition + 1) % size;
            const double toDriveNow = inputVolts / wentIn;

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];

                // The BBD and its filters over this sample, from the compressor's last output;
                // then the expander: gain = its input's rectified average / 0.7 V, inverting
                // Curve's image filter, if on: the chip's output with its images removed
                const double held = bbd.output (s.bbd, std::max (0.0, current.noise));
                const double filtered = imageFilter.process (s.images, held);
                const double fromBbd = held + current.imageFilter * (filtered - held);
                s.expanderLevel += rectifier * (std::abs (fromBbd) - s.expanderLevel);
                const double wet = std::clamp (-fromBbd * std::max (s.expanderLevel, floorVolts) / unityVolts,
                                               -swingVolts, swingVolts);

                // Pre-emphasis (IC1a), then the compressor: the ΔG cell in the feedback, so the
                // output's rectified average times its gain balances the input and INTENSITY
                const double x = (double) data[ch][n] * inputVolts;
                const double emphasized = s.pre.process (s.inputHighPass.process (x, inputHighPass), preEmphasis);
                const double summed = emphasized + feedback * wet * toDriveNow;
                // On a note's attack the gain is still high from the quiet before, and the output
                // clips at the op-amp's swing for a few ms; at 2x into the BBD, so that doesn't
                // fold (the rectifier only averages it, so it takes the host-rate clip)
                const double unclipped = -summed * unityVolts / std::max (s.compressorLevel, floorVolts);
                const double compressed = swing (unclipped);
                s.compressorLevel += rectifier * (std::abs (compressed) - s.compressorLevel);
                s.bbd.held = oversampleSwing ? s.swing.process (unclipped) : compressed;

                // Into the BBD, behind (as in the flanger): over the sample before the one just
                // known, on a smooth curve through the inputs. Nothing is added to the delay
                bbd.inputInterpolated (s.bbd, inputLag);

                // IC1b: dry through R32, ECHO's wiper through R37, de-emphasised
                const double mixed = s.de.process (emphasized + echo * wet * toDriveNow, deEmphasis);
                data[ch][n] = (float) (mixed / inputVolts);
            }
        }
    }

    /** The clock at a REPEAT RATE position, 0 (longest) to 1 (shortest). */
    static double clockForRate (double rate)
    {
        using namespace DelayCircuit;
        const auto parallel = [] (double a, double b) { return a * b / (a + b); };
        const double trimmed = R47 + VR3;
        const double timing = parallel (trimmed, repeatRatePot * (1.0 - std::clamp (rate, 0.0, 1.0)) + R48);
        return slowestClockHz * parallel (trimmed, repeatRatePot + R48) / timing;
    }

    static double delaySecondsForRate (double rate) { return (DelayCircuit::bbdStages / 2) / clockForRate (rate); }

    /** One sample of the clock: REPEAT RATE alone sets it; nothing sweeps. */
    void stepSweep() noexcept { clockHz = clockForRate (current.repeatRate); }

    double getClockHz() const noexcept        { return clockHz; }
    double getDelaySeconds() const noexcept   { return bbd.getFifoLength() / clockHz; }

private:
    /** A pot's wiper (position 0 to 1) into a resistor to a virtual earth: the gain, as a voltage through that resistor. */
    static double wiperInto (double position, double pot, double load)
    {
        const double x = std::clamp (position, 0.0, 1.0);
        return x * load / (x * (1.0 - x) * pot + load);
    }

    /**
        Not part of the pedal. The BBD's output holds each sample for a clock period, so it carries
        images of the echo mirrored about the clock: at the longest delay (6.85 kHz), a 1.4-2.2 kHz
        harmonic reappears at 4.6-5.5 kHz. The pedal's filters leave them 23-37 dB down, where they
        can be heard as a metallic hash. This removes them: a 16th-order Butterworth low-pass at
        0.45 x the clock, which follows Repeat Rate. At short delays it's far above the audio.
    */
    struct ImageFilter
    {
        static constexpr int sections = 8;
        struct State { std::array<double, sections> z1 {}, z2 {}; };

        void setCutoff (double hz, double rate) noexcept
        {
            const double k = std::tan (pi * hz / rate);
            for (int i = 0; i < sections; ++i)
            {
                const double q = 1.0 / (2.0 * std::cos (pi * (2 * i + 1) / (4.0 * sections)));
                const double n = 1.0 / (1.0 + k / q + k * k);
                b0[(size_t) i] = k * k * n;
                a1[(size_t) i] = 2.0 * (k * k - 1.0) * n;
                a2[(size_t) i] = (1.0 - k / q + k * k) * n;
            }
        }

        double process (State& st, double x) const noexcept
        {
            for (size_t i = 0; i < (size_t) sections; ++i)
            {
                const double y = b0[i] * x + st.z1[i];
                st.z1[i] = 2.0 * b0[i] * x - a1[i] * y + st.z2[i];
                st.z2[i] = b0[i] * x - a2[i] * y;
                x = y;
            }
            return x;
        }

        std::array<double, sections> b0 {}, a1 {}, a2 {};
    };

    void updateImageFilter() noexcept
    {
        const double cutoff = std::min (0.45 * clockHz, 0.42 * sampleRate);
        if (std::abs (cutoff - imageCutoff) > 1e-4 * cutoff)
        {
            imageCutoff = cutoff;
            imageFilter.setCutoff (cutoff, sampleRate);
        }
    }

    struct ChannelState
    {
        HighPassState inputHighPass;
        BiquadState pre, de;
        double compressorLevel = 0.0, expanderLevel = 0.0;
        Oversampled<DelayCircuit::swing> swing;
        BbdLine::Channel bbd;
        ImageFilter::State images;
    };

    static BbdLine::Settings bbdSettings()
    {
        BbdLine::Settings s;
        s.stages = DelayCircuit::bbdStages;

        // Q2: 3-pole Sallen-Key (R14-R16 10k, C11 6.8n, C13 82n to the emitter, C14 330p),
        // into R17 10k and R18 100k
        s.inputPoles = { { -24065.8, 0.0 }, { -7129.8, 13227.8 }, { -7129.8, -13227.8 } };
        s.inputGain = 0.9800;

        // Q3, 3-pole (R21-R23 10k, C17 2.2n, C19 33n, C18 1n), into Q4, 2-pole (R24, R26 10k,
        // C20 39n, C21 330p), into R28 10k and the expander's inputs (10k, 20k); solved together.
        // R21 is fed from VR2's wiper: each half (5k) in series with a BBD output (about 1k,
        // loaded by R19/R20 100k), the two in parallel, so 3k in series with R21
        s.outputPoles = { { -80267.9, 0.0 }, { -8568.8, 26671.5 }, { -8568.8, -26671.5 },
                          { -3835.1, 10770.8 }, { -3835.1, -10770.8 } };
        s.outputGain = 0.9462;

        s.saturationGain = DelayCircuit::saturationGain;
        s.transferLoss = DelayCircuit::chargeTransferLoss;
        s.noisePerTick = DelayCircuit::noisePerTick;
        return s;
    }

    double sampleRate = 48000.0;
    std::vector<ChannelState> channels;
    BbdLine bbd { bbdSettings() };

    HighPassCoefficients inputHighPass;
    BiquadCoefficients preEmphasis, deEmphasis;

    DelayControls target, current;
    double smoothing = 1.0, rectifier = 1.0;
    double clockHz = 20e3;
    bool oversampleSwing = true;
    int inputLag = 1;
    ImageFilter imageFilter;
    double imageCutoff = 0.0;
    std::vector<double> driveHistory;
    int historyPosition = 0;
};

/**
    For an editor's picture of the echoes: a short burst of noise, peaking at -12 dBFS, played through
    the whole analog delay at these controls (its BBD, filters, compander and feedback). Each echo is
    measured whole, by its energy, against the burst (as its peak, 1 = 0 dBFS), with how bright it is:
    1 as bright as the burst, 0 four octaves duller. Runs a copy at 32 kHz for up to 2 s, about 20 ms;
    not for the audio thread (it allocates).
*/
struct Echo
{
    double at = 0.0;                    // seconds after the burst
    float level = 0.0f, bright = 1.0f;
};

struct Echoes
{
    double seconds = 1.0;               // the picture's length: four echoes or more
    float played = 0.25f;
    std::vector<Echo> repeats;
};

inline Echoes previewEchoes (const DelayControls& controls)
{
    constexpr double rate = 32000.0;
    const double delay = AnalogDelay::delaySecondsForRate (controls.repeatRate);
    Echoes echoes;
    echoes.seconds = delay <= 0.125 ? 0.5 : delay <= 0.25 ? 1.0 : 2.0;

    auto model = std::make_unique<AnalogDelay>();
    model->setControls (controls);
    model->prepare (rate, 1);

    // The burst under half the shortest delay, so echoes don't run together
    const int burst = (int) (0.4 * std::min (delay, 0.03) * rate), total = (int) (echoes.seconds * rate);
    std::vector<float> audio ((size_t) (total + 2 * burst), 0.0f);
    std::uint32_t noise = 0x12345678u;
    const double pole = std::exp (-2.0 * 3.14159265358979323846 * 600.0 / rate);
    double dull = 0.0, sum = 0.0;
    for (int i = 0; i < burst; ++i)
    {
        noise = noise * 1664525u + 1013904223u;
        dull = pole * dull + (1.0 - pole) * ((double) (noise >> 8) / 8388608.0 - 1.0);
        audio[(size_t) i] = (float) dull;
        sum += dull * dull;
    }
    const float scale = 0.5f * echoes.played / (float) std::sqrt (sum / burst);
    for (int i = 0; i < burst; ++i)
        audio[(size_t) i] *= scale;

    // The energy, and the slope's: over the signal's, it goes with frequency squared
    const auto measure = [&audio] (int from, int length)
    {
        double power = 0.0, slope = 0.0;
        for (int i = std::max (1, from); i < std::min ((int) audio.size(), from + length); ++i)
        {
            const double x = audio[(size_t) i], d = x - audio[(size_t) i - 1];
            power += x * x;
            slope += d * d;
        }
        return std::pair { power, 0.5 * std::log2 ((slope + 1.0e-15) / (power + 1.0e-15)) };
    };
    const auto [playedPower, playedBright] = measure (0, burst);

    for (int i = 0; i < (int) audio.size(); i += 256)
    {
        float* block = audio.data() + i;
        model->process (&block, 1, std::min (256, (int) audio.size() - i));
    }

    for (int k = 1; k * delay < echoes.seconds - 0.01 * echoes.seconds; ++k)
    {
        // Over twice the burst, as the filters spread it
        const auto [power, bright] = measure ((int) (k * delay * rate), 2 * burst);
        echoes.repeats.push_back ({ k * delay, echoes.played * (float) std::sqrt (power / playedPower),
                                    (float) std::clamp (1.0 + 0.25 * (bright - playedBright), 0.0, 1.0) });
    }
    return echoes;
}

//==============================================================================
/**
    Component values for the vibrato, from the circuit diagram of a classic 1980s BBD vibrato
    pedal (MN3207 and MN3102, a TL022 sine LFO and a BA662 OTA for the depth) and its
    documentation: Rate 2 to 15 Hz; Rise Time from no delay to about 3 s to reach the full sweep;
    VR4 set for an 8.3 us clock period with the effect off.
*/
namespace VibratoCircuit
{
    constexpr double R4 = 1e6, C1 = 22e-9;          // Q1's input: 7.2 Hz
    constexpr double C3 = 1e-6;                     // into IC1a (R14): 3.4 Hz

    // IC1a pre-emphasis: R14 47k, and C2 in series with R15 || R16 (15k each), into the inverting
    // input; R13 47k || C9 33p across it. IC1b de-emphasis: R11 47k in; R10 47k || C6 33p ||
    // (R9 10k + C7 6.8n) across
    constexpr double R13 = 47e3, R14 = 47e3, R15R16 = 7.5e3, C2 = 6.8e-9, C9 = 33e-12;
    constexpr double R9 = 10e3, R10 = 47e3, R11 = 47e3, C6 = 33e-12, C7 = 6.8e-9;
    constexpr double C19 = 47e-9, R24 = 330e3;      // after the BBD: 10 Hz
    constexpr double C8 = 0.1e-6;                   // into R11: 34 Hz

    // LFO (IC5a). Its feedback is a bridged T, C24 and C25 with R54 + RATE (VR1, 250k C) from their
    // junction to the reference, in parallel with a resistive T, R47 and R48 with R45. Q8 takes
    // the output through R52 (D4 clamping its base, R50 from its collector) and feeds a clipped,
    // inverted copy back through R53 to the junction, which keeps it oscillating at a steady level
    constexpr double C24 = 47e-9, C25 = 47e-9, R47 = 1e6, R48 = 1e6, R45 = 100e3, R53 = 1e6;
    constexpr double R54 = 4.7e3, ratePot = 250e3;
    constexpr double R30 = 6.8e3, R51 = 33e3, R50 = 220e3, R52 = 33e3;
    constexpr double referenceVolts = 4.5;          // IC5b's buffered half-supply, which the LFO swings about
    constexpr double lfoSupplyVolts = 9.0 - referenceVolts;
    constexpr double opAmpSwing = 3.0;              // the TL022's output, either side of the reference
    constexpr double q8Is = 1.5e-14, q8BetaF = 300.0, q8BetaR = 5.0;   // 2SC945-P

    // DEPTH (VR2, 50k B), fed from the LFO through R56, into the OTA (IC4) through R42 and R43
    constexpr double R56 = 15e3, depthPot = 50e3, R42 = 330e3, R43 = 1e3;

    // The OTA's output current into R41 (to the reference), buffered; its bias current from Q9's
    // emitter through R55. Q9 follows C26, which RISE TIME (VR3, 250k A) and R58 charge from Q10
    // (through D7) when the effect is switched on. The bias input sits about two diode drops up
    constexpr double R41 = 100e3, R55 = 33e3, abcVolts = 1.2, thermalVolts = 0.02585;
    constexpr double C26 = 6.8e-6, R58 = 15e3, risePot = 250e3, riseVolts = 9.0 - 0.1 - 0.6;
    constexpr double q9Vbe = 0.62, q9Beta = 300.0;

    // The buffer drives Q6's base through R37, with C21 to ground; Q6's emitter feeds the R36/R35
    // divider, which pre-charges the clock's C20 through D3
    constexpr double R37 = 470e3, C21 = 47e-9, R35 = 8.2e3, R36 = 1.8e3;
    constexpr double q6Vbe = 0.62, q6Beta = 300.0;

    // Clock (IC3). C20 47p charges through R32 47k + VR4 (470k B) from the filtered rail (Q7's
    // emitter, about 8.3 V), which VR4 sets for an 8.3 us clock with the effect off
    constexpr double C20 = 47e-12, oscillatorStray = 5e-12, R32 = 47e3, vr4Max = 470e3;
    constexpr double clockSupplyVolts = 8.3, centreClockHz = 1.0 / 8.3e-6;

    // MN3207
    constexpr int bbdStages = 1024;
    constexpr double noisePerTick = 135e-6;         // the chorus's: the same chip, the same emphasis

}

/** The vibrato's control positions, all 0 to 1 except Drive, in dB, and Noise, a gain on the BBD's hiss. */
struct VibratoControls
{
    double rate = 0.3, depth = 0.5, riseTime = 0.0, driveDb = 0.0;
    double noise = 0.0;
};

/**
    The vibrato: wet only, its pitch swung by a sine LFO. The LFO is the circuit itself, solved
    as it runs (its frequency and level both come from the parts); its depth comes up through
    the OTA as C26 charges, at the rate RISE TIME sets, each time the effect is switched on
    (reset()). One LFO and clock for all channels, each channel its own audio circuit.
*/
class Vibrato
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace VibratoCircuit;

        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        period = 1.0 / sampleRate;
        channels.assign ((size_t) std::max (0, numChannels), {});

        inputHighPass.set (1.0 / (2.0 * pi * R4 * C1), sampleRate);
        couplingHighPass.set (1.0 / (2.0 * pi * R14 * C3), sampleRate);
        bbdHighPass.set (1.0 / (2.0 * pi * R24 * C19), sampleRate);
        outputHighPass.set (1.0 / (2.0 * pi * R11 * C8), sampleRate);

        // -(R13 || C9) (1/R14 + sC2 / (1 + sC2 R15R16))
        preEmphasis.setAnalog (-R13 / R14, -R13 / R14 * C2 * (R15R16 + R14), 0.0,
                               1.0, R13 * C9 + C2 * R15R16, R13 * C9 * C2 * R15R16, sampleRate);

        // -Zf / R11, Zf = R10 || C6 || (R9 + C7)
        deEmphasis.setAnalog (-R10 / R11, -R10 / R11 * R9 * C7, 0.0,
                              1.0, (R9 + R10) * C7 + R10 * C6, R10 * R9 * C6 * C7, sampleRate);

        bbd.prepare (sampleRate);
        lfoSteps = std::max (1, (int) std::ceil (period / 25e-6));

        // Q6's base: R37 and C21, loaded by Q6 (beta x its emitter's resistors)
        const double load = (q6Beta + 1.0) * (R35 + R36);
        q6Follow = 1.0 - std::exp (-period / (C21 * R37 * load / (R37 + load)));
        smoothing = 1.0 - std::exp (-1.0 / (0.02 * sampleRate));
        reset();
    }

    void reset()
    {
        for (size_t i = 0; i < channels.size(); ++i)
        {
            channels[i] = {};
            BbdLine::resetChannel (channels[i].bbd, 0x9E3779B1u * (uint32_t) (i + 1));
        }

        bbd.reset();
        current = target;

        // The LFO free-runs in the pedal, so it starts already at its level (see startLfo()). The
        // depth starts at none, with C26 empty, as when the pedal is switched on
        lfo = startLfo (rateResistance (current.rate));
        riseCapacitor = 0.0;
        q6Base = q6BaseFor (VibratoCircuit::referenceVolts);
        clockHz = clockForBase (q6Base);
    }

    void setControls (const VibratoControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (data[c][n]))
                    data[c][n] = 0.0f;

        using namespace VibratoCircuit;
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            current.rate     += smoothing * (target.rate - current.rate);
            current.depth    += smoothing * (target.depth - current.depth);
            current.riseTime = target.riseTime;
            current.driveDb  += smoothing * (target.driveDb - current.driveDb);
            current.noise    += smoothing * (target.noise - current.noise);

            stepSweep();
            bbd.advance (clockHz);

            const double inputVolts = voltsAtFullScale * std::pow (10.0, current.driveDb / 20.0);
            const double noiseScale = std::max (0.0, current.noise) * inputVolts / voltsAtFullScale;

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];

                const double fromBbd = bbd.output (s.bbd, noiseScale);
                const double wet = s.de.process (s.outputHighPass.process (s.bbdHighPass.process (fromBbd, bbdHighPass), outputHighPass), deEmphasis);

                const double in = (double) data[ch][n] * inputVolts;
                s.bbd.held = s.pre.process (s.couplingHighPass.process (s.inputHighPass.process (in, inputHighPass), couplingHighPass), preEmphasis);
                bbd.inputInterpolated (s.bbd);   // over the previous sample, on a smooth curve (as in the flanger)

                data[ch][n] = (float) (wet / inputVolts);
            }
        }
    }

    /**
        The LFO's frequency at a Rate position. Its two equations, linearised with Q8's feedback
        left out, give s^2 C25 + s a (C24 + C25) + a g = 0, with a = 1 / (R47 R48 C24 G) (G the
        conductance at the R47/R48/R45 junction) and g = 1 / (R54 + RATE) + 1 / R53. Q8 cancels
        the damping, so it runs at sqrt(a g / C25): 14.3 Hz to 2.17 Hz, against 15 and 2 in the
        documentation. The running circuit agrees within 1%.
    */
    static double lfoHz (double rate)
    {
        using namespace VibratoCircuit;
        const double junction = 1.0 / R47 + 1.0 / R48 + 1.0 / R45;
        const double a = 1.0 / (R47 * R48 * C24 * junction);
        const double g = 1.0 / rateResistance (rate) + 1.0 / R53;
        return std::sqrt (a * g / C25) / (2.0 * pi);
    }

    /** R54 and RATE's resistance (250k C: most of the change near the slow end). */
    static double rateResistance (double rate)
    {
        using namespace VibratoCircuit;
        return R54 + ratePot * audioTaper (1.0 - rate);
    }

    /** One sample of the sweep: the LFO, then DEPTH and the OTA, with RISE TIME's bias, give the clock. */
    void stepSweep() noexcept { clockHz = stepClock (stepLfo (rateResistance (current.rate))); }

    /** The clock with the effect off (no OTA output), from R32 + VR4 as set. */
    static double effectOffClockHz()           { return clockTable().clockForDivider (dividerFor (q6BaseFor (VibratoCircuit::referenceVolts))); }

    /** R32 + VR4 as the calibration sets it. */
    static double chargeResistance()          { return calibratedCharge(); }

    double getClockHz() const noexcept        { return clockHz; }
    double getDelaySeconds() const noexcept   { return bbd.getFifoLength() / clockHz; }
    double getLfoVolts() const noexcept       { return lfoOutput (lfo); }
    double getRiseVolts() const noexcept      { return riseCapacitor; }

private:
    /** C24's and C25's voltages (the junction M against IC5's inverting input, and M against
        the output), and Q8's base and collector, kept for Newton's method. */
    struct LfoState
    {
        double v24 = 0.01, v25 = 0.0, base = 0.0, collector = VibratoCircuit::lfoSupplyVolts;
    };

    static double lfoOutput (const LfoState& st) noexcept
    {
        return std::clamp (st.v24 - st.v25, -VibratoCircuit::opAmpSwing, VibratoCircuit::opAmpSwing);
    }

    /** Q8's collector network: R30/R51's junction for an LFO output, by Newton's method on Q8's base and collector. */
    static double q8Junction (double out, double m, double& base, double& collector) noexcept
    {
        using namespace VibratoCircuit;
        constexpr double vt = 0.02585;
        const double g = 1.0 / R30 + 1.0 / R51 + 1.0 / R53;
        const double dIs = PrechargeOscillator::diodeIs, dNVt = PrechargeOscillator::diodeNVt;

        for (int i = 0; i < 50; ++i)
        {
            const double k = (lfoSupplyVolts / R30 + collector / R51 + m / R53) / g;
            const double eb = std::exp (std::min (base / vt, 80.0));
            const double ec = std::exp (std::min ((base - collector) / vt, 80.0));
            const double ed = std::exp (std::min (-base / dNVt, 80.0));
            const double ic = q8Is * (eb - ec) - q8Is / q8BetaR * (ec - 1.0);
            const double ib = q8Is / q8BetaF * (eb - 1.0) + q8Is / q8BetaR * (ec - 1.0);
            const double id = dIs * (ed - 1.0);

            const double f1 = (out - base) / R52 + (collector - base) / R50 + id - ib;
            const double f2 = (k - collector) / R51 - (collector - base) / R50 - ic;

            const double dIcB = q8Is * (eb - ec) / vt - q8Is / q8BetaR * ec / vt;
            const double dIcC = q8Is * ec / vt + q8Is / q8BetaR * ec / vt;
            const double dIbB = q8Is / q8BetaF * eb / vt + q8Is / q8BetaR * ec / vt;
            const double dIbC = -q8Is / q8BetaR * ec / vt;

            const double a11 = -1.0 / R52 - 1.0 / R50 - dIs * ed / dNVt - dIbB, a12 = 1.0 / R50 - dIbC;
            const double a21 = 1.0 / R50 - dIcB, a22 = 1.0 / (R51 * R51 * g) - 1.0 / R51 - 1.0 / R50 - dIcC;
            const double det = a11 * a22 - a12 * a21;
            if (det == 0.0 || ! std::isfinite (det))
                break;
            const double dB = (-f1 * a22 + f2 * a12) / det, dC = (-f2 * a11 + f1 * a21) / det;

            base += std::clamp (dB, -0.1, 0.1);
            collector += std::clamp (dC, -1.0, 1.0);
            if (std::abs (dB) < 1e-9 && std::abs (dC) < 1e-7)
                break;
        }

        return (lfoSupplyVolts / R30 + collector / R51 + m / R53) / g;
    }

    /** dv24/dt and dv25/dt (IC5's inverting input held at the reference). */
    static std::pair<double, double> lfoSlopes (LfoState& st, double rateOhms) noexcept
    {
        using namespace VibratoCircuit;
        const double m = st.v24, out = lfoOutput (st);
        const double junction = (out / R48) / (1.0 / R47 + 1.0 / R48 + 1.0 / R45);
        const double d24 = -junction / (R47 * C24);
        const double k = q8Junction (out, m, st.base, st.collector);
        const double d25 = -(C24 * d24 + m / rateOhms + (m - k) / R53) / C25;
        return { d24, d25 };
    }

    /** One RK4 step of dt. */
    static void stepLfoState (LfoState& st, double rateOhms, double dt) noexcept
    {
        const auto [a24, a25] = lfoSlopes (st, rateOhms);
        auto t = st;
        t.v24 = st.v24 + 0.5 * dt * a24; t.v25 = st.v25 + 0.5 * dt * a25;
        const auto [b24, b25] = lfoSlopes (t, rateOhms);
        t.v24 = st.v24 + 0.5 * dt * b24; t.v25 = st.v25 + 0.5 * dt * b25;
        const auto [c24, c25] = lfoSlopes (t, rateOhms);
        t.v24 = st.v24 + dt * c24; t.v25 = st.v25 + dt * c25;
        const auto [e24, e25] = lfoSlopes (t, rateOhms);
        st.v24 += dt / 6.0 * (a24 + 2.0 * b24 + 2.0 * c24 + e24);
        st.v25 += dt / 6.0 * (a25 + 2.0 * b25 + 2.0 * c25 + e25);
        st.base = t.base;
        st.collector = t.collector;
    }

    /** The LFO's settled level (once): run from rest for 3 s at Rate 50%, then its peak over a cycle. */
    static double settledLfoLevel()
    {
        static const double level = []
        {
            LfoState st;
            const double rateOhms = rateResistance (0.5);
            double peak = 0.0;
            for (int i = 0; i < 160000; ++i)
            {
                stepLfoState (st, rateOhms, 20e-6);
                if (i >= 150000)
                    peak = std::max (peak, std::abs (lfoOutput (st)));
            }
            return peak;
        }();
        return level;
    }

    /**
        The LFO at a positive peak of its settled output O: there dO/dt = 0, so dv25/dt = dv24/dt
        = -a O, and the junction M follows from its currents: M (1/(R54 + RATE) + 1/R53) =
        K/R53 + (C24 + C25) a O, with K (R30/R51's junction) from Q8, here saturated.
    */
    static LfoState startLfo (double rateOhms) noexcept
    {
        using namespace VibratoCircuit;
        const double level = settledLfoLevel();
        const double junction = 1.0 / R47 + 1.0 / R48 + 1.0 / R45;
        const double a = 1.0 / (R47 * R48 * C24 * junction);
        LfoState st;
        double m = 0.0;
        for (int i = 0; i < 4; ++i)
        {
            const double k = q8Junction (level, m, st.base, st.collector);
            m = (k / R53 + (C24 + C25) * a * level) / (1.0 / rateOhms + 1.0 / R53);
        }
        st.v24 = m;
        st.v25 = m - level;
        return st;
    }

    double stepLfo (double rateOhms) noexcept
    {
        const double dt = period / lfoSteps;
        for (int i = 0; i < lfoSteps; ++i)
            stepLfoState (lfo, rateOhms, dt);
        return lfoOutput (lfo);
    }

    /** From the LFO to the clock: DEPTH, the OTA with its bias from C26, R37/C21 into Q6, the divider. */
    double stepClock (double lfoVolts) noexcept
    {
        using namespace VibratoCircuit;

        // C26 charging through R58 + RISE TIME from Q10, less Q9's base current
        const double emitter = std::max (0.0, riseCapacitor - q9Vbe);
        const double bias = std::max (0.0, emitter - abcVolts) / R55;
        const double rise = R58 + risePot * audioTaper (current.riseTime);
        riseCapacitor += period / C26 * ((riseVolts - riseCapacitor) / rise - bias / (q9Beta + 1.0));
        riseCapacitor = std::clamp (riseCapacitor, 0.0, riseVolts);

        // DEPTH's wiper (its Thevenin equivalent) into R42 and R43: the OTA's input
        const double d = std::clamp (current.depth, 0.0, 1.0);
        const double lower = depthPot * d, upper = R56 + depthPot * (1.0 - d);
        const double wiper = lfoVolts * lower / (R56 + depthPot);
        const double source = upper * lower / (upper + lower);
        const double input = wiper * R43 / (source + R42 + R43);

        const double buffer = referenceVolts + R41 * bias * std::tanh (input / (2.0 * thermalVolts));

        // Q6's base, through R37 and C21 (see prepare())
        q6Base += q6Follow * (q6BaseFor (buffer) - q6Base);
        return clockForBase (q6Base);
    }

    /** Q6's base, settled, for the buffer's output (R37 against Q6's base current). */
    static double q6BaseFor (double buffer) noexcept
    {
        using namespace VibratoCircuit;
        const double load = (q6Beta + 1.0) * (R35 + R36);
        return (buffer + R37 * q6Vbe / load) / (1.0 + R37 / load);
    }

    static double dividerFor (double base) noexcept
    {
        using namespace VibratoCircuit;
        return std::max (0.0, base - q6Vbe) * R35 / (R35 + R36);
    }

    static double clockForBase (double base) noexcept { return clockTable().clockForDivider (dividerFor (base)); }

    static PrechargeOscillator oscillatorWith (double chargeOhms)
    {
        using namespace VibratoCircuit;
        PrechargeOscillator o;
        o.chargeResistance = chargeOhms;
        o.capacitance = C20 + oscillatorStray;
        o.supplyVolts = clockSupplyVolts;
        o.dividerSource = R35 * R36 / (R35 + R36);
        return o;
    }

    /** VR4: R32 + VR4 for the documented clock with the effect off, by bisection (clamped to the trim's range). */
    static double calibratedCharge()
    {
        static const double ohms = []
        {
            using namespace VibratoCircuit;
            const double divider = dividerFor (q6BaseFor (referenceVolts));
            double low = R32, high = R32 + vr4Max;
            for (int i = 0; i < 60; ++i)
            {
                const double mid = 0.5 * (low + high);
                (oscillatorWith (mid).clockHz (divider) > centreClockHz ? low : high) = mid;
            }
            return 0.5 * (low + high);
        }();
        return ohms;
    }

    static const PrechargeClockTable& clockTable()
    {
        static const PrechargeClockTable table { oscillatorWith (calibratedCharge()), 5.0 };
        return table;
    }

    struct ChannelState
    {
        HighPassState inputHighPass, couplingHighPass, bbdHighPass, outputHighPass;
        BiquadState pre, de;
        BbdLine::Channel bbd;
    };

    static BbdLine::Settings bbdSettings()
    {
        BbdLine::Settings s;
        s.stages = VibratoCircuit::bbdStages;

        // Q2: 2-pole Sallen-Key (R17, R18 10k, C10 10n to the emitter, C12 47p), into R22 10k
        s.inputPoles = { { -31956.2, 141937.2 }, { -31956.2, -141937.2 } };
        s.inputGain = 0.9856;

        // Q4: 3-pole (R28, R27, R26 10k, C18 2.7n, C17 4.7n to the emitter, C16 220p), fed from
        // the chip (about 1k) through C19, into Q3: 2-pole (R21, R20 10k, C14 3.9n to the
        // emitter, C13 150p + C15 47p), into R19 10k and R11 47k
        s.outputPoles = { { -35083.1, 0.0 }, { -43781.0, 85668.5 }, { -43781.0, -85668.5 },
                          { -32533.9, 108804.8 }, { -32533.9, -108804.8 } };
        s.outputGain = 0.9804 * 0.9792;

        s.saturationGain = Circuit::saturationGain;    // the MN3207's typical THD is the MN3204's
        s.transferLoss = Circuit::chargeTransferLoss;
        s.noisePerTick = VibratoCircuit::noisePerTick;
        return s;
    }

    double sampleRate = 48000.0, period = 1.0 / 48000.0;
    std::vector<ChannelState> channels;
    BbdLine bbd { bbdSettings() };

    HighPassCoefficients inputHighPass, couplingHighPass, bbdHighPass, outputHighPass;
    BiquadCoefficients preEmphasis, deEmphasis;

    VibratoControls target, current;
    double smoothing = 1.0;
    int lfoSteps = 1;
    double q6Follow = 1.0;
    LfoState lfo;
    double riseCapacitor = 0.0, q6Base = 0.0, clockHz = VibratoCircuit::centreClockHz;
};
} // namespace ModulationDsp
