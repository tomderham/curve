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

#include "AveragedTanh.h"
#include "ModulationDsp.h"
#include "SaturationDsp.h"
#include "PreviewNotes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

//==============================================================================
/**
    The Compressor node's processing: five models.

    - Ota: a 1970s feedback compressor pedal built around a CA3080 OTA. The input network boosts
      treble into the OTA's tanh and the load cuts it after; a phase splitter drives two transistors
      that discharge a timing capacitor on the peaks, and the capacitor sets the OTA's bias current.
    - Vca: a 1980s feedback compressor pedal built around an exponential VCA chip (-5.9 mV/dB).
      Its detector discharges a timing capacitor, the Attack knob sets how fast it recharges, and
      Sustain caps the capacitor, which sets the most gain the pedal has.
    - Optical: a solid-state levelling amplifier built around an optical cell: an electroluminescent
      panel, lit by the amplified sidechain, facing a photoresistor that shunts the signal.
    - Fet: a studio peak limiter with a field-effect transistor as the lower half of a divider, its
      gate driven by a rectifier that listens after it. The Ratio buttons set both how much of the
      signal the rectifier gets and how far its diodes are held off, so all of them pressed at once
      is a setting of its own.
    - Limiter: a lookahead limiter whose ceiling holds on true peaks.

    Component designators follow each circuit's documentation. Each model keeps one timing state
    for all channels when linked, or one per channel. No allocation after prepare().
*/
namespace CompressorDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr double thermalVoltage = 0.02585;

using SaturationDsp::Smoothed;

/** Keeps the cells right when Link is switched. Linked, only the first cell moves, so switching
    it off starts every channel from it, rather than from where each was left; switching it on
    starts the first from the cell reducing most (moreReduction (a, b): a reduces more than b). */
template <typename Cell, typename MoreReduction>
void relinkCells (std::vector<Cell>& cells, bool& wasLinked, bool linked, int count, MoreReduction moreReduction) noexcept
{
    if (linked == wasLinked || cells.empty())
        return;

    const auto used = cells.begin() + std::min (count, (int) cells.size());
    if (linked)
        cells.front() = *std::min_element (cells.begin(), used, moreReduction);
    else
        std::fill (cells.begin() + 1, cells.end(), cells.front());
    wasLinked = linked;
}
using SaturationDsp::finiteOrZero;
using SaturationDsp::gainFor;
using SaturationDsp::smoothingFor;
using SaturationDsp::softLimit;

/** The Limiter looks this far ahead. */
constexpr double lookaheadSeconds = 0.0015;

/** The true-peak interpolator: a 48-point Hann-windowed sinc, as in the Meter, for 8x, with the
    largest point refined by a parabola. (4x alone reads full-band peaks up to 0.7 dB low, and the
    ceiling has to hold.) Each sample's peak, truePeakDelay samples after it arrives, covers the
    interpolated points on both sides of it. */
constexpr int truePeakTaps = 48, truePeakOversampling = 8, truePeakPhases = truePeakOversampling - 1, truePeakDelay = 24;

inline int lookaheadSamples (double sampleRate) noexcept
{
    return std::max (1, (int) std::lround (lookaheadSeconds * sampleRate));
}

/** The latency of the node's other models: the 4 samples that the oversampled ones take. VCA,
    which takes none, delays its output to match, so switching among them doesn't move the timing. */
constexpr int unlimitedLatencySamples = SaturationDsp::latencySamples;

/** The Limiter's latency. */
inline int latencySamples (double sampleRate) noexcept
{
    return truePeakDelay + lookaheadSamples (sampleRate);
}

inline double dbOf (double gain) noexcept { return 20.0 * std::log10 (std::max (gain, 1e-12)); }

//==============================================================================
/** A first-order section H(s) = (b0 + b1 s) / (a0 + a1 s) by the bilinear transform, prewarped
    at warpHz. */
struct FirstOrder
{
    double n0 = 1.0, n1 = 0.0, d1 = 0.0, x1 = 0.0, y1 = 0.0;

    void set (double b0, double b1, double a0, double a1, double warpHz, double sampleRate) noexcept
    {
        const double w = 2.0 * pi * std::min (warpHz, 0.45 * sampleRate);
        const double c = w / std::tan (w / (2.0 * sampleRate));
        const double norm = 1.0 / (a0 + a1 * c);
        n0 = (b0 + b1 * c) * norm;
        n1 = (b0 - b1 * c) * norm;
        d1 = (a0 - a1 * c) * norm;
    }

    void setHighPass (double hz, double sampleRate) noexcept { set (0.0, 1.0, 2.0 * pi * hz, 1.0, hz, sampleRate); }
    void setLowPass (double hz, double sampleRate) noexcept  { set (2.0 * pi * hz, 0.0, 2.0 * pi * hz, 1.0, hz, sampleRate); }

    void reset() noexcept { x1 = y1 = 0.0; }

    double process (double x) noexcept
    {
        const double y = n0 * x + n1 * x1 - d1 * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

/** A smooth minimum of a and b, within about width of the corner. */
inline double softMin (double a, double b, double width) noexcept
{
    const double d = a - b;
    return b + 0.5 * (d - std::sqrt (d * d + width * width));
}

inline double safeExp (double x) noexcept { return std::exp (std::min (x, 40.0)); }

//==============================================================================
/**
    One detector transistor: its base driven from vSource through a coupling capacitor (and in
    the VCA pedal a series resistor), with a bias resistor and a clamp diode (anode to ground) to
    ground, and the emitter grounded. Solved per sample by backward Euler, Newton on the base.
    Returns the collector current.
*/
struct DetectorTransistor
{
    struct Parts
    {
        double seriesR = 0.0, couplingC = 10e-9, biasR = 1e6;
        double diodeIs = 2.52e-9, diodeN = 1.752;           // 1N914
        double transistorIs = 6.73e-15, beta = 200.0;       // 2N3904 / 2SC945 class
    };

    double vc = 0.0, vb = 0.0;   // coupling capacitor (source side minus base side), base

    void reset() noexcept { vc = vb = 0.0; }

    double step (double vSource, const Parts& p, double dt) noexcept
    {
        const double rc = p.seriesR + dt / p.couplingC;
        const double nvt = p.diodeN * thermalVoltage;
        double v = vb;

        for (int i = 0; i < 8; ++i)
        {
            const double ed = safeExp (-v / nvt), eq = safeExp (v / thermalVoltage);
            const double f = (vSource - vc - v) / rc - v / p.biasR + p.diodeIs * (ed - 1.0)
                             - p.transistorIs / p.beta * (eq - 1.0);
            const double df = -1.0 / rc - 1.0 / p.biasR - p.diodeIs / nvt * ed
                              - p.transistorIs / (p.beta * thermalVoltage) * eq;
            const double delta = std::clamp (-f / df, -0.1, 0.1);
            v += delta;
            if (std::abs (delta) < 1e-7)
                break;
        }

        vb = v;
        vc += dt * (vSource - vc - v) / rc / p.couplingC;
        return p.transistorIs * (safeExp (v / thermalVoltage) - 1.0);
    }
};

/** A transistor discharging a capacitor stops pulling once the capacitor is nearly down: a soft
    saturation, so the capacitor can't be driven below ground. */
inline double saturationFactor (double volts) noexcept
{
    const double v = std::max (volts, 0.0);
    return v / (v + 0.05);
}

//==============================================================================
// OTA model
//==============================================================================
namespace OtaCircuit
{
    constexpr double supply = 9.0, bias = 2.54;
    constexpr double volts = 1.0;                            // 0 dBFS = 1 V peak, times Drive

    // Input buffer: C1 10n into R1 10k + R2 1M || beta x R3 10k
    constexpr double inputHighPassHz = 23.5;

    // The OTA's input network: R7 15k || C4 10n to AC ground, the 2k trimmer between the pins
    constexpr double R7 = 15e3, C4 = 10e-9, trimmer = 2e3;

    // Its load: R8 150k || Q2's input (about beta x R10 = 2M), with C5 1n
    constexpr double R8 = 150e3, loadR = R8 * 2e6 / (R8 + 2e6), C5 = 1e-9;

    // Q2's emitter can swing about 1.9 V down (to ground) and 2.5 V up (to saturation)
    constexpr double swing = 1.9;

    // Detector and timing: Q3/Q4 discharge C8 10u; R13 150k recharges it; Q5 follows it
    constexpr double C8 = 10e-6, R13 = 150e3, R17 = 27e3, sensitivityPot = 500e3;
    constexpr double vbe = 0.6, beta = 200.0;

    // Output: Q2's emitter through C9 50n into R14 10k + RV2 50k (Output)
    constexpr double R14 = 10e3, outputPot = 50e3, C9 = 50e-9;
    constexpr double outputHighPassHz = 1.0 / (2.0 * pi * (R14 + outputPot) * C9);

}

struct OtaControls
{
    double sensitivity = 0.5;   // 0-1
    double output = 0.5;        // 0-1: at 50%, nothing else takes the output over -1 dBFS
    double driveDb = 0.0;
    bool link = true;
};

template <int factor>
class OtaModel
{
public:
    /** The oversampler's round trip, in host samples. */
    static constexpr int latency = 4;

    void prepare (double newSampleRate, int numChannels)
    {
        using namespace OtaCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        const double fast = sampleRate * factor;
        dt = 1.0 / fast;
        smoothing = smoothingFor (0.02, sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        cells.assign (channels.size(), Cell {});

        // v_d / v_in = 2k / (2k + Z), Z = R7 / (1 + s R7 C4)
        const double tau = R7 * C4;
        for (auto& ch : channels)
        {
            ch.input.setHighPass (inputHighPassHz, sampleRate);
            ch.network.set (trimmer, trimmer * tau, trimmer + R7, trimmer * tau, 1.0 / (2.0 * pi * tau), fast);
            ch.load.set (loadR, 0.0, 1.0, loadR * C5, 1.0 / (2.0 * pi * loadR * C5), fast);
            ch.output.setHighPass (outputHighPassHz, sampleRate);
        }
        reset();
    }

    void reset()
    {
        applyTargets();
        drive.snap();
        sensitivityR.snap();
        outputGain.snap();
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.input.reset();
            ch.network.reset();
            ch.load.reset();
            ch.output.reset();
            ch.shaper.reset();
            ch.q3.reset();
            ch.q4.reset();
        }
        const double idle = idleVolts (sensitivityR.current);
        for (auto& c : cells)
            c.v = idle;
        wasLinked = target.link;
    }

    void setControls (const OtaControls& c) noexcept { target = c; }

    /** The bias current for a timing-capacitor voltage. */
    static double iabcFor (double c8, double potR) noexcept
    {
        using namespace OtaCircuit;
        return std::max (0.0, c8 - 2.0 * vbe) / (R17 + potR);
    }

    /** C8's voltage with no signal, where R13's current feeds only Q5's base. */
    static double idleVolts (double potR) noexcept
    {
        using namespace OtaCircuit;
        // V = supply - R13 Iabc / beta, Iabc = (V - 2 Vbe) / (R17 + pot)
        const double k = R13 / (beta * (R17 + potR));
        return (supply + k * 2.0 * vbe) / (1.0 + k);
    }

    static double sensitivityOhms (double sensitivity) noexcept
    {
        // The taper isn't known; this one makes the most gain, which goes as 1 / (R17 + pot), rise
        // evenly in dB over the knob's turn, about 13 dB fully down to 39 dB fully up
        using namespace OtaCircuit;
        const double s = std::clamp (sensitivity, 0.0, 1.0);
        return (R17 + sensitivityPot) * std::pow (R17 / (R17 + sensitivityPot), s) - R17;
    }

    static double outputFraction (double output) noexcept
    {
        using namespace OtaCircuit;
        return outputPot * ModulationDsp::audioTaper (std::clamp (output, 0.0, 1.0)) / (R14 + outputPot);
    }

    /** Puts the most the circuit can put out at about -1 dBFS with Output at 50%, so that no Sensitivity
        or Drive setting takes the output over full scale there. Q2's swing sets it, less 6.8 dB
        for the output coupling's overshoot on a clipped attack, measured with hard low-E plucks at
        Sensitivity full and Drive +12 dB. */
    static double outputTrim() noexcept
    {
        using namespace OtaCircuit;
        return 0.891 * 0.457 * volts / (swing * outputFraction (0.5));
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace OtaCircuit;
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0)
            return;

        const bool linked = target.link;
        relinkCells (cells, wasLinked, linked, count, [] (const Cell& a, const Cell& b) { return a.v < b.v; });
        DetectorTransistor::Parts parts;
        double lowestIabc = 1e9, idleIabc = 0.0;

        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            sensitivityR.step (smoothing);
            outputGain.step (smoothing);
            const double potR = sensitivityR.current;
            const double outScale = outputGain.current / volts;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                ch.os.up (ch.input.process (drive.current * finiteOrZero (data[c][n])), ch.fast);
            }

            for (int j = 0; j < factor; ++j)
            {
                for (auto& cell : cells)
                    cell.discharge = 0.0;

                for (int c = 0; c < count; ++c)
                {
                    auto& ch = channels[(size_t) c];
                    auto& cell = cells[linked ? 0 : (size_t) c];
                    const double iabc = iabcFor (cell.v, potR);
                    const double vd = ch.network.process (ch.fast[j]);
                    const double out = softLimit (ch.load.process (iabc * ch.shaper.process (vd / (2.0 * thermalVoltage))), swing, 0.8);
                    ch.fast[j] = out;

                    // The phase splitter: the collector is the inverse of the emitter
                    cell.discharge += ch.q3.step (-out, parts, dt) + ch.q4.step (out, parts, dt);
                }

                for (int c = 0; c < (linked ? 1 : count); ++c)
                {
                    auto& cell = cells[(size_t) c];
                    const double iabc = iabcFor (cell.v, potR);
                    const double k = dt / C8;
                    cell.v = (cell.v + k * (supply / R13 - iabc / beta - cell.discharge * saturationFactor (cell.v)))
                             / (1.0 + k / R13);
                    cell.v = std::clamp (cell.v, 0.0, supply);
                }
            }

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                data[c][n] = (float) (ch.output.process (ch.os.down (ch.fast)) * outScale);
            }

            for (int c = 0; c < (linked ? 1 : count); ++c)
                lowestIabc = std::min (lowestIabc, iabcFor (cells[(size_t) c].v, potR));
            idleIabc = iabcFor (idleVolts (potR), potR);
        }

        reduction = lowestIabc < 1e8 ? std::max (0.0, dbOf (idleIabc / std::max (lowestIabc, 1e-12))) : 0.0;
    }

    /** The gain reduction over the last block, in dB (positive). */
    double gainReductionDb() const noexcept { return reduction; }

    /** For the tests: the first cell's timing-capacitor voltage. */
    double timingVolts() const noexcept { return cells.empty() ? 0.0 : cells[0].v; }

private:
    struct Channel
    {
        SaturationDsp::Oversampler<factor> os;
        FirstOrder input, network, load, output;
        AveragedTanh shaper;   // the OTA's curve: treble-boosted, a bright, hot signal is nearly squared by it
        DetectorTransistor q3, q4;
        double fast[factor] {};
    };

    struct Cell
    {
        double v = 0.0, discharge = 0.0;
    };

    void applyTargets() noexcept
    {
        drive.target = OtaCircuit::volts * gainFor (target.driveDb);
        sensitivityR.target = sensitivityOhms (target.sensitivity);
        outputGain.target = outputTrim() * outputFraction (target.output);
    }

    OtaControls target;
    Smoothed drive, sensitivityR, outputGain;
    std::vector<Channel> channels;
    std::vector<Cell> cells;
    bool wasLinked = true;
    double sampleRate = 48000.0, dt = 1.0 / 192000.0, smoothing = 0.0, reduction = 0.0;
};
using Ota = OtaModel<4>;

//==============================================================================
// VCA model
//==============================================================================
namespace VcaCircuit
{
    constexpr double supply = 9.0, reference = 4.5;
    constexpr double volts = 0.5;                            // 0 dBFS = 0.5 V peak, times Drive

    constexpr double inputHighPassHz = 7.2;                  // C2 22n into R3 1M
    constexpr double vcaInputHighPassHz = 15.9;              // C4 1u into R9 10k (the VCA's virtual ground)
    constexpr double ivPoleHz = 8842.0;                      // R6 10k || C5 1.8n

    // The VCA (datasheet): -5.9 mV/dB on GC1; GC2 and GC3 driven from node X, GC1 at the reference
    constexpr double voltsPerDb = 0.0059;

    // Control: Q7 follows C8 at V_GS, R11 15k / R10 1k divide its offset from 4.5 V by 16
    constexpr double followerOffset = 0.4, followerCeiling = 8.9, divider = 16.0;

    // Detector: each base through 47k and 10n, 1M bias, clamp diode
    constexpr double seriesR = 47e3, couplingC = 10e-9, biasR = 1e6;

    // Timing: C8 4u7, recharged from 9 V by R2 22k + VR3 250k (Attack); Sustain clamps it
    constexpr double C8 = 4.7e-6, R2 = 22e3, attackPot = 250e3;
    constexpr double R4 = 4.7e3, sustainPot = 20e3, R3 = 22e3, clampDrop = 0.55;

    // Op-amps swing about 3.5 V either side of the reference
    constexpr double swing = 3.5;

    // Tone: R5 10k in, R4 10k feedback, VR2 20k between the inputs, wiper to R1 4.7k + C1 27n
    constexpr double toneR5 = 10e3, toneR4 = 10e3, tonePot = 20e3, toneR1 = 4.7e3, toneC1 = 27e-9;

    // Level: C13 47n into R36 10k + VR1 50k
    constexpr double R36 = 10e3, levelPot = 50e3, C13 = 47e-9;
    constexpr double levelHighPassHz = 1.0 / (2.0 * pi * (R36 + levelPot) * C13);

}

struct VcaControls
{
    double sustain = 0.5;   // 0-1
    double attack = 0.5;    // 0-1
    double tone = 0.5;      // 0-1, dark to bright
    double level = 0.5;     // 0-1: at 50%, nothing else takes the output over -1 dBFS
    double driveDb = 0.0;
    bool link = true;
};

class Vca
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        using namespace VcaCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        dt = 1.0 / sampleRate;
        smoothing = smoothingFor (0.02, sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        cells.assign (channels.size(), Cell {});
        for (auto& ch : channels)
        {
            ch.input.setHighPass (inputHighPassHz, sampleRate);
            ch.vcaInput.setHighPass (vcaInputHighPassHz, sampleRate);
            ch.iv.setLowPass (ivPoleHz, sampleRate);
            ch.level.setHighPass (levelHighPassHz, sampleRate);
        }
        reset();
    }

    void reset()
    {
        applyTargets();
        drive.snap();
        attackR.snap();
        clamp.snap();
        tone.snap();
        levelGain.snap();
        setTone (tone.current);
        for (auto& ch : channels)
        {
            ch.input.reset();
            ch.vcaInput.reset();
            ch.iv.reset();
            ch.tone1.reset();
            ch.tone2.reset();
            ch.level.reset();
            ch.q6.reset();
            ch.q8.reset();
        }
        for (auto& c : cells)
            c.v = clamp.current;
        wasLinked = target.link;
    }

    void setControls (const VcaControls& c) noexcept { target = c; }

    /** The VCA's gain in dB for a timing-capacitor voltage. */
    static double gainDbFor (double c8) noexcept
    {
        using namespace VcaCircuit;
        const double source = softMin (c8 + followerOffset, followerCeiling, 0.1);
        return (source - reference) / divider / voltsPerDb;
    }

    static double sustainVolts (double sustain) noexcept
    {
        using namespace VcaCircuit;
        const double s = std::clamp (sustain, 0.0, 1.0);
        return supply * (R3 + sustainPot * s) / (R4 + sustainPot + R3);
    }

    /** The Attack pot, reverse log, from its clockwise end (the 9 V side, as Sustain's is on the
        board) to its wiper: clockwise recharges faster, most of the change early in the turn. */
    static double attackOhms (double attack) noexcept
    {
        using namespace VcaCircuit;
        return R2 + attackPot * (1.0 - ModulationDsp::reverseLogTaper (std::clamp (attack, 0.0, 1.0)));
    }

    static double levelFraction (double level) noexcept
    {
        using namespace VcaCircuit;
        return levelPot * ModulationDsp::audioTaper (std::clamp (level, 0.0, 1.0)) / (R36 + levelPot);
    }

    /** Puts the most the circuit can put out at -1 dBFS with Level at 50%, so that no Sustain or
        Drive setting takes the output over full scale there. The op-amps' swing sets it, less
        2.4 dB for the tone and Level coupling's overshoot on a clipped attack, measured with hard
        low-E plucks at Sustain full and Drive +12 dB. */
    static double outputTrim() noexcept
    {
        using namespace VcaCircuit;
        return 0.891 * 0.759 * volts / (swing * levelFraction (0.5));
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace VcaCircuit;
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0)
            return;

        const bool linked = target.link;
        relinkCells (cells, wasLinked, linked, count, [] (const Cell& a, const Cell& b) { return a.v < b.v; });
        DetectorTransistor::Parts parts;
        parts.seriesR = seriesR;
        parts.couplingC = couplingC;
        parts.biasR = biasR;
        double lowest = 1e9;

        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            attackR.step (smoothing);
            clamp.step (smoothing);
            levelGain.step (smoothing);
            if (tone.moving())
            {
                tone.step (smoothing);
                setTone (tone.current);
            }

            for (auto& cell : cells)
                cell.discharge = 0.0;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                auto& cell = cells[linked ? 0 : (size_t) c];
                const double g = gainFor (gainDbFor (cell.v));
                double v = ch.vcaInput.process (ch.input.process (drive.current * finiteOrZero (data[c][n])));
                v = softLimit (ch.iv.process (-g * v), swing, 0.85);

                cell.discharge += ch.q8.step (v, parts, dt) + ch.q6.step (-v, parts, dt);

                double out = softLimit (ch.tone2.process (ch.tone1.process (v)), swing, 0.85);
                out = ch.level.process (out) * levelGain.current;
                data[c][n] = (float) (out / volts);
            }

            for (int c = 0; c < (linked ? 1 : count); ++c)
            {
                auto& cell = cells[(size_t) c];
                const double k = dt / C8;
                cell.v = (cell.v + k * (supply / attackR.current - cell.discharge * saturationFactor (cell.v)))
                         / (1.0 + k / attackR.current);
                cell.v = std::clamp (cell.v, 0.0, clamp.current);
                lowest = std::min (lowest, cell.v);
            }
        }

        reduction = lowest < 1e8 ? std::max (0.0, gainDbFor (clamp.current) - gainDbFor (lowest)) : 0.0;
    }

    double gainReductionDb() const noexcept { return reduction; }
    double timingVolts() const noexcept { return cells.empty() ? 0.0 : cells[0].v; }

    /** For the tests: the tone stage's response at hz. */
    std::complex<double> toneResponse (double hz) const noexcept
    {
        const auto z = std::polar (1.0, -2.0 * pi * hz / sampleRate);
        const auto h = [&] (const FirstOrder& f) { return (f.n0 + f.n1 * z) / (1.0 + f.d1 * z); };
        return h (toneSections[0]) * h (toneSections[1]);
    }

    /** The tone stage's analog response at hz, from the network (for the tests). */
    static std::complex<double> toneAnalog (double tone, double hz) noexcept
    {
        using namespace VcaCircuit;
        const double t = std::clamp (tone, 0.001, 0.999);
        const double ra = tonePot * t, rb = tonePot * (1.0 - t);
        const std::complex<double> s (0.0, 2.0 * pi * hz);
        const auto z1 = toneR1 + 1.0 / (s * toneC1);
        const double alpha = tonePot / ra, beta = tonePot / rb;
        return (rb + toneR4 + alpha * z1) * (ra + beta * z1) / ((rb + alpha * z1) * (ra + toneR5 + beta * z1));
    }

private:
    struct Channel
    {
        FirstOrder input, vcaInput, iv, tone1, tone2, level;
        DetectorTransistor q6, q8;
    };

    struct Cell
    {
        double v = 0.0, discharge = 0.0;
    };

    void applyTargets() noexcept
    {
        drive.target = VcaCircuit::volts * gainFor (target.driveDb);
        attackR.target = attackOhms (target.attack);
        clamp.target = sustainVolts (target.sustain) + VcaCircuit::clampDrop;
        tone.target = std::clamp (target.tone, 0.0, 1.0);
        levelGain.target = outputTrim() * levelFraction (target.level);
    }

    /** The tone network, solved for an ideal op-amp, as two first-order sections:
        H = (alpha + s C1 (Rb + R4 + alpha R1)) (beta + s C1 (Ra + beta R1))
            / ((alpha + s C1 (Rb + alpha R1)) (beta + s C1 (Ra + R5 + beta R1))),
        alpha = 20k / Ra, beta = 20k / Rb, with Ra from the + input to the wiper. */
    void setTone (double toneValue) noexcept
    {
        using namespace VcaCircuit;
        const double t = std::clamp (toneValue, 0.001, 0.999);
        const double ra = tonePot * t, rb = tonePot * (1.0 - t);
        const double alpha = tonePot / ra, beta = tonePot / rb, c = toneC1;
        const double a1 = c * (rb + toneR4 + alpha * toneR1), b1 = c * (rb + alpha * toneR1);
        const double a2 = c * (ra + beta * toneR1), b2 = c * (ra + toneR5 + beta * toneR1);
        toneSections[0].set (alpha, a1, alpha, b1, alpha / (2.0 * pi * b1), sampleRate);
        toneSections[1].set (beta, a2, beta, b2, beta / (2.0 * pi * b2), sampleRate);
        for (auto& ch : channels)
        {
            ch.tone1.n0 = toneSections[0].n0; ch.tone1.n1 = toneSections[0].n1; ch.tone1.d1 = toneSections[0].d1;
            ch.tone2.n0 = toneSections[1].n0; ch.tone2.n1 = toneSections[1].n1; ch.tone2.d1 = toneSections[1].d1;
        }
    }

    VcaControls target;
    Smoothed drive, attackR, clamp, tone, levelGain;
    FirstOrder toneSections[2];
    std::vector<Channel> channels;
    std::vector<Cell> cells;
    bool wasLinked = true;
    double sampleRate = 48000.0, dt = 1.0 / 48000.0, smoothing = 0.0, reduction = 0.0;
};

//==============================================================================
// FET model
//==============================================================================
namespace FetCircuit
{
    // The attenuator: R6 27k, then Q1's drain, its source at signal ground through C2
    constexpr double R6 = 27e3;

    // Q1 is selected, and its figures aren't in the documents: pinch-off is set by where the bias
    // supply can put its gate (up to -2.87 V), and the conductance by the manual's curves (Figure 3-1),
    // which it follows within about 1 dB on average. How soft its corner is comes from recordings
    // of such limiters
    constexpr double pinchOff = -2.65, siemensPerVolt = 0.8e-3, pinchWidth = 0.06;

    // Half the drain's signal is fed to the gate, which cancels Q1's curvature; the trimmer R16 sets it
    constexpr double gateShare = 0.5;

    // The preamplifier: its gain puts 4:1's threshold at the manual's -30 dB; Q4 swings about 10 V
    constexpr double preampGain = 13.0, preampSwing = 10.0;

    // The sidechain amplifier, R68 47k over R63 4.7k and R65; its two outputs are opposite in phase
    constexpr double sidechainGain = 10.5, sidechainSwing = 11.0;

    // Its input, from the preamplifier's output: R26 56k, R25 68k, R24 56k, R2 56k, R23 47k; the
    // buttons pick a tap. All pressed, they join the taps, shorting R25, R24 and R2
    constexpr double R26 = 56e3, R25 = 68e3, R24 = 56e3, R2 = 56e3, R23 = 47e3;

    // What holds the diodes off, from the -10 V supply: R45 2.2k, R44 1.5k, R43 560, R42 470, R87 150
    // to the bias trimmer, which has R82 10k to the supply, and itself (R81 2k) and R83 3.9k to ground
    constexpr double supply = -10.0, R45 = 2.2e3, R44 = 1.5e3, R43 = 560.0, R42 = 470.0, R87 = 150.0;
    constexpr double R82 = 10e3, biasToGround = 2e3 * 3.9e3 / 5.9e3;
    constexpr double diodeDrop = 0.5, diodeWidth = 0.06;

    // Timing: C27 0.22u on the gate, charged through R76 470 and R77 25k (Attack), discharged through
    // R79 270k and R78 5M (Release)
    constexpr double C27 = 0.22e-6, R76 = 470.0, attackPot = 25e3, R79 = 270e3, releasePot = 5e6;

    // Q1's gate is midway between C27 and C5 0.22u, which brings that signal: R7 and R9, 2.2M each.
    // C5 takes about a second to follow C27, so the reduction left by a long loud passage lets go
    // slowly, and a short peak's quickly
    constexpr double C5 = 0.22e-6, R7 = 2.2e6, R9 = 2.2e6;

    constexpr double fastestAttackUs = 20.0, slowestAttackUs = 800.0, fastestReleaseMs = 50.0, slowestReleaseMs = 1100.0;

    constexpr double inputHighPassHz = 5.0;

    // 0 dBFS = 0.35 V peak at the attenuator with Input at 0 dB, so playing at about -12 dBFS is
    // 8 dB over the 4:1 threshold
    constexpr double volts = 0.35;

    // The line amplifier could go about 28 dB over a compressed signal; here it stops at -1 dBFS
    // with Output at 0 dB, so an attack let through can't be louder than that
    constexpr double outputScale = 0.62, outputCeiling = 0.891;
}

struct FetControls
{
    static constexpr int allButtons = 4;

    double inputDb = 0.0;
    double outputDb = 0.0;
    double attackUs = 200.0;     // the circuit's own scale, 20 to 800
    double releaseMs = 300.0;    // 50 to 1100
    int ratio = 0;               // 4:1, 8:1, 12:1, 20:1, all buttons
    bool link = true;
};

class Fet
{
public:
    static constexpr int factor = 4;

    /** The oversampler's round trip, in host samples. */
    static constexpr int latency = 4;

    /** What a Ratio button sets: the sidechain's share of the signal, the voltage the diodes are
        held at, and the gate's at rest. */
    struct Setting { double share, diodeVolts, restVolts; };

    static Setting settingFor (int ratio) noexcept
    {
        using namespace FetCircuit;
        const bool all = ratio >= FetControls::allButtons;
        constexpr double total = R26 + R25 + R24 + R2 + R23;
        const double shares[] = { R23 / total, (R23 + R2) / total, (R23 + R2 + R24) / total, (R23 + R2 + R24 + R25) / total };
        const double belowTap[] = { R87, R87 + R42, R87 + R42 + R43, R87 + R42 + R43 + R44 };
        const double chain = all ? R45 + R87 : R45 + belowTap[3];

        const double toSupply = chain * R82 / (chain + R82);
        const double bias = supply * biasToGround / (biasToGround + toSupply);
        const int index = std::clamp (ratio, 0, 3);
        // The trimmer, set as the manual has it (1 dB of loss at rest), with a single button pressed
        const double trimmed = restForOneDecibel() / biasWithOneButton();
        return { all ? R23 / (R23 + R26) : shares[index],
                 bias + (supply - bias) * (all ? R87 : belowTap[index]) / chain,
                 bias * trimmed };
    }

    void prepare (double newSampleRate, int numChannels)
    {
        using namespace FetCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        dt = 1.0 / (sampleRate * factor);
        smoothing = smoothingFor (0.02, sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        cells.assign (channels.size(), Cell {});
        for (auto& ch : channels)
            ch.input.setHighPass (inputHighPassHz, sampleRate);
        reset();
    }

    void reset()
    {
        applyTargets();
        for (auto* s : { &inputGain, &outputGain, &share, &diodeVolts, &restVolts })
            s->snap();
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.input.reset();
            ch.drain = 0.0;
        }
        for (auto& c : cells)
            c.v = c.stored = restVolts.current;
        wasLinked = target.link;
    }

    void setControls (const FetControls& c) noexcept { target = c; }

    /** How far Q1's gate is past pinch-off: 0 well below it, with a soft corner. */
    static double overdrive (double gateVolts) noexcept
    {
        using namespace FetCircuit;
        return softPlus (gateVolts - pinchOff, pinchWidth);
    }

    /** The attenuator's loss in dB (positive), for a gate voltage. */
    static double lossDb (double gateVolts) noexcept
    {
        using namespace FetCircuit;
        return dbOf (1.0 + R6 * siemensPerVolt * overdrive (gateVolts));
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace FetCircuit;
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0)
            return;

        const bool linked = target.link;
        relinkCells (cells, wasLinked, linked, count, [] (const Cell& a, const Cell& b) { return a.gate() > b.gate(); });
        double highest = -100.0;
        constexpr double curvature = 0.5 * siemensPerVolt * (1.0 - 2.0 * gateShare);

        for (int n = 0; n < numSamples; ++n)
        {
            for (auto* s : { &inputGain, &outputGain, &share, &diodeVolts, &restVolts })
                s->step (smoothing);

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                ch.os.up (ch.input.process (inputGain.current * finiteOrZero (data[c][n])), ch.fast);
            }

            for (int j = 0; j < factor; ++j)
            {
                for (auto& cell : cells)
                    cell.push = 0.0;

                for (int c = 0; c < count; ++c)
                {
                    auto& ch = channels[(size_t) c];
                    auto& cell = cells[linked ? 0 : (size_t) c];
                    const double conductance = siemensPerVolt * overdrive (cell.gate());
                    ch.drain = ch.fast[j] / (1.0 + R6 * std::max (0.0, conductance - curvature * ch.drain));
                    const double out = softLimit (preampGain * ch.drain, preampSwing, 0.8);
                    ch.fast[j] = out;

                    // Full-wave: one or the other of the diodes, whichever half it is
                    const double rectified = softLimit (std::abs (out) * share.current * sidechainGain, sidechainSwing, 0.8);
                    cell.push = std::max (cell.push, softPlus (rectified + diodeVolts.current - diodeDrop - cell.v, diodeWidth));
                }

                for (int c = 0; c < (linked ? 1 : count); ++c)
                {
                    auto& cell = cells[(size_t) c];
                    const double across = cell.stored - cell.v;
                    cell.v += attackK * cell.push + releaseK * (restVolts.current - cell.v) + shareK * across;
                    cell.stored -= storeK * across;
                }
            }

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                const double out = ch.os.down (ch.fast) * outputScale;
                data[c][n] = (float) (softLimit (out, outputCeiling, 0.75) * outputGain.current);
            }

            for (int c = 0; c < (linked ? 1 : count); ++c)
                highest = std::max (highest, cells[(size_t) c].gate());
        }

        reduction = std::max (0.0, lossDb (highest) - restLoss);
    }

    /** The gain reduction over the last block, in dB (positive). */
    double gainReductionDb() const noexcept { return reduction; }

    /** For the tests: the first cell's gate voltage. */
    double timingVolts() const noexcept { return cells.empty() ? 0.0 : cells[0].gate(); }

private:
    struct Channel
    {
        SaturationDsp::Oversampler<factor> os;
        FirstOrder input;
        double fast[factor] {};
        double drain = 0.0;
    };

    /** C27's voltage, C5's, and what the diodes put into C27. */
    struct Cell
    {
        double v = 0.0, stored = 0.0, push = 0.0;
        double gate() const noexcept { return v + (stored - v) * FetCircuit::R7 / (FetCircuit::R7 + FetCircuit::R9); }
    };

    static double softPlus (double x, double width) noexcept
    {
        const double u = x / width;
        return u > 30.0 ? x : u < -30.0 ? 0.0 : width * std::log1p (std::exp (u));
    }

    static constexpr double restLoss = 1.0;

    /** The gate voltage at which the attenuator loses restLoss. */
    static double restForOneDecibel() noexcept
    {
        using namespace FetCircuit;
        const double wanted = (std::pow (10.0, restLoss / 20.0) - 1.0) / (R6 * siemensPerVolt);
        return pinchOff + pinchWidth * std::log (std::expm1 (wanted / pinchWidth));
    }

    /** The bias trimmer's supply end, with one Ratio button pressed. */
    static double biasWithOneButton() noexcept
    {
        using namespace FetCircuit;
        constexpr double chain = R45 + R44 + R43 + R42 + R87, toSupply = chain * R82 / (chain + R82);
        return supply * biasToGround / (biasToGround + toSupply);
    }

    void applyTargets() noexcept
    {
        using namespace FetCircuit;
        inputGain.target = volts * gainFor (target.inputDb);
        outputGain.target = gainFor (target.outputDb);
        const auto setting = settingFor (target.ratio);
        share.target = setting.share;
        diodeVolts.target = setting.diodeVolts;
        restVolts.target = setting.restVolts;

        // The times are the circuit's nameplate ones; across each knob the resistance runs evenly
        const double slow = std::clamp ((target.attackUs - fastestAttackUs) / (slowestAttackUs - fastestAttackUs), 0.0, 1.0);
        const double slower = std::clamp ((target.releaseMs - fastestReleaseMs) / (slowestReleaseMs - fastestReleaseMs), 0.0, 1.0);
        attackK = 1.0 - std::exp (-dt / ((R76 + attackPot * slow) * C27));
        releaseK = 1.0 - std::exp (-dt / ((R79 + releasePot * slower) * C27));
        shareK = 1.0 - std::exp (-dt / ((R7 + R9) * C27));
        storeK = 1.0 - std::exp (-dt / ((R7 + R9) * C5));
    }

    FetControls target;
    Smoothed inputGain, outputGain, share, diodeVolts, restVolts;
    std::vector<Channel> channels;
    std::vector<Cell> cells;
    bool wasLinked = true;
    double sampleRate = 48000.0, dt = 1.0 / 192000.0, smoothing = 0.0, reduction = 0.0;
    double attackK = 0.0, releaseK = 0.0, shareK = 0.0, storeK = 0.0;
};

//==============================================================================
// Optical model
//==============================================================================
namespace OpticalCircuit
{
    /** 0 dBFS = 21.8 V peak. The original is a line-level amplifier (there, 0 dBu = -18 dBFS
        would be 8.72 V); here its sidechain sees the signal 8 dB hotter than that, so Peak
        Reduction reaches instrument-level playing, peaking well below full scale. The Gain pot is
        padded by as much (gainPad), so the audio path's gain is as at line level. */
    constexpr double volts = 21.8, gainPad = 8.72 / volts;

    // The attenuator: R1 68k, then node A (the sidechain tap, loaded by R21 100k), R3 1.3k, node F
    // (the photoresistor, and R4 100k, the Gain pot)
    constexpr double R1 = 68e3, R3 = 1.3e3, R21 = 100e3, R4 = 100e3;

    // The amplifier: R14 220k against R12 5.6k; its output swings about 11 V, which outputTrim
    // puts at -1 dBFS. Clipped hard, its peaks go over that, up to full scale
    constexpr double amplifierGain = 1.0 + 220e3 / 5.6e3, amplifierSwing = 11.0;
    constexpr double outputTrim = 0.891 * volts / amplifierSwing;

    // Sidechain: C6 4n7 into R25 4M7 || R26 1M; Q7 with R27 33k (|| Q8's input) and R28 10k in
    // its emitter (the rear trim, near its flat end: turned up, it brings the level down on sibilants),
    // R29 1k5 + C7 4n7 from the wiper to ground; Q7 runs at 0.41 mA
    constexpr double sidechainHighPassHz = 1.0 / (2.0 * pi * (4.7e6 * 1e6 / 5.7e6) * 4.7e-9);
    constexpr double R27 = 33e3 * 660e3 / 693e3, R28 = 10e3, R29 = 1.5e3, C7 = 4.7e-9, emphasisPosition = 0.08;
    constexpr double q7re = 0.02585 / 0.41e-3;

    // Driver: R35 68k against R32 1k8 + half of R31 10k (Stereo Adj at mid); about 12 V of swing
    constexpr double driverGain = 68e3 / (1.8e3 + 5e3), driverSwing = 12.0;

    // The cell. Its timing, and the panel's rise with frequency, are fitted to recordings of such
    // amplifiers, with the attack kept to the documented 1.5 ms or less. The step-up's ratio and the
    // panel's constants aren't documented: panelScale and elB put 17 to 23 dB of reduction at +4 dBu
    // with Peak Reduction full
    constexpr double panelScale = 56.0;              // the cell's autotransformer step-up, and the rest
    constexpr double elB = 40.0;                    // Alfrey-Taylor: L = exp(-b / sqrt(V))
    constexpr double weightingLowHz = 310.0, weightingHighHz = 700.0;   // the panel's rise with frequency (7 dB)
    constexpr double panelSeconds = 0.0007;         // the panel's mean-square averaging
    constexpr double onOhms = 100.0, darkOhms = 5e6, gamma = 0.92;
    constexpr double attackSeconds = 0.0085;
    constexpr double fastReleaseSeconds = 0.18;
    constexpr double slowShareBase = 0.25, slowShareHistory = 0.09;
    constexpr double slowReleaseMin = 1.0, slowReleaseMax = 8.0;
    constexpr double historyRiseSeconds = 4.0, historyFallSeconds = 30.0;
    constexpr double historyReferenceOhms = 10e3;  // history counts conductance against this (about 17 dB of reduction)
}

struct OpticalControls
{
    double peakReduction = 0.5;   // 0-1
    double gain = 0.5;            // 0-1; the amplifier and the limit after it keep the output within full scale at any setting
    bool limit = false;
    bool link = true;
};

class Optical
{
public:
    static constexpr int factor = 4;    // the amplifier's; the cell and what lights it run at the host's rate
    static constexpr int latency = 4;

    void prepare (double newSampleRate, int numChannels)
    {
        using namespace OpticalCircuit;
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        smoothing = smoothingFor (0.02, sampleRate);
        const auto coefficient = [this] (double seconds) { return 1.0 - std::exp (-1.0 / (seconds * sampleRate)); };
        panelK = coefficient (panelSeconds);
        attackK = coefficient (attackSeconds);
        fastK = coefficient (fastReleaseSeconds);
        historyUpK = coefficient (historyRiseSeconds);
        historyDownK = coefficient (historyFallSeconds);

        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        cells.assign (channels.size(), Cell {});

        // Q7's stage: -Rc / (Ru + re + Rl || (R29 + 1/sC7)), Ru above the wiper, Rl below
        const double rl = R28 * emphasisPosition, ru = R28 - rl;
        const double tau1 = (rl + R29) * C7, tau2 = R29 * C7;
        const double b0 = R27, b1 = R27 * tau1, a0 = ru + q7re + rl, a1 = (ru + q7re) * tau1 + rl * tau2;

        // The panel's rise with frequency, as a shelf on its drive
        const double wl = 2.0 * pi * weightingLowHz, wh = 2.0 * pi * weightingHighHz;
        for (auto& ch : channels)
        {
            ch.highPass.setHighPass (sidechainHighPassHz, sampleRate);
            ch.emphasis.set (b0, b1, a0, a1, 1.0 / (2.0 * pi * tau1), sampleRate);
            ch.weighting.set (wl / wh, 1.0 / wh, 1.0, 1.0 / wh, std::sqrt (weightingLowHz * weightingHighHz), sampleRate);
        }
        reset();
    }

    void reset()
    {
        applyTargets();
        peakReduction.snap();
        makeup.snap();
        for (auto& ch : channels)
        {
            ch.highPass.reset();
            ch.emphasis.reset();
            ch.weighting.reset();
            ch.os.reset();
            ch.amplifier.reset();
        }
        for (auto& c : cells)
            c = Cell {};
        limitMix.snap();
        wasLinked = target.link;
    }

    void setControls (const OpticalControls& c) noexcept { target = c; }

    /** The photoresistor's resistance for its conductance (the dark resistance in parallel). */
    static double ldrOhms (double conductance) noexcept
    {
        return 1.0 / (conductance + 1.0 / OpticalCircuit::darkOhms);
    }

    /** The divider with Limit switched mix of the way in (0 to 1): the two blended, so that
        switching it under heavy reduction moves the ratio smoothly rather than in a step. */
    static void divider (double ldr, double mix, double& a, double& f) noexcept
    {
        if (mix <= 0.0 || mix >= 1.0)
            return divider (ldr, mix >= 1.0, a, f);

        double a0 = 0.0, f0 = 0.0, a1 = 0.0, f1 = 0.0;
        divider (ldr, false, a0, f0);
        divider (ldr, true, a1, f1);
        a = a0 + mix * (a1 - a0);
        f = f0 + mix * (f1 - f0);
    }

    /** Node A's and node F's share of the source, for a photoresistor resistance. */
    static void divider (double ldr, bool limit, double& a, double& f) noexcept
    {
        using namespace OpticalCircuit;
        const double rf = ldr * R4 / (ldr + R4);
        if (limit)
        {
            const double za = R21 * (R3 + rf) / (R21 + R3 + rf);
            a = za / (R1 + za);
            f = a * rf / (R3 + rf);
        }
        else
        {
            const double rfa = rf * R21 / (rf + R21);
            a = f = rfa / (R1 + rfa);
        }
    }

    /** The panel's light (0 to 1) for its drive's RMS voltage. */
    static double lightFor (double rmsVolts) noexcept
    {
        return rmsVolts > 1e-6 ? std::exp (-OpticalCircuit::elB / std::sqrt (rmsVolts)) : 0.0;
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        using namespace OpticalCircuit;
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0)
            return;

        const bool linked = target.link;
        relinkCells (cells, wasLinked, linked, count, [] (const Cell& a, const Cell& b) { return a.g > b.g; });
        double lowest = 1.0;

        for (int n = 0; n < numSamples; ++n)
        {
            peakReduction.step (smoothing);
            makeup.step (smoothing);
            limitMix.step (smoothing);
            const double mix = limitMix.current;
            double darkF = 0.0, darkA = 0.0;
            divider (darkOhms, mix, darkA, darkF);

            for (auto& cell : cells)
                cell.drive = 0.0;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                auto& cell = cells[linked ? 0 : (size_t) c];
                double a = 0.0, f = 0.0;
                divider (ldrOhms (cell.g), mix, a, f);

                const double source = volts * finiteOrZero (data[c][n]);
                // The amplifier, oversampled: clipped, it's nearly a square wave. Without what would
                // fold back, that peaks higher than the swing, which is caught at full scale
                double fast[factor];
                ch.os.up (source * f * makeup.current * amplifierGain, fast);
                for (auto& v : fast)
                    v = ch.amplifier.process (v);
                data[c][n] = (float) softLimit (ch.os.down (fast) * outputTrim / volts, 1.0, 0.9);

                // The sidechain from node A; linked, the Q7 collectors are tied, so the mean
                const double q7 = ch.emphasis.process (ch.highPass.process (source * a * peakReduction.current));
                cell.drive += q7 / (linked ? count : 1);
            }

            for (int c = 0; c < (linked ? 1 : count); ++c)
            {
                auto& cell = cells[(size_t) c];
                auto& ch = channels[(size_t) c];
                const double panel = panelScale * softLimit (cell.drive * driverGain, driverSwing, 0.8);
                const double weighted = ch.weighting.process (panel);
                cell.meanSquare += panelK * (weighted * weighted - cell.meanSquare);
                stepCell (cell, lightFor (std::sqrt (cell.meanSquare)));

                double a = 0.0, f = 0.0;
                divider (ldrOhms (cell.g), mix, a, f);
                lowest = std::min (lowest, f / darkF);
            }
        }

        reduction = std::max (0.0, -dbOf (lowest));
    }

    double gainReductionDb() const noexcept { return reduction; }

    /** For the tests: the first cell's photoresistor resistance. */
    double ldrResistance() const noexcept { return cells.empty() ? 0.0 : ldrOhms (cells[0].g); }

private:
    struct Channel
    {
        FirstOrder highPass, emphasis, weighting;
        SaturationDsp::Oversampler<factor> os;
        AveragedSoftLimit amplifier { OpticalCircuit::amplifierSwing, 0.8 };
    };

    /** The photoresistor: a fast part that follows the light, and a slow part, a share of it,
        whose release lengthens with the light it has had (its history). */
    struct Cell
    {
        double drive = 0.0, meanSquare = 0.0, fast = 0.0, slow = 0.0, history = 0.0, g = 0.0;
    };

    void stepCell (Cell& cell, double light) noexcept
    {
        using namespace OpticalCircuit;
        const double gTarget = std::pow (light, gamma) / onOhms;
        const double exposure = gTarget / (gTarget + 1.0 / historyReferenceOhms);
        cell.history += (exposure > cell.history ? historyUpK : historyDownK) * (exposure - cell.history);

        cell.fast += (gTarget > cell.fast ? attackK : fastK) * (gTarget - cell.fast);

        const double share = slowShareBase + slowShareHistory * cell.history;
        const double slowTarget = share * gTarget;
        const double slowSeconds = slowReleaseMin + (slowReleaseMax - slowReleaseMin) * cell.history;
        const double slowK = 1.0 - std::exp (-1.0 / (slowSeconds * sampleRate));
        cell.slow += (slowTarget > cell.slow ? attackK : slowK) * (slowTarget - cell.slow);

        cell.g = std::max (cell.fast, cell.slow);
    }

    void applyTargets() noexcept
    {
        peakReduction.target = ModulationDsp::audioTaper (std::clamp (target.peakReduction, 0.0, 1.0));
        makeup.target = OpticalCircuit::gainPad * ModulationDsp::audioTaper (std::clamp (target.gain, 0.0, 1.0));
        limitMix.target = target.limit ? 1.0 : 0.0;
    }

    OpticalControls target;
    Smoothed peakReduction, makeup, limitMix;
    std::vector<Channel> channels;
    std::vector<Cell> cells;
    bool wasLinked = true;
    double sampleRate = 48000.0, smoothing = 0.0, reduction = 0.0;
    double panelK = 0.0, attackK = 0.0, fastK = 0.0, historyUpK = 0.0, historyDownK = 0.0;
};

//==============================================================================
// Limiter
//==============================================================================
struct LimiterControls
{
    double inputDb = 0.0;
    double ceilingDb = -1.0;     // dBTP
    double releaseMs = 100.0;
    bool link = true;
};

/**
    Each sample's required gain is the ceiling over its true peak; the gain applied is a moving
    average, over the lookahead, of the sliding minimum of the required gain over the lookahead, so
    every value averaged covers the peak. The true peak is read as the Meter reads it (a 48-point
    windowed sinc), on an 8x grid with the largest point refined by a parabola. That holds each
    sample's own gain exactly; the points between samples mix neighbours that the moving gain
    scaled a little differently, which on deep limiting of full-band material can leave a few
    hundredths of a dB.

    The signal is delayed by the interpolator's delay plus the lookahead (latencySamples).
*/
class Limiter
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        lookahead = lookaheadSamples (sampleRate);
        delay = latencySamples (sampleRate);
        smoothing = smoothingFor (0.02, sampleRate);
        historyUpK = smoothingFor (2.0, sampleRate);
        historyDownK = smoothingFor (2.0, sampleRate);
        designInterpolator();

        const size_t count = (size_t) std::max (1, numChannels);
        channels.assign (count, Channel {});
        for (auto& ch : channels)
        {
            ch.peak.prepare();
            ch.delay.prepare (delay);
        }
        gains.assign (count, Gain {});
        for (auto& g : gains)
            g.limiting.prepare (lookahead);
        linkedGain.limiting.prepare (lookahead);
        linkStep = 1.0 / (linkFadeSeconds * sampleRate);
        reset();
    }

    void reset()
    {
        applyTargets();
        inputGain.snap();
        ceiling.snap();
        for (auto& ch : channels)
        {
            ch.peak.clear();
            ch.delay.clear();
            ch.required = 1.0;
            ch.pending = 0.0;
        }
        for (auto& g : gains)
            clearGain (g);
        clearGain (linkedGain);
        linkMix = target.link ? 1.0 : 0.0;
    }

    void setControls (const LimiterControls& c) noexcept { target = c; }

    int latency() const noexcept { return delay; }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0)
            return;

        const double linkTarget = target.link ? 1.0 : 0.0;
        const double releaseSeconds = std::max (0.001, target.releaseMs / 1000.0);
        double lowest = 1.0;

        for (int n = 0; n < numSamples; ++n)
        {
            inputGain.step (smoothing);
            ceiling.step (smoothing);

            double linkedRequired = 1.0;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                const double x = inputGain.current * finiteOrZero (data[c][n]);
                ch.required = std::min (1.0, ceiling.current / std::max (ch.peak.push (x, coefficients), 1e-12));
                linkedRequired = std::min (linkedRequired, ch.required);
                ch.pending = ch.delay.push (x);
            }
            // The linked gain runs all the time, the channels' own gains only while unlinked or
            // fading, and switching Link fades from one to the other. Each holds the ceiling on
            // its own (the linked gain covers every channel), so any mix of them does too.
            const double previousMix = linkMix;
            linkMix += std::clamp (linkTarget - linkMix, -linkStep, linkStep);
            if (previousMix >= 1.0 && linkMix < 1.0)
                for (int c = 0; c < count; ++c)
                    gains[(size_t) c] = linkedGain;   // unlinking starts where the linked gain is

            stepGain (linkedGain, linkedRequired, releaseSeconds);

            for (int c = 0; c < count; ++c)
            {
                double applied = linkedGain.applied;
                if (linkMix < 1.0)
                {
                    auto& g = gains[(size_t) c];
                    stepGain (g, channels[(size_t) c].required, releaseSeconds);
                    applied = g.applied + linkMix * (linkedGain.applied - g.applied);
                }
                lowest = std::min (lowest, applied);
                data[c][n] = (float) (channels[(size_t) c].pending * applied);
            }
        }

        reduction = std::max (0.0, -dbOf (lowest));
    }

    double gainReductionDb() const noexcept { return reduction; }

private:
    using Coefficients = std::array<std::array<double, truePeakTaps>, truePeakPhases>;

    /** The true peak around the sample truePeakDelay ago, t: the largest of the 8x grid from
        t - 1 to t + 1, refined by a parabola through its neighbours. */
    struct PeakReader
    {
        static constexpr int segment = truePeakOversampling;   // grid steps from one sample to the next
        std::vector<double> input;      // the window, written twice so it reads contiguously
        std::array<double, 2 * segment + 1> grid {};            // t - 1 .. t + 1
        int position = 0;

        void prepare() { input.assign ((size_t) (2 * truePeakTaps), 0.0); clear(); }
        void clear() noexcept { std::fill (input.begin(), input.end(), 0.0); grid.fill (0.0); position = 0; }

        double push (double x, const Coefficients& kernel) noexcept
        {
            input[(size_t) position] = input[(size_t) (position + truePeakTaps)] = x;
            position = (position + 1) % truePeakTaps;

            // The segment t - 1 .. t moves down; t .. t + 1 is interpolated afresh. Oldest first:
            // window[k], k = 0..47; t is at k = taps - 1 - truePeakDelay
            for (int i = 0; i < segment; ++i)
                grid[(size_t) i] = grid[(size_t) (i + segment)];
            const double* window = input.data() + position;
            constexpr int now = truePeakTaps - 1 - truePeakDelay;
            grid[(size_t) segment] = window[now];
            for (int p = 0; p < truePeakPhases; ++p)
            {
                const auto& c = kernel[(size_t) p];
                double sum = 0.0;
                for (int k = 0; k < truePeakTaps; ++k)
                    sum += c[(size_t) k] * window[k];
                grid[(size_t) (segment + 1 + p)] = sum;
            }
            grid[(size_t) (2 * segment)] = window[now + 1];

            int largest = 0;
            for (int i = 1; i <= 2 * segment; ++i)
                if (std::abs (grid[(size_t) i]) > std::abs (grid[(size_t) largest]))
                    largest = i;
            double peak = std::abs (grid[(size_t) largest]);
            if (largest > 0 && largest < 2 * segment)
            {
                const double a = grid[(size_t) (largest - 1)], b = grid[(size_t) largest], c = grid[(size_t) (largest + 1)];
                const double curve = a - 2.0 * b + c;
                if (curve * b < 0.0)   // b is a crest, not a slope
                {
                    const double offset = 0.5 * (a - c) / curve;
                    peak = std::max (peak, std::abs (b - 0.25 * (a - c) * offset));
                }
            }
            return peak;
        }
    };

    struct Delay
    {
        std::vector<double> ring;
        int position = 0;

        void prepare (int samples) { ring.assign ((size_t) samples + 1, 0.0); clear(); }
        void clear() noexcept { std::fill (ring.begin(), ring.end(), 0.0); position = 0; }

        /** Writes x; returns the value written the delay ago. */
        double push (double x) noexcept
        {
            ring[(size_t) position] = x;
            position = (position + 1) % (int) ring.size();
            return ring[(size_t) position];
        }
    };

    /** The sliding minimum over the last span + 1 values, and a moving average over span + 1. */
    struct MinimumAverage
    {
        struct Entry { double value = 1.0; long long time = 0; };
        std::vector<Entry> queue;      // a ring: the sliding minimum's candidates
        int head = 0, tail = 0, span = 1;
        long long time = 0;
        std::vector<double> window;
        double sum = 0.0;
        int windowPosition = 0;

        void prepare (int newSpan)
        {
            span = std::max (1, newSpan);
            queue.assign ((size_t) span + 2, {});
            window.assign ((size_t) span + 1, 1.0);
            clear();
        }

        void clear() noexcept
        {
            head = tail = 0;
            time = 0;
            std::fill (window.begin(), window.end(), 1.0);
            sum = (double) window.size();
            windowPosition = 0;
        }

        double minimum (double value) noexcept
        {
            const int size = (int) queue.size();
            const long long now = time++;
            while (tail != head)
            {
                const int last = (tail + size - 1) % size;
                if (queue[(size_t) last].value < value)
                    break;
                tail = last;
            }
            queue[(size_t) tail] = { value, now };
            tail = (tail + 1) % size;
            while (queue[(size_t) head].time <= now - (long long) (span + 1))
                head = (head + 1) % size;
            return queue[(size_t) head].value;
        }

        double average (double value) noexcept
        {
            sum += value - window[(size_t) windowPosition];
            window[(size_t) windowPosition] = value;
            windowPosition = (windowPosition + 1) % (int) window.size();
            if (windowPosition == 0)   // resum now and then, so rounding doesn't creep
            {
                sum = 0.0;
                for (auto v : window)
                    sum += v;
            }
            return sum / (double) window.size();
        }
    };

    struct Channel
    {
        PeakReader peak;
        Delay delay;
        double required = 1.0, pending = 0.0;
    };

    struct Gain
    {
        MinimumAverage limiting;
        double released = 1.0, history = 0.0, applied = 1.0;
    };

    void designInterpolator() noexcept
    {
        // The point (p + 1) / 8 of the way from the sample truePeakDelay ago to the next one
        for (int p = 0; p < truePeakPhases; ++p)
        {
            double sum = 0.0;
            for (int k = 0; k < truePeakTaps; ++k)
            {
                const double position = (double) k - (double) (truePeakTaps - 1 - truePeakDelay) - (p + 1) / (double) truePeakOversampling;
                const double sinc = std::abs (position) < 1e-12 ? 1.0 : std::sin (pi * position) / (pi * position);
                const double window = 0.5 + 0.5 * std::cos (pi * position / (truePeakTaps / 2));
                coefficients[(size_t) p][(size_t) k] = sinc * window;
                sum += sinc * window;
            }
            for (auto& v : coefficients[(size_t) p])
                v /= sum;
        }
    }

    static void clearGain (Gain& g) noexcept
    {
        g.limiting.clear();
        g.released = 1.0;
        g.history = 0.0;
        g.applied = 1.0;
    }

    void stepGain (Gain& g, double required, double releaseSeconds) noexcept
    {
        const double minimum = g.limiting.minimum (required);

        // Release, in dB: brief limiting recovers at Release; sustained limiting slows it, up to 5x
        const bool limiting = minimum < 0.999;
        g.history += (limiting ? historyUpK : historyDownK) * ((limiting ? 1.0 : 0.0) - g.history);
        const double seconds = releaseSeconds * (1.0 + 4.0 * g.history);
        const double releaseK = 1.0 - std::exp (-1.0 / (seconds * sampleRate));
        const double releasedDb = dbOf (g.released) + releaseK * (0.0 - dbOf (g.released));
        g.released = std::min (minimum, gainFor (releasedDb));

        g.applied = std::min (1.0, g.limiting.average (g.released));
    }

    void applyTargets() noexcept
    {
        inputGain.target = gainFor (target.inputDb);
        ceiling.target = gainFor (std::min (0.0, target.ceilingDb));
    }

    LimiterControls target;
    Smoothed inputGain, ceiling;
    Coefficients coefficients {};
    std::vector<Channel> channels;
    std::vector<Gain> gains;
    Gain linkedGain;
    static constexpr double linkFadeSeconds = 0.01;
    double linkMix = 1.0, linkStep = 1.0 / 480.0;
    double sampleRate = 48000.0, smoothing = 0.0, historyUpK = 0.0, historyDownK = 0.0, reduction = 0.0;
    int lookahead = 72, delay = 96;
};

//==============================================================================
/** For the editor's picture: the peak in and out of each of points equal slices of the first
    seconds, the whole model (one channel) playing PreviewNotes. */
template <typename Model, typename Controls>
std::array<std::vector<float>, 2> previewLevels (const Controls& controls, double seconds, int points)
{
    constexpr double rate = 24000.0;
    const int length = (int) std::lround (seconds * rate);
    const auto input = PreviewNotes::make (rate, length);
    auto output = input;

    Model model;
    model.setControls (controls);
    model.prepare (rate, 1);
    constexpr int block = 240;
    for (int start = 0; start < length; start += block)
    {
        float* data[] = { output.data() + start };
        model.process (data, 1, std::min (block, length - start));
    }
    return { PreviewNotes::slicePeaks (input, points), PreviewNotes::slicePeaks (output, points) };
}
}
