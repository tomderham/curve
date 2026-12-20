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
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>
#include "ModulationDsp.h"

//==============================================================================
/**
    The Phaser node's processing: three classic 1970s phaser circuits, component by component, in
    volts relative to each circuit's bias.

    - Jfet: four op-amp all-pass stages with JFETs as the variable resistors, and an optional
      feedback resistor into the second stage.
    - Optical: ten all-pass stages, six swept by LED/LDR optocouplers through an exponential LED
      driver, with a 4-position Intensity switch.
    - Ota: four all-pass stages built around OTAs, with a Color switch that closes a feedback loop
      around the whole chain.

    Every stage is discretized by the trapezoidal rule, with its corner prewarped. The feedback
    loops are delay-free and are solved within each sample. Each channel has its own circuit; one
    LFO sweeps them all. No latency, no allocation after prepare().
*/
namespace PhaserDsp
{
constexpr double pi = 3.14159265358979323846;

/** 0 dBFS at the input, in volts peak; Drive multiplies it. */
constexpr double voltsAtFullScale = 0.5;

/** An input sample: one that isn't a number would stay in the circuits for good. */
inline double finiteOrZero (float x) noexcept { return std::isfinite (x) ? (double) x : 0.0; }

//==============================================================================
/** An output that runs out of swing: linear up to 85% of its limit, then a smooth knee into it.
    Limits are measured from the bias, upward and downward. */
struct Swing
{
    double up = 3.0, down = 3.0;

    double operator() (double v) const noexcept
    {
        const double limit = v >= 0.0 ? up : down;
        const double knee = 0.85 * limit, a = std::abs (v);
        if (a <= knee)
            return v;
        const double span = limit - knee;
        return std::copysign (knee + span * std::tanh ((a - knee) / span), v);
    }

    double slope (double v) const noexcept
    {
        const double limit = v >= 0.0 ? up : down;
        const double knee = 0.85 * limit, a = std::abs (v);
        if (a <= knee)
            return 1.0;
        const double t = std::tanh ((a - knee) / (limit - knee));
        return 1.0 - t * t;
    }
};

/** The trapezoidal rule's conductance for a capacitor whose node has a total conductance g
    (siemens), prewarped so that the corner g / (2 pi C) is exact. */
inline double prewarpedConductance (double g, double capacitance, double sampleRate) noexcept
{
    const double hz = std::min (g / (2.0 * pi * capacitance), 0.45 * sampleRate);
    if (hz < 1e-3)
        return 2.0 * capacitance * sampleRate;
    return 2.0 * pi * hz * capacitance / std::tan (pi * hz / sampleRate);
}

/** A value the audio thread writes and the editor reads. */
struct RelaxedValue
{
    std::atomic<double> value { 0.0 };
    void store (double v) noexcept { value.store (v, std::memory_order_relaxed); }
    double load() const noexcept   { return value.load (std::memory_order_relaxed); }
};

/** The input's volts at 0 dBFS for a Drive setting. */
inline double driveVolts (double driveDb) noexcept
{
    return voltsAtFullScale * std::pow (10.0, driveDb / 20.0);
}

inline double smoothingFor (double seconds, double sampleRate) noexcept
{
    return 1.0 - std::exp (-1.0 / (seconds * sampleRate));
}

//==============================================================================
/** An op-amp all-pass stage: input through Rin to the inverting input with Rf across, and through
    C to the + input, which has R to the bias. H(s) = (sRC - 1) / (sRC + 1) for Rf = Rin.
    The capacitor's state is a TPT integrator, so the stage is affine in its input. */
struct LinearStage
{
    double s = 0.0;

    /** The + input for an input x, with g = tan (pi fc / fs). */
    double plus (double x, double g) const noexcept { return (x - s) / (1.0 + g); }

    /** The output, unity-gain form: y = alpha x + beta. */
    static double alpha (double g) noexcept { return (1.0 - g) / (1.0 + g); }
    double beta (double g) const noexcept   { return -2.0 * s / (1.0 + g); }

    void commit (double x, double g) noexcept
    {
        const double lp = (g * x + s) / (1.0 + g);
        s = 2.0 * lp - s;
    }
};

inline double tptCoefficient (double hz, double sampleRate) noexcept
{
    return std::tan (pi * std::min (hz, 0.45 * sampleRate) / sampleRate);
}

//==============================================================================
//==============================================================================
namespace JfetCircuit
{
    constexpr double vref = 5.1;                                  // D2
    constexpr double inputHighPassHz = 1.0 / (2.0 * pi * (10e3 + 470e3) * 10e-9);   // R3 + R14, C5
    constexpr double outputHighPassHz = 1.0 / (2.0 * pi * 150e3 * 47e-9);           // R2, C2
    constexpr double stageR = 24e3, stageC = 47e-9;               // R6/R25/R26/R23, C1/C3/C6/C9
    constexpr double R10 = 10e3, R28 = 24e3;                      // the feedback into stage 2
    constexpr double feedbackGain = R10 / R28;

    // 2N5952: the middle of the datasheet's ranges (V_GS(off) -1.3 to -3.5 V, I_DSS 4 to 8 mA)
    constexpr double pinchOff = -2.4, idss = 6e-3;
    constexpr double beta = idss / (pinchOff * pinchOff);

    // LFO (U1b): R19 to Vref and R21 from the output set the thresholds
    constexpr double R19 = 150e3, R21 = 470e3;
    constexpr double outHigh = 7.5, outLow = 1.5;                 // TL061 on 9 V
    constexpr double C10 = 15e-6, R22 = 3.9e6, R20 = 1e6, C4 = 47e-9;
    constexpr double speedPot = 470e3, speedMinimum = 8.2e3;      // minimum assumed

    constexpr double threshold (double out) { return (vref / R19 + out / R21) / (1.0 / R19 + 1.0 / R21); }

    /** The trimmer's voltage: the gates reach pinch-off at the bottom of the slow swing. */
    constexpr double trimVolts()
    {
        const double share = R22 / (R20 + R22);                   // the trimmer's share at the gate node
        return (vref + pinchOff - (1.0 - share) * threshold (outLow)) / share;
    }

    constexpr Swing opAmp { 2.4, 3.6 };                           // 7.5 V and 1.5 V around 5.1 V
}

struct JfetControls
{
    double speed = 0.5;         // 0-1, slow to fast
    bool feedback = false;      // R28
    double driveDb = 0.0;
};

class Jfet
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace JfetCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        period = 1.0 / sampleRate;
        channels.assign ((size_t) std::max (0, numChannels), {});
        inputHighPass.set (inputHighPassHz, sampleRate);
        outputHighPass.set (outputHighPassHz, sampleRate);
        smoothing = smoothingFor (0.02, sampleRate);
        reset();
    }

    void reset()
    {
        using namespace JfetCircuit;
        for (auto& c : channels)
            c = {};

        inputVolts = driveVolts (target.driveDb);
        outputHigh = true;
        triangle = threshold (outLow);
        gate = trimVolts() * R22 / (R20 + R22) + triangle * R20 / (R20 + R22);
        stageHz.store (corner (gate - vref - pinchOff));
    }

    void setControls (const JfetControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace JfetCircuit;
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        const double targetVolts = driveVolts (target.driveDb);
        for (int n = 0; n < numSamples; ++n)
        {
            inputVolts += smoothing * (targetVolts - inputVolts);
            stepSweep();

            // The JFETs' gate overdrive, and the stages' conductance for the capacitor's prewarp
            Sample k;
            k.overdrive = gate - vref - pinchOff;
            k.gR = 1.0 / stageR;
            k.gc = prewarpedConductance (k.gR + 2.0 * beta * std::max (0.0, k.overdrive), stageC, sampleRate);

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];
                const double in = finiteOrZero (data[ch][n]) * inputVolts;
                const double dry = opAmp (s.inputHighPass.process (in, inputHighPass));   // U1a

                // Stage 1, and stage 2's + input, which the feedback doesn't reach
                const double v1 = s.stages[0].solve (dry, k);
                const double y1 = opAmp (2.0 * v1 - dry);
                const double v2 = s.stages[1].solve (y1, k);

                double y2 = 0.0, v3 = 0.0, y3 = 0.0, v4 = 0.0, y4 = 0.0;
                const auto runFrom = [&] (double from2)
                {
                    v3 = s.stages[2].solve (from2, k);
                    y3 = opAmp (2.0 * v3 - from2);
                    v4 = s.stages[3].solve (y3, k);
                    y4 = opAmp (2.0 * v4 - y3);
                };

                if (target.feedback)
                {
                    // y2 = Swing (2.417 v2 - y1 - 0.417 y4), with y4 a function of y2: Newton on y2
                    const double a = (2.0 + feedbackGain) * v2 - y1;
                    y2 = s.lastY2;
                    for (int i = 0; i < 6; ++i)
                    {
                        runFrom (y2);
                        const double d3 = opAmp.slope (2.0 * v3 - y2) * (2.0 * s.stages[2].slope (v3, k) - 1.0);
                        const double d4 = opAmp.slope (2.0 * v4 - y3) * (2.0 * s.stages[3].slope (v4, k) - 1.0);
                        const double u = a - feedbackGain * y4;
                        const double r = y2 - opAmp (u);
                        const double dr = 1.0 + opAmp.slope (u) * feedbackGain * d3 * d4;
                        const double step = r / dr;
                        y2 -= step;
                        if (std::abs (step) < 1e-9)
                            break;
                    }
                    runFrom (y2);
                }
                else
                {
                    y2 = opAmp (2.0 * v2 - y1);
                    runFrom (y2);
                }

                s.stages[0].commit (dry, v1, k);
                s.stages[1].commit (y1, v2, k);
                s.stages[2].commit (y2, v3, k);
                s.stages[3].commit (y3, v4, k);
                s.lastY2 = y2;

                // Q1 sums dry and wet equally (its inversion is left out)
                const double out = s.outputHighPass.process (dry + y4, outputHighPass);
                data[ch][n] = (float) (out / inputVolts);
            }
        }
    }

    //==============================================================================
    // The circuit's laws, also used by the tests

    /** R36 at a Speed position: linear, as assumed. */
    static double speedResistance (double speed)
    {
        using namespace JfetCircuit;
        return speedMinimum + (speedPot - speedMinimum) * (1.0 - std::clamp (speed, 0.0, 1.0));
    }

    /** The LFO's rate, without R22's small load on C10. */
    static double lfoHz (double speed)
    {
        using namespace JfetCircuit;
        const double hi = threshold (outHigh), lo = threshold (outLow);
        const double cycles = std::log ((outHigh - lo) / (outHigh - hi)) + std::log ((hi - outLow) / (lo - outLow));
        return 1.0 / (cycles * speedResistance (speed) * C10);
    }

    /** A stage's corner for a gate overdrive (gate minus pinch-off, relative to the source). */
    static double corner (double overdrive)
    {
        using namespace JfetCircuit;
        const double g = 1.0 / stageR + 2.0 * beta * std::max (0.0, overdrive);
        return g / (2.0 * pi * stageC);
    }

    /** For the tests: stops the LFO with the gates at a voltage. */
    void holdGate (double volts) noexcept { held = true; gate = volts; }

    double getGateVolts() const noexcept     { return gate; }
    double getTriangleVolts() const noexcept { return triangle; }
    double getStageHz() const noexcept       { return stageHz.load(); }

    /** One sample of the sweep: the LFO moves the JFETs' gates, so the stages' corner. */
    void stepSweep() noexcept
    {
        using namespace JfetCircuit;
        if (! held)
            stepLfo();
        stageHz.store (corner (gate - vref - pinchOff));
    }

private:
    struct Sample
    {
        double overdrive = 0.0, gR = 0.0, gc = 0.0;
    };

    /** The + input's node: C from the stage's input, 24k and the JFET's channel to Vref. */
    struct Stage
    {
        double vcPrev = 0.0, iPrev = 0.0;

        static double channelCurrent (double v, double overdrive) noexcept
        {
            // Shichman-Hodges, symmetric: the gate is referenced to whichever terminal is lower
            const double a = std::max (0.0, overdrive), b = std::max (0.0, overdrive - v);
            return JfetCircuit::beta * (a * a - b * b);
        }

        double solve (double x, const Sample& k) const noexcept
        {
            using JfetCircuit::beta;
            const double h = k.gc * vcPrev + iPrev;
            double v = (k.gc * x - h) / (k.gc + k.gR + 2.0 * beta * std::max (0.0, k.overdrive));
            for (int i = 0; i < 8; ++i)
            {
                const double f = k.gc * (x - v) - h - k.gR * v - channelCurrent (v, k.overdrive);
                const double df = k.gc + k.gR + 2.0 * beta * std::max (0.0, k.overdrive - v);
                const double step = f / df;
                v += step;
                if (std::abs (step) < 1e-10)
                    break;
            }
            return v;
        }

        /** dv/dx at a solution. */
        double slope (double v, const Sample& k) const noexcept
        {
            return k.gc / (k.gc + k.gR + 2.0 * JfetCircuit::beta * std::max (0.0, k.overdrive - v));
        }

        void commit (double x, double v, const Sample& k) noexcept
        {
            const double vc = x - v;
            iPrev = k.gc * (vc - vcPrev) - iPrev;
            vcPrev = vc;
        }
    };

    struct ChannelState
    {
        ModulationDsp::HighPassState inputHighPass, outputHighPass;
        std::array<Stage, 4> stages {};
        double lastY2 = 0.0;
    };

    /** C10 and the gate node (C4), solved together by the trapezoidal rule. */
    void stepLfo() noexcept
    {
        using namespace JfetCircuit;
        const double r36 = speedResistance (target.speed);
        const double out = outputHigh ? outHigh : outLow;
        const double trim = trimVolts();

        // d/dt [t, g] = A [t, g] + b
        const double a11 = -(1.0 / r36 + 1.0 / R22) / C10, a12 = 1.0 / (R22 * C10);
        const double a21 = 1.0 / (R22 * C4),               a22 = -(1.0 / R20 + 1.0 / R22) / C4;
        const double b1 = out / (r36 * C10), b2 = trim / (R20 * C4);
        const double h = 0.5 * period;

        const double r1 = triangle + h * (a11 * triangle + a12 * gate) + period * b1;
        const double r2 = gate + h * (a21 * triangle + a22 * gate) + period * b2;
        const double m11 = 1.0 - h * a11, m12 = -h * a12, m21 = -h * a21, m22 = 1.0 - h * a22;
        const double det = m11 * m22 - m12 * m21;
        triangle = (r1 * m22 - m12 * r2) / det;
        gate = (m11 * r2 - m21 * r1) / det;

        if (outputHigh && triangle >= threshold (outHigh))
            outputHigh = false;
        else if (! outputHigh && triangle <= threshold (outLow))
            outputHigh = true;
    }

    double sampleRate = 48000.0, period = 1.0 / 48000.0, smoothing = 0.0;
    JfetControls target;
    double inputVolts = voltsAtFullScale;
    std::vector<ChannelState> channels;
    ModulationDsp::HighPassCoefficients inputHighPass, outputHighPass;
    bool outputHigh = true, held = false;
    double triangle = 0.0, gate = 0.0;
    RelaxedValue stageHz;
};

//==============================================================================
//==============================================================================
namespace OpticalCircuit
{
    constexpr double inputHighPassHz = 1.0 / (2.0 * pi * 470e3 * 0.01e-6);   // C-2, R-24
    constexpr double bufferGain = 1.5;                                       // A-4, set by R-25 and R-26
    constexpr double outputHighPassHz = 1.0 / (2.0 * pi * (150e3 + 3.1e3) * 1e-6);   // C-1 into R-4
    constexpr double stageC = 0.01e-6;
    constexpr double fixedR = 20e3, sweptR = 100e3;
    constexpr double R34 = 18e3, feedbackGain = 10e3 / R34;                  // into stage 3

    // LFO (A1): thresholds (9 + out) / 3, C-3 charged through R-18 and Speed
    constexpr double outHigh = 7.5, outLow = 1.5;
    constexpr double thresholdHigh = (9.0 + outHigh) / 3.0, thresholdLow = (9.0 + outLow) / 3.0;
    constexpr double C3 = 15e-6, R18 = 4.7e3, speedPot = 500e3;

    // LED driver (designators of the factory drawing)
    constexpr double supply = 9.0;
    constexpr double R3 = 150e3, R2 = 2.4e3, R6 = 22e3, R1 = 6.2e3, R5 = 47e3, trimPot = 20e3, R10 = 39e3;
    constexpr double R17 = 120e3, R16 = 6.2e3, R7 = 100e3, R39 = 20.0;
    constexpr double trimPosition = 0.5;
    constexpr double followerVbe = 0.55;                                     // Q2
    constexpr double thermalVoltage = 0.02585, saturationCurrent = 1e-14, transistorBeta = 400.0;   // ZTX109C

    // Optocoupler (a VTL5C4/2-class cell)
    constexpr double turnOnSeconds = 0.006, fastTurnOffSeconds = 0.003;
    constexpr double slowRiseOhmsPerSecond = 170e3, darkOhms = 400e6;

    constexpr Swing opAmp { 3.0, 3.0 };
}

struct OpticalControls
{
    double speed = 0.5;         // 0-1, slow to fast
    int intensity = 1;          // 0-3: positions 1-4
    double driveDb = 0.0;
};

class Optical
{
public:
    static constexpr int numStages = 10;

    void prepare (double newSampleRate, int numChannels)
    {
        using namespace OpticalCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        period = 1.0 / sampleRate;
        channels.assign ((size_t) std::max (0, numChannels), {});
        inputHighPass.set (inputHighPassHz, sampleRate);
        outputHighPass.set (outputHighPassHz, sampleRate);
        fixedG = tptCoefficient (1.0 / (2.0 * pi * fixedR * stageC), sampleRate);
        smoothing = smoothingFor (0.02, sampleRate);
        turnOn = 1.0 - std::exp (-period / turnOnSeconds);
        fastOff = 1.0 - std::exp (-period / fastTurnOffSeconds);
        driverTable();
        reset();
    }

    void reset()
    {
        for (auto& c : channels)
            c = {};

        inputVolts = driveVolts (target.driveDb);
        outputHigh = true;
        triangle = OpticalCircuit::thresholdLow;
        const double g = 1.0 / ldrOhms (ledMilliamps (triangle, narrow()));
        fastG = 2.0 / 3.0 * g;
        slowG = g / 3.0;
        stageHz.store (sweptHz());
    }

    void setControls (const OpticalControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace OpticalCircuit;
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        const bool feedback = target.intensity >= 2;

        const double targetVolts = driveVolts (target.driveDb);
        for (int n = 0; n < numSamples; ++n)
        {
            inputVolts += smoothing * (targetVolts - inputVolts);
            stepSweep();

            const double hz = sweptHz();
            const double sweptG = tptCoefficient (hz, sampleRate);
            std::array<double, numStages> g;
            for (int i = 0; i < numStages; ++i)
                g[(size_t) i] = (i >= 2 && i < 8) ? sweptG : fixedG;

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];
                const double in = finiteOrZero (data[ch][n]) * inputVolts;
                const double dry = opAmp (bufferGain * s.inputHighPass.process (in, inputHighPass));   // A-4

                std::array<double, numStages + 1> x;     // x[i] is stage i's input; x[10] the last output
                x[0] = dry;
                for (int i = 0; i < 2; ++i)
                    x[(size_t) i + 1] = opAmp (2.0 * s.stages[(size_t) i].plus (x[(size_t) i], g[(size_t) i]) - x[(size_t) i]);

                const double v3 = s.stages[2].plus (x[2], g[2]);
                if (feedback)
                {
                    // y3 = 2.556 v3 - y2 - 0.556 y9, with y9 = A y3 + B through stages 4-9
                    double A = 1.0, B = 0.0;
                    for (size_t i = 3; i < 9; ++i)
                    {
                        const double alpha = LinearStage::alpha (g[i]);
                        A *= alpha;
                        B = alpha * B + s.stages[i].beta (g[i]);
                    }
                    const double c = (2.0 + feedbackGain) * v3 - x[2];
                    x[3] = opAmp ((c - feedbackGain * B) / (1.0 + feedbackGain * A));
                }
                else
                {
                    x[3] = opAmp (2.0 * v3 - x[2]);
                }

                for (size_t i = 3; i < (size_t) numStages; ++i)
                    x[i + 1] = opAmp (2.0 * s.stages[i].plus (x[i], g[i]) - x[i]);

                for (size_t i = 0; i < (size_t) numStages; ++i)
                    s.stages[i].commit (x[i], g[i]);

                // R-12 and R-9: an equal passive mix
                const double out = s.outputHighPass.process (0.5 * (dry + x[numStages]), outputHighPass);
                data[ch][n] = (float) (out / inputVolts);
            }
        }
    }

    //==============================================================================
    // The circuit's laws, also used by the tests

    /** The Speed pot plus R-18: a log pot, wired so the rate rises evenly with the knob. */
    static double speedResistance (double speed)
    {
        using namespace OpticalCircuit;
        return R18 + speedPot * ModulationDsp::audioTaper (1.0 - std::clamp (speed, 0.0, 1.0));
    }

    static double lfoHz (double speed)
    {
        using namespace OpticalCircuit;
        const double half = std::log ((outHigh - thresholdLow) / (outHigh - thresholdHigh));
        return 1.0 / (2.0 * half * speedResistance (speed) * C3);
    }

    /** The LED current for C-3's voltage, in mA, from the solved driver. */
    static double ledMilliamps (double c3Volts, bool narrow)
    {
        const auto& t = driverTable();
        const double position = (c3Volts - DriverTable::lowVolts) / DriverTable::step;
        const int i = std::clamp ((int) std::floor (position), 0, DriverTable::size - 2);
        const double f = std::clamp (position - i, 0.0, 1.0);
        const auto& logs = t.logMilliamps[narrow ? 1 : 0];
        return std::exp (logs[(size_t) i] + f * (logs[(size_t) i + 1] - logs[(size_t) i]));
    }

    /** The LDR's static resistance for an LED current in mA: log-log through the curve's points. */
    static double ldrOhms (double milliamps)
    {
        constexpr std::array<double, 4> ma { 0.01, 0.1, 1.0, 10.0 };
        constexpr std::array<double, 4> ohms { 100e3, 12e3, 1.5e3, 150.0 };
        if (milliamps <= ma[0])
        {
            const double slope = std::log (ohms[0] / ohms[1]) / std::log (ma[1] / ma[0]);
            return std::min (OpticalCircuit::darkOhms, ohms[0] * std::pow (ma[0] / std::max (milliamps, 1e-9), slope));
        }
        for (size_t i = 1; i < ma.size(); ++i)
        {
            if (milliamps <= ma[i])
            {
                const double t = std::log (milliamps / ma[i - 1]) / std::log (ma[i] / ma[i - 1]);
                return ohms[i - 1] * std::pow (ohms[i] / ohms[i - 1], t);
            }
        }
        return ohms.back() * std::pow (ma.back() / milliamps, std::log (ohms[2] / ohms[3]) / std::log (10.0));
    }

    /** A swept stage's corner for an LDR resistance. */
    static double sweptCorner (double ldr)
    {
        using namespace OpticalCircuit;
        return (1.0 / sweptR + 1.0 / ldr) / (2.0 * pi * stageC);
    }

    /** For the tests: stops the LFO with C-3 at a voltage, and the LDRs settled there. */
    void holdLfo (double c3Volts) noexcept
    {
        held = true;
        triangle = c3Volts;
        const double g = 1.0 / ldrOhms (ledMilliamps (triangle, narrow()));
        fastG = 2.0 / 3.0 * g;
        slowG = g / 3.0;
    }

    /** For the tests: moves the held LFO to a voltage, leaving the LDRs to follow at their own pace. */
    void moveHeldLfo (double c3Volts) noexcept { triangle = c3Volts; }

    double getLdrOhms() const noexcept      { return 1.0 / (fastG + slowG); }
    double getTriangleVolts() const noexcept { return triangle; }
    double getStageHz() const noexcept       { return stageHz.load(); }

    /** One sample of the sweep: the LFO drives the LEDs, the LDRs follow, giving the stages' corner. */
    void stepSweep() noexcept
    {
        if (! held)
            stepLfo();
        stepLdr (ledMilliamps (triangle, narrow()));
        stageHz.store (sweptHz());
    }

private:
    bool narrow() const noexcept { return target.intensity == 0 || target.intensity == 2; }
    double sweptHz() const noexcept { return sweptCorner (getLdrOhms()); }

    void stepLfo() noexcept
    {
        using namespace OpticalCircuit;
        const double out = outputHigh ? outHigh : outLow;
        triangle = out + (triangle - out) * std::exp (-period / (speedResistance (target.speed) * C3));
        if (outputHigh && triangle >= thresholdHigh)
            outputHigh = false;
        else if (! outputHigh && triangle <= thresholdLow)
            outputHigh = true;
    }

    /** Two parts: a fast one, two thirds of the conductance, that follows the light within a few
        ms; and a slow one whose resistance, once the light falls, rises at a steady rate. */
    void stepLdr (double milliamps) noexcept
    {
        using namespace OpticalCircuit;
        const double g = 1.0 / ldrOhms (milliamps);
        const double fastTarget = 2.0 / 3.0 * g, slowTarget = g / 3.0;
        fastG += (fastTarget > fastG ? turnOn : fastOff) * (fastTarget - fastG);

        if (slowTarget >= slowG)
            slowG += turnOn * (slowTarget - slowG);
        else
            slowG = std::max (slowTarget, 1.0 / (1.0 / slowG + slowRiseOhmsPerSecond * period));
    }

    //==============================================================================
    struct DriverTable
    {
        static constexpr int size = 257;
        static constexpr double lowVolts = 2.5, highVolts = 6.5, step = (highVolts - lowVolts) / (size - 1);
        std::array<std::array<double, size>, 2> logMilliamps {};
    };

    /** The LED driver's DC solution: node voltages N, base B, M, Q-1's base W and the reference R. */
    static double solveDriver (double baseDrive, bool narrow, std::array<double, 5>& x)
    {
        using namespace OpticalCircuit;
        const double vt = thermalVoltage, is = saturationCurrent, bf = transistorBeta;
        const auto ic = [=] (double vbe) { return is * (std::exp (std::min (vbe, 1.2) / vt) - 1.0); };
        const auto vbeFor = [=] (double i) { return vt * std::log (i / is + 1.0); };
        const double referenceThevenin = supply * R16 / (R17 + R16), referenceR = R17 * R16 / (R17 + R16);
        const double top = trimPot * (1.0 - trimPosition), bottom = trimPot * trimPosition;

        // The Darlington's emitter current for its base voltage (bisection)
        const auto emitter = [=] (double vb)
        {
            double lo = 0.0, hi = 0.2;
            for (int i = 0; i < 80; ++i)
            {
                const double m = 0.5 * (lo + hi);
                const double f = (m > 0.0 ? vbeFor (m / bf) + vbeFor (m) : 0.0) + R39 * m - vb;
                (f > 0.0 ? hi : lo) = m;
            }
            return 0.5 * (lo + hi);
        };

        const auto residuals = [&] (const std::array<double, 5>& v, std::array<double, 5>& f)
        {
            const double vn = v[0], vb = v[1], vm = v[2], vw = v[3], vr = v[4];
            const double ie = emitter (vb), ib = ie / bf / bf, ibw = ic (vw) / bf;
            f[0] = (supply - vn) / R6 + (vm - vn) / R2 - (vn - vb) / R1 - (vn - vw) / (R5 + top) - ic (vw);
            f[1] = (vn - vb) / R1 + (baseDrive - vb) / R7 - ib;
            if (narrow)
            {
                f[1] += (supply - vm) / R3 + (vn - vm) / R2;
                f[2] = vm - vb;
            }
            else
            {
                f[2] = (supply - vm) / R3 - (vm - vn) / R2;
            }
            f[3] = (vn - vw) / (R5 + top) - (vw - vr) / (bottom + R10) - ibw;
            f[4] = (vw - vr) / (bottom + R10) + (referenceThevenin - vr) / referenceR;
            return ie;
        };

        for (int iteration = 0; iteration < 200; ++iteration)
        {
            std::array<double, 5> f {}, fp {};
            residuals (x, f);
            std::array<std::array<double, 6>, 5> m {};
            for (int j = 0; j < 5; ++j)
            {
                auto xp = x;
                xp[(size_t) j] += 1e-7;
                residuals (xp, fp);
                for (int i = 0; i < 5; ++i)
                    m[(size_t) i][(size_t) j] = (fp[(size_t) i] - f[(size_t) i]) / 1e-7;
            }
            for (int i = 0; i < 5; ++i)
                m[(size_t) i][5] = -f[(size_t) i];

            for (int c = 0; c < 5; ++c)
            {
                int p = c;
                for (int r = c + 1; r < 5; ++r)
                    if (std::abs (m[(size_t) r][(size_t) c]) > std::abs (m[(size_t) p][(size_t) c]))
                        p = r;
                std::swap (m[(size_t) c], m[(size_t) p]);
                for (int r = 0; r < 5; ++r)
                {
                    if (r == c)
                        continue;
                    const double k = m[(size_t) r][(size_t) c] / m[(size_t) c][(size_t) c];
                    for (int cc = c; cc < 6; ++cc)
                        m[(size_t) r][(size_t) cc] -= k * m[(size_t) c][(size_t) cc];
                }
            }

            double largest = 0.0;
            std::array<double, 5> dx {};
            for (int i = 0; i < 5; ++i)
            {
                dx[(size_t) i] = m[(size_t) i][5] / m[(size_t) i][(size_t) i];
                largest = std::max (largest, std::abs (dx[(size_t) i]));
            }
            const double lambda = largest < 0.05 ? 1.0 : 0.05 / largest;
            for (int i = 0; i < 5; ++i)
                x[(size_t) i] += lambda * dx[(size_t) i];
            if (largest < 1e-10)
                break;
        }
        std::array<double, 5> f {};
        return residuals (x, f);
    }

    static const DriverTable& driverTable()
    {
        static const DriverTable table = []
        {
            DriverTable t;
            for (int depth = 0; depth < 2; ++depth)
            {
                std::array<double, 5> x { 0.9, 1.1, 0.9, 0.6, 0.44 };
                for (int i = 0; i < DriverTable::size; ++i)
                {
                    const double c3 = DriverTable::lowVolts + i * DriverTable::step;
                    const double ie = solveDriver (c3 - OpticalCircuit::followerVbe, depth == 1, x);
                    t.logMilliamps[(size_t) depth][(size_t) i] = std::log (std::max (1e-9, 1000.0 * ie));
                }
            }
            return t;
        }();
        return table;
    }

    struct ChannelState
    {
        ModulationDsp::HighPassState inputHighPass, outputHighPass;
        std::array<LinearStage, numStages> stages {};
    };

    double sampleRate = 48000.0, period = 1.0 / 48000.0, smoothing = 0.0, turnOn = 0.0, fastOff = 0.0;
    double fixedG = 0.0;
    OpticalControls target;
    double inputVolts = voltsAtFullScale;
    std::vector<ChannelState> channels;
    ModulationDsp::HighPassCoefficients inputHighPass, outputHighPass;
    bool outputHigh = true, held = false;
    double triangle = 0.0, fastG = 0.0, slowG = 0.0;
    RelaxedValue stageHz;
};

//==============================================================================
//==============================================================================
namespace OtaCircuit
{
    constexpr double thermalVoltage = 0.02585;
    constexpr double stageC = 6.8e-9;
    constexpr double inputR = 100e3;
    constexpr double bufferGain = 2.0;                                       // 4.7k / 4.7k
    constexpr double bufferHighPassHz = 1.0 / (2.0 * pi * 470e3 * 0.0068e-6);
    constexpr double outputHighPassHz = 1.0 / (2.0 * pi * 470e3 * 0.1e-6);
    constexpr double dryR = 30e3, wetR = 27e3;

    /** Pin 2's share of the stage's input and output: Rin and 27k against 1k to the bias. */
    constexpr double share (double from, double rin) { return (1.0 / from) / (1.0 / rin + 1.0 / 27e3 + 1.0 / 1e3); }
    constexpr double firstA = share (30e3, 30e3), firstB = share (27e3, 30e3);
    constexpr double otherA = share (27e3, 27e3), otherB = share (27e3, 27e3);

    // Color: stage 4 -> 3.3k -> T (4.7k to ground) -> 27k (+ 270k when off) -> 0.1 uF -> node A
    constexpr double tShare = 4.7e3 / (3.3e3 + 4.7e3), tResistance = 3.3e3 * 4.7e3 / (3.3e3 + 4.7e3);
    constexpr double colorOnR = tResistance + 27e3, colorOffR = colorOnR + 270e3, colorC = 0.1e-6;

    // LFO: the integrator's current through the Rate pot charges 33 uF
    constexpr double integratorC = 33e-6, ratePot = 1e6;
    constexpr double rateSource = 1.957 - 0.6, rateSourceR = 5.87e3;         // 27k/7.5k, less the diode

    // The capacitor drives the Darlington, whose emitter feeds the four OTA bias inputs through
    // 100 ohms: three junctions and the resistor between the ramp and the stages' total current
    constexpr double controlR = 100.0, controlJunctions = 3.0;

    // The Schmitt stage senses that total current, which the Darlington's collector draws from
    // its input, so it turns the ramp round at two currents. Solved from its DC equations by
    // continuation (2N5087s; within 3% for Is 5-20 fA and beta 150-400): Color off puts 22k
    // across the 15k; Color on joins the 1.8k to the 1k
    constexpr double lowOff = 63.7e-6, highOff = 570e-6;
    constexpr double lowOn = 40.8e-6, highOn = 856e-6;

    constexpr Swing buffer { 2.3, 5.0 };                                     // 6 V on a 9 V supply
}

struct OtaControls
{
    double rate = 0.5;          // 0-1, slow to fast
    bool color = false;
    double driveDb = 0.0;
};

class Ota
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace OtaCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        period = 1.0 / sampleRate;
        channels.assign ((size_t) std::max (0, numChannels), {});
        bufferHighPass.set (bufferHighPassHz, sampleRate);
        outputHighPass.set (outputHighPassHz, sampleRate);
        colorG = 2.0 * colorC * sampleRate;
        smoothing = smoothingFor (0.02, sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& c : channels)
            c = {};
        inputVolts = driveVolts (target.driveDb);
        rising = true;
        total = target.color ? OtaCircuit::lowOn : OtaCircuit::lowOff;
        ramp = rampVolts (total);
        stageHz.store (corner (total / 4.0));
    }

    void setControls (const OtaControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace OtaCircuit;
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        const double feedbackR = target.color ? colorOnR : colorOffR;

        const double targetVolts = driveVolts (target.driveDb);
        for (int n = 0; n < numSamples; ++n)
        {
            inputVolts += smoothing * (targetVolts - inputVolts);
            stepSweep();

            Sample k;
            k.bias = total / 4.0;
            const double gm = k.bias / (2.0 * thermalVoltage);
            k.gcFirst = prewarpedConductance (gm * firstB, stageC, sampleRate);
            k.gcOther = prewarpedConductance (gm * otherB, stageC, sampleRate);

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];
                const double in = finiteOrZero (data[ch][n]) * inputVolts;

                // Node A = p + q * V_T, from the input through 100k and the Color branch's capacitor
                const double rr = feedbackR + 1.0 / colorG;
                const double h = colorG * s.colorVc + s.colorI;
                const double denominator = 1.0 / inputR + 1.0 / rr;
                const double p = (in / inputR - h / (colorG * rr)) / denominator;
                const double q = (1.0 / rr) / denominator;

                // The loop: A -> buffer -> four stages -> y4 -> T -> A. Newton on y4
                Chain c;
                double y4 = s.lastY4;
                for (int i = 0; i < 6; ++i)
                {
                    const double a = p + q * tShare * y4;
                    run (s, k, a, c);
                    const double r = y4 - c.y[4];
                    const double dr = 1.0 - c.slope * q * tShare;
                    const double step = r / dr;
                    y4 -= step;
                    if (std::abs (step) < 1e-9)
                        break;
                }

                const double a = p + q * tShare * y4;
                run (s, k, a, c);
                y4 = c.y[4];
                commit (s, k, a, c);

                const double colorI = (tShare * y4 - a - h / colorG) / rr;
                s.colorVc = (colorI + h) / colorG;
                s.colorI = colorI;
                s.lastY4 = y4;

                // The mixer at S: dry through 30k, wet through 27k
                const double mixed = (c.y[0] / dryR + y4 / wetR) / (1.0 / dryR + 1.0 / wetR);
                const double out = s.outputHighPass.process (mixed, outputHighPass);
                data[ch][n] = (float) (out / inputVolts);
            }
        }
    }

    //==============================================================================
    // The circuit's laws, also used by the tests

    /** The integrator's current at a Rate position: a log pot, wired so the rate rises evenly. */
    static double integratorCurrent (double rate)
    {
        using namespace OtaCircuit;
        return rateSource / (rateSourceR + ratePot * ModulationDsp::audioTaper (1.0 - std::clamp (rate, 0.0, 1.0)));
    }

    /** The ramp's swing between the Schmitt stage's two currents. */
    static double swing (bool color)
    {
        using namespace OtaCircuit;
        return color ? rampVolts (highOn) - rampVolts (lowOn) : rampVolts (highOff) - rampVolts (lowOff);
    }

    static double lfoHz (double rate, bool color)
    {
        return integratorCurrent (rate) / (2.0 * swing (color) * OtaCircuit::integratorC);
    }

    /** One stage's control current at a point of the ramp (0 to 1). */
    static double stageCurrent (double position, bool color)
    {
        using namespace OtaCircuit;
        const double low = rampVolts (color ? lowOn : lowOff);
        return totalCurrentFor (low + std::clamp (position, 0.0, 1.0) * swing (color), color ? lowOn : lowOff) / 4.0;
    }

    /** The corner of a 27k stage for a control current. */
    static double corner (double bias)
    {
        using namespace OtaCircuit;
        return bias / (2.0 * thermalVoltage) * otherB / (2.0 * pi * stageC);
    }

    /** For the tests: stops the LFO at a point of its ramp (0 to 1). */
    void holdLfo (double position) noexcept
    {
        held = true;
        ramp = rampVolts (target.color ? OtaCircuit::lowOn : OtaCircuit::lowOff) + std::clamp (position, 0.0, 1.0) * swing (target.color);
    }

    double getRamp() const noexcept    { return ramp; }
    double getStageHz() const noexcept { return stageHz.load(); }

    /** One sample of the sweep: the LFO's ramp sets the stages' control current, so their corner. */
    void stepSweep() noexcept
    {
        if (! held)
            stepLfo();
        total = totalCurrentFor (ramp, total);
        stageHz.store (corner (total / 4.0));
    }

private:
    struct Sample
    {
        double bias = 0.0, gcFirst = 0.0, gcOther = 0.0;
    };

    /** C from the stage's input X to the OTA's output (pin 1), which the Darlington follows. */
    struct Stage
    {
        double vcPrev = 0.0, iPrev = 0.0;

        double solve (double x, double a, double b, double gc, double bias, double& dydx) const noexcept
        {
            const double twoVt = 2.0 * OtaCircuit::thermalVoltage, gm = bias / twoVt;
            double y = (gc * (x + vcPrev) + iPrev - gm * a * x) / (gc + gm * b);
            double t = 0.0;
            for (int i = 0; i < 8; ++i)
            {
                t = std::tanh (-(a * x + b * y) / twoVt);
                const double f = gc * (y - x - vcPrev) - iPrev - bias * t;
                const double df = gc + gm * b * (1.0 - t * t);
                const double step = f / df;
                y -= step;
                if (std::abs (step) < 1e-10)
                    break;
            }
            t = std::tanh (-(a * x + b * y) / twoVt);
            const double sech2 = 1.0 - t * t;
            dydx = (gc - gm * a * sech2) / (gc + gm * b * sech2);
            return y;
        }

        void commit (double x, double y, double gc) noexcept
        {
            const double vc = y - x;
            iPrev = gc * (vc - vcPrev) - iPrev;
            vcPrev = vc;
        }
    };

    struct ChannelState
    {
        ModulationDsp::HighPassState bufferHighPass, outputHighPass;
        std::array<Stage, 4> stages {};
        double colorVc = 0.0, colorI = 0.0, lastY4 = 0.0;
    };

    struct Chain
    {
        double hp = 0.0;
        std::array<double, 5> y {};     // y[0] the buffer, y[1..4] the stages
        double slope = 0.0;             // dy4 / dA
    };

    void run (const ChannelState& s, const Sample& k, double a, Chain& c) const noexcept
    {
        using namespace OtaCircuit;
        const auto& hpState = s.bufferHighPass;
        c.hp = bufferHighPass.b * (a - hpState.x1) + bufferHighPass.a * hpState.y1;
        c.y[0] = buffer (bufferGain * c.hp);
        c.slope = buffer.slope (bufferGain * c.hp) * bufferGain * bufferHighPass.b;

        for (size_t i = 0; i < 4; ++i)
        {
            double d = 0.0;
            c.y[i + 1] = i == 0 ? s.stages[i].solve (c.y[i], firstA, firstB, k.gcFirst, k.bias, d)
                                : s.stages[i].solve (c.y[i], otherA, otherB, k.gcOther, k.bias, d);
            c.slope *= d;
        }
    }

    void commit (ChannelState& s, const Sample& k, double a, const Chain& c) const noexcept
    {
        s.bufferHighPass.process (a, bufferHighPass);
        for (size_t i = 0; i < 4; ++i)
            s.stages[i].commit (c.y[i], c.y[i + 1], i == 0 ? k.gcFirst : k.gcOther);
    }

    /** The integrator's ramp: a constant current, turned round when the stages' total current
        reaches either of the Schmitt stage's currents. */
    void stepLfo() noexcept
    {
        using namespace OtaCircuit;
        const double step = integratorCurrent (target.rate) * period / integratorC;
        ramp += rising ? step : -step;

        const double low = target.color ? lowOn : lowOff, high = target.color ? highOn : highOff;
        if (rising && ramp >= rampVolts (high))
            rising = false;
        else if (! rising && ramp <= rampVolts (low))
            rising = true;
    }

    /** The ramp's voltage for a total current, on a scale whose zero doesn't matter. */
    static double rampVolts (double total)
    {
        using namespace OtaCircuit;
        return controlJunctions * thermalVoltage * std::log (total / 1e-14) + controlR * total;
    }

    /** The total current for the ramp's voltage (Newton, from a guess). */
    static double totalCurrentFor (double volts, double guess)
    {
        using namespace OtaCircuit;
        double i = std::max (guess, 1e-9);
        for (int n = 0; n < 60; ++n)
        {
            const double f = rampVolts (i) - volts;
            const double df = controlJunctions * thermalVoltage / i + controlR;
            const double next = std::max (i - f / df, 0.1 * i);
            if (std::abs (next - i) < 1e-12 * i)
                return next;
            i = next;
        }
        return i;
    }

    double sampleRate = 48000.0, period = 1.0 / 48000.0, smoothing = 0.0, colorG = 0.0;
    OtaControls target;
    double inputVolts = voltsAtFullScale;
    std::vector<ChannelState> channels;
    ModulationDsp::HighPassCoefficients bufferHighPass, outputHighPass;
    bool rising = true, held = false;
    double ramp = 0.0, total = 1e-4;
    RelaxedValue stageHz;
};

/**
    For an editor's picture of the sweep: the swept stages' corner (Hz) over the first `seconds`
    after the model starts at these controls, at `points` evenly spaced times. It runs the
    model's own sweep (stepSweep(), as process() does) on a copy with no audio channels, at a
    low rate, so it's cheap; not for the audio thread (it allocates).
*/
template <typename Model, typename ModelControls>
std::vector<double> previewStageHz (const ModelControls& controls, double seconds, int points)
{
    constexpr double rate = 4000.0;
    std::vector<double> hz ((size_t) std::max (points, 2));
    auto model = std::make_unique<Model>();
    model->setControls (controls);
    model->prepare (rate, 0);
    const double samplesPerPoint = seconds * rate / (double) (hz.size() - 1);
    double done = 0.0;
    for (size_t i = 0; i < hz.size(); ++i)
    {
        for (const double until = (double) i * samplesPerPoint; done < until; done += 1.0)
            model->stepSweep();
        hz[i] = model->getStageHz();
    }
    return hz;
}

} // namespace PhaserDsp
