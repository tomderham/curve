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
#include <type_traits>
#include <vector>
#include "PhaserDsp.h"
#include "TremoloDsp.h"

//==============================================================================
/**
    The Envelope Filter node's processing: filters whose frequency follows the playing, a pedal or
    an LFO.

    - Optical: a 1970s-90s envelope filter pedal's circuit, component by component: a Wien-bridge
      peak in an op-amp's positive feedback, tuned by a dual light-dependent resistor whose LED a
      rectified, amplified copy of the input lights.
    - Synth: a 1990s studio envelope filter: an envelope follower (or gate) sweeping a 24 dB/oct
      low-pass that self-oscillates, a VCA, and an LFO.
    - Trigger: a 1990s triggered filter pedal: each note past a threshold fires an attack/decay
      sweep, lighting the LED of an optical state-variable filter (high-pass, band-pass or
      low-pass).
    - Wah: a classic inductor wah's circuit, component by component: two transistors, the
      inductor, and the rocker's pot.

    Every model's filter is driven by one control value, which comes from the playing (Envelope),
    from Position (Pedal) or from an LFO. Each channel has its own filter. No latency, no
    allocation after prepare().
*/
namespace EnvelopeFilterDsp
{
constexpr double pi = 3.14159265358979323846;

/** 0 dBFS at the input, in volts peak: a hot pickup's peaks. */
constexpr double voltsAtFullScale = 0.5;

/** An input sample, or silence in place of a NaN or infinity, which would otherwise stay in the
    filters' and circuits' state for good. */
inline double finite (float x) noexcept { return std::isfinite (x) ? (double) x : 0.0; }

using TremoloDsp::RelaxedValue;
using TremoloDsp::Swing;

/** A one-pole smoother's coefficient for a time constant. */
inline double smoothingFor (double seconds, double sampleRate) noexcept
{
    return seconds > 0.0 ? 1.0 - std::exp (-1.0 / (seconds * sampleRate)) : 1.0;
}

//==============================================================================
/**
    Twice the sample rate and back: two-path polyphase all-pass half-bands (elliptic, 6
    coefficients, 80 dB down from 0.3 of the 2x rate), designed by Valenzuela and Constantinides'
    method. Minimum phase: a few samples' group delay in the bass, no latency to report.
*/
namespace HalfBand
{
    constexpr int numCoefficients = 6;
    constexpr double transition = 0.05;

    inline const std::array<double, numCoefficients>& coefficients()
    {
        static const std::array<double, numCoefficients> c = []
        {
            std::array<double, numCoefficients> result {};
            double k = std::tan ((1.0 - transition * 2.0) * pi / 4.0);
            k *= k;
            const double kk = std::pow (1.0 - k * k, 0.25);
            const double e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
            const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
            const int order = numCoefficients * 2 + 1;

            for (int index = 0; index < numCoefficients; ++index)
            {
                const int c1 = index + 1;
                double num = 0.0, den = 0.0, term = 0.0, sign = 1.0;
                for (int i = 0; i == 0 || std::abs (term) > 1e-100; ++i, sign = -sign)
                {
                    term = std::pow (q, i * (i + 1)) * std::sin ((i * 2 + 1) * c1 * pi / order) * sign;
                    num += term;
                }
                sign = -1.0;
                for (int i = 1; i == 1 || std::abs (term) > 1e-100; ++i, sign = -sign)
                {
                    term = std::pow (q, i * i) * std::cos (i * 2 * c1 * pi / order) * sign;
                    den += term;
                }
                const double ww = num * std::pow (q, 0.25) / (den + 0.5), w2 = ww * ww;
                const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
                result[(size_t) index] = (1.0 - x) / (1.0 + x);
            }
            return result;
        }();
        return c;
    }

    /** One path: first-order all-passes at the low rate, taking every other coefficient. */
    struct Path
    {
        std::array<double, numCoefficients / 2> x1 {}, y1 {};

        double process (double x, int first) noexcept
        {
            const auto& a = coefficients();
            for (size_t i = 0; i < x1.size(); ++i)
            {
                const double y = a[(size_t) first + 2 * i] * (x - y1[i]) + x1[i];
                x1[i] = x;
                y1[i] = y;
                x = y;
            }
            return x;
        }
    };

    struct Up
    {
        Path even, odd;

        /** Two samples at 2x, in time order, for one at the host rate. */
        void process (double x, double& first, double& second) noexcept
        {
            first = even.process (x, 0);
            second = odd.process (x, 1);
        }
    };

    struct Down
    {
        Path even, odd;

        /** One sample at the host rate from two at 2x, in time order. */
        double process (double first, double second) noexcept
        {
            return 0.5 * (even.process (second, 0) + odd.process (first, 1));
        }
    };
}

//==============================================================================
/**
    A light-dependent resistor lit by an LED: a VTL5C4/2-class optocoupler, the Phaser's cell.
    Its static curve, and two parts in parallel: a fast one, two thirds of the conductance, that
    follows the light within a few ms, and a slow one whose resistance, once the light falls,
    rises at a steady rate. The slow part gives these filters their tail.
*/
struct Cell
{
    void prepare (double sampleRate) noexcept
    {
        using namespace PhaserDsp::OpticalCircuit;
        period = 1.0 / sampleRate;
        turnOn = 1.0 - std::exp (-period / turnOnSeconds);
        fastOff = 1.0 - std::exp (-period / fastTurnOffSeconds);
    }

    void settle (double milliamps) noexcept
    {
        const double g = 1.0 / PhaserDsp::Optical::ldrOhms (milliamps);
        fastG = 2.0 / 3.0 * g;
        slowG = g / 3.0;
    }

    void step (double milliamps) noexcept
    {
        using namespace PhaserDsp::OpticalCircuit;
        const double g = 1.0 / PhaserDsp::Optical::ldrOhms (milliamps);
        const double fastTarget = 2.0 / 3.0 * g, slowTarget = g / 3.0;
        fastG += (fastTarget > fastG ? turnOn : fastOff) * (fastTarget - fastG);

        if (slowTarget >= slowG)
            slowG += turnOn * (slowTarget - slowG);
        else
            slowG = std::max (slowTarget, 1.0 / (1.0 / slowG + slowRiseOhmsPerSecond * period));
    }

    double ohms() const noexcept { return 1.0 / (fastG + slowG); }

    double period = 1.0 / 48000.0, turnOn = 0.0, fastOff = 0.0;
    double fastG = 1e-6, slowG = 1e-6;
};

//==============================================================================
/** What drives the filter. */
enum class Source { envelope = 0, pedal = 1, lfo = 2 };

/** The LFO: about 0.1 to 100 Hz; triangle, square, ramp up, ramp down. */
struct LfoControls
{
    double hz = 1.0;
    int wave = 0;
    double depth = 0.5;     // 0-1
};

class Lfo
{
public:
    enum Wave { triangle = 0, square = 1, rampUp = 2, rampDown = 3 };

    static constexpr double minHz = 0.1, maxHz = 100.0;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        edge = smoothingFor (0.0003, sampleRate);   // softens the square's and ramps' jumps, against clicks
        reset();
    }

    /** At the bottom of its cycle. */
    void reset() noexcept
    {
        phase = 0.0;
        value = -1.0;
    }

    /** The value now, -1 to 1, then a step on. */
    double next (const LfoControls& c) noexcept
    {
        value += edge * (shape (c.wave, phase) - value);
        phase += std::clamp (c.hz, minHz, maxHz) / sampleRate;
        phase -= std::floor (phase);
        return value;
    }

    static double shape (int wave, double p) noexcept
    {
        switch (wave)
        {
            case square:   return p < 0.5 ? -1.0 : 1.0;
            case rampUp:   return -1.0 + 2.0 * p;
            case rampDown: return 1.0 - 2.0 * p;
            default:       return p < 0.5 ? -1.0 + 4.0 * p : 3.0 - 4.0 * p;
        }
    }

    double getPhase() const noexcept { return phase; }

private:
    double sampleRate = 48000.0, edge = 1.0, phase = 0.0, value = -1.0;
};

/** The control value, 0 to 1, from Position or the LFO: Position smoothed (MIDI's coarse steps
    arrive at irregular times), the LFO swept from 0 up to its Depth. */
struct SourceControls
{
    Source source = Source::envelope;
    double position = 0.0;  // 0-1, heel to toe
    LfoControls lfo;
};

class SourceSignal
{
public:
    void prepare (double sampleRate) noexcept
    {
        smoothing = smoothingFor (0.005, sampleRate);
        lfo.prepare (sampleRate);
    }

    void reset (double position) noexcept
    {
        stage1 = stage2 = position;
        lfo.reset();
        lastLfo = -1.0;
    }

    /** One sample on: the smoothed Position and the LFO, whichever is used. */
    void step (const SourceControls& c) noexcept
    {
        const double target = std::clamp (c.position, 0.0, 1.0);
        stage1 += smoothing * (target - stage1);
        stage2 += smoothing * (stage1 - stage2);
        lastLfo = lfo.next (c.lfo);
    }

    double position() const noexcept { return stage2; }
    double lfoValue() const noexcept { return lastLfo; }
    double lfoSweep (const SourceControls& c) const noexcept { return std::clamp (c.lfo.depth, 0.0, 1.0) * 0.5 * (1.0 + lastLfo); }

    /** The value that stands in for the envelope, for Pedal and LFO. */
    double value (const SourceControls& c) const noexcept { return c.source == Source::lfo ? lfoSweep (c) : position(); }

private:
    double smoothing = 1.0, stage1 = 0.0, stage2 = 0.0, lastLfo = -1.0;
    Lfo lfo;
};

//==============================================================================
/**
    An envelope follower in the manner of a 1990s studio envelope filter's: a full-wave rectifier
    and integrator, a 12 dB/oct low-pass at 75 Hz, then a shaper whose Attack and Release limit
    how fast the control voltage may rise and fall (at zero they have no effect). In Gate mode a
    Schmitt trigger on the smoothed level switches the control fully on or off.
*/
struct FollowerControls
{
    double sensitivityDb = 12.0;    // gain into the follower
    double attack = 0.0;            // seconds to rise from 0 to full, 0 to 2
    double release = 0.3;           // seconds to fall from full to 0, 0 to 5
    bool gate = false;
};

class Follower
{
public:
    static constexpr double lowPassHz = 75.0, integratorSeconds = 0.002;
    static constexpr double gateOn = 0.5, gateOff = 0.35;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        integrator = smoothingFor (integratorSeconds, sampleRate);
        const double w = 2.0 * pi * lowPassHz;
        lowPass.setAnalog (1.0, 0.0, 0.0, 1.0, std::sqrt (2.0) / w, 1.0 / (w * w), sampleRate);
        reset();
    }

    void reset() noexcept
    {
        integrated = 0.0;
        filter.reset();
        level = cv = 0.0;
        open = false;
    }

    /** Takes a rectified input (digital full scale) and returns the control voltage, 0 to 1. */
    double process (double rectified, const FollowerControls& c) noexcept
    {
        integrated += integrator * (rectified - integrated);
        // A sine's rectified mean is 2/pi of its peak: scaled back, the level reads the peak
        level = std::max (0.0, filter.process (integrated, lowPass)) * 0.5 * pi * std::pow (10.0, c.sensitivityDb / 20.0);

        double target;
        if (c.gate)
        {
            if (open && level < gateOff)       open = false;
            else if (! open && level > gateOn) open = true;
            target = open ? 1.0 : 0.0;
        }
        else
        {
            target = rail (level);
        }

        // The shaper: a slew limit, in full scale per second
        const double up = c.attack > 0.0 ? 1.0 / (c.attack * sampleRate) : 1.0;
        const double down = c.release > 0.0 ? 1.0 / (c.release * sampleRate) : 1.0;
        cv += std::clamp (target - cv, -down, up);
        return cv;
    }

    double getLevel() const noexcept { return level; }
    double getCv() const noexcept    { return cv; }
    bool isOpen() const noexcept     { return open; }

    /** The control voltage's ceiling: linear to 0.85, then a smooth knee into 1. */
    static double rail (double v) noexcept { return Swing { 1.0, 1.0 } (v); }

private:
    double sampleRate = 48000.0, integrator = 1.0, integrated = 0.0, level = 0.0, cv = 0.0;
    bool open = false;
    ModulationDsp::BiquadCoefficients lowPass;
    ModulationDsp::BiquadState filter;
};

//==============================================================================
//==============================================================================
/** Component values for the Optical model, from a trace of the pedal's circuit. */
namespace OpticalCircuit
{
    constexpr double supply = 9.0, reference = 4.5;

    // Input and filter: 10k and 0.01u in, 100k to Y, Y to the reference by 100k and to the op-amp's
    // - input by 220k, 430k feedback; the Wien bridge in the positive feedback
    constexpr double Rin = 10e3, Cin = 0.01e-6, Rxy = 100e3, Ryref = 100e3, Rym = 220e3, Rfeedback = 430e3;
    constexpr double Rwien = 220e3, Cwien = 0.02e-6;
    constexpr double Cout = 0.05e-6, Rload = 1e6;

    // The envelope amplifier: 2.2M feedback, 10k, the Level pot (100k, reverse log) and 0.1u to ground.
    // The detector: 4.7u, a 1N4148 clamp, a 1N4148 into 1u, then 2.2k to the LED. One trace has 470k
    // and 22k: with those the sweep only starts above about -15 dBFS, and tops out near 1 kHz
    constexpr double Rgain = 10e3, Cgain = 0.1e-6, levelPot = 100e3, RampFeedback = 2.2e6;
    constexpr double Cpump = 4.7e-6, Chold = 1e-6, Rled = 2.2e3;

    // The Range pot (100k) between 100k from the supply and 22k to ground, its wiper on the LED
    constexpr double Rtop = 100e3, rangePot = 100e3, Rbottom = 22e3;

    // TL022s on 9 V: about 1.5 V short of each rail; their output stage's resistance
    constexpr Swing opAmp { 3.0, 3.0 };
    constexpr double opAmpOhms = 200.0;

    // 1N4148; the optocoupler's red LED, 1.75 V at 1 mA
    constexpr double diodeIs = 2.52e-9, diodeN = 1.752;
    constexpr double ledN = 2.0, ledVolts = 1.75;

    /** The series cell's resistance over the shunt cell's: a matched pair is within a few per cent.
        This way round the bridge's loop gain stays under 1. */
    constexpr double cellMismatch = 1.01;

    /** Pedal and LFO set the detector's capacitor in place of the envelope, from the LED's voltage
        (as at rest) to the most the envelope holds it at with the LED drawing on it through 2.2k:
        about 3.6 V, short of the 4.8 V (the swing doubled, less two diode drops) it charges to
        unloaded. */
    constexpr double detectorTopVolts = 3.6;
}

struct OpticalControls
{
    double inputDb = 12.0;  // Curve's: how hot the signal into the circuit is, the output matched
    double level = 0.5;     // 0-1: the envelope amplifier's gain
    double range = 0.5;     // 0-1: the LED's bias, where the sweep starts
    SourceControls source;
};

class Optical
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace OpticalCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        source.prepare (sampleRate);
        cell.prepare (sampleRate);
        inputSmoothing = smoothingFor (0.02, sampleRate);
        outputHighPass.set (1.0 / (2.0 * pi * Rload * Cout), sampleRate);

        HalfBand::coefficients();
        channels.assign ((size_t) std::max (0, numChannels), {});
        for (auto& ch : channels)
            buildFilter (ch);

        // The detector's resting point, found here at length; reset() starts from it
        buildDetector();
        detectorRest = { reference, 0.0, 0.0, 1.0 };
        restart (200);
    }

    /** Afresh, as when the pedal is switched on. Cheap enough for the audio thread: the detector
        starts from its last resting point, and the filter rests at the reference throughout. */
    void reset() noexcept { restart (2); }

    void setControls (const OpticalControls& c) noexcept { target = c; }

private:
    void restart (int rounds) noexcept
    {
        using namespace OpticalCircuit;
        if (channels.empty())    // not prepared: no circuits yet
            return;

        source.reset (target.source.position);
        inputGain = std::pow (10.0, target.inputDb / 20.0);
        ampCap = ampCurrent = 0.0;
        updateBias();
        detector.setSupplyOhms (forcedSupply, 1e12);
        detector.setSupply (ampSupply, reference);

        detector.solveOperatingPoint (detectorRest, rounds);
        for (size_t i = 0; i < detectorRest.size(); ++i)
            detectorRest[i] = detector.voltage ((int) i);
        milliamps = ledMilliamps();
        cell.settle (milliamps);

        // Every node of the filter rests at the reference (its supplies and the op-amp's midpoint
        // all sit there), whatever the cells
        std::array<double, 7> rest;
        rest.fill (reference);
        for (auto& ch : channels)
        {
            setCells (ch);
            ch.circuit.setSupply (ch.input, reference);
            ch.circuit.solveOperatingPoint (rest, 1);
            ch.up = {};
            ch.down = {};
            ch.highPass.reset();
            ch.x = 0.0;
        }
        filterHz.store (peakHz());
    }

public:
    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace OpticalCircuit;
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        updateBias();
        const bool forced = target.source.source != Source::envelope;
        detector.setSupplyOhms (forcedSupply, forced ? 10.0 : 1e12);

        const double inputTarget = std::pow (10.0, target.inputDb / 20.0);
        for (int n = 0; n < numSamples; ++n)
        {
            source.step (target.source);
            inputGain += inputSmoothing * (inputTarget - inputGain);

            // The envelope amplifier hears node X of the loudest channel, so a mono source into one
            // side of a stereo node isn't halved
            double x = 0.0;
            for (int ch = 0; ch < used; ++ch)
                if (std::abs (channels[(size_t) ch].x) > std::abs (x))
                    x = channels[(size_t) ch].x;
            detector.setSupply (ampSupply, reference + envelopeAmp (x));
            if (forced)
            {
                // From the LED's own voltage (no current through 22k, as at rest) up to the top
                const double led = detector.voltage (nodeF);
                detector.setSupply (forcedSupply, led + source.value (target.source) * std::max (0.0, detectorTopVolts - led));
            }
            detector.step();
            milliamps = ledMilliamps();
            cell.step (milliamps);

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];
                setCells (s);

                double first, second;
                s.up.process (finite (data[ch][n]) * voltsAtFullScale * inputGain, first, second);
                const double a = stepFilter (s, first);
                const double xa = s.circuit.voltage (nodeX) - reference;
                const double b = stepFilter (s, second);
                s.x = 0.5 * (xa + s.circuit.voltage (nodeX) - reference);

                const double out = s.highPass.process (s.down.process (a, b), outputHighPass);
                data[ch][n] = (float) (out / (voltsAtFullScale * inputGain) * outputTrim);
            }
        }
        filterHz.store (peakHz());
        ledShown.store (milliamps);
    }

    //==============================================================================
    // The circuit's laws, also used by the tests

    /** The envelope amplifier's gain at high frequencies for a Level setting. */
    static double envelopeGain (double level) noexcept
    {
        using namespace OpticalCircuit;
        return 1.0 + RampFeedback / (Rgain + levelPotOhms (level));
    }

    /** The Level pot's resistance in the gain leg: a reverse-log pot, turned up toward 0 ohms. */
    static double levelPotOhms (double level) noexcept
    {
        return OpticalCircuit::levelPot * ModulationDsp::audioTaper (1.0 - std::clamp (level, 0.0, 1.0));
    }

    /** The Range wiper's open voltage and its resistance. */
    static void rangeBias (double range, double& volts, double& ohms) noexcept
    {
        using namespace OpticalCircuit;
        const double t = std::clamp (range, 0.0, 1.0);
        const double top = Rtop + (1.0 - t) * rangePot, bottom = Rbottom + t * rangePot;
        volts = supply * bottom / (top + bottom);
        ohms = top * bottom / (top + bottom);
    }

    /** The Wien bridge's peak for the two cells' resistances. */
    static double peakHzFor (double shuntCell, double seriesCell) noexcept
    {
        using namespace OpticalCircuit;
        const double rp = Rwien * shuntCell / (Rwien + shuntCell), rs = Rwien * seriesCell / (Rwien + seriesCell);
        return 1.0 / (2.0 * pi * Cwien * std::sqrt (rp * rs));
    }

    double getFilterHz() const noexcept      { return filterHz.load(); }
    double getLedMilliamps() const noexcept  { return ledShown.load(); }
    double getCellOhms() const noexcept      { return cell.ohms(); }

    /** For the tests: the detector's capacitor, in volts. */
    double getDetectorVolts() const noexcept { return detector.voltage (nodeE); }

    /** Curve's output trim, 3 dB: the dry signal comes through 2 dB down, the peak about 16 dB
        over that, so a note sweeping through it is about as loud as without it. */
    static constexpr double outputTrim = 0.7;

private:
    // Nodes of the filter circuit: the input after 10k, X, Y, the op-amp's - and + inputs, the
    // series arm's middle, the output
    static constexpr int nodeIn = 0, nodeX = 1, nodeY = 2, nodeMinus = 3, nodePlus = 4, nodeS = 5, nodeOut = 6;
    // The detector's: the amplifier's output, the pump's other side, the hold capacitor, the LED
    static constexpr int nodeA = 0, nodeD = 1, nodeE = 2, nodeF = 3;

    struct Channel
    {
        TremoloDsp::Circuit<7> circuit;
        int input = 0, shuntCell = 0, seriesCell = 0;
        HalfBand::Up up;
        HalfBand::Down down;
        ModulationDsp::HighPassState highPass;
        double x = 0.0;     // node X's signal, for the envelope amplifier
    };

    void buildFilter (Channel& ch)
    {
        using namespace OpticalCircuit;
        auto& c = ch.circuit;
        c.setTimeStep (0.5 / sampleRate);
        ch.input = c.supply (nodeIn, reference, Rin);
        c.capacitor (nodeIn, nodeX, Cin);
        c.resistor (nodeX, nodeY, Rxy);
        c.supply (nodeY, reference, Ryref);
        c.resistor (nodeY, nodeMinus, Rym);
        c.resistor (nodeOut, nodeMinus, Rfeedback);
        c.opAmp (nodePlus, nodeMinus, nodeOut, reference, opAmp, 1e5, opAmpOhms);

        // Shunt arm, + input to the reference: 220k, cell 1, 0.02u (to ground: the same in AC)
        c.supply (nodePlus, reference, Rwien);
        ch.shuntCell = c.supply (nodePlus, reference, 1e6);
        c.capacitor (nodePlus, -1, Cwien);

        // Series arm, from the output: 0.02u, then 220k and cell 2
        c.capacitor (nodeOut, nodeS, Cwien);
        c.resistor (nodeS, nodePlus, Rwien);
        ch.seriesCell = c.resistor (nodeS, nodePlus, 1e6);
    }

    void buildDetector()
    {
        using namespace OpticalCircuit;
        detector = {};
        detector.setTimeStep (1.0 / sampleRate);
        ampSupply = detector.supply (nodeA, reference, opAmpOhms);
        detector.capacitor (nodeA, nodeD, Cpump);
        const TremoloDsp::Circuit<4>::Junction signal { diodeIs, diodeN * 0.02585 };
        detector.diode (-1, nodeD, signal);
        detector.diode (nodeD, nodeE, signal);
        detector.capacitor (nodeE, -1, Chold);
        detector.resistor (nodeE, nodeF, Rled);
        biasSupply = detector.supply (nodeF, 0.0, 1e5);
        detector.diode (nodeF, -1, ledLaw());
        forcedSupply = detector.supply (nodeE, 0.0, 1e12);
    }

    static TremoloDsp::Circuit<4>::Junction ledLaw() noexcept
    {
        using namespace OpticalCircuit;
        const double nvt = ledN * 0.02585;
        return { 1e-3 / std::exp (ledVolts / nvt), nvt };
    }

    double ledMilliamps() const noexcept
    {
        double slope;
        return 1e3 * std::max (0.0, ledLaw().current (detector.voltage (nodeF), slope));
    }

    void updateBias() noexcept
    {
        double volts, ohms;
        rangeBias (target.range, volts, ohms);
        detector.setSupply (biasSupply, volts);
        detector.setSupplyOhms (biasSupply, ohms);
    }

    /** The envelope amplifier: non-inverting, its gain leg (10k, the Level pot, 0.1u) solved by the
        trapezoidal rule. Run out of swing, its - input leaves node X's voltage and follows the
        divider of the feedback and the leg. Returns the output, from the reference. */
    double envelopeAmp (double in) noexcept
    {
        using namespace OpticalCircuit;
        const double r = Rgain + levelPotOhms (target.level), k = 0.5 / (sampleRate * Cgain);
        const double history = ampCap + k * ampCurrent;
        double current = (in - history) / (r + k);
        const double linear = in + RampFeedback * current;
        const double out = opAmp (linear);
        if (std::abs (out - linear) > 1e-15)
            current = (out - history) / (RampFeedback + r + k);
        ampCap = history + k * current;
        ampCurrent = current;
        return out;
    }

    void setCells (Channel& ch) noexcept
    {
        const double ohms = cell.ohms();
        ch.circuit.setSupplyOhms (ch.shuntCell, ohms);
        ch.circuit.setResistor (ch.seriesCell, ohms * OpticalCircuit::cellMismatch);
    }

    double stepFilter (Channel& ch, double volts) noexcept
    {
        ch.circuit.setSupply (ch.input, OpticalCircuit::reference + volts);
        ch.circuit.step();
        return ch.circuit.voltage (nodeOut) - OpticalCircuit::reference;
    }

    double peakHz() const noexcept { return peakHzFor (cell.ohms(), cell.ohms() * OpticalCircuit::cellMismatch); }

    double sampleRate = 48000.0;
    OpticalControls target;
    SourceSignal source;
    Cell cell;
    TremoloDsp::Circuit<4> detector;
    std::array<double, 4> detectorRest {};
    int ampSupply = 0, biasSupply = 0, forcedSupply = 0;
    double ampCap = 0.0, ampCurrent = 0.0, milliamps = 0.0, inputGain = 1.0, inputSmoothing = 1.0;
    std::vector<Channel> channels;
    ModulationDsp::HighPassCoefficients outputHighPass;
    RelaxedValue filterHz, ledShown;
};

//==============================================================================
//==============================================================================
/**
    The Synth model: per channel (or linked), the follower; Env Sweep moves a 24 dB/oct low-pass
    from Cut Off by up to 10 octaves either way; the same envelope can set the level (the VCA). An
    LFO moves the filter, the level or both.

    The filter is a four-stage ladder with a tanh in each stage and in the resonance loop, solved
    without a delay in the loop (each stage's tanh as a gain about the last solution, solved twice
    a sample), at twice the sample rate. The tanhs bound the self-oscillation.
*/
struct SynthControls
{
    FollowerControls follower;
    double sweepOctaves = 4.0;      // -10 to 10
    double cutoffHz = 200.0;        // 20 Hz to 20 kHz
    double resonance = 0.3;         // 0-1; self-oscillates near the top
    int lfoTarget = 2;              // 0 VCA, 1 both, 2 VCF
    bool vca = false;               // the envelope sets the level
    bool keyInput = false;          // the follower hears the Key input
    bool linked = false;            // one envelope for every channel, from the loudest
    bool invertedStereo = false;    // even channels get the LFO inverted
    SourceControls source;
};

class Synth
{
public:
    static constexpr double maxResonance = 4.3;     // the loop gain; 4 is the edge of oscillation
    static constexpr double lfoOctaves = 4.0;       // the LFO's swing at full Depth, either way
    static constexpr double drive = 1.0;            // full scale into the ladder's tanh units

    enum LfoTarget { toVca = 0, toBoth = 1, toVcf = 2 };

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        source.prepare (sampleRate);
        controlSmoothing = smoothingFor (0.01, sampleRate);
        HalfBand::coefficients();
        channels.assign ((size_t) std::max (0, numChannels), {});
        for (auto& ch : channels)
            ch.follower.prepare (sampleRate);
        reset();
    }

    void reset()
    {
        source.reset (target.source.position);
        for (auto& ch : channels)
        {
            ch.follower.reset();
            ch.stages = {};
            ch.outputs = {};
            ch.up = {};
            ch.down = {};
            ch.g = gFor (target.cutoffHz);
        }
        smoothedLogCutoff = std::log2 (std::clamp (target.cutoffHz, 1.0, 24000.0));
        smoothedK = maxResonance * std::clamp (target.resonance, 0.0, 1.0);
        smoothedSweep = std::clamp (target.sweepOctaves, -10.0, 10.0);
        wasLinked = target.linked;
        filterHz.store (target.cutoffHz);
    }

    void setControls (const SynthControls& c) noexcept { target = c; }

    /** key may be null (no Key input): then the follower hears nothing when set to the Key. */
    void process (float* const* data, int numChannels, int numSamples, const float* const* key = nullptr, int keyChannels = 0) noexcept
    {
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        // Unlinked again: each follower picks up from the shared one, not from where it stopped
        if (wasLinked && ! target.linked)
            for (int ch = 1; ch < used; ++ch)
                channels[(size_t) ch].follower = channels[0].follower;
        wasLinked = target.linked;

        const double kTarget = maxResonance * std::clamp (target.resonance, 0.0, 1.0);
        const double logCutoffTarget = std::log2 (std::clamp (target.cutoffHz, 1.0, 24000.0));
        const double sweepTarget = std::clamp (target.sweepOctaves, -10.0, 10.0);
        const bool toFilter = target.lfoTarget != toVca, toLevel = target.lfoTarget != toVcf;
        const double depth = std::clamp (target.source.lfo.depth, 0.0, 1.0);
        double shownHz = filterHz.load();

        for (int n = 0; n < numSamples; ++n)
        {
            source.step (target.source);
            const double lfo = source.lfoValue();

            // Cut Off, Resonance and Env Sweep glide, so moving them doesn't step the filter
            smoothedK += controlSmoothing * (kTarget - smoothedK);
            smoothedLogCutoff += controlSmoothing * (logCutoffTarget - smoothedLogCutoff);
            smoothedSweep += controlSmoothing * (sweepTarget - smoothedSweep);
            const double k = smoothedK, makeUp = std::sqrt (1.0 + k);

            // What each follower hears
            const auto heard = [&] (int ch)
            {
                if (target.keyInput)
                    return key != nullptr && keyChannels > 0 ? std::abs (finite (key[std::min (ch, keyChannels - 1)][n])) : 0.0;
                return std::abs (finite (data[ch][n]));
            };
            if (target.linked)
            {
                double loudest = 0.0;
                for (int ch = 0; ch < used; ++ch)
                    loudest = std::max (loudest, heard (ch));
                channels[0].follower.process (loudest, target.follower);
            }
            else
            {
                for (int ch = 0; ch < used; ++ch)
                    channels[(size_t) ch].follower.process (heard (ch), target.follower);
            }

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];
                const double cv = channels[target.linked ? 0 : (size_t) ch].follower.getCv();
                // The envelope, or Position; with the LFO as the source, the LFO alone moves the filter,
                // once, as LFO to and Stereo Inverted say
                double sweep = 0.0;
                if (target.source.source == Source::envelope)   sweep = cv;
                else if (target.source.source == Source::pedal) sweep = source.value (target.source);
                const double channelLfo = target.invertedStereo && (ch % 2) == 1 ? -lfo : lfo;

                double octaves = smoothedSweep * sweep;
                if (toFilter)
                    octaves += lfoOctaves * depth * channelLfo;
                const double hz = std::exp2 (smoothedLogCutoff + octaves);
                const double g = gFor (hz);
                if (ch == 0)
                    shownHz = std::clamp (hz, 1.0, maxHz());

                double first, second;
                s.up.process (finite (data[ch][n]) * drive, first, second);
                const double a = ladder (s, first, 0.5 * (s.g + g), k);
                const double b = ladder (s, second, g, k);
                s.g = g;

                double gain = makeUp / drive;
                if (target.vca)
                    gain *= cv;
                if (toLevel)
                    gain *= 1.0 - depth * 0.5 * (1.0 - channelLfo);
                data[ch][n] = (float) (s.down.process (a, b) * gain);
            }
        }
        filterHz.store (shownHz);
    }

    double getFilterHz() const noexcept    { return filterHz.load(); }
    double getEnvelope (int ch = 0) const noexcept
    {
        if (channels.empty())
            return 0.0;
        return channels[target.linked ? 0 : (size_t) std::clamp (ch, 0, (int) channels.size() - 1)].follower.getCv();
    }
    /** Whether the gate is open on any channel (one, when linked). */
    bool isGateOpen() const noexcept
    {
        const size_t count = target.linked ? std::min<size_t> (1, channels.size()) : channels.size();
        for (size_t ch = 0; ch < count; ++ch)
            if (channels[ch].follower.isOpen())
                return true;
        return false;
    }

    /** The ladder's integrator coefficient at 2x for a cutoff, held below 0.4 of the 2x rate. */
    double gFor (double hz) const noexcept { return std::tan (pi * std::clamp (hz, 1.0, maxHz()) / (2.0 * sampleRate)); }
    double maxHz() const noexcept { return std::min (24000.0, 0.8 * sampleRate); }

private:
    struct Channel
    {
        Follower follower;
        std::array<double, 4> stages {}, outputs {};
        HalfBand::Up up;
        HalfBand::Down down;
        double g = 0.0;
    };

    /** tanh(v) / v: a stage's gain about v. */
    static double tanhGain (double v) noexcept
    {
        if (std::abs (v) < 1e-4)
            return 1.0 - v * v / 3.0;
        return std::tanh (v) / v;
    }

    /** One step of the ladder at 2x: each stage y = s + g (tanh(in) - tanh(y)), the first stage's
        in being x - k y4. Each tanh is taken as a gain about an estimate (the last outputs, then
        this step's first solution), which leaves a linear system solved directly. */
    static double ladder (Channel& ch, double x, double g, double k) noexcept
    {
        auto& s = ch.stages;
        auto y = ch.outputs;
        for (int pass = 0; pass < 2; ++pass)
        {
            const double tIn = tanhGain (x - k * y[3]);
            std::array<double, 4> t;
            for (size_t i = 0; i < 4; ++i)
                t[i] = tanhGain (y[i]);

            // y[i] = a[i] + b[i] y[3]
            std::array<double, 4> a, b;
            a[0] = (s[0] + g * tIn * x) / (1.0 + g * t[0]);
            b[0] = -g * tIn * k / (1.0 + g * t[0]);
            for (size_t i = 1; i < 4; ++i)
            {
                a[i] = (s[i] + g * t[i - 1] * a[i - 1]) / (1.0 + g * t[i]);
                b[i] = g * t[i - 1] * b[i - 1] / (1.0 + g * t[i]);
            }
            y[3] = a[3] / (1.0 - b[3]);
            for (size_t i = 0; i < 3; ++i)
                y[i] = a[i] + b[i] * y[3];
        }

        for (size_t i = 0; i < 4; ++i)
            s[i] = 2.0 * y[i] - s[i];
        ch.outputs = y;
        return y[3];
    }

    double sampleRate = 48000.0, controlSmoothing = 1.0;
    double smoothedLogCutoff = 0.0, smoothedK = 0.0, smoothedSweep = 0.0;
    bool wasLinked = false;
    SynthControls target;
    SourceSignal source;
    std::vector<Channel> channels;
    RelaxedValue filterHz;
};

//==============================================================================
//==============================================================================
/**
    The Trigger model. The trigger holds a gate while the detected level is over Sensitivity's
    threshold; the gate charges the sweep capacitor through Attack, and Decay drains it all the
    time, so a short note with a slow Attack and a short Decay barely moves it. The capacitor's
    voltage sets the LED's current; the optocoupler's two cells are the integrators' resistors of
    a 2-pole state-variable filter, so the sweep's curve, and its lag, come from the cell. Range
    switches the integrators' capacitors in octave steps. Color sets the resonance, up to just
    short of oscillation. The op-amps clip at the supply's swing (9 or 12 V).
*/
namespace TriggerCircuit
{
    // LED current at rest and at full sweep. The sweep sets it on a log scale between the two, so
    // the filter moves about evenly in octaves; at rest the cell, still faintly lit, holds the
    // filter an octave or two above the bottom of the range rather than down in the subsonics
    constexpr double idleMilliamps = 0.01, fullMilliamps = 1.5;
    constexpr double Rparallel = 470e3;                            // across each cell
    constexpr double Clowest = 47e-9;                              // the Lo range's integrator capacitors
    constexpr double halfTriggerHz = 150.0;                        // the trigger's high-pass in the ½ position
    constexpr double minQ = 0.5, maxQ = 20.0;
    constexpr Swing swing9 { 3.5, 3.5 }, swing12 { 5.0, 5.0 };
    constexpr double hysteresisDb = 6.0;
}

struct TriggerControls
{
    double sensitivity = 0.5;   // 0-1: the threshold, from -10 dBFS up to -60 dBFS
    double attack = 0.2;        // 0-1: 1 ms to 1 s
    double decay = 0.5;         // 0-1: 20 ms to 5 s
    bool down = false;          // sweep downward
    int trigger = 1;            // 0 off (a static filter), 1 full, 2 half (ignores the lows)
    double color = 0.5;         // 0-1: resonance
    double intensity = 0.7;     // 0-1: the sweep's depth
    double blend = 1.0;         // 0 dry to 1 filtered
    int range = 2;              // 0-3, Lo to Hi
    int mode = 2;               // 0 high-pass, 1 band-pass, 2 low-pass
    bool twelveVolts = false;
    SourceControls source;
};

class Trigger
{
public:
    enum Mode { highPass = 0, bandPass = 1, lowPass = 2 };

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        source.prepare (sampleRate);
        cell.prepare (sampleRate);
        HalfBand::coefficients();
        const double w = 2.0 * pi * TriggerCircuit::halfTriggerHz;
        halfHighPass.setAnalog (0.0, 0.0, 1.0 / (w * w), 1.0, std::sqrt (2.0) / w, 1.0 / (w * w), sampleRate);
        peakRelease = std::exp (-1.0 / (0.02 * sampleRate));
        channels.assign ((size_t) std::max (0, numChannels), {});
        reset();
    }

    void reset()
    {
        source.reset (target.source.position);
        sweep = 0.0;
        peak = 0.0;
        gate = false;
        triggerFilter.reset();
        milliamps = ledMilliamps (driveFor (sweep));
        cell.settle (milliamps);
        for (auto& ch : channels)
            ch = {};
        g = gFor (filterHzFor (cell.ohms(), target.range));
        filterHz.store (filterHzFor (cell.ohms(), target.range));
        triggered.store (0.0);
    }

    void setControls (const TriggerControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace TriggerCircuit;
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        const double q = minQ * std::pow (maxQ / minQ, std::clamp (target.color, 0.0, 1.0));
        const double damping = 1.0 / (2.0 * q);
        const Swing swing = target.twelveVolts ? swing12 : swing9;
        const double blend = std::clamp (target.blend, 0.0, 1.0);
        const double threshold = thresholdFor (target.sensitivity);
        const double release = threshold * std::pow (10.0, -hysteresisDb / 20.0);
        const double attackSeconds = attackFor (target.attack), decaySeconds = decayFor (target.decay);
        const bool listening = target.trigger != 0 && target.source.source == Source::envelope;   // Off, Pedal and LFO ignore it

        for (int n = 0; n < numSamples; ++n)
        {
            source.step (target.source);

            // The trigger: the loudest channel, peak-detected
            double mix = 0.0;
            for (int ch = 0; ch < used; ++ch)
                if (std::abs (finite (data[ch][n])) > std::abs (mix))
                    mix = finite (data[ch][n]);
            const double heard = std::abs (target.trigger == 2 ? triggerFilter.process (mix, halfHighPass) : mix);
            peak = std::max (heard, peak * peakRelease);
            if (! listening)                     gate = false;
            else if (gate && peak < release)     gate = false;
            else if (! gate && peak > threshold) gate = true;

            // The sweep capacitor: charged through Attack while the gate's on, drained through Decay
            const double tau = gate ? 1.0 / (1.0 / attackSeconds + 1.0 / decaySeconds) : decaySeconds;
            const double settled = gate ? tau / attackSeconds : 0.0;
            sweep = settled + (sweep - settled) * std::exp (-1.0 / (tau * sampleRate));

            milliamps = ledMilliamps (driveFor (target.source.source == Source::envelope ? sweep : source.value (target.source)));
            cell.step (milliamps);
            const double hz = filterHzFor (cell.ohms(), target.range);
            const double newG = gFor (hz);

            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];
                double first, second;
                const double dry = finite (data[ch][n]) * voltsAtFullScale;
                s.up.process (dry, first, second);
                const double a = svf (s, first, 0.5 * (g + newG), damping, swing, blend);
                const double b = svf (s, second, newG, damping, swing, blend);
                data[ch][n] = (float) (s.down.process (a, b) / voltsAtFullScale);
            }
            g = newG;
        }
        filterHz.store (filterHzFor (cell.ohms(), target.range));
        triggered.store (gate ? 1.0 : 0.0);
    }

    //==============================================================================
    // The laws, also used by the tests

    static double thresholdFor (double sensitivity) noexcept { return std::pow (10.0, (-10.0 - 50.0 * std::clamp (sensitivity, 0.0, 1.0)) / 20.0); }
    static double attackFor (double attack) noexcept         { return 0.001 * std::pow (1000.0, std::clamp (attack, 0.0, 1.0)); }
    static double decayFor (double decay) noexcept           { return 0.02 * std::pow (250.0, std::clamp (decay, 0.0, 1.0)); }

    /** The sweep's share of the LED current: up from rest, or down from Intensity. Off holds the
        filter where Intensity sets it. */
    double driveFor (double sweepVolts) const noexcept
    {
        const double intensity = std::clamp (target.intensity, 0.0, 1.0);
        if (target.trigger == 0 && target.source.source == Source::envelope)
            return intensity;
        const double v = std::clamp (sweepVolts, 0.0, 1.0);
        return intensity * (target.down ? 1.0 - v : v);
    }

    static double ledMilliamps (double drive) noexcept
    {
        using namespace TriggerCircuit;
        return idleMilliamps * std::pow (fullMilliamps / idleMilliamps, std::clamp (drive, 0.0, 1.0));
    }

    /** The filter's frequency for a cell resistance and a range: 1 / (2 pi R C). */
    static double filterHzFor (double cellOhms, int range) noexcept
    {
        using namespace TriggerCircuit;
        const double r = cellOhms * Rparallel / (cellOhms + Rparallel);
        const double c = Clowest / std::exp2 (std::clamp (range, 0, 3));
        return 1.0 / (2.0 * pi * r * c);
    }

    double getFilterHz() const noexcept { return filterHz.load(); }
    bool isTriggered() const noexcept   { return triggered.load() > 0.5; }
    double getSweep() const noexcept    { return sweep; }

private:
    struct Channel
    {
        double s1 = 0.0, s2 = 0.0;
        HalfBand::Up up;
        HalfBand::Down down;
    };

    double gFor (double hz) const noexcept { return std::tan (pi * std::min (hz, 0.8 * sampleRate) / (2.0 * sampleRate)); }

    /** One step of the state-variable filter at 2x (trapezoidal integrators), its integrators run
        out of swing; LP and HP come out inverted, as an inverting two-integrator loop's taps do,
        BP in phase, and Blend mixes them with the dry signal. */
    double svf (Channel& s, double x, double gain, double damping, const Swing& swing, double blend) const noexcept
    {
        const double hp = (x - (2.0 * damping + gain) * s.s1 - s.s2) / (1.0 + 2.0 * damping * gain + gain * gain);
        const double v1 = gain * hp;
        const double bp = v1 + s.s1;
        s.s1 = swing (bp + v1);
        const double v2 = gain * bp;
        const double lp = v2 + s.s2;
        s.s2 = swing (lp + v2);

        double wet;
        switch (target.mode)
        {
            case highPass: wet = -swing (hp); break;
            case bandPass: wet = swing (bp); break;
            default:       wet = -swing (lp); break;
        }
        return x + blend * (wet - x);
    }

    double sampleRate = 48000.0;
    TriggerControls target;
    SourceSignal source;
    Cell cell;
    double sweep = 0.0, peak = 0.0, peakRelease = 0.0, milliamps = 0.0, g = 0.0;
    bool gate = false;
    ModulationDsp::BiquadCoefficients halfHighPass;
    ModulationDsp::BiquadState triggerFilter;
    std::vector<Channel> channels;
    RelaxedValue filterHz, triggered;
};

//==============================================================================
//==============================================================================
/** Component values for the Wah model, from the parts list of a mid-1990s production wah. */
namespace WahCircuit
{
    constexpr double supply = 9.0;
    constexpr double bufferVolts = 3.45, bufferOhms = 100.0;   // the input buffer's emitter: its bias, its output resistance
    constexpr double R1 = 68e3, C1 = 0.01e-6, R2 = 1.5e3, R3 = 22e3, R4 = 390.0;
    constexpr double R5 = 470e3, R6 = 470e3, R7 = 33e3, R8 = 82e3, R10 = 10e3;
    constexpr double C2 = 0.01e-6, C3 = 4.7e-6, C4 = 0.22e-6, C5 = 0.22e-6;
    constexpr double L1 = 0.5, inductorOhms = 50.0;            // 500 mH; a typical wah inductor's winding
    constexpr double pot = 100e3;

    /** The pot's travel under the rocker, as the fraction from wiper to ground: toe down (high) near
        ground, heel down (low) near the top. */
    constexpr double heelHz = 450.0, toeHz = 1600.0;

    /** The peak against the pot (x, the wiper's fraction from ground): the feedback through Q2
        multiplies C2's apparent capacitance, more as x rises. Measured on this circuit (small
        signal, 1% steps), read between points on log scales. */
    constexpr std::array<double, 7> potPoints { 0.02, 0.04, 0.08, 0.15, 0.3, 0.5, 0.8 };
    constexpr std::array<double, 7> peakPoints { 1694.0, 1417.0, 1127.0, 896.0, 672.0, 545.0, 451.0 };
}

struct WahControls
{
    FollowerControls follower { 12.0, 0.01, 0.25, false };
    SourceControls source { Source::pedal, 0.5, {} };
};

class Wah
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        source.prepare (sampleRate);
        follower.prepare (sampleRate);
        channels.assign ((size_t) std::max (0, numChannels), {});
        for (auto& ch : channels)
        {
            build (ch);
            ch.circuit.setTimeStep (1.0 / sampleRate);
        }

        // The operating point, once: every channel starts from it
        if (! channels.empty())
        {
            auto& c = channels[0].circuit;
            setPot (channels[0], potFraction (target.source.position));
            c.solveOperatingPoint ({ WahCircuit::bufferVolts, 1.3, 0.65, 5.0, 1.3, 1.3, 0.0, 0.0, 4.5, 3.9 });
            rest = c.getState();
        }
        reset();
    }

    void reset()
    {
        source.reset (target.source.position);
        follower.reset();
        position = source.position();
        for (auto& ch : channels)
        {
            ch.circuit.setState (rest);
            ch.circuit.syncCapacitors();
            setPot (ch, potFraction (position));
        }
        filterHz.store (peakHzFor (potFraction (position)));
    }

    void setControls (const WahControls& c) noexcept { target = c; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        const int used = std::min (numChannels, (int) channels.size());
        if (used <= 0)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            source.step (target.source);
            if (target.source.source == Source::envelope)
            {
                double loudest = 0.0;
                for (int ch = 0; ch < used; ++ch)
                    loudest = std::max (loudest, std::abs (finite (data[ch][n])));
                position = follower.process (loudest, target.follower);
            }
            else
            {
                position = source.value (target.source);
            }

            const double x = potFraction (position);
            for (int ch = 0; ch < used; ++ch)
            {
                auto& s = channels[(size_t) ch];
                setPot (s, x);
                s.circuit.setSupply (s.input, WahCircuit::bufferVolts + finite (data[ch][n]) * voltsAtFullScale);
                s.circuit.step();
                data[ch][n] = (float) (s.circuit.voltage (nodeP) / voltsAtFullScale);
            }
        }
        filterHz.store (peakHzFor (potFraction (position)));
    }

    //==============================================================================
    /** The rocker: Position 0 (heel) to 1 (toe), shaped as a special-taper pot would be so that the
        peak moves evenly in pitch from 450 Hz to 1.6 kHz; returns the wiper's fraction from ground. */
    static double potFraction (double position) noexcept
    {
        using namespace WahCircuit;
        const double hz = heelHz * std::pow (toeHz / heelHz, std::clamp (position, 0.0, 1.0));
        return std::clamp (std::exp (interpolate (std::log (hz), peakPoints, potPoints)), 0.001, 0.995);
    }

    static double peakHzFor (double fraction) noexcept
    {
        using namespace WahCircuit;
        return std::exp (interpolate (std::log (std::max (fraction, 1e-4)), potPoints, peakPoints));
    }

    double getFilterHz() const noexcept { return filterHz.load(); }
    double getPosition() const noexcept { return position; }

    /** For the tests: a node's DC voltage at the operating point. */
    double restVolts (int node) const noexcept { return rest.x[(size_t) node]; }

    static constexpr int nodeN1 = 0, nodeB1 = 1, nodeE1 = 2, nodeC1 = 3, nodeT = 4, nodeB = 5;
    static constexpr int nodeP = 6, nodeW = 7, nodeB2 = 8, nodeE2 = 9;

private:
    using Net = TremoloDsp::Circuit<10>;

    /** Reads `to` against `from` at log value v, straight between points on log scales (and
        beyond the ends). `from` may rise or fall. */
    static double interpolate (double v, const std::array<double, 7>& from, const std::array<double, 7>& to) noexcept
    {
        const bool rising = from.back() > from.front();
        size_t i = 1;
        while (i < from.size() - 1 && (rising ? v > std::log (from[i]) : v < std::log (from[i])))
            ++i;
        const double x0 = std::log (from[i - 1]), x1 = std::log (from[i]);
        const double t = (v - x0) / (x1 - x0);
        return std::log (to[i - 1]) + t * (std::log (to[i]) - std::log (to[i - 1]));
    }

    struct Channel
    {
        Net circuit;
        int input = 0, potTop = 0, potBottom = 0;
    };

    static void build (Channel& ch)
    {
        using namespace WahCircuit;
        auto& c = ch.circuit;
        const Net::Npn q { 2e-14, 900.0, 5.0 };     // high-gain Darlington-free NPN, hFE about 900

        ch.input = c.supply (nodeN1, bufferVolts, R1 + bufferOhms);
        c.capacitor (nodeN1, nodeB1, C1);
        c.npn (nodeB1, nodeC1, nodeE1, q);
        c.resistor (nodeE1, -1, R4);
        c.supply (nodeC1, supply, R3);
        c.resistor (nodeC1, nodeT, R6);
        c.resistor (nodeT, -1, R8);
        c.capacitor (nodeT, -1, C3);
        c.inductor (nodeT, nodeB, L1, inductorOhms);
        c.resistor (nodeT, nodeB, R7);
        c.resistor (nodeB, nodeB1, R2);
        c.capacitor (nodeE2, nodeB, C2);
        c.capacitor (nodeC1, nodeP, C4);
        ch.potTop = c.resistor (nodeP, nodeW, 0.5 * pot);
        ch.potBottom = c.resistor (nodeW, -1, 0.5 * pot);
        c.capacitor (nodeW, nodeB2, C5);
        c.resistor (nodeC1, nodeB2, R5);
        c.npn (nodeB2, -1, nodeE2, q, supply);
        c.resistor (nodeE2, -1, R10);
    }

    static void setPot (Channel& ch, double fraction) noexcept
    {
        ch.circuit.setResistor (ch.potTop, (1.0 - fraction) * WahCircuit::pot);
        ch.circuit.setResistor (ch.potBottom, fraction * WahCircuit::pot);
    }

    double sampleRate = 48000.0;
    WahControls target;
    SourceSignal source;
    Follower follower;
    double position = 0.5;
    Net::State rest;
    std::vector<Channel> channels;
    RelaxedValue filterHz;
};

//==============================================================================
/** The pictures' playing: two notes picked on a guitar's G string (196 Hz and its first
    harmonics, a 5 ms attack, falling about 9 dB a second, muted after 1.5 s), the first peaking
    at previewNoteDb, the second 12 dB softer. */
constexpr std::array<double, 2> previewNoteSeconds { 0.25, 2.25 };
constexpr double previewNoteDb = -12.0, previewSoftNoteDb = -24.0, previewNoteLength = 1.5;

inline std::vector<float> previewNotes (double sampleRate, int length)
{
    const int noteLength = std::max (1, (int) std::lround (previewNoteLength * sampleRate));
    std::vector<double> note ((size_t) noteLength);
    double peak = 1e-12;
    for (int n = 0; n < noteLength; ++n)
    {
        const double t = n / sampleRate;
        double x = 0.0;
        for (int h = 1; h <= 6; ++h)
            x += std::sin (2.0 * pi * 196.0 * h * t) / h;
        x *= std::min ({ 1.0, t / 0.005, (previewNoteLength - t) / 0.03 }) * std::exp (-t / 1.0);
        note[(size_t) n] = x;
        peak = std::max (peak, std::abs (x));
    }

    std::vector<float> out ((size_t) std::max (0, length), 0.0f);
    for (size_t i = 0; i < previewNoteSeconds.size(); ++i)
    {
        const double gain = std::pow (10.0, (i == 0 ? previewNoteDb : previewSoftNoteDb) / 20.0) / peak;
        const int start = (int) std::lround (previewNoteSeconds[i] * sampleRate);
        for (int n = 0; n < noteLength && start + n < length; ++n)
            out[(size_t) (start + n)] += (float) (gain * note[(size_t) n]);
    }
    return out;
}

/** The filter's frequency over the first seconds, the whole model (one channel) playing
    previewNotes() after a moment's silence: points + 1 values, evenly spaced from the start to
    the end. The Synth's
    follower hears the notes through the Key input too, so it hears them either way. */
template <typename Model, typename Controls>
std::vector<double> previewFilterHz (const Controls& controls, double seconds, int points)
{
    constexpr double rate = 24000.0;
    const int length = (int) std::lround (seconds * rate);
    auto input = previewNotes (rate, length);
    const auto key = input;

    Model model;
    model.setControls (controls);
    model.prepare (rate, 1);

    // A moment's silence first, for the filter to come to rest where the controls set it
    {
        std::vector<float> silence ((size_t) (0.1 * rate), 0.0f), keySilence = silence;
        float* data[] = { silence.data() };
        if constexpr (std::is_same_v<Model, Synth>)
        {
            const float* keyData[] = { keySilence.data() };
            model.process (data, 1, (int) silence.size(), keyData, 1);
        }
        else
        {
            model.process (data, 1, (int) silence.size());
        }
    }

    std::vector<double> hz;
    hz.reserve ((size_t) points + 1);
    hz.push_back (model.getFilterHz());
    for (int i = 0; i < points; ++i)
    {
        const int start = (int) ((long long) length * i / points);
        const int end = (int) ((long long) length * (i + 1) / points);
        float* data[] = { input.data() + start };
        if constexpr (std::is_same_v<Model, Synth>)
        {
            const float* keyData[] = { key.data() + start };
            model.process (data, 1, end - start, keyData, 1);
        }
        else
        {
            model.process (data, 1, end - start);
        }
        hz.push_back (model.getFilterHz());
    }
    return hz;
}
}
