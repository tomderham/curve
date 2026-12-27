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

#include "TubeCircuit.h"
#include "SaturationDsp.h"

#include <utility>

/**
    The Compressor node's two tube models, each a whole circuit solved by TubeCircuit.

    - VariableMu: a 1950s push-pull leveling amplifier. A remote-cutoff twin triode is turned down by
      the rectified output, through timing capacitors that can charge a second, slow one (Double).
    - TubeOpto: a tube compressor whose photoresistor shunts the signal after the input transformer,
      its light driven by a solid-state sidechain, before a feedback amplifier of four triodes.

    Component designators follow each circuit's documentation; the photoresistor and the output
    stage's imbalance were fitted to recordings of the units. No allocation after prepare().
*/
namespace CompressorDsp
{
using TubeCircuit::Netlist;
using TubeCircuit::RestingPoint;

/** What the two models share: the channels, oversampling, and running equal channels once. */
template <typename Voice>
class TubeModel
{
protected:
    struct Channel
    {
        SaturationDsp::Oversampler<4> four;
        SaturationDsp::Oversampler<2> two;
        Voice voice;
        double fresh[4] {}, late = 0.0;
    };

    /** The circuits run at 4x, or 2x from 88.2 kHz up: about 200 kHz either way, where what they
        alias stays some 90 dB down and their response is within 0.1 dB of a higher rate's. */
    void prepareChannels (int numChannels)
    {
        factor = sampleRate > 64000.0 ? 2 : 4;
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
    }

    void up (Channel& ch, double x) const noexcept
    {
        factor == 4 ? ch.four.up (x, ch.fresh) : ch.two.up (x, ch.fresh);
    }

    double down (Channel& ch) const noexcept
    {
        if (factor == 4)
            return ch.four.down (ch.fresh);
        return std::exchange (ch.late, ch.two.down (ch.fresh));     // 2x's round trip is a sample shorter
    }

    static void resetFilters (Channel& ch) noexcept
    {
        ch.four.reset();
        ch.two.reset();
        ch.late = 0.0;
    }

    /** Whether every channel has had the same input since they were last alike, so that the first can
        stand for them all; a guitar on both sides is common, and the circuits take some work. When
        the inputs part, the others carry on from the first. */
    bool runAsOne (float* const* data, int count, int numSamples) noexcept
    {
        bool same = true;
        for (int c = 1; c < count && same; ++c)
            same = std::equal (data[c], data[c] + numSamples, data[0]);

        if (alike && ! same)
        {
            alike = false;
            for (int c = 1; c < count; ++c)
                channels[(size_t) c] = channels[0];
        }
        sameFor = same ? std::min (sameFor + numSamples, 1 << 28) : 0;
        return alike;
    }

    /** After a block run channel by channel on equal input: whether they have come together again. */
    void joinAgain (float* const* data, int count, int numSamples, int enoughSamples) noexcept
    {
        if (alike || sameFor < enoughSamples)
            return;
        for (int c = 1; c < count; ++c)
        {
            if (! channels[(size_t) c].voice.isNear (channels[0].voice))
                return;
            for (int n = 0; n < numSamples; ++n)
                if (std::abs (data[c][n] - data[0][n]) > 1e-5f)
                    return;
        }
        alike = true;
    }

    static void copyToOthers (float* const* data, int count, int numSamples) noexcept
    {
        for (int c = 1; c < count; ++c)
            std::copy (data[0], data[0] + numSamples, data[c]);
    }

    std::vector<Channel> channels;
    double sampleRate = 48000.0;
    int factor = 4;
    bool alike = true;
    int sameFor = 0;
};

/** The input as the circuits take it: nothing infinite, and no more than 30 dB over full scale. */
inline double tubeInput (float x) noexcept { return std::clamp (SaturationDsp::finiteOrZero (x), -32.0, 32.0); }

//==============================================================================
// Variable-mu model
//==============================================================================
namespace VariableMuCircuit
{
    constexpr double sourceOhms = 600.0, loadOhms = 600.0;

    // The timing: R35 charges C10 (0.5u), R36 lets it go; C11 (1u) joins it, or in Double through R37
    constexpr double C10 = 0.5e-6, C11 = 1e-6, R37 = 10e6, joined = 1e3;
    constexpr std::array<double, 3> R36 { 0.655e6, 1.53e6, 4.7e6 };   // fast, medium, and the drawing's

    // The output stage at full Balance: R41, the 100 ohm trimmer between its cathodes, this far to
    // one end, and the tubes this far apart. The unit recorded is about halfway
    constexpr double R41 = 100.0, fullTrim = 0.3, fullMismatch = 0.24;

    // 0 dBFS at Input 0 dB, as the peak voltage of the 600 ohm source before the input pad
    constexpr double fullScale = 4.5;
    constexpr double outputTrim = 0.02;

    enum Variable { r36, s1, r41a, r41b, numVariables };
    using System = TubeCircuit::System<18, 18, numVariables>;

    struct Built
    {
        Netlist netlist;
        int timing = 0;   // C10 among the elements, then C11
    };

    inline double trimOhms (double share) noexcept { return 0.5 + (R41 - 1.0) * share; }

    /** The circuit, with its output stage balance (0 to 1) of the way to full Balance. */
    inline Built build (double balance)
    {
        Built built;
        auto& n = built.netlist;
        constexpr int ground = 0;

        // T1's primary, after the 20 dB pad; the balanced line drawn single-ended
        n.input = n.node();
        n.supply (n.input, 0.0);
        const int line = n.node(), pad = n.node(), padded = n.node(), winding = n.node(), primary = n.node();
        n.resistor (n.input, line, sourceOhms);
        n.resistor (line, pad, 480.0);
        n.resistor (pad, ground, 120.0);
        n.resistor (pad, padded, 480.0);
        n.resistor (padded, winding, 45.0);
        n.inductor (winding, primary, 3e-3);
        n.core (primary, ground, 12.0, 0.015);

        // Its secondary, centered on the control voltage
        const int secondaryA = n.node(), secondaryB = n.node(), loaded = n.node(), control = n.node();
        n.tap = control;
        n.transformer (secondaryA, secondaryB, primary, ground, 13.1);
        n.resistor (secondaryA, loaded, 3e3);
        n.capacitor (loaded, secondaryB, 60e-12);
        n.resistor (loaded, secondaryB, 200e3);
        const int gridA = n.node(), gridB = n.node();
        n.resistor (loaded, gridA, 1.0);
        n.resistor (gridA, control, 100e3);
        n.resistor (secondaryB, gridB, 1.0);
        n.resistor (gridB, control, 100e3);
        n.capacitor (gridA, ground, 15e-12);
        n.capacitor (gridB, ground, 15e-12);

        // V1, the variable-mu pair
        const int plate1A = n.node(), plate1B = n.node(), cathode1A = n.node(), cathode1B = n.node(), tail = n.node();
        n.triode (plate1A, gridA, cathode1A, TubeCircuit::tube6386);
        n.triode (plate1B, gridB, cathode1B, TubeCircuit::tube6386);
        n.resistor (cathode1A, tail, 130.0);
        n.resistor (cathode1B, tail, 130.0);
        n.resistor (tail, ground, 68.0);
        const int supply = n.node(), supply1 = n.node();
        n.supply (supply, 300.0);
        n.resistor (supply, supply1, 20e3);
        n.capacitor (supply1, ground, 15e-6);
        n.resistor (supply1, plate1A, 10e3);
        n.resistor (supply1, plate1B, 10e3);

        // V2
        const int grid2A = n.node(), grid2B = n.node(), plate2A = n.node(), plate2B = n.node(), cathode2A = n.node(), cathode2B = n.node();
        n.capacitor (plate1A, grid2A, 0.1e-6);
        n.capacitor (plate1B, grid2B, 0.1e-6);
        n.resistor (grid2A, ground, 330e3);
        n.resistor (grid2B, ground, 330e3);
        n.triode (plate2A, grid2A, cathode2A, TubeCircuit::tube12AT7);
        n.triode (plate2B, grid2B, cathode2B, TubeCircuit::tube12AT7);
        n.resistor (cathode2A, ground, 1500.0);
        n.resistor (cathode2B, ground, 1500.0);
        n.resistor (supply, plate2A, 82e3);
        n.resistor (supply, plate2B, 82e3);

        // V3 and V4, the output stage
        const int grid3A = n.node(), grid3B = n.node(), plate3A = n.node(), plate3B = n.node(), screen = n.node(),
                  cathode3A = n.node(), cathode3B = n.node(), wiper = n.node();
        n.capacitor (plate2A, grid3A, 0.02e-6);
        n.capacitor (plate2B, grid3B, 0.02e-6);
        n.resistor (grid3A, ground, 150e3);
        n.resistor (grid3B, ground, 150e3);
        n.beam (plate3A, grid3A, screen, cathode3A, 1.0 - 0.5 * fullMismatch * balance);
        n.beam (plate3B, grid3B, screen, cathode3B, 1.0 + 0.5 * fullMismatch * balance);
        n.resistor (wiper, ground, 150.0);
        n.resistor (supply, screen, 12e3);
        n.capacitor (screen, ground, 10e-6);

        // Feedback, from the plates to the second stage's cathodes
        const int feedbackA = n.node(), feedbackB = n.node();
        n.capacitor (plate3A, feedbackA, 0.1e-6);
        n.resistor (feedbackA, cathode2A, 150e3);
        n.capacitor (plate3B, feedbackB, 0.1e-6);
        n.resistor (feedbackB, cathode2B, 150e3);

        // T2, wound so that the output has the input's polarity, and the output pad
        const int woundA = n.node(), woundB = n.node(), out1 = n.node(), out2 = n.node(), out3 = n.node(), out4 = n.node();
        n.resistor (plate3A, woundA, 530.0);
        n.resistor (plate3B, woundB, 530.0);
        n.capacitor (plate3A, plate3B, 400e-12);
        n.transformer (woundA, supply, ground, out1, 2.12);
        n.transformer (supply, woundB, ground, out1, 2.12);
        n.core (woundA, woundB, 20.0, 0.9);
        n.resistor (out1, out2, 25.0);
        n.inductor (out2, out3, 1.2e-3);
        n.output = n.node();
        n.resistor (out3, ground, 1200.0);
        n.resistor (out3, out4, 540.0);
        n.resistor (out4, ground, 1200.0);
        n.resistor (out4, n.output, 320.0);
        n.resistor (n.output, ground, loadOhms);

        // The rectifier, held off until the plates swing past the 105 V reference's divider
        const int diodeA = n.node(), diodeB = n.node(), anodes = n.node(), bias = n.node(), reference = n.node();
        n.capacitor (plate3A, diodeA, 0.1e-6);
        n.capacitor (plate3B, diodeB, 0.1e-6);
        n.supply (reference, 105.0);
        n.resistor (reference, bias, 75e3);
        n.resistor (bias, ground, 24e3);
        n.resistor (diodeA, bias, 270e3);
        n.resistor (diodeB, bias, 270e3);
        n.diode (anodes, diodeA);
        n.diode (anodes, diodeB);
        n.resistor (anodes, ground, 1e10);
        n.resistor (anodes, control, 56e3);   // R35

        const int slow = n.node();
        built.timing = (int) n.elements.size();
        n.capacitor (control, ground, C10);
        n.capacitor (slow, ground, C11);

        n.variable (control, ground, R36[2]);
        n.variable (slow, control, R37);
        n.variable (cathode3A, wiper, trimOhms (0.5 + fullTrim * balance));
        n.variable (cathode3B, wiper, trimOhms (0.5 - fullTrim * balance));
        n.settle();
        return built;
    }

    /** The circuit at rest across Balance, worked out once. */
    constexpr int restingSteps = 4;
    inline const std::array<RestingPoint, restingSteps + 1>& restingPoints()
    {
        static const auto points = []
        {
            std::array<RestingPoint, restingSteps + 1> p;
            for (int k = 0; k <= restingSteps; ++k)
                p[(size_t) k] = RestingPoint::of (build ((double) k / restingSteps).netlist);
            return p;
        }();
        return points;
    }
}

struct VariableMuControls
{
    double inputDb = 0.0;       // how hard the circuit is driven
    int recovery = 1;           // 0 fast, 1 medium, 2 slow
    bool doubled = true;        // a second, slow time constant
    double balance = 0.0;       // 0 (matched) to 1
    double outputDb = 0.0;
    bool link = true;
};

struct VariableMuVoice
{
    VariableMuCircuit::System::State state;

    bool isNear (const VariableMuVoice& other) const noexcept
    {
        return std::abs (state.out[1] - other.state.out[1]) < 1e-3;
    }
};

class VariableMuModel : private TubeModel<VariableMuVoice>
{
public:
    static constexpr int latency = SaturationDsp::latencySamples;

    void prepare (double newSampleRate, int numChannels)
    {
        using namespace VariableMuCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        smoothing = SaturationDsp::smoothingFor (0.02, sampleRate);
        resting = &restingPoints();
        const auto built = build (0.0);
        timing = built.timing;
        system.tolerance = 1e-2;
        prepareChannels (numChannels);
        system.prepare (built.netlist, sampleRate * factor);
        reset();
    }

    void reset() noexcept
    {
        applyTargets();
        for (auto* s : { &input, &output, &balance, &recoveryLog, &slowLog })
            s->snap();
        applyResistors();

        const double at = balance.current * VariableMuCircuit::restingSteps;
        const int k = std::clamp ((int) at, 0, VariableMuCircuit::restingSteps - 1);
        for (auto& ch : channels)
        {
            resetFilters (ch);
            system.rest (ch.voice.state, (*resting)[(size_t) k], (*resting)[(size_t) k + 1], at - k);
        }
        alike = true;
        sameFor = 0;
        reduction = 0.0;
    }

    void setControls (const VariableMuControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0 || numSamples <= 0)
            return;

        const bool asOne = runAsOne (data, count, numSamples);
        const int running = asOne ? 1 : count;
        const bool joined = target.link && running > 1;
        double lowest = 0.0;

        for (int n = 0; n < numSamples; ++n)
        {
            input.step (smoothing);
            output.step (smoothing);
            for (auto* s : { &balance, &recoveryLog, &slowLog })
                s->step (smoothing);
            if (--untilResistors <= 0)
            {
                untilResistors = resistorInterval;
                if (std::abs (balance.current - applied[0]) + std::abs (recoveryLog.current - applied[1]) + std::abs (slowLog.current - applied[2]) > 1e-5)
                    applyResistors();
            }

            for (int c = 0; c < running; ++c)
                up (channels[(size_t) c], tubeInput (data[c][n]) * input.current);

            for (int k = 0; k < factor; ++k)
            {
                for (int c = 0; c < running; ++c)
                {
                    auto& ch = channels[(size_t) c];
                    ch.fresh[k] = system.step (ch.voice.state, ch.fresh[k]);
                }

                // Linked, the control lines are joined: the capacitors share their charge
                if (joined)
                    for (int e = timing; e < timing + 2; ++e)
                    {
                        double sum = 0.0;
                        for (int c = 0; c < running; ++c)
                            sum += channels[(size_t) c].voice.state.z[e];
                        for (int c = 0; c < running; ++c)
                            channels[(size_t) c].voice.state.z[e] = sum / running;
                    }
            }

            for (int c = 0; c < running; ++c)
            {
                auto& ch = channels[(size_t) c];
                double y = down (ch) * output.current;
                if (! std::isfinite (y))
                {
                    system.rest (ch.voice.state, (*resting)[0], (*resting)[1], 0.0);
                    resetFilters (ch);
                    y = 0.0;
                }
                data[c][n] = (float) y;
                lowest = std::min (lowest, ch.voice.state.out[1]);
            }
        }

        if (asOne)
            copyToOthers (data, count, numSamples);
        else
            joinAgain (data, count, numSamples, (int) (0.5 * sampleRate));
        reduction = reductionFor (lowest);
    }

    double gainReductionDb() const noexcept { return reduction; }

    /** The gain reduction at 1 kHz for a control voltage (0 and down), as the circuit has it. */
    static double reductionFor (double volts) noexcept
    {
        constexpr std::array<double, 2> at[] { { 0.0, 0.0 }, { 1.0, 1.71 }, { 2.0, 3.35 }, { 3.0, 4.75 }, { 4.0, 6.1 }, { 6.0, 8.3 }, { 8.5, 10.3 },
                                                { 12.0, 12.4 }, { 16.0, 14.3 }, { 22.0, 16.6 }, { 30.0, 18.5 }, { 40.0, 20.6 }, { 55.0, 23.5 },
                                                { 70.0, 26.8 }, { 85.0, 33.0 } };
        const double v = std::max (0.0, -volts);
        for (size_t k = 1; k < std::size (at); ++k)
            if (v <= at[k][0])
                return at[k - 1][1] + (at[k][1] - at[k - 1][1]) * (v - at[k - 1][0]) / (at[k][0] - at[k - 1][0]);
        return at[std::size (at) - 1][1];
    }

    /** For the tests: the control voltage, and the samples the solver gave up on. */
    double controlVolts (int channel) const noexcept { return channels[(size_t) channel].voice.state.out[1]; }
    long unsettled() const noexcept
    {
        long sum = 0;
        for (const auto& ch : channels)
            sum += ch.voice.state.unsettled;
        return sum;
    }

private:
    static constexpr int resistorInterval = 4;

    void applyTargets() noexcept
    {
        using namespace VariableMuCircuit;
        input.target = fullScale * SaturationDsp::gainFor (target.inputDb);
        output.target = outputTrim * SaturationDsp::gainFor (target.outputDb);
        balance.target = std::clamp (target.balance, 0.0, 1.0);
        recoveryLog.target = std::log (R36[(size_t) std::clamp (target.recovery, 0, 2)]);
        slowLog.target = std::log (target.doubled ? R37 : VariableMuCircuit::joined);
    }

    void applyResistors() noexcept
    {
        using namespace VariableMuCircuit;
        const double b = balance.current;
        const double ohms[numVariables] { std::exp (recoveryLog.current), std::exp (slowLog.current),
                                          trimOhms (0.5 + fullTrim * b), trimOhms (0.5 - fullTrim * b) };
        system.setResistors (ohms);
        system.setBeamScale (0, 1.0 - 0.5 * fullMismatch * b);
        system.setBeamScale (1, 1.0 + 0.5 * fullMismatch * b);
        for (auto& ch : channels)
            ch.voice.state.refresh = true;
        applied = { balance.current, recoveryLog.current, slowLog.current };
        untilResistors = resistorInterval;
    }

    VariableMuControls target;
    SaturationDsp::Smoothed input, output, balance, recoveryLog, slowLog;
    std::array<double, 3> applied {};
    VariableMuCircuit::System system;
    const std::array<RestingPoint, VariableMuCircuit::restingSteps + 1>* resting = nullptr;
    int timing = 0, untilResistors = 0;
    double smoothing = 0.0, reduction = 0.0;
};

//==============================================================================
// Tube Opto model
//==============================================================================
namespace TubeOptoCircuit
{
    constexpr double fullScale = 8.7016;       // 0 dBFS = +18 dBu, peak volts
    constexpr double fullGainDb = 29.46;       // the Gain pot all the way up
    constexpr double thresholdVolts = 0.00216; // the Threshold wiper for a threshold of 0 dBFS

    // The photoresistor, from recordings: its conductance over the sidechain's volts, a curve that eases
    // above about 13 dB of reduction, and its speed at 0.25 V, higher with more light. A part of it
    // answers quickly, the rest more slowly
    constexpr double cellOhms = 15.4e3, darkOhms = 10e6, reference = 0.25, gamma = 1.407, gammaTop = 1.1, kneeVolts = 0.4,
                     attackSeconds = 2.93e-3, releaseSeconds = 19.3e-3, speed = 0.686, floorVolts = 0.005,
                     quickShare = 0.654, quickSeconds = 1.8e-3;

    // The sidechain: C3 10u charged through P4 and let go through P5, each 500k
    constexpr double C3 = 10e-6, attackPot = 500e3, releasePot = 500e3, rail = 13.5, drop = 0.65;

    // What the cell shunts: the input divider and the ratio control before it, the Gain pot after
    constexpr double ahead = 50.6e3, ratioPot = 10e3, gainPot = 100e3;

    enum Variable { p2, gainAbove, gainBelow, numVariables };
    using System = TubeCircuit::System<16, 11, numVariables>;

    inline Netlist build()
    {
        Netlist n;
        constexpr int ground = 0;

        // TR1 and the input divider
        n.input = n.node();
        n.supply (n.input, 0.0);
        const int primary = n.node(), leak = n.node(), core = n.node(), secondary = n.node(), loaded = n.node();
        n.resistor (n.input, primary, 50.0);
        n.resistor (primary, leak, 40.0);
        n.inductor (leak, core, 1e-3);
        n.core (core, ground, 2.5, 0.06);
        n.transformer (secondary, ground, core, ground, 8.8);
        n.resistor (secondary, loaded, 2500.0);
        n.capacitor (loaded, ground, 600e-12);
        n.resistor (loaded, ground, 68.1e3);
        const int divided = n.node(), cell = n.node(), wiper = n.node();
        n.tap = divided;
        n.resistor (loaded, divided, 100e3);
        n.resistor (divided, ground, 100e3);
        n.resistor (wiper, ground, 1e6);
        n.capacitor (wiper, ground, 100e-12);   // V1A's Miller capacitance
        n.cell (cell, ground, 1.0 / darkOhms);
        const int supply1 = n.node(), supply2 = n.node();
        n.supply (supply1, 240.0);
        n.supply (supply2, 270.0);

        // V1A, with the feedback winding at the foot of its cathode
        const int plate1 = n.node(), cathode1 = n.node(), foot = n.node(), feedback = n.node(), third = n.node();
        n.triode (plate1, wiper, cathode1, TubeCircuit::tube12AX7);
        n.resistor (supply1, plate1, 200e3);
        n.resistor (cathode1, foot, 2.26e3);
        n.capacitor (cathode1, foot, 10e-6);
        n.resistor (foot, feedback, 470.0 * 0.54);
        n.resistor (feedback, ground, 470.0 * 0.46);
        n.resistor (third, feedback, 1e3);

        // V1B, the phase splitter
        const int grid2 = n.node(), damping = n.node(), junction = n.node(), plate2 = n.node(), cathode2 = n.node();
        n.capacitor (plate1, grid2, 22e-9);
        n.capacitor (grid2, damping, 100e-12);
        n.resistor (damping, ground, 47.5e3);
        n.triode (plate2, grid2, cathode2, TubeCircuit::tube12AX7);
        n.resistor (supply1, plate2, 100e3);
        n.resistor (cathode2, junction, 2.61e3);
        n.resistor (junction, ground, 100e3);
        n.resistor (grid2, junction, 1e6);
        n.capacitor (plate2, grid2, 1.7e-12);

        // V2, push-pull
        const int grid3 = n.node(), grid4 = n.node(), bias = n.node(), plate3 = n.node(), plate4 = n.node(), cathode3 = n.node(), cathode4 = n.node();
        n.capacitor (cathode2, grid3, 0.33e-6);
        n.capacitor (plate2, grid4, 0.33e-6);
        n.resistor (supply1, bias, 475e3);
        n.resistor (bias, ground, 51.1e3);
        n.resistor (grid3, bias, 1e6);
        n.resistor (grid4, bias, 1e6);
        n.triode (plate3, grid3, cathode3, TubeCircuit::tube12AU7);
        n.triode (plate4, grid4, cathode4, TubeCircuit::tube12AU7);
        n.resistor (cathode3, ground, 4.7e3);
        n.capacitor (cathode3, ground, 47e-6);
        n.resistor (cathode4, ground, 4.7e3);
        n.capacitor (cathode4, ground, 47e-6);
        n.capacitor (plate3, grid3, 1.6e-12);
        n.capacitor (plate4, grid4, 1.6e-12);

        // TR2, whose third winding is the feedback
        const int woundA = n.node(), woundB = n.node(), out1 = n.node(), out2 = n.node(), zobel = n.node();
        n.output = n.node();
        n.resistor (plate3, woundA, 350.0);
        n.resistor (plate4, woundB, 350.0);
        n.capacitor (plate3, plate4, 300e-12);
        n.transformer (woundA, supply2, out1, ground, 2.0);
        n.transformer (supply2, woundB, out1, ground, 2.0);
        n.transformer (third, ground, out1, ground, 0.4);
        n.core (woundA, woundB, 400.0, 0.8);
        n.resistor (out1, out2, 20.0);
        n.inductor (out2, n.output, 1e-3);
        n.resistor (n.output, zobel, 1e3);
        n.capacitor (zobel, ground, 3.3e-9);
        n.resistor (n.output, ground, 600.0);

        n.variable (divided, cell, 1.0);
        n.variable (cell, wiper, gainPot * 0.5);
        n.variable (wiper, ground, gainPot * 0.5);
        n.settle();
        return n;
    }

    inline const RestingPoint& restingPoint()
    {
        static const auto point = RestingPoint::of (build());
        return point;
    }

    /** The photoresistor's conductance for the volts it is lit with. */
    inline double conductanceFor (double volts) noexcept
    {
        const double v = std::max (volts, 0.0), eased = v / kneeVolts, e4 = eased * eased * eased * eased;
        return 1.0 / darkOhms + std::pow (v / reference, gamma) * std::pow (1.0 + e4, 0.25 * (gammaTop - gamma)) / cellOhms;
    }

    /** Both from tables: the conductance, and how much faster than at the reference the cell is. The
        voltage's square root spreads the curve's quick start over more of the table. */
    struct CellTables
    {
        TubeCircuit::Table conductance { 0.0, 4.0, 2048, [] (double root, double& slope)
        {
            const double e = 1e-5;
            slope = (conductanceFor ((root + e) * (root + e)) - conductanceFor (std::pow (std::max (0.0, root - e), 2.0))) / (root > e ? 2.0 * e : e);
            return conductanceFor (root * root);
        } };
        TubeCircuit::Table quickness { 0.0, 4.0, 2048, [] (double root, double& slope)
        {
            const double low = std::sqrt (floorVolts), r = std::max (root, low), y = std::pow (r * r / reference, speed);
            slope = root > low ? 2.0 * speed * y / r : 0.0;
            return y;
        } };

        static const CellTables& get() { static const CellTables tables; return tables; }
    };
}

struct TubeOptoControls
{
    enum Timing { fixed, manual, both };

    double thresholdDb = -38.0;   // a steady tone at this peak level is turned down 1 dB
    double ratio = 4.0;           // 2 to 10
    int timing = fixed;           // both: whichever of the two asks for more
    double attack = 0.3, release = 0.3;   // 0-1: the pots
    double gainDb = 4.0;          // 0: as loud as it came, with no reduction
    bool link = true;
};

struct TubeOptoVoice
{
    TubeOptoCircuit::System::State state;
    // The sidechain: C1's filter, the rectifier, C3, the control voltage, and the two parts of the light
    double filtered = 0.0, before = 0.0, rectified = 0.0, held = -0.03, control = 0.0, slow = 0.0, quick = 0.0, node = 0.0, drive = 0.0;

    double light() const noexcept { return slow + TubeOptoCircuit::quickShare * (quick - slow); }

    bool isNear (const TubeOptoVoice& other) const noexcept
    {
        return std::abs (light() - other.light()) < 1e-4 && std::abs (held - other.held) < 1e-4;
    }
};

class TubeOptoModel : private TubeModel<TubeOptoVoice>
{
public:
    static constexpr int latency = SaturationDsp::latencySamples;

    void prepare (double newSampleRate, int numChannels)
    {
        using namespace TubeOptoCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        smoothing = SaturationDsp::smoothingFor (0.02, sampleRate);
        prepareChannels (numChannels);
        step = 1.0 / (sampleRate * factor);
        const auto coefficient = [this] (double seconds) { return 1.0 - std::exp (-step / seconds); };
        bufferK = coefficient (4.75e-6);
        rectifierK = coefficient (2e-6);
        controlK = coefficient (16.7e-6);
        attackK = coefficient (attackSeconds);
        releaseK = coefficient (releaseSeconds);
        quickK = coefficient (quickSeconds);
        tables = &CellTables::get();
        resting = &restingPoint();
        system.tolerance = 1e-3;
        system.prepare (build(), sampleRate * factor);
        reset();
    }

    void reset() noexcept
    {
        applyTargets();
        for (auto* s : { &threshold, &ratio, &gain, &attack, &release })
            s->snap();
        applyResistors();
        for (auto& ch : channels)
        {
            resetFilters (ch);
            restVoice (ch.voice);
        }
        alike = true;
        sameFor = 0;
        reduction = 0.0;
    }

    void setControls (const TubeOptoControls& c) noexcept { target = c; }

    /** The Ratio pot (0 to 1) for a ratio: 2:1 at one end, 10:1 at the other, 6:1 just under halfway. */
    static double ratioPosition (double r) noexcept { return std::pow (std::clamp ((r - 2.0) / 8.0, 0.0, 1.0), 1.108); }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace TubeOptoCircuit;
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0 || numSamples <= 0)
            return;

        const bool asOne = runAsOne (data, count, numSamples);
        const int running = asOne ? 1 : count;
        const bool joined = target.link && running > 1;
        double brightest = 0.0;

        for (int n = 0; n < numSamples; ++n)
        {
            for (auto* s : { &threshold, &ratio, &gain, &attack, &release })
                s->step (smoothing);
            if (--untilResistors <= 0)
            {
                untilResistors = resistorInterval;
                if (std::abs (gain.current - applied[0]) + std::abs (ratio.current - applied[1]) > 1e-5)
                    applyResistors();
            }

            for (int c = 0; c < running; ++c)
                up (channels[(size_t) c], tubeInput (data[c][n]) * fullScale);

            for (int k = 0; k < factor; ++k)
            {
                double most = 0.0;
                for (int c = 0; c < running; ++c)
                {
                    auto& v = channels[(size_t) c].voice;
                    detect (v);
                    most = std::max (most, v.drive);
                }
                for (int c = 0; c < running; ++c)
                {
                    auto& ch = channels[(size_t) c];
                    lightCell (ch.voice, joined ? most : ch.voice.drive);
                    ch.fresh[k] = system.step (ch.voice.state, ch.fresh[k]);
                }
            }

            for (int c = 0; c < running; ++c)
            {
                auto& ch = channels[(size_t) c];
                double y = down (ch) / fullScale;
                if (! std::isfinite (y))
                {
                    restVoice (ch.voice);
                    resetFilters (ch);
                    y = 0.0;
                }
                data[c][n] = (float) y;
                brightest = std::max (brightest, ch.voice.state.cell);
            }
        }

        if (asOne)
            copyToOthers (data, count, numSamples);
        else
            joinAgain (data, count, numSamples, (int) (0.5 * sampleRate));

        const double before = ahead + ratioPot * ratio.current, seen = before * gainPot / (before + gainPot);
        reduction = std::max (0.0, SaturationDsp::finiteOrZero ((float) (20.0 * std::log10 (1.0 + std::max (0.0, brightest - 1.0 / darkOhms) * seen))));
    }

    double gainReductionDb() const noexcept { return reduction; }

    /** For the tests: the samples the solver gave up on. */
    long unsettled() const noexcept
    {
        long sum = 0;
        for (const auto& ch : channels)
            sum += ch.voice.state.unsettled;
        return sum;
    }

private:
    static constexpr int resistorInterval = 2;

    void restVoice (TubeOptoVoice& v) const noexcept
    {
        v = {};
        system.rest (v.state, *resting, *resting, 0.0);
        v.state.cell = 1.0 / TubeOptoCircuit::darkOhms;
    }

    void applyTargets() noexcept
    {
        threshold.target = TubeOptoCircuit::thresholdVolts * SaturationDsp::gainFor (-target.thresholdDb);
        ratio.target = ratioPosition (target.ratio);
        gain.target = target.gainDb;
        attack.target = std::clamp (target.attack, 0.0, 1.0);
        release.target = std::clamp (target.release, 0.0, 1.0);
    }

    void applyResistors() noexcept
    {
        using namespace TubeOptoCircuit;
        const double wiper = std::clamp (SaturationDsp::gainFor (gain.current - fullGainDb), 1e-4, 1.0);
        const double ohms[numVariables] { ratioPot * ratio.current + 1.0, gainPot * (1.0 - wiper) + 1.0, gainPot * wiper };
        system.setResistors (ohms);
        for (auto& ch : channels)
            ch.voice.state.refresh = true;
        applied = { gain.current, ratio.current };
        untilResistors = resistorInterval;
    }

    /** The sidechain, from the input divider to the voltage that lights the cell. */
    void detect (TubeOptoVoice& v) const noexcept
    {
        using namespace TubeOptoCircuit;
        const double in = v.state.out[1] * threshold.current;
        v.filtered += bufferK * (in - v.filtered);
        const double buffered = std::clamp (in + v.filtered, -rail, rail), jump = buffered - v.before;

        // The full-wave rectifier: |x|'s average since the last sample, so that its corners alias less
        const double whole = std::abs (jump) > 1e-7 ? 0.5 * (buffered * std::abs (buffered) - v.before * std::abs (v.before)) / jump
                                                    : std::abs (buffered);
        v.before = buffered;
        v.rectified += rectifierK * (whole - 0.03 - v.rectified);

        v.drive = 0.0;
        if (target.timing != TubeOptoControls::fixed)
        {
            // C3 is charged and let go by a comparator that swings to its rails, so by nearly
            // constant currents
            if (v.rectified > v.held)
            {
                const double charge = std::clamp ((rail - drop - v.held) / (274.0 + attackPot * attack.current), 0.0, 0.02);
                v.held = std::min (v.rectified, v.held + step / C3 * charge);
            }
            else
            {
                v.held = std::max (v.rectified, v.held - step / C3 * releaseCurrent (v));
            }
            v.drive = std::max (v.drive, v.held);
        }
        else
        {
            v.held = std::max (v.rectified, 0.0);   // ready for Manual
        }
        if (target.timing != TubeOptoControls::manual)
            v.drive = std::max (v.drive, v.rectified);
    }

    /** What the release network draws from C3, through a transistor's junction. */
    double releaseCurrent (TubeOptoVoice& v) const noexcept
    {
        using namespace TubeOptoCircuit;
        const double r9 = 47.5e3 + releasePot * release.current, r10 = 624e3, conductance = 1.0 / r10 + 1.0 / r9;
        const double open = (15.0 / r10 - rail / r9) / conductance;
        if (v.held <= open)
            return 0.0;
        const double all = v.held - open;
        double u = std::min (v.node, 0.8);
        for (int n = 0; n < 12; ++n)
        {
            const double x = 2.52e-9 * std::exp (u / 0.0453), error = x - 2.52e-9 - (all - u) * conductance;
            const double d = error / (x / 0.0453 + conductance);
            u -= std::clamp (d, -0.1, 0.1);
            if (std::abs (d) < 1e-7)
                break;
        }
        v.node = u;
        return (all - u) * conductance;
    }

    void lightCell (TubeOptoVoice& v, double drive) const noexcept
    {
        using namespace TubeOptoCircuit;
        v.control += controlK * (drive - v.control);
        double unused = 0.0;
        const double fast = tables->quickness (std::sqrt (std::max (v.slow, 0.0)), unused);
        v.slow += std::min (1.0, fast * (v.control > v.slow ? attackK : releaseK)) * (v.control - v.slow);
        v.quick += std::min (1.0, fast * quickK) * (v.control - v.quick);
        v.state.cell = tables->conductance (std::sqrt (std::max (v.light(), 0.0)), unused);
    }

    TubeOptoControls target;
    SaturationDsp::Smoothed threshold, ratio, gain, attack, release;
    std::array<double, 2> applied {};
    TubeOptoCircuit::System system;
    const RestingPoint* resting = nullptr;
    const TubeOptoCircuit::CellTables* tables = nullptr;
    int untilResistors = 0;
    double step = 1.0 / 384000.0, smoothing = 0.0, reduction = 0.0;
    double bufferK = 0.0, rectifierK = 0.0, controlK = 0.0, attackK = 0.0, releaseK = 0.0, quickK = 0.0;
};
}
