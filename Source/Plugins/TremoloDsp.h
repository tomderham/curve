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
#include "SaturationDsp.h"

//==============================================================================
/**
    The Tremolo node's processing: classic tremolo circuits, component by component, in volts.

    - Vca: a 1990s tremolo pedal. A relaxation LFO (Schmitt trigger and integrator), a Wave stage
      that amplifies the triangle into the op-amp's rails, a Depth pot, an RC filter on the control
      voltage, and a linear-control VCA.

    Each channel has its own audio path; one LFO drives them all. No latency, no allocation after
    prepare().
*/
namespace TremoloDsp
{
constexpr double pi = 3.14159265358979323846;

/** Whether a setting has moved, beyond rounding. */
inline bool changed (double a, double b) noexcept { return std::abs (a - b) > 1e-12 * std::max (std::abs (a), std::abs (b)); }

/** A value the audio thread writes and the editor reads. */
struct RelaxedValue
{
    std::atomic<double> value { 0.0 };
    void store (double v) noexcept { value.store (v, std::memory_order_relaxed); }
    double load() const noexcept   { return value.load (std::memory_order_relaxed); }
};

/** An op-amp output that runs out of swing: linear up to 85% of its limit, then a smooth knee
    into it. Limits are measured from the bias, upward and downward. */
struct Swing
{
    double up = 3.5, down = 3.5;

    double operator() (double v) const noexcept
    {
        const double limit = v >= 0.0 ? up : down;
        const double knee = 0.85 * limit, a = std::abs (v);
        if (a <= knee)
            return v;
        const double span = limit - knee;
        return std::copysign (knee + span * std::tanh ((a - knee) / span), v);
    }
};

//==============================================================================
/** Tempo sync: the LFO's rate from a note division, and its phase from the song position. */
struct SyncDivision
{
    const char* name;
    double quarterNotes;    // one LFO cycle, in quarter notes
};

inline const std::array<SyncDivision, 12>& syncDivisions()
{
    static const std::array<SyncDivision, 12> divisions { {
        { "1/1", 4.0 }, { "1/2", 2.0 }, { "1/4.", 1.5 }, { "1/4", 1.0 }, { "1/4T", 2.0 / 3.0 }, { "1/8.", 0.75 },
        { "1/8", 0.5 }, { "1/8T", 1.0 / 3.0 }, { "1/16.", 0.375 }, { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 },
    } };
    return divisions;
}

/** A division's rate at a tempo. */
inline double syncHz (int division, double bpm) noexcept
{
    const auto& d = syncDivisions()[(size_t) std::clamp (division, 0, (int) syncDivisions().size() - 1)];
    return bpm / 60.0 / d.quarterNotes;
}

/** Where in its cycle the LFO should be at a song position (in quarter notes), from 0 to 1. */
inline double syncPhase (int division, double ppq) noexcept
{
    const auto& d = syncDivisions()[(size_t) std::clamp (division, 0, (int) syncDivisions().size() - 1)];
    const double cycles = ppq / d.quarterNotes;
    return cycles - std::floor (cycles);
}

//==============================================================================
/** The pedal's knobs, 0 to 1, and Sync's rate (0: off, the Rate knob sets it). */
struct VcaControls
{
    double rate = 0.5, wave = 0.5, depth = 0.5;
    double syncHz = 0.0;
};

/**
    A 1990s tremolo pedal built around a linear-control VCA (see the model doc for the readings).

    - LFO: IC4b, a Schmitt trigger whose + input sums R36 (from 9 V), R45 (to ground), R37 (its own
      output) and R29 (the integrator's output), against the 4.5 V reference. IC4a integrates the
      Rate wiper's voltage through R31 into C20 + C21 (back to back, 0.5 uF). Rate (VR2 100kB) is
      a divider of the Schmitt's output, with R20 on the reference side. R36/R45 centre the
      triangle 1.03 V above the reference, so the square the Wave stage makes is on for 71% of
      the cycle.
    - Wave: IC3a, gain -(R21 + VR1)/R38, 1.2 to 11.2 (VR1 100kA as a variable resistor), clipping at
      its rails, then IC3b, gain -R27/R19 about 4.9 V (R32 from 5.5 V, R28 to 4.5 V).
    - Depth: VR3 100kB from 5.5 V to IC3b's output; the wiper drives R8 into C4, with R10 to 4.5 V.
      That RC (9-11 ms) rounds the square's edges, and at fast rates keeps it from muting fully.
    - VCA (IC1b): current in through R9, out into IC2a's R12, gain (R12/R9)/2 per volt between the
      control pin and COM (4.5 V), off below 0 V. Exact: the datasheet's distortion is far below
      the pedal's playing levels.
    - Output: C1 into R2 || R5 || (R3 || Q2's input), a high-pass at 86 Hz.
*/
class Vca
{
public:
    // Supplies and the op-amps' swing (1 V from each rail, from the datasheet's +-14 V on +-15 V)
    static constexpr double supply = 9.0, supply55 = 5.5, reference = 4.5;
    static constexpr double outputHigh = 8.0, outputLow = 1.0;

    // LFO
    static constexpr double R36 = 330e3, R45 = 100e3, R37 = 47e3, R29 = 33e3;
    static constexpr double R31 = 56e3, R20 = 10e3, ratePot = 100e3, integratorC = 0.5e-6;

    // Wave and Depth
    static constexpr double R38 = 10e3, R21 = 12e3, wavePot = 100e3;
    static constexpr double R19 = 10e3, R27 = 1.5e3, R32 = 15e3, R28 = 10e3;
    static constexpr double depthPot = 100e3, R8 = 100e3, C4 = 0.1e-6, R10 = 1e6;

    // VCA and output
    static constexpr double R9 = 10e3, R12 = 22e3;
    static constexpr double C1 = 27e-9, R2 = 100e3, R5 = 1e6, R3 = 330e3;
    static constexpr double q2Beta = 300.0, R6 = 10e3, R4 = 100e3;

    /** The triangle's turning points, in volts: where IC4b's + input crosses the reference. */
    struct Thresholds { double low, high; };

    static Thresholds thresholds() noexcept
    {
        const double g = 1.0 / R36 + 1.0 / R45 + 1.0 / R37 + 1.0 / R29;
        const double k = reference * g - supply / R36;
        return { R29 * (k - outputHigh / R37), R29 * (k - outputLow / R37) };
    }

    /** The integrator's charging current, in amps, at a Rate setting. */
    static double rampCurrent (double rate) noexcept
    {
        const double a = std::clamp (rate, 0.0, 1.0);    // B taper: linear
        const double toReference = R20 + a * ratePot, toOutput = (1.0 - a) * ratePot;
        const double v = (outputHigh - reference) * toReference / (toReference + toOutput);
        const double r = toReference * toOutput / (toReference + toOutput);
        return v / (R31 + r);
    }

    /** The LFO's rate for a charging current. */
    static double hzForCurrent (double current) noexcept
    {
        const auto t = thresholds();
        return current / (2.0 * integratorC * (t.high - t.low));
    }

    static double lfoHz (double rate) noexcept { return hzForCurrent (rampCurrent (rate)); }
    static double minHz() noexcept { return lfoHz (0.0); }
    static double maxHz() noexcept { return lfoHz (1.0); }

    /** IC3a's gain at a Wave setting (VR1 is an A taper). */
    static double waveGain (double wave) noexcept
    {
        return (R21 + wavePot * ModulationDsp::audioTaper (wave)) / R38;
    }

    /** The VCA's gain per volt on its control pin. */
    static constexpr double vcaGainPerVolt = R12 / R9 / 2.0;

    /** The output coupling's high-pass corner. */
    static double outputHighPassHz() noexcept
    {
        const double q2Input = q2Beta * (R6 * R4 / (R6 + R4));
        const double load = 1.0 / (1.0 / R2 + 1.0 / R5 + 1.0 / R3 + 1.0 / q2Input);
        return 1.0 / (2.0 * pi * C1 * load);
    }

    //==============================================================================
    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        highPass.set (outputHighPassHz(), sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), {});
        reset();
    }

    void setControls (const VcaControls& c) noexcept { controls = c; }

    /** The LFO at the start of its cycle (the triangle's top, the gain at its highest), and the
        control voltage settled there. */
    void reset() noexcept
    {
        setPhase (0.0);
        controlVolts = settledControl (waveOutput());
        for (auto& ch : channels)
            ch.highPass.reset();
    }

    /** Where the LFO is in its cycle, 0 to 1: 0 at the triangle's top, 0.5 at its bottom. */
    double getPhase() const noexcept
    {
        const auto t = thresholds();
        const double along = (t.high - triangle) / (t.high - t.low);
        return std::clamp (falling ? 0.5 * along : 1.0 - 0.5 * along, 0.0, 1.0);
    }

    void setPhase (double phase) noexcept
    {
        const auto t = thresholds();
        phase -= std::floor (phase);
        falling = phase < 0.5;
        triangle = falling ? t.high - 2.0 * phase * (t.high - t.low)
                           : t.low + 2.0 * (phase - 0.5) * (t.high - t.low);
    }

    /** Whether Sync's rate is one the Rate knob can reach (otherwise the rate is held at the end
        of its range, and the phase isn't locked to the song). */
    bool syncInRange() const noexcept
    {
        return controls.syncHz > 0.0 && controls.syncHz >= minHz() * 0.999 && controls.syncHz <= maxHz() * 1.001;
    }

    /** The LFO's rate now, in Hz. */
    double currentHz() const noexcept { return hzForCurrent (current()); }

    /** The VCA's gain now, for the editor. */
    double getGain() const noexcept { return shownGain.load(); }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        if (numSamples <= 0)
            return;
        const int count = std::min (numChannels, (int) channels.size());
        const double step = current() / integratorC / sampleRate;   // volts per sample
        const auto t = thresholds();
        const double gain = waveGain (controls.wave);
        const double depth = std::clamp (controls.depth, 0.0, 1.0);
        const double wiperResistance = depthPot * depth * (1.0 - depth);
        const double g1 = 1.0 / (R8 + wiperResistance), g2 = 1.0 / R10;
        const double settle = 1.0 - std::exp (-(g1 + g2) / (C4 * sampleRate));

        double vcaGain = 0.0;
        for (int n = 0; n < numSamples; ++n)
        {
            // The triangle, turning exactly at the thresholds
            if (falling)
            {
                triangle -= step;
                if (triangle <= t.low)
                {
                    triangle = t.low + (t.low - triangle);
                    falling = false;
                }
            }
            else
            {
                triangle += step;
                if (triangle >= t.high)
                {
                    triangle = t.high - (triangle - t.high);
                    falling = true;
                }
            }

            const double wiper = depthWiper (waveOutput (gain), depth);
            const double target = (g1 * wiper + g2 * reference) / (g1 + g2);
            controlVolts += settle * (target - controlVolts);
            vcaGain = vcaGainPerVolt * std::max (0.0, controlVolts - reference);

            for (int ch = 0; ch < count; ++ch)
            {
                auto& state = channels[(size_t) ch];
                const double in = std::isfinite (data[ch][n]) ? data[ch][n] : 0.0;
                const double y = state.highPass.process (vcaGain * in, highPass);
                data[ch][n] = (float) y;
            }
        }

        shownGain.store (vcaGain);
    }

private:
    struct Channel
    {
        ModulationDsp::HighPassState highPass;
    };

    /** The integrator's current: from the Rate knob, or from Sync held to the knob's range. */
    double current() const noexcept
    {
        if (controls.syncHz > 0.0)
        {
            const auto t = thresholds();
            const double wanted = controls.syncHz * 2.0 * integratorC * (t.high - t.low);
            return std::clamp (wanted, rampCurrent (0.0), rampCurrent (1.0));
        }
        return rampCurrent (controls.rate);
    }

    /** IC3b's output for the triangle now. */
    double waveOutput (double gain) const noexcept
    {
        const Swing swing { outputHigh - reference, reference - outputLow };
        const double ic3a = reference + swing (-gain * (triangle - reference));
        const double plus = reference + (supply55 - reference) * R28 / (R32 + R28);
        return plus + R27 / R19 * (plus - ic3a);
    }

    double waveOutput() const noexcept { return waveOutput (waveGain (controls.wave)); }

    /** Depth's wiper, from 5.5 V (pin 1) to IC3b's output (pin 3). */
    static double depthWiper (double ic3b, double depth) noexcept
    {
        return supply55 + depth * (ic3b - supply55);
    }

    /** C4's voltage once settled with IC3b at a voltage. */
    double settledControl (double ic3b) const noexcept
    {
        const double depth = std::clamp (controls.depth, 0.0, 1.0);
        const double g1 = 1.0 / (R8 + depthPot * depth * (1.0 - depth)), g2 = 1.0 / R10;
        return (g1 * depthWiper (ic3b, depth) + g2 * reference) / (g1 + g2);
    }

    VcaControls controls;
    double sampleRate = 48000.0;
    double triangle = 0.0;
    bool falling = true;
    double controlVolts = reference;
    ModulationDsp::HighPassCoefficients highPass;
    std::vector<Channel> channels;
    RelaxedValue shownGain;
};

//==============================================================================
/**
    A 12AX7 triode (and the 7025, the same tube selected for low noise): Koren's plate current
    model with his published 12AX7 constants, and Dempwolf's grid current. Currents in amps.
*/
struct Triode
{
    static constexpr double mu = 100.0, ex = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0;
    static constexpr double gridG = 6.062e-4, gridC = 13.9, gridXi = 1.354;

    static void softplusAndSigmoid (double u, double& soft, double& sig) noexcept
    {
        if (u > 30.0)
        {
            soft = u;
            sig = 1.0;
            return;
        }
        const double e = std::exp (u);
        soft = std::log1p (e);
        sig = e / (1.0 + e);
    }

    /** Plate current, and its slopes against the grid-cathode and plate-cathode voltages. */
    static double plate (double vgk, double vpk, double& dVgk, double& dVpk) noexcept
    {
        dVgk = dVpk = 0.0;
        if (vpk <= 0.0)
            return 0.0;
        const double s = std::sqrt (kvb + vpk * vpk);
        const double u = kp * (1.0 / mu + vgk / s);
        double soft, sig;
        softplusAndSigmoid (u, soft, sig);
        const double e1 = vpk / kp * soft;
        if (e1 <= 1e-12)
            return 0.0;
        const double ip = 2.0 * std::pow (e1, ex) / kg1;
        const double dIdE = ex * ip / e1;
        dVgk = dIdE * vpk * sig / s;
        dVpk = dIdE * (soft / kp - vpk * vpk * vgk * sig / (s * s * s));
        return ip;
    }

    /** Grid current (grid to cathode), and its slope. */
    static double grid (double vgk, double& dVgk) noexcept
    {
        dVgk = 0.0;
        if (vgk < -1.5)    // under a nanoamp
            return 0.0;
        double soft, sig;
        softplusAndSigmoid (gridC * vgk, soft, sig);
        const double w = soft / gridC;
        if (w <= 1e-15)
            return 0.0;
        const double ig = gridG * std::pow (w, gridXi);
        dVgk = gridXi * ig / w * sig;
        return ig;
    }
};

//==============================================================================
/**
    A small circuit solved by nodal analysis: resistors, resistors to fixed supplies, capacitors
    and inductors (trapezoidal), triodes, a neon lamp, diodes, bipolar transistors (Ebers-Moll)
    and op-amps that run out of swing. Each step solves the node voltages by Newton's method with
    a dense matrix, which suits the few nodes of a pedal's or a tremolo's circuit. Node -1 is
    ground.
*/
template <int N>
class Circuit
{
public:
    static constexpr int ground = -1;

    struct Neon
    {
        int node = ground;
        double supply = 0.0, series = 100e3;
        double strike = 90.0, maintain = 60.0, extinguish = 52.0;
        bool lit = false;

        /** The current from the supply through the lamp into its node, and its slope against that node. */
        double current (double v, double& slope) const noexcept
        {
            const double across = supply - v;
            slope = 0.0;
            if (! lit || across <= maintain)
                return 0.0;
            slope = -1.0 / series;
            return (across - maintain) / series;
        }
    };

    /** A junction's diode law, Is (e^(v / nVt) - 1), continued as a straight line past 1 A so
        that Newton's first steps can't overflow it. */
    struct Junction
    {
        double is = 1e-14, nvt = 0.02585;

        double current (double v, double& slope) const noexcept
        {
            const double limit = nvt * std::log (1.0 / is);
            if (v > limit)
            {
                const double atLimit = is * std::exp (limit / nvt);
                slope = atLimit / nvt;
                return atLimit - is + slope * (v - limit);
            }
            const double e = is * std::exp (v / nvt);
            slope = e / nvt;
            return e - is;
        }
    };

    /** An NPN transistor's Ebers-Moll constants: saturation current, forward and reverse beta. */
    struct Npn
    {
        double is = 1e-14, betaF = 100.0, betaR = 5.0;
    };

    int resistor (int a, int b, double ohms)
    {
        resistors.push_back ({ a, b, 1.0 / std::max (ohms, 1e-3) });
        dirty = true;
        return (int) resistors.size() - 1;
    }

    void setResistor (int index, double ohms) noexcept
    {
        if (index < 0 || index >= (int) resistors.size())    // not built yet
            return;
        auto& r = resistors[(size_t) index];
        const double g = 1.0 / std::max (ohms, 1e-3);
        if (changed (r.g, g))
        {
            r.g = g;
            dirty = true;
        }
    }

    int supply (int a, double volts, double ohms)
    {
        supplies.push_back ({ a, volts, 1.0 / ohms });
        dirty = true;
        return (int) supplies.size() - 1;
    }

    /** A supply's voltage (a signal source, for one); its resistance is kept. */
    void setSupply (int index, double volts) noexcept
    {
        if (index >= 0 && index < (int) supplies.size())    // not built yet otherwise
            supplies[(size_t) index].volts = volts;
    }

    /** A supply's resistance (a variable resistor to a fixed voltage, for one). */
    void setSupplyOhms (int index, double ohms) noexcept
    {
        if (index < 0 || index >= (int) supplies.size())    // not built yet
            return;
        auto& s = supplies[(size_t) index];
        const double g = 1.0 / std::max (ohms, 1e-3);
        if (changed (s.g, g))
        {
            s.g = g;
            dirty = true;
        }
    }
    void capacitor (int a, int b, double farads)   { capacitors.push_back ({ a, b, farads }); dirty = true; }

    /** A triode; a plate of ground means one tied straight to a supply of plateVolts. */
    void triode (int g, int p, int k, double plateVolts = 0.0) { triodes.push_back ({ g, p, k, plateVolts }); }

    void neon (int node, double supplyVolts, double seriesOhms) { neonLamp = { node, supplyVolts, seriesOhms }; hasNeon = true; }

    /** A diode from anode to cathode. */
    void diode (int anode, int cathode, Junction law) { diodes.push_back ({ anode, cathode, law }); }

    /** An NPN transistor; a collector of ground means one tied straight to a supply of collectorVolts. */
    void npn (int b, int c, int e, Npn law, double collectorVolts = 0.0) { transistors.push_back ({ b, c, e, law, collectorVolts }); }

    /** An inductor with its winding's resistance in series. */
    void inductor (int a, int b, double henries, double seriesOhms) { inductors.push_back ({ a, b, henries, std::max (seriesOhms, 1e-3) }); dirty = true; }

    /** An op-amp: its output, through outputOhms, is mid plus the open-loop gain times the inputs'
        difference, until it runs out of swing (measured from mid). */
    void opAmp (int plus, int minus, int out, double mid, Swing swing, double openLoopGain = 1e5, double outputOhms = 100.0)
    {
        opAmps.push_back ({ plus, minus, out, mid, swing, openLoopGain, 1.0 / outputOhms });
    }

    void setTimeStep (double seconds) noexcept
    {
        if (changed (seconds, dt))
        {
            dt = seconds;
            dirty = true;
        }
    }

    double voltage (int node) const noexcept { return node == ground ? 0.0 : x[(size_t) node]; }
    double timeStep() const noexcept         { return dt; }
    const Neon& getNeon() const noexcept     { return neonLamp; }
    double neonCurrent() const noexcept      { double s; return hasNeon ? neonLamp.current (voltage (neonLamp.node), s) : 0.0; }

    /** The whole state, to store and restore (a settled oscillator, for one). */
    struct State
    {
        std::array<double, N> x {};
        std::vector<double> capCurrents, inductorCurrents;
        bool lit = false;
    };

    State getState() const
    {
        State s { x, {}, {}, neonLamp.lit };
        for (const auto& c : capacitors)
            s.capCurrents.push_back (c.current);
        for (const auto& l : inductors)
            s.inductorCurrents.push_back (l.current);
        return s;
    }

    void setState (const State& s) noexcept
    {
        x = s.x;
        for (size_t i = 0; i < capacitors.size() && i < s.capCurrents.size(); ++i)
            capacitors[i].current = s.capCurrents[i];
        for (size_t i = 0; i < inductors.size() && i < s.inductorCurrents.size(); ++i)
            inductors[i].current = s.inductorCurrents[i];
        neonLamp.lit = s.lit;
    }

    /** The current through an inductor, from a to b. */
    double inductorCurrent (int index) const noexcept { return inductors[(size_t) index].current; }

    /** The DC operating point (capacitors open), from a first guess of every node at the given
        voltages, in at most rounds x 50 Newton iterations (a few suffice from a close guess, as
        on the audio thread). */
    void solveOperatingPoint (const std::array<double, N>& guess, int rounds = 200) noexcept
    {
        x = guess;
        dcSolve = true;
        dirty = true;
        for (int i = 0; i < rounds; ++i)
            if (newton (50))
                break;
        dcSolve = false;
        dirty = true;
        for (auto& c : capacitors)
            c.current = 0.0;
        for (auto& l : inductors)
            l.current = (voltage (l.a) - voltage (l.b)) / l.ohms;
        syncCapacitors();
    }

    /** One time step. */
    void step() noexcept
    {
        newton (20);

        for (auto& c : capacitors)
        {
            const double v = voltage (c.a) - voltage (c.b);
            const double geq = 2.0 * c.farads / dt;
            c.current = geq * (v - c.v) - c.current;
            c.v = v;
        }

        for (auto& l : inductors)
        {
            const double v = voltage (l.a) - voltage (l.b);
            l.current = inductorG (l) * (v + l.v + (2.0 * l.henries / dt - l.ohms) * l.current);
            l.v = v;
        }

        if (hasNeon)
        {
            const double across = neonLamp.supply - voltage (neonLamp.node);
            if (neonLamp.lit && across < neonLamp.extinguish)
                neonLamp.lit = false;
            else if (! neonLamp.lit && across > neonLamp.strike)
                neonLamp.lit = true;
        }
    }

    /** Scales some nodes' departure from a resting state by r, and the currents of the
        capacitors that lie among them (or between them and ground), then restores the
        capacitors' voltages. */
    template <size_t K>
    void scaleTowards (const State& rest, const std::array<int, K>& nodes, double r) noexcept
    {
        std::array<bool, N> among {};
        for (const int n : nodes)
        {
            among[(size_t) n] = true;
            x[(size_t) n] = rest.x[(size_t) n] + r * (x[(size_t) n] - rest.x[(size_t) n]);
        }
        const auto inside = [&] (int n) { return n == ground || among[(size_t) n]; };
        for (auto& c : capacitors)
            if (inside (c.a) && inside (c.b))
                c.current *= r;
        syncCapacitors();
    }

    /** Restores the capacitors' voltages from the node voltages (after setState or an operating point). */
    void syncCapacitors() noexcept
    {
        for (auto& c : capacitors)
            c.v = voltage (c.a) - voltage (c.b);
        for (auto& l : inductors)
            l.v = voltage (l.a) - voltage (l.b);
    }

private:
    struct Resistor  { int a, b; double g; };
    struct Supply    { int a; double volts, g; };
    struct Capacitor { int a, b; double farads, v = 0.0, current = 0.0; };
    struct Tube      { int g, p, k; double plateVolts; };
    struct Diode     { int a, k; Junction law; };
    struct Bjt       { int b, c, e; Npn law; double collectorVolts; };
    struct Inductor  { int a, b; double henries, ohms, v = 0.0, current = 0.0; };
    struct OpAmp     { int plus, minus, out; double mid; Swing swing; double gain, g; };

    double inductorG (const Inductor& l) const noexcept { return dcSolve ? 1.0 / l.ohms : 1.0 / (l.ohms + 2.0 * l.henries / dt); }

    /** The swing's slope at v. */
    static double swingSlope (const Swing& s, double v) noexcept
    {
        const double limit = v >= 0.0 ? s.up : s.down;
        const double knee = 0.85 * limit, a = std::abs (v);
        if (a <= knee)
            return 1.0;
        const double t = std::tanh ((a - knee) / (limit - knee));
        return 1.0 - t * t;
    }

    using Matrix = std::array<std::array<double, N>, N>;

    static void stamp (Matrix& m, int a, int b, double g) noexcept
    {
        if (a != ground) m[(size_t) a][(size_t) a] += g;
        if (b != ground) m[(size_t) b][(size_t) b] += g;
        if (a != ground && b != ground)
        {
            m[(size_t) a][(size_t) b] -= g;
            m[(size_t) b][(size_t) a] -= g;
        }
    }

    void rebuild() noexcept
    {
        for (auto& row : linear)
            row.fill (0.0);
        for (int i = 0; i < N; ++i)
            linear[(size_t) i][(size_t) i] = 1e-12;   // keeps a node held only by capacitors defined
        for (const auto& r : resistors)
            stamp (linear, r.a, r.b, r.g);
        for (const auto& s : supplies)
            stamp (linear, s.a, ground, s.g);
        if (! dcSolve)
            for (const auto& c : capacitors)
                stamp (linear, c.a, c.b, 2.0 * c.farads / dt);
        for (const auto& l : inductors)
            stamp (linear, l.a, l.b, inductorG (l));
        dirty = false;
    }

    /** Newton's method on the node voltages; true once converged. */
    bool newton (int iterations) noexcept
    {
        if (dirty)
            rebuild();

        // What doesn't change between iterations: the supplies, and the capacitors' history
        std::array<double, N> fixed {};
        for (const auto& s : supplies)
            fixed[(size_t) s.a] += s.volts * s.g;
        if (! dcSolve)
        {
            for (const auto& c : capacitors)
            {
                const double history = 2.0 * c.farads / dt * c.v + c.current;
                if (c.a != ground) fixed[(size_t) c.a] += history;
                if (c.b != ground) fixed[(size_t) c.b] -= history;
            }
            for (const auto& l : inductors)
            {
                // The part of the current from a to b that doesn't depend on this step's voltage
                const double history = inductorG (l) * (l.v + (2.0 * l.henries / dt - l.ohms) * l.current);
                if (l.a != ground) fixed[(size_t) l.a] -= history;
                if (l.b != ground) fixed[(size_t) l.b] += history;
            }
        }

        for (int it = 0; it < iterations; ++it)
        {
            Matrix j = linear;
            std::array<double, N> f {};
            for (int r = 0; r < N; ++r)
            {
                double sum = -fixed[(size_t) r];
                for (int c = 0; c < N; ++c)
                    sum += linear[(size_t) r][(size_t) c] * x[(size_t) c];
                f[(size_t) r] = sum;
            }

            for (const auto& t : triodes)
            {
                const double vg = voltage (t.g), vk = voltage (t.k);
                const double vp = t.p == ground ? t.plateVolts : voltage (t.p);
                double dg, dp, dgg;
                const double ip = Triode::plate (vg - vk, vp - vk, dg, dp);
                const double ig = Triode::grid (vg - vk, dgg);

                // Currents leaving each node into the tube: ip at the plate, ig at the grid,
                // -(ip + ig) at the cathode; slopes against vg, vp, vk
                const auto add = [&] (int node, double value, double sg, double sp, double sk)
                {
                    if (node == ground)
                        return;
                    f[(size_t) node] += value;
                    if (t.g != ground) j[(size_t) node][(size_t) t.g] += sg;
                    if (t.p != ground) j[(size_t) node][(size_t) t.p] += sp;
                    if (t.k != ground) j[(size_t) node][(size_t) t.k] += sk;
                };
                add (t.p, ip, dg, dp, -dg - dp);
                add (t.g, ig, dgg, 0.0, -dgg);
                add (t.k, -ip - ig, -dg - dgg, -dp, dg + dp + dgg);
            }

            // Adds a current leaving a node into a device, and its slopes against other nodes
            const auto leave = [&] (int node, double value) { if (node != ground) f[(size_t) node] += value; };
            const auto depends = [&] (int node, int against, double value) { if (node != ground && against != ground) j[(size_t) node][(size_t) against] += value; };

            for (const auto& d : diodes)
            {
                double g;
                const double i = d.law.current (voltage (d.a) - voltage (d.k), g) + 1e-12 * (voltage (d.a) - voltage (d.k));
                g += 1e-12;
                leave (d.a, i);
                leave (d.k, -i);
                depends (d.a, d.a, g);  depends (d.a, d.k, -g);
                depends (d.k, d.a, -g); depends (d.k, d.k, g);
            }

            for (const auto& q : transistors)
            {
                const double vb = voltage (q.b), ve = voltage (q.e);
                const double vc = q.c == ground ? q.collectorVolts : voltage (q.c);
                const Junction junction { q.law.is, 0.02585 };
                double gf, gr;
                const double forward = junction.current (vb - ve, gf);
                const double reverse = junction.current (vb - vc, gr);
                const double ic = forward - reverse * (1.0 + 1.0 / q.law.betaR);
                const double ib = forward / q.law.betaF + reverse / q.law.betaR;

                // Slopes against vb, vc, ve
                const double cb = gf - gr * (1.0 + 1.0 / q.law.betaR), cc = gr * (1.0 + 1.0 / q.law.betaR), ce = -gf;
                const double bb = gf / q.law.betaF + gr / q.law.betaR, bc = -gr / q.law.betaR, be = -gf / q.law.betaF;
                leave (q.c, ic);
                leave (q.b, ib);
                leave (q.e, -ic - ib);
                depends (q.c, q.b, cb);        depends (q.c, q.c, cc);        depends (q.c, q.e, ce);
                depends (q.b, q.b, bb);        depends (q.b, q.c, bc);        depends (q.b, q.e, be);
                depends (q.e, q.b, -cb - bb);  depends (q.e, q.c, -cc - bc);  depends (q.e, q.e, -ce - be);
            }

            for (const auto& o : opAmps)
            {
                const double u = o.gain * (voltage (o.plus) - voltage (o.minus));
                const double drive = o.mid + o.swing (u);
                const double ds = o.g * swingSlope (o.swing, u) * o.gain;
                leave (o.out, o.g * (voltage (o.out) - drive));
                depends (o.out, o.out, o.g);
                depends (o.out, o.plus, -ds);
                depends (o.out, o.minus, ds);
            }

            if (hasNeon)
            {
                double slope;
                const double in = neonLamp.current (voltage (neonLamp.node), slope);
                f[(size_t) neonLamp.node] -= in;
                j[(size_t) neonLamp.node][(size_t) neonLamp.node] -= slope;
            }

            // Settled once every node's currents balance to well under a nanoamp
            double residual = 0.0;
            for (int r = 0; r < N; ++r)
                residual = std::max (residual, std::abs (f[(size_t) r]));
            if (residual < 1e-11 && it > 0)
                return true;

            // Solve j * delta = -f, by Gaussian elimination with partial pivoting
            std::array<double, N> delta {};
            for (int r = 0; r < N; ++r)
                delta[(size_t) r] = -f[(size_t) r];
            for (int c = 0; c < N; ++c)
            {
                int pivot = c;
                for (int r = c + 1; r < N; ++r)
                    if (std::abs (j[(size_t) r][(size_t) c]) > std::abs (j[(size_t) pivot][(size_t) c]))
                        pivot = r;
                std::swap (j[(size_t) c], j[(size_t) pivot]);
                std::swap (delta[(size_t) c], delta[(size_t) pivot]);
                const double d = j[(size_t) c][(size_t) c];
                if (d == 0.0)
                    return false;
                for (int r = c + 1; r < N; ++r)
                {
                    const double m = j[(size_t) r][(size_t) c] / d;
                    if (m == 0.0)
                        continue;
                    for (int k = c; k < N; ++k)
                        j[(size_t) r][(size_t) k] -= m * j[(size_t) c][(size_t) k];
                    delta[(size_t) r] -= m * delta[(size_t) c];
                }
            }
            for (int r = N - 1; r >= 0; --r)
            {
                double sum = delta[(size_t) r];
                for (int k = r + 1; k < N; ++k)
                    sum -= j[(size_t) r][(size_t) k] * delta[(size_t) k];
                delta[(size_t) r] = sum / j[(size_t) r][(size_t) r];
            }

            // A non-finite step (a non-finite source) is refused, so the state stays usable
            double largest = 0.0;
            for (int r = 0; r < N; ++r)
            {
                if (! std::isfinite (delta[(size_t) r]))
                    return false;
                largest = std::max (largest, std::abs (delta[(size_t) r]));
            }
            double scale = largest > 20.0 ? 20.0 / largest : 1.0;

            // An op-amp driven past its swing has next to no slope, so the step can't see it come
            // back: from beyond one rail it would land beyond the other, and back, for ever. A step
            // that takes one across is shortened to bring it to the other side's knee, where its
            // slope tells the next step where it settles
            bool limited = false;
            for (const auto& o : opAmps)
            {
                const auto diff = [&] (const std::array<double, N>& at) noexcept
                {
                    return (o.plus == ground ? 0.0 : at[(size_t) o.plus]) - (o.minus == ground ? 0.0 : at[(size_t) o.minus]);
                };
                std::array<double, N> moved = x;
                for (int r = 0; r < N; ++r)
                    moved[(size_t) r] += scale * delta[(size_t) r];
                const double from = o.gain * diff (x), to = o.gain * diff (moved);
                const double knee = 0.85 * (to >= 0.0 ? o.swing.up : o.swing.down);
                if (from * to < 0.0 && std::abs (to) > knee && std::abs (from) > 0.85 * std::min (o.swing.up, o.swing.down))
                {
                    scale *= (std::copysign (knee, to) - from) / (to - from);
                    limited = true;
                }
            }

            for (int r = 0; r < N; ++r)
                x[(size_t) r] += scale * delta[(size_t) r];
            if (largest < 1e-5 && ! limited)    // the next step would be far smaller still: Newton's converges quadratically
                return true;
        }
        return false;
    }

    std::vector<Resistor> resistors;
    std::vector<Supply> supplies;
    std::vector<Capacitor> capacitors;
    std::vector<Tube> triodes;
    std::vector<Diode> diodes;
    std::vector<Bjt> transistors;
    std::vector<Inductor> inductors;
    std::vector<OpAmp> opAmps;
    Neon neonLamp;
    bool hasNeon = false, dirty = true, dcSolve = false;
    double dt = 1.0 / 8000.0;
    Matrix linear {};
    std::array<double, N> x {};
};

//==============================================================================
/** The amp models' knobs, 0 to 1, Drive in dB, and Sync's rate (0: off, Speed sets it). */
struct AmpControls
{
    double speed = 0.5, intensity = 0.5, driveDb = 0.0;
    double syncHz = 0.0;
};

/** Where the song is, for Sync's phase lock: the song position at the block's first sample, and
    how far it moves each sample. Locks only while playing. */
struct SongPosition
{
    bool playing = false;
    int division = 0;
    double ppq = 0.0, ppqPerSample = 0.0;
};

/**
    An amp's tremolo oscillator, run as a circuit at about 4 kHz (a whole number of samples per
    step) and interpolated to the sample rate. The Design gives the circuit, its Speed rheostat,
    what the model takes from it, and the moment each cycle starts (phase 0).

    The table: the oscillator's rate and settled state at nine Speed resistances, from the circuit,
    once per run of the app. Speed's knob reads its rate from it, a reset starts the oscillator
    from the nearest settled state (already running, at the start of its cycle), and Sync sets
    the resistance for a rate from it. While the transport plays, a slow phase lock trims that
    rate so each cycle starts on the division's grid.
*/
template <class Design>
class AmpOscillator
{
public:
    static constexpr int N = Design::nodes;
    using Net = Circuit<N>;
    static constexpr double tableRate = 4000.0;
    static constexpr int tableSize = 9;

    // The phase lock, per cycle: the rate is trimmed by 0.7 of the phase error (in cycles), plus
    // 0.2 of it summed (the table's own error), within 15%
    static constexpr double lockProportional = 0.7, lockIntegral = 0.2;

    struct Entry
    {
        double ohms = 0.0, hz = 0.0;
        typename Net::State state;
        typename Design::Extra extra;
    };

    /** The Speed rheostat's resistance (with its stop resistor) at a knob position: reverse log,
        so the resistance falls fast at the start of the knob's travel (clockwise is faster). */
    static double speedOhms (double speed) noexcept
    {
        return Design::speedStop + Design::speedPot * ModulationDsp::audioTaper (1.0 - std::clamp (speed, 0.0, 1.0));
    }

    static const std::array<Entry, tableSize>& table()
    {
        static const std::array<Entry, tableSize> entries = buildTable();
        return entries;
    }

    /** The rate at a Speed resistance, from the table (log rate against log resistance). */
    static double hzForOhms (double ohms) noexcept
    {
        const auto& t = table();
        const double u = std::log (std::clamp (ohms, t.back().ohms, t.front().ohms));
        for (size_t i = 1; i < t.size(); ++i)
        {
            const double u0 = std::log (t[i - 1].ohms), u1 = std::log (t[i].ohms);
            if (u >= u1 || i + 1 == t.size())
            {
                const double a = std::clamp ((u - u0) / (u1 - u0), 0.0, 1.0);
                return std::exp (std::log (t[i - 1].hz) + a * (std::log (t[i].hz) - std::log (t[i - 1].hz)));
            }
        }
        return t.front().hz;
    }

    /** The Speed resistance for a rate (held to the table's range). */
    static double ohmsForHz (double hz) noexcept
    {
        const auto& t = table();
        const double v = std::log (std::clamp (hz, t.front().hz, t.back().hz));
        for (size_t i = 1; i < t.size(); ++i)
        {
            const double v0 = std::log (t[i - 1].hz), v1 = std::log (t[i].hz);
            if (v <= v1 || i + 1 == t.size())
            {
                const double a = std::clamp ((v - v0) / (v1 - v0), 0.0, 1.0);
                return std::exp (std::log (t[i - 1].ohms) + a * (std::log (t[i].ohms) - std::log (t[i - 1].ohms)));
            }
        }
        return t.back().ohms;
    }

    static double minHz() noexcept { return table().front().hz; }
    static double maxHz() noexcept { return table().back().hz; }
    static double speedHz (double speed) noexcept { return hzForOhms (speedOhms (speed)); }

    //==============================================================================
    void prepare (double sampleRate)
    {
        table();
        samplesPerStep = std::max (1, (int) std::floor (sampleRate / tableRate));
        net = Net {};
        handles = Design::build (net);
        net.setTimeStep (samplesPerStep / sampleRate);
        reset();
    }

    /** Back at the start of the cycle, from the settled state nearest the resistance Speed or
        Sync sets now; the phase lock starts over. */
    void reset() noexcept
    {
        restart (settingOhms (0.0));
        trim = integral = lastError = 0.0;
    }

    /** The circuit at rest (its DC operating point), which an LFO network's nodes can be eased
        toward after a reset. */
    static const typename Net::State& restState()
    {
        static const typename Net::State rest = []
        {
            Net c;
            Design::build (c);
            c.solveOperatingPoint (Design::guess());
            return c.getState();
        }();
        return rest;
    }

    /** Scales the LFO on some nodes (and the capacitors among them) toward rest, by r. */
    template <size_t K>
    void scaleFromRest (const std::array<int, K>& nodes, double r) noexcept
    {
        net.scaleTowards (restState(), nodes, r);
        previous = current = Design::outputs (net, extra);
    }

    /** The Design's outputs at the latest step. */
    const typename Design::Outputs& outputsNow() const noexcept { return current; }

    /** The transport started: a song position on the grid (within 5% of a cycle) restarts the
        cycle, so it's on the beat from the first; elsewhere the phase lock brings it in. Returns
        whether it restarted: the settled states are at full Intensity, so a Design whose
        Intensity is inside the network scales them back, as after reset(). */
    bool transportStarted (double phase) noexcept
    {
        if (syncInRange() && (phase < 0.05 || phase > 0.95))
        {
            const double kept = integral;
            restart (settingOhms (kept));
            integral = trim = kept;
            return true;
        }
        return false;
    }

private:
    /** The Speed resistance: the knob's, or Sync's for its rate, trimmed by the phase lock. */
    double settingOhms (double lockTrim) const noexcept
    {
        return syncing ? ohmsForHz (wantedHz * (1.0 + lockTrim)) : knobOhms;
    }

    /** The settled state nearest a Speed resistance, at the start of its cycle. */
    void restart (double ohms) noexcept
    {
        const auto& t = table();
        size_t nearest = 0;
        for (size_t i = 1; i < t.size(); ++i)
            if (std::abs (std::log (t[i].ohms / ohms)) < std::abs (std::log (t[nearest].ohms / ohms)))
                nearest = i;
        net.setState (t[nearest].state);
        net.syncCapacitors();
        extra = t[nearest].extra;
        ohmsNow = ohms;
        net.setResistor (handles.speed, ohms);
        previous = current = Design::outputs (net, extra);
        countdown = samplesPerStep;
    }

public:
    Net& circuit() noexcept                       { return net; }
    const typename Design::Handles& getHandles() const noexcept { return handles; }

    /** Speed's knob, or Sync's rate, for the coming samples. */
    void setRate (double speed, double syncHz) noexcept
    {
        // Sync switched, or its rate moved more than a tempo's drift (a new division, say): the
        // phase lock's correction was for the old rate, so it starts over
        const bool nowSyncing = syncHz > 0.0;
        const double nowHz = nowSyncing ? syncHz : 0.0;
        if (nowSyncing != syncing || (nowSyncing && std::abs (nowHz - wantedHz) > 0.02 * wantedHz))
            trim = integral = lastError = 0.0;

        syncing = nowSyncing;
        wantedHz = nowHz;
        knobOhms = speedOhms (speed);
    }

    bool syncInRange() const noexcept { return syncing && wantedHz >= minHz() * 0.999 && wantedHz <= maxHz() * 1.001; }

    /** The rate the oscillator is set to: Speed's, or Sync's held to the circuit's range. */
    double currentHz() const noexcept
    {
        return syncing ? std::clamp (wantedHz, minHz(), maxHz()) : hzForOhms (knobOhms);
    }

    /** How far the last cycle's start was from the division's grid, in cycles (positive: late). */
    double phaseError() const noexcept { return lastError; }

    /** The Design's outputs at the next sample, interpolated between steps. The song position
        is the sample's, for the phase lock. */
    template <class Locked>
    typename Design::Outputs next (Locked&& phaseAt) noexcept
    {
        if (--countdown <= 0)
        {
            countdown = samplesPerStep;
            stepCircuit (phaseAt);
        }
        const double a = 1.0 - (double) countdown / samplesPerStep;
        typename Design::Outputs out;
        for (size_t i = 0; i < out.size(); ++i)
            out[i] = previous[i] + a * (current[i] - previous[i]);
        return out;
    }

private:
    template <class Locked>
    void stepCircuit (Locked& phaseAt) noexcept
    {
        // The Speed resistance: the knob's, or Sync's from the table with the phase lock's trim
        const double ohms = settingOhms (trim);
        if (changed (ohms, ohmsNow))
        {
            ohmsNow = ohms;
            net.setResistor (handles.speed, ohms);
        }

        net.step();
        previous = current;
        const bool started = Design::advance (net, extra, net.timeStep());
        current = Design::outputs (net, extra);

        // A cycle started: how far it is from the division's grid, in cycles (positive: late)
        if (started && syncing)
        {
            double phase = 0.0;
            if (syncInRange() && phaseAt (phase))
            {
                const double error = phase > 0.5 ? phase - 1.0 : phase;
                lastError = error;
                integral = std::clamp (integral + lockIntegral * error, -0.1, 0.1);
                trim = std::clamp (lockProportional * error + integral, -0.15, 0.15);
            }
            else
            {
                trim = integral;
            }
        }
    }

    static std::array<Entry, tableSize> buildTable()
    {
        Net c;
        const auto h = Design::build (c);
        c.setTimeStep (1.0 / tableRate);
        const double slowest = speedOhms (0.0), fastest = speedOhms (1.0);
        c.setResistor (h.speed, slowest);
        c.solveOperatingPoint (Design::guess());
        auto kicked = c.getState();
        kicked.x[(size_t) Design::kickNode] += 0.5;
        c.setState (kicked);
        c.syncCapacitors();

        typename Design::Extra extra {};
        const auto run = [&] (double seconds)
        {
            for (int n = 0; n < (int) (seconds * tableRate); ++n)
            {
                c.step();
                Design::advance (c, extra, 1.0 / tableRate);
            }
        };
        run (4.0);

        std::array<Entry, tableSize> t;
        for (int i = 0; i < tableSize; ++i)
        {
            auto& e = t[(size_t) i];
            e.ohms = std::exp (std::log (slowest) + i * (std::log (fastest) - std::log (slowest)) / (tableSize - 1));
            c.setResistor (h.speed, e.ohms);
            run (1.0);

            // The rate, from the cycles' starts over a second and a half
            int count = 0, first = -1, last = -1;
            for (int n = 0; n < (int) (1.5 * tableRate) || count < 3; ++n)
            {
                c.step();
                if (Design::advance (c, extra, 1.0 / tableRate))
                {
                    if (first < 0)
                        first = n;
                    last = n;
                    ++count;
                }
                if (n > (int) (10.0 * tableRate))
                    break;
            }
            e.hz = count > 1 ? (count - 1) * tableRate / (last - first) : 0.0;

            // The state at the start of a cycle
            for (int n = 0; n < (int) tableRate; ++n)
            {
                c.step();
                if (Design::advance (c, extra, 1.0 / tableRate))
                    break;
            }
            e.state = c.getState();
            e.extra = extra;
        }
        return t;
    }

    Net net;
    typename Design::Handles handles {};
    typename Design::Extra extra {};
    typename Design::Outputs previous {}, current {};
    int samplesPerStep = 12, countdown = 12;
    double knobOhms = 1e6, ohmsNow = 1e6, wantedHz = 0.0;
    bool syncing = false;
    double trim = 0.0, integral = 0.0, lastError = 0.0;
};

//==============================================================================
/**
    The optical model's oscillator, lamp and cell: a mid-1960s amp's tremolo. Nodes: V4a's plate,
    the ladder's P, Q and V4a's grid, the two cathodes, V4b's plate.

    - V4a (half a 12AX7): plate 220k from B+, cathode 2.7k || 25 uF; the ladder .02 into Speed
      (3M reverse-log rheostat + 100k), .01 into 1M, .01 into 1M, back to its grid. The ladder's
      far end (the footswitch jack) is grounded: the running state.
    - V4b (the other half): grid on the ladder's middle node Q, cathode 100k || 25 uF, plate 10M
      to B+ and a neon lamp + 100k to B+. Its cathode charges to the oscillator's peaks, so it
      conducts in pulses, and the lamp strikes on each.
    - The CdS cell's conductance: dark 1.5M; lit, a power law of the lamp's current (R ~ I^-0.8,
      5k at 1 mA, the lamp's peak current near the middle of Speed's range); rising with 10 ms,
      falling in two parts, 60% with 35 ms and 40% with 140 ms. Assumed: no data on the cell.

    supplyVolts is B+: the American combo amp's (ComboDsp.h) is higher.
*/
template <int supplyVolts>
struct OpticalDesignAt
{
    static constexpr int nodes = 7;
    enum Node { plate1, ladderP, ladderQ, grid1, cathode1, cathode2, plate2 };
    static constexpr int kickNode = grid1;

    static constexpr double bPlus = supplyVolts;
    static constexpr double plateLoad1 = 220e3, cathodeR1 = 2.7e3, cathodeC1 = 25e-6;
    static constexpr double C1 = 0.02e-6, C2 = 0.01e-6, C3 = 0.01e-6, ladderR = 1e6;
    static constexpr double speedPot = 3e6, speedStop = 100e3;
    static constexpr double cathodeR2 = 100e3, cathodeC2 = 25e-6, plateLoad2 = 10e6, lampSeries = 100e3;

    static constexpr double cellDark = 1.5e6, cellLit = 5e3, cellReferenceAmps = 1e-3, cellGamma = 0.8;
    static constexpr double cellRise = 0.010, cellFallFast = 0.035, cellFallSlow = 0.140, cellFastShare = 0.6;

    struct Handles { int speed = 0; };
    struct Extra   { double fast = 0.0, slow = 0.0; bool lit = false; };
    using Outputs = std::array<double, 1>;   // the cell's conductance

    template <class Net>
    static Handles build (Net& c)
    {
        constexpr int gnd = Net::ground;
        Handles h;
        c.supply (plate1, bPlus, plateLoad1);
        c.capacitor (plate1, ladderP, C1);
        h.speed = c.resistor (ladderP, gnd, speedStop + speedPot);
        c.capacitor (ladderP, ladderQ, C2);
        c.resistor (ladderQ, gnd, ladderR);
        c.capacitor (ladderQ, grid1, C3);
        c.resistor (grid1, gnd, ladderR);
        c.resistor (cathode1, gnd, cathodeR1);
        c.capacitor (cathode1, gnd, cathodeC1);
        c.triode (grid1, plate1, cathode1);
        c.triode (ladderQ, plate2, cathode2);
        c.resistor (cathode2, gnd, cathodeR2);
        c.capacitor (cathode2, gnd, cathodeC2);
        c.supply (plate2, bPlus, plateLoad2);
        c.neon (plate2, bPlus, lampSeries);
        return h;
    }

    static std::array<double, nodes> guess() { return { 250.0, 0.0, 0.0, 0.0, 1.5, 1.5, 340.0 }; }

    /** The cell, one step on; true when the lamp has just struck (a cycle's start: the light
        is about to come up, so the level is at its highest). */
    template <class Net>
    static bool advance (const Net& c, Extra& e, double dt) noexcept
    {
        const double amps = c.neonCurrent();
        const double target = amps > 0.0 ? std::pow (amps / cellReferenceAmps, cellGamma) / cellLit : 0.0;
        const auto approach = [dt] (double& g, double wanted, double fall)
        {
            const double tau = wanted > g ? cellRise : fall;
            g += (wanted - g) * (1.0 - std::exp (-dt / tau));
        };
        approach (e.fast, cellFastShare * target, cellFallFast);
        approach (e.slow, (1.0 - cellFastShare) * target, cellFallSlow);

        const bool lit = c.getNeon().lit;
        const bool struck = lit && ! e.lit;
        e.lit = lit;
        return struck;
    }

    template <class Net>
    static Outputs outputs (const Net&, const Extra& e) noexcept
    {
        return { 1.0 / cellDark + e.fast + e.slow };
    }
};

using OpticalDesign = OpticalDesignAt<410>;

/**
    The optical model's signal path: the mixer triode's plate (about 38k) drives node M through
    .1 uF; M is loaded by the 50k Intensity pot, top to M and bottom to ground, with the cell
    from its wiper to ground, and by the mixing resistor into the next stage (about 400k in all).
    The gain at M with the cell dark (0.54) is taken as unity. Linear: no Drive.
*/
class Optical
{
public:
    static constexpr double sourceR = 38e3, couplingC = 0.1e-6, intensityPot = 50e3, loadR = 400e3;
    using Oscillator = AmpOscillator<OpticalDesign>;

    static double minHz() noexcept { return Oscillator::minHz(); }
    static double maxHz() noexcept { return Oscillator::maxHz(); }
    static double speedHz (double speed) noexcept { return Oscillator::speedHz (speed); }

    /** The pot from its wiper to ground, at an Intensity setting (reverse log). */
    static double wiperToGround (double intensity) noexcept
    {
        return intensityPot * ModulationDsp::reverseLogTaper (std::clamp (intensity, 0.0, 1.0));
    }

    /** M's load: the pot and cell, in parallel with the next stage. */
    static double load (double intensity, double cellOhms) noexcept
    {
        const double bottom = wiperToGround (intensity), top = intensityPot - bottom;
        const double shunt = top + bottom * cellOhms / (bottom + cellOhms);
        return shunt * loadR / (shunt + loadR);
    }

    /** The gain at M, above the coupling's corner, against the cell dark. */
    static double gain (double intensity, double cellOhms) noexcept
    {
        const double z = load (intensity, cellOhms);
        return z / (sourceR + z) / darkGain();
    }

    static double darkGain() noexcept
    {
        const double z = intensityPot * loadR / (intensityPot + loadR);
        return z / (sourceR + z);
    }

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        oscillator.prepare (sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), {});
        reset();
    }

    void setControls (const AmpControls& c) noexcept
    {
        controls = c;
        oscillator.setRate (c.speed, c.syncHz);
    }

    void reset() noexcept
    {
        oscillator.reset();
        wasPlaying = false;
        runningIntensity = controls.intensity;
        for (auto& ch : channels)
            ch.capacitor = 0.0;
    }

    bool syncInRange() const noexcept { return oscillator.syncInRange(); }
    double currentHz() const noexcept { return oscillator.currentHz(); }
    double phaseError() const noexcept { return oscillator.phaseError(); }
    double getGain() const noexcept   { return shownGain.load(); }

    void process (float* const* data, int numChannels, int numSamples, const SongPosition& song = {}) noexcept
    {
        if (numSamples <= 0)
            return;
        const int count = std::min (numChannels, (int) channels.size());
        const double capR = 1.0 / (2.0 * couplingC * sampleRate);    // trapezoidal companion
        const double norm = 1.0 / darkGain();

        // Intensity moves sample by sample across the block, as the pot would
        const double fromIntensity = runningIntensity, toIntensity = controls.intensity;
        runningIntensity = toIntensity;
        double g = 1.0;

        if (song.playing && ! wasPlaying)
            oscillator.transportStarted (syncPhase (song.division, song.ppq));
        wasPlaying = song.playing;

        for (int n = 0; n < numSamples; ++n)
        {
            const auto out = oscillator.next ([&] (double& phase)
            {
                if (! song.playing)
                    return false;
                phase = syncPhase (song.division, song.ppq + n * song.ppqPerSample);
                return true;
            });
            const double cell = out[0] > 0.0 ? 1.0 / out[0] : 1e12;    // dark before prepare()
            const double bottom = wiperToGround (fromIntensity + (toIntensity - fromIntensity) * (n + 1) / numSamples);
            const double top = intensityPot - bottom;
            const double shunt = top + bottom * cell / (bottom + cell);
            const double z = shunt * loadR / (shunt + loadR);
            g = z / (sourceR + z) * norm;

            for (int ch = 0; ch < count; ++ch)
            {
                auto& s = channels[(size_t) ch];
                const double in = std::isfinite (data[ch][n]) ? data[ch][n] : 0.0;
                const double i = (in - s.capacitor) / (sourceR + z + capR);
                const double v = s.capacitor + capR * i;
                s.capacitor = 2.0 * v - s.capacitor;
                data[ch][n] = (float) (i * z * norm);
            }
        }
        shownGain.store (g);
    }

private:
    struct Channel { double capacitor = 0.0; };

    AmpControls controls;
    double sampleRate = 48000.0;
    Oscillator oscillator;
    bool wasPlaying = false;
    double runningIntensity = 0.5;
    std::vector<Channel> channels;
    RelaxedValue shownGain;
};

//==============================================================================
/**
    The harmonic model's oscillator and LFO network: an early-1960s amp's harmonic tremolo. Nodes:
    the oscillator's plate, ladder and cathode; the follower's cathode; the LFO filter (A, N); the
    Intensity wiper W; the phase splitter's grid, junction, cathode and plate; and the two
    couplings and grids of the modulated stage.

    - Oscillator (half a 12AX7): plate 470k from B+ (350 V), .05 uF to ground; cathode
      4.7k || 25 uF; the ladder .02 into Speed (4M reverse-log rheostat + 100k), .01 into 1M (to
      the cathode), .01 into 1M, back to its grid.
    - Cathode follower (the other half), its grid on the oscillator's plate, cathode 470k to
      ground; then 8.2M into .02 in series with N's .1 uF to ground, a low-pass at 1.2 Hz.
    - Intensity (10M reverse log) from N to ground, the wiper W with .1 uF to ground and .01 into
      the split-load phase splitter (56k plate load from 370 V, 1.5k + 56k cathode, grid 1M to the
      junction), its plate and cathode each .1 uF to ground.
    - Each splitter output: .05 uF and 1M into a grid of the modulated stage, 1M to ground: the
      top grid (high band) from the plate, the bottom (low band) from the cathode.
*/
struct HarmonicDesign
{
    static constexpr int nodes = 17;
    enum Node { plate, ladderX, ladderY, grid, cathode, follower, filterA, filterN, wiper,
                splitGrid, splitJunction, splitCathode, splitPlate, topCoupling, topGrid, bottomCoupling, bottomGrid };
    static constexpr int kickNode = grid;

    static constexpr double oscillatorSupply = 350.0, splitterSupply = 370.0;
    static constexpr double plateLoad = 470e3, plateC = 0.05e-6, cathodeR = 4.7e3, cathodeC = 25e-6;
    static constexpr double C1 = 0.02e-6, C2 = 0.01e-6, C3 = 0.01e-6, ladderR = 1e6;
    static constexpr double speedPot = 4e6, speedStop = 100e3;
    static constexpr double followerR = 470e3, filterR = 8.2e6, filterC1 = 0.02e-6, filterC2 = 0.1e-6;
    static constexpr double intensityPot = 10e6, potEnd = 100.0, wiperC = 0.1e-6, splitterC = 0.01e-6;
    static constexpr double splitLoad = 56e3, splitCathodeR1 = 1.5e3, splitCathodeR2 = 56e3, splitGridR = 1e6;
    static constexpr double splitOutputC = 0.1e-6, gridC = 0.05e-6, gridSeriesR = 1e6, gridR = 1e6;

    struct Handles { int speed = 0, intensityTop = 0, intensityBottom = 0; };
    struct Extra   { double last = 0.0; bool rising = false; };
    using Outputs = std::array<double, 2>;   // the top and bottom grids' LFO

    /** The nodes past the Intensity pot, whose LFO scales with it. */
    static constexpr std::array<int, 9> pastIntensity { wiper, splitGrid, splitJunction, splitCathode, splitPlate,
                                                        topCoupling, topGrid, bottomCoupling, bottomGrid };

    /** A cycle's start counts only with at least this much LFO between the grids: at low
        Intensity the pot leaves microvolts, too close to the solver's tolerance to time. */
    static constexpr double eventFloorVolts = 1e-3;

    /** The wiper's gain at a rate: the pot's division, and its source resistance into the
        wiper's .1 uF (N taken as stiff). */
    static double wiperGain (double intensity, double hz) noexcept
    {
        const auto [top, bottom] = intensityOhms (intensity);
        const double source = top * bottom / (top + bottom);
        const double w = 2.0 * pi * hz * wiperC * source;
        return bottom / (top + bottom) / std::sqrt (1.0 + w * w);
    }

    /** The pot's two halves at an Intensity setting: wiper to N, wiper to ground. */
    static std::pair<double, double> intensityOhms (double intensity) noexcept
    {
        const double t = ModulationDsp::reverseLogTaper (std::clamp (intensity, 0.0, 1.0));
        return { std::max (potEnd, intensityPot * (1.0 - t)), std::max (potEnd, intensityPot * t) };
    }

    template <class Net>
    static Handles build (Net& c)
    {
        constexpr int gnd = Net::ground;
        Handles h;
        c.supply (plate, oscillatorSupply, plateLoad);
        c.capacitor (plate, gnd, plateC);
        c.capacitor (plate, ladderX, C1);
        h.speed = c.resistor (ladderX, gnd, speedStop + speedPot);
        c.capacitor (ladderX, ladderY, C2);
        c.resistor (ladderY, cathode, ladderR);
        c.capacitor (ladderY, grid, C3);
        c.resistor (grid, gnd, ladderR);
        c.resistor (cathode, gnd, cathodeR);
        c.capacitor (cathode, gnd, cathodeC);
        c.triode (grid, plate, cathode);

        c.triode (plate, gnd, follower, oscillatorSupply);
        c.resistor (follower, gnd, followerR);
        c.resistor (follower, filterA, filterR);
        c.capacitor (filterA, filterN, filterC1);
        c.capacitor (filterN, gnd, filterC2);

        const auto [top, bottom] = intensityOhms (1.0);
        h.intensityTop = c.resistor (filterN, wiper, top);
        h.intensityBottom = c.resistor (wiper, gnd, bottom);
        c.capacitor (wiper, gnd, wiperC);
        c.capacitor (wiper, splitGrid, splitterC);

        c.resistor (splitGrid, splitJunction, splitGridR);
        c.resistor (splitCathode, splitJunction, splitCathodeR1);
        c.resistor (splitJunction, gnd, splitCathodeR2);
        c.capacitor (splitCathode, gnd, splitOutputC);
        c.supply (splitPlate, splitterSupply, splitLoad);
        c.capacitor (splitPlate, gnd, splitOutputC);
        c.triode (splitGrid, splitPlate, splitCathode);

        c.capacitor (splitPlate, topCoupling, gridC);
        c.resistor (topCoupling, topGrid, gridSeriesR);
        c.resistor (topGrid, gnd, gridR);
        c.capacitor (splitCathode, bottomCoupling, gridC);
        c.resistor (bottomCoupling, bottomGrid, gridSeriesR);
        c.resistor (bottomGrid, gnd, gridR);
        return h;
    }

    static std::array<double, nodes> guess()
    {
        std::array<double, nodes> g {};
        g[plate] = 180.0; g[cathode] = 1.6; g[follower] = 175.0; g[filterA] = 175.0;
        g[splitGrid] = 65.0; g[splitJunction] = 65.0; g[splitCathode] = 67.0; g[splitPlate] = 300.0;
        return g;
    }

    /** True at the top grid's LFO peak against the bottom's (the high band at its loudest, the
        low band at its quietest: a cycle's start). */
    template <class Net>
    static bool advance (const Net& c, Extra& e, double) noexcept
    {
        const double d = c.voltage (topGrid) - c.voltage (bottomGrid);
        const bool peak = e.rising && d < e.last && e.last > eventFloorVolts;
        e.rising = d > e.last;
        e.last = d;
        return peak;
    }

    template <class Net>
    static Outputs outputs (const Net& c, const Extra&) noexcept
    {
        return { c.voltage (topGrid), c.voltage (bottomGrid) };
    }
};

/**
    The harmonic model's signal path. The signal S (the channel's output, taken as a stiff source)
    splits into two bands into the grids of a 7025 whose halves share a cathode (4.7k || 4 uF), each
    with 100k from 370 V; two 470k resistors mix the plates.

    - High band: 250 pF into the top grid's 0.5M (1M to ground, 1M back to the splitter), with the
      triode's Miller capacitance (about 90 pF) at the grid: a high-pass at 0.94 kHz, level 250/340.
    - Low band: 220k into .01 uF to ground, then .005 uF into the bottom grid's 0.5M: a hump around
      50-70 Hz.
    - Each grid: the LFO from the network above, plus its band, through 0.5M (the grid's own
      resistance, which grid current works against).
    - The stage solved per sample (plates, shared cathode, grids) from the tube's curves, so the
      gain modulation and its distortion come from the tube. The mixing node is taken as unloaded,
      so the 470k pair is 940k between the plates.
    - Drive sets the volts at S for full scale, from 2 V peak at 0 dB; the output is scaled back by
      as much, and normalized so the high band alone, well above its corner, at the tube's resting
      bias, gives unity. The stage runs at twice the sample rate, so the harmonics of a hard-driven
      one don't fold back.
    - After the mix, two couplings (into the phase inverter, and on to the power tubes), taken as
      20 Hz each.
    - The LFO alone moves the plates too: driven this hard, the halves' currents don't sum to a
      constant, so they move together at twice the LFO's rate, which the mix doesn't cancel. In the
      amp the output transformer and the speaker take that thump. Here a stage with no signal, on
      the same LFO, gives it, and it's subtracted from every channel: with no signal in, nothing
      comes out, however far a low Drive scales the output up.
*/
class Harmonic
{
public:
    using Oscillator = AmpOscillator<HarmonicDesign>;

    static constexpr double stageSupply = 370.0, stageLoad = 100e3, mixR = 470e3;
    static constexpr double stageCathodeR = 4.7e3, stageCathodeC = 4e-6, gridSourceR = 0.5e6;
    static constexpr double highC = 250e-12, millerC = 90e-12;
    static constexpr double lowR = 220e3, lowC1 = 0.01e-6, lowC2 = 0.005e-6;
    static constexpr double fullScaleVolts = 2.0, couplingHz = 20.0, driveGlideSeconds = 0.025;
    static constexpr int oversampling = 2;

    static double minHz() noexcept { return Oscillator::minHz(); }
    static double maxHz() noexcept { return Oscillator::maxHz(); }
    static double speedHz (double speed) noexcept { return Oscillator::speedHz (speed); }

    static double highBandHz() noexcept    { return 1.0 / (2.0 * pi * gridSourceR * (highC + millerC)); }

    /** The volts at S for a full-scale sample, at a Drive setting. */
    static double inputScaleFor (double driveDb) noexcept { return fullScaleVolts * std::pow (10.0, driveDb / 20.0); }
    static double highBandLevel() noexcept { return highC / (highC + millerC); }

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        oscillator.prepare (sampleRate);

        highBand.set (highBandHz(), sampleRate);
        lowBand.setAnalog (0.0, lowC2 * gridSourceR, 0.0,
                           1.0, lowC2 * gridSourceR + lowR * (lowC1 + lowC2), lowR * gridSourceR * lowC1 * lowC2, sampleRate);
        outputHighPass.set (couplingHz, sampleRate);
        driveGlide = 1.0 - std::exp (-1.0 / (driveGlideSeconds * sampleRate));

        channels.assign ((size_t) std::max (1, numChannels), {});
        for (auto& ch : channels)
            buildStage (ch, 1.0 / (oversampling * sampleRate));
        buildStage (silent, 1.0 / sampleRate);
        restingGain = stageGain (channels.front());
        setControls (controls);    // the oscillator's circuit was built anew, at full Intensity
        reset();
    }

    void setControls (const AmpControls& c) noexcept
    {
        controls = c;
        oscillator.setRate (c.speed, c.syncHz);
        const auto [top, bottom] = HarmonicDesign::intensityOhms (c.intensity);
        auto& net = oscillator.circuit();
        net.setResistor (oscillator.getHandles().intensityTop, top);
        net.setResistor (oscillator.getHandles().intensityBottom, bottom);
    }

    void reset() noexcept
    {
        oscillator.reset();
        wasPlaying = false;
        runningDriveDb = controls.driveDb;

        scaleToIntensity();

        // Each channel's stage settled with its grids at the LFO it starts from (the top of the
        // cycle), so a reset doesn't step the grids
        const auto lfo = oscillator.outputsNow();
        const auto settle = [&] (Channel& ch)
        {
            ch.stage.setState (restState);
            ch.stage.setSupply (ch.topSource, lfo[0]);
            ch.stage.setSupply (ch.bottomSource, lfo[1]);
            ch.stage.solveOperatingPoint (restState.x, 1);
        };
        settle (silent);
        for (auto& ch : channels)
        {
            settle (ch);
            ch.high.reset();
            ch.low.reset();
            ch.output.reset();
            ch.output2.reset();
            ch.os.reset();
        }
    }

    bool syncInRange() const noexcept { return oscillator.syncInRange(); }
    double currentHz() const noexcept { return oscillator.currentHz(); }
    double phaseError() const noexcept { return oscillator.phaseError(); }

    /** For the tests: the LFO on the top grid at the oscillator's latest step. */
    double topGridNow() const noexcept { return oscillator.outputsNow()[0]; }

    /** The LFO on the top grid now (the bottom's is its opposite). */
    double getTopGridVolts() const noexcept { return shownTop.load(); }

    /** The modulated stage's shared cathode at rest, in volts. */
    double restingCathodeVolts() const noexcept { return restState.x[(size_t) stageCathode]; }

    void process (float* const* data, int numChannels, int numSamples, const SongPosition& song = {}) noexcept
    {
        if (numSamples <= 0)
            return;
        const int count = std::min (numChannels, (int) channels.size());
        double top = 0.0;

        // Drive glides, and the output's compensation with it: slowly enough that what the filters
        // still hold from a high Drive isn't made louder as it's turned down
        const bool driveMoving = std::abs (controls.driveDb - runningDriveDb) > 1.0e-6;
        double inputScale = inputScaleFor (runningDriveDb);

        if (song.playing && ! wasPlaying && oscillator.transportStarted (syncPhase (song.division, song.ppq)))
            scaleToIntensity();
        wasPlaying = song.playing;

        for (int n = 0; n < numSamples; ++n)
        {
            const auto lfo = oscillator.next ([&] (double& phase)
            {
                if (! song.playing)
                    return false;
                phase = syncPhase (song.division, song.ppq + n * song.ppqPerSample);
                return true;
            });
            top = lfo[0];
            if (driveMoving)
            {
                runningDriveDb += driveGlide * (controls.driveDb - runningDriveDb);
                inputScale = inputScaleFor (runningDriveDb);
            }
            const double outputScale = -1.0 / (restingGain * highBandLevel() * inputScale);

            silent.stage.setSupply (silent.topSource, lfo[0]);
            silent.stage.setSupply (silent.bottomSource, lfo[1]);
            silent.stage.step();
            const double thump = mixOf (silent);

            for (int ch = 0; ch < count; ++ch)
            {
                auto& s = channels[(size_t) ch];
                const double x = std::isfinite (data[ch][n]) ? inputScale * data[ch][n] : 0.0;
                const double high = highBandLevel() * s.high.process (x, highBand);
                const double low = s.low.process (x, lowBand);
                double highs[oversampling], lows[oversampling];
                s.os.up (high, low, highs, lows);
                for (int j = 0; j < oversampling; ++j)
                {
                    s.stage.setSupply (s.topSource, lfo[0] + highs[j]);
                    s.stage.setSupply (s.bottomSource, lfo[1] + lows[j]);
                    s.stage.step();
                    highs[j] = mixOf (s) - thump;
                }
                const double coupled = s.output2.process (s.output.process (s.os.down (highs), outputHighPass), outputHighPass);
                data[ch][n] = (float) (outputScale * coupled);
            }
        }
        shownTop.store (top);
    }

private:
    /** The settled states were taken at full Intensity: the LFO past the pot is scaled to the
        Intensity set, by the wiper's gain at the oscillator's rate, so a low Intensity doesn't
        start with a full-Intensity swing on the grids. */
    void scaleToIntensity() noexcept
    {
        const double hz = oscillator.currentHz();
        oscillator.scaleFromRest (HarmonicDesign::pastIntensity,
                                  HarmonicDesign::wiperGain (controls.intensity, hz) / HarmonicDesign::wiperGain (1.0, hz));
    }

    enum StageNode { topPlate, bottomPlate, stageCathode, topGridNode, bottomGridNode, stageNodes };
    using Stage = Circuit<stageNodes>;

    /** The two bands up to the stage's rate, and its mix back down. */
    struct BandOversampler
    {
        SaturationDsp::Oversampler<oversampling> top, bottom;

        void reset() noexcept { top.reset(); bottom.reset(); }
        void up (double high, double low, double* highs, double* lows) noexcept { top.up (high, highs); bottom.up (low, lows); }
        double down (const double* mix) noexcept { return top.down (mix); }
    };

    struct Channel
    {
        Stage stage;
        int topSource = 0, bottomSource = 0;
        ModulationDsp::HighPassState high, output, output2;
        ModulationDsp::BiquadState low;
        BandOversampler os;
    };

    /** The mix of a stage's plates, in volts. */
    static double mixOf (const Channel& ch) noexcept
    {
        return 0.5 * (ch.stage.voltage (topPlate) + ch.stage.voltage (bottomPlate));
    }

    void buildStage (Channel& ch, double timeStep)
    {
        constexpr int gnd = Stage::ground;
        auto& c = ch.stage;
        c.supply (topPlate, stageSupply, stageLoad);
        c.supply (bottomPlate, stageSupply, stageLoad);
        c.resistor (topPlate, bottomPlate, 2.0 * mixR);
        c.resistor (stageCathode, gnd, stageCathodeR);
        c.capacitor (stageCathode, gnd, stageCathodeC);
        ch.topSource = c.supply (topGridNode, 0.0, gridSourceR);
        ch.bottomSource = c.supply (bottomGridNode, 0.0, gridSourceR);
        c.triode (topGridNode, topPlate, stageCathode);
        c.triode (bottomGridNode, bottomPlate, stageCathode);
        c.setTimeStep (timeStep);
        c.solveOperatingPoint ({ 335.0, 335.0, 3.3, 0.0, 0.0 });
        restState = c.getState();
    }

    /** The mix's gain per volt on the top grid alone, with the cathode bypassed, at rest: the
        tube's slope and plate resistance into the loads and the 940k between the plates. */
    double stageGain (const Channel& ch) const noexcept
    {
        const double vk = ch.stage.voltage (stageCathode);
        double gm, gp;
        Triode::plate (-vk, ch.stage.voltage (topPlate) - vk, gm, gp);
        const double g0 = 1.0 / stageLoad + gp, gm2 = 1.0 / (2.0 * mixR);
        // Nodes v1, v2: (g0 + gm2) v1 - gm2 v2 = -gm; -gm2 v1 + (g0 + gm2) v2 = 0
        const double a = g0 + gm2, det = a * a - gm2 * gm2;
        const double v1 = -gm * a / det, v2 = -gm * gm2 / det;
        return -0.5 * (v1 + v2);
    }

    AmpControls controls;
    double sampleRate = 48000.0;
    Oscillator oscillator;
    ModulationDsp::HighPassCoefficients highBand, outputHighPass;
    ModulationDsp::BiquadCoefficients lowBand;
    std::vector<Channel> channels;
    Channel silent;    // the LFO with no signal, for its thump
    typename Stage::State restState;
    double restingGain = 1.0, runningDriveDb = 0.0, driveGlide = 1.0;
    bool wasPlaying = false;
    RelaxedValue shownTop;
};

/**
    For an editor's picture: how the model's level moves over the first `seconds` after it
    starts at these controls. It plays steady tones through the whole model (its oscillator,
    lamp and cell or VCA, its filters and tube) on a copy, at 16 kHz, and gives each tone's gain
    (1 = unity) in `points` equal slices: the peak, for one tone, or each tone's own amplitude,
    picked out by demodulating, for several (the harmonic model's lows and highs). A few to about
    50 ms; not for the audio thread (it allocates).
*/
template <typename Model, typename ModelControls>
std::vector<std::vector<float>> previewLevels (const ModelControls& controls, const std::vector<double>& tones, double seconds, int points)
{
    constexpr double rate = 16000.0, pi2 = 2.0 * 3.14159265358979323846;
    const double amplitude = 0.5 / (double) std::max<size_t> (1, tones.size());
    auto model = std::make_unique<Model>();
    model->setControls (controls);
    model->prepare (rate, 1);
    model->reset();

    const int total = (int) (seconds * rate);
    std::vector<float> audio ((size_t) total, 0.0f);
    for (int i = 0; i < total; ++i)
    {
        double x = 0.0;
        for (auto hz : tones)
            x += amplitude * std::sin (pi2 * hz * i / rate);
        audio[(size_t) i] = (float) x;
    }
    for (int i = 0; i < total; i += 256)
    {
        float* block = audio.data() + i;
        model->process (&block, 1, std::min (256, total - i));
    }

    std::vector<std::vector<float>> levels (tones.size(), std::vector<float> ((size_t) std::max (points, 1), 0.0f));
    const auto sliceOf = [&] (int i) { return (size_t) std::min (points - 1, (int) ((long long) i * points / total)); };
    if (tones.size() == 1)
    {
        for (int i = 0; i < total; ++i)
        {
            auto& level = levels[0][sliceOf (i)];
            level = std::max (level, (float) (std::abs (audio[(size_t) i]) / amplitude));
        }
        return levels;
    }

    // Each tone's amplitude: its in-phase and quadrature parts, through two 25 Hz low-passes
    const double smooth = 1.0 - std::exp (-pi2 * 25.0 / rate);
    for (size_t t = 0; t < tones.size(); ++t)
    {
        double i1 = 0.0, q1 = 0.0, i2 = 0.0, q2 = 0.0;
        for (int i = 0; i < total; ++i)
        {
            const double phase = pi2 * tones[t] * i / rate, y = audio[(size_t) i];
            i1 += smooth * (2.0 * y * std::cos (phase) - i1);
            q1 += smooth * (2.0 * y * std::sin (phase) - q1);
            i2 += smooth * (i1 - i2);
            q2 += smooth * (q1 - q2);
            levels[t][sliceOf (i)] = (float) (std::sqrt (i2 * i2 + q2 * q2) / amplitude);
        }
    }
    return levels;
}
}
