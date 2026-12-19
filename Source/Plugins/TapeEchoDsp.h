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
#include <complex>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include "SaturationDsp.h"
#include "TremoloDsp.h"

//==============================================================================
/**
    The Tape Echo node's processing: a 1970s tape echo with one record head and three playback
    heads on a loop of tape, component by component, in volts.

    - Input: the instrument jack's pad (with its capacitor's lift above the band) and the Input
      pot into the mix node, then the input amp: three transistors in a feedback loop (51.6 dB
      closed), solved each sample with the first transistor's exponential curve and the output's
      swing (5.5 V peak each way) inside the loop. Its output (J) feeds the dry leg and the
      record path.
    - Record path: J and the Intensity feedback meet at a passive node, then the record preamp
      (clipping at its swing), the record amp's pre-emphasis (a zero at 2.34 kHz) and its swing,
      then the tape's hysteresis (Saturation's Jiles-Atherton model, set close to its
      anhysteretic curve, as the bias makes it: quiet sounds record clean) and a little
      square-law second harmonic, 8x oversampled.
    - Tape: a running tape position; each playback head reads what was recorded a fixed distance
      upstream, so the delay is distance over speed and a speed change glides the pitch, from one
      rule. The heads the Mode selects are wired in parallel: their mean is played back. It plays
      back inverted (the heads' windings), so the first echo is in phase with the dry and the
      loop inverts on every pass.
    - Playback: the tape's losses at the playback speed (fitted to a measured first echo at five
      speeds) and Tape Wear's dulling, as minimum-phase FIRs from a bank, then the playback amp's
      low end. Darkening sets how much of the losses is in the loop (all of it, as the circuit
      has them: repeats darken pass by pass) and how much on the echo's way out only (a nearly
      flat loop, as measured on the maker's software model); the first echo is the same either way.
    - Intensity: the playback feeds back through the Intensity pot (fed at its wiper), a trimmer
      and a low-pass into the record node. The trimmer is set as at the factory: the loop's peak
      gain reaches 1 at Intensity 75%, Repeat Rate at its center, one head; with the flat loop,
      the pot's law and the runaway point (about 92%) are the measured ones.
    - Echo: the Echo pot (with its treble cut that moves with the pot) and a Baxandall tone stage,
      then a passive mix with the dry. Mix scales the two legs around the hardware's balance.
    - Transport: a motor whose speed lags its target (slower to slow down than to speed up), wow
      and flutter (capstan and pinch-roller harmonics, slow drift, scrape), and the splice once
      per loop of tape.
    - Sync: head 2 plays on the note, heads 1 and 3 at half and one and a half of it; the motor's
      range stretches to fit, and the heads slide to whole ratios.
    - Long, as later digital versions of this echo have: the motor runs at half speed, so every
      delay doubles, and the tape's losses follow it down (they go by wavelength, so at half speed
      they are the bottom speed's an octave lower). With Sync the note sets the speed, so Long
      does nothing.

    Each channel has its own tape and circuits; one transport drives them all. No latency, no
    allocation after prepare().
*/
namespace TapeEchoDsp
{
using SaturationDsp::pi;
using SaturationDsp::Biquad;
using SaturationDsp::Smoothed;
using SaturationDsp::softLimit;
using SaturationDsp::finiteOrZero;
using SaturationDsp::smoothingFor;
using TremoloDsp::RelaxedValue;

constexpr int oversampling = SaturationDsp::oversampling;
using Oversampler = SaturationDsp::Oversampler<oversampling>;
using Hysteresis = SaturationDsp::TapeModel<oversampling>::Hysteresis;
using HysteresisParameters = SaturationDsp::TapeModel<oversampling>::Parameters;
constexpr double fieldLimit = SaturationDsp::TapeModel<oversampling>::fieldLimit;

//==============================================================================
// The heads and the motor

/** The playback heads' delays relative to head 1's: fixed distances along the tape. */
constexpr std::array<double, 3> headRatios { 1.0, 1.956, 2.966 };

/** The top speed: it only scales the loss filters (their fit absorbs it). */
constexpr double topSpeed = 0.40;               // m/s
constexpr double shortestDelay = 0.05496;       // head 1 at the top speed, s
constexpr double longestDelay = 0.153;          // head 1 at the bottom speed, s
constexpr double headOneDistance = topSpeed * shortestDelay;   // m
constexpr double bottomSpeed = headOneDistance / longestDelay;

/** Long: the motor at half its speed, so every delay twice as long. */
constexpr double longFactor = 2.0;
constexpr double longBottomSpeed = bottomSpeed / longFactor;

/** Head 1's delay (ms) at the Repeat Rate knob's positions 0, 1/16, ... 15/16 and 1, as measured. */
constexpr std::array<double, 17> repeatRateDelaysMs {
    153.0, 139.25, 130.56, 122.67, 115.98, 109.6, 103.73, 98.12, 92.94,
    87.9, 82.85, 77.85, 72.98, 68.21, 63.6, 59.17, 54.96,
};

/** Head 1's delay (s) at a Repeat Rate (0 slowest to 1 fastest): the table, log-interpolated. */
inline double repeatRateDelay (double rate) noexcept
{
    // The table's points are 16 steps apart on a 0-255 knob, and the last 15
    const double s = std::clamp (rate, 0.0, 1.0) * 255.0;
    const int i = std::min (15, (int) (s / 16.0));
    const double start = 16.0 * i, span = i == 15 ? 15.0 : 16.0;
    const double u = std::clamp ((s - start) / span, 0.0, 1.0);
    const double a = std::log (repeatRateDelaysMs[(size_t) i]), b = std::log (repeatRateDelaysMs[(size_t) i + 1]);
    return 0.001 * std::exp (a + u * (b - a));
}

/** The Mode selector's head combinations, as bit masks (bit 0: head 1). */
constexpr std::array<int, 7> modeHeads { 0b001, 0b010, 0b100, 0b110, 0b011, 0b101, 0b111 };
constexpr std::array<const char*, 7> modeNames { "1", "2", "3", "2+3", "1+2", "1+3", "1+2+3" };

/** With Sync, the heads sit at exactly 1, 2 and 3 times head 1's delay (half the note, the note,
    one and a half), and the motor's range stretches so the common note values fit at any tempo. */
constexpr std::array<double, 3> syncRatios { 1.0, 2.0, 3.0 };
constexpr double syncShortestDelay = 0.02;           // head 1, s
constexpr double syncLongestDelay = 4.0 / 3.0;       // head 1, s: head 3 at 4 s

inline double shortestRatio (int mode, bool synced = false) noexcept
{
    const int heads = modeHeads[(size_t) std::clamp (mode, 0, 6)];
    for (int k = 0; k < 3; ++k)
        if ((heads >> k) & 1)
            return (synced ? syncRatios : headRatios)[(size_t) k];
    return 1.0;
}

/** The motor's lag on speed. Measured on a unit as the time a full sweep's delay takes to cover
    86% of its change (3.78 s slowing down, 2.14 s speeding up); these time constants on speed
    give those. */
constexpr double slowingSeconds = 1.306;
constexpr double speedingSeconds = 1.836;

/** The loop of tape, and the splice's length along it. */
constexpr double loopLength = 3.9;              // m
constexpr double spliceLength = 0.006;          // m
constexpr double capstanDiameter = 0.004;       // m
constexpr double pinchRollerDiameter = 0.012;   // m

//==============================================================================
// Levels

/** The input amp's output (J) at the nominal level, rms, and the stages' levels there at 1 kHz
    (from the schematic's annotations). */
constexpr double nominalJ = 0.390;
constexpr double nominalRecordPreamp = 0.930;   // Q3's collector
constexpr double recordAmpGain = 1.5;           // the record current trimmer at mid travel, into Q4
constexpr double nominalPlayback = 0.550;       // the playback amp's output
constexpr double nominalToneOut = 0.450;        // the tone stage's output

/** The instrument jack: R93 8.2k (with C91 1 nF across it) in series with the top of the Input
    pot (VR3 10kB), whose wiper drives R3 47k into the mix node. */
constexpr double padOhms = 8.2e3, padFarads = 1e-9, inputPotOhms = 10e3, mixFeedOhms = 47e3;

/** The mix node's other legs: R1 and R2 (4.7k each) from the two mic pots, both at zero, so to
    ground; and the input amp's own input (C22, R21 and Q1's bias). That last isn't read off the
    schematic: it's solved from the annotated levels, 2.4 mV at the mic jack giving 1.04 mV at
    Q1's base (that mic's pot at full; the instrument's taken at zero), which need about 22.6k on
    the node. */
constexpr double micFeedOhms = 4.7e3;
constexpr double annotatedMicJack = 2.4e-3, annotatedBase = 1.04e-3;

inline double ampInputOhms() noexcept
{
    const double k = annotatedBase / annotatedMicJack;
    const double shunt = micFeedOhms * k / (1.0 - k);   // everything the mic's R1 sees to ground
    return 1.0 / (1.0 / shunt - 1.0 / micFeedOhms - 1.0 / mixFeedOhms);
}

/** The mix node's resistance to ground, as the instrument's leg sees it. */
inline double mixShuntOhms() noexcept { return 1.0 / (2.0 / micFeedOhms + 1.0 / ampInputOhms()); }

/** The mix node's voltage (Q1's base) over the wiper's. */
inline double mixDivider() noexcept { return mixShuntOhms() / (mixFeedOhms + mixShuntOhms()); }

/** What the pad drives: the pot's top part, then its lower part loaded by R3 into the node. */
inline double padLoadOhms (double input) noexcept
{
    const double a = std::clamp (input, 0.0, 1.0);
    const double lower = a * inputPotOhms, load = mixFeedOhms + mixShuntOhms();
    return (1.0 - a) * inputPotOhms + lower * load / std::max (lower + load, 1e-9);
}

/** The wiper's voltage over the jack's, in the band (C91 open). */
inline double inputDivider (double input) noexcept
{
    const double a = std::clamp (input, 0.0, 1.0);
    const double lower = a * inputPotOhms, load = mixFeedOhms + mixShuntOhms();
    const double shunt = lower * load / std::max (lower + load, 1e-9);
    return shunt / (padOhms + padLoadOhms (input));
}

/** C91's lift, over the pad's in-band loss: (1 + s R93 C91) / (1 + s (R93 || load) C91), a zero at
    19.4 kHz and a pole at 35-39 kHz (with Input). Its squared magnitude at hz. */
inline double inputLiftPower (double hz, double input) noexcept
{
    const double load = padLoadOhms (input);
    const double z = 2.0 * pi * hz * padOhms * padFarads;
    const double p = 2.0 * pi * hz * (padOhms * load / (padOhms + load)) * padFarads;
    return (1.0 + z * z) / (1.0 + p * p);
}

/** The lift as a filter. Its pole is above the band, and at 44.1 and 48 kHz above the Nyquist
    frequency, so a bilinear transform can't place it. Instead a first-order filter matching the
    circuit's magnitude at DC, at 10 kHz (or a quarter of the rate, if lower) and at the Nyquist
    frequency: within about 0.25 dB of it to 20 kHz. */
inline void setInputLift (Biquad& b, double input, double rate) noexcept
{
    const auto power = [input] (double hz) { return inputLiftPower (hz, input); };
    const double mid = std::min (10e3, 0.25 * rate), c = std::cos (2.0 * pi * mid / rate);
    const double atDc = 1.0, atMid = power (mid), atTop = power (0.5 * rate);

    // |H|^2 = (A - B cos w) / (C - D cos w), with C = 1 + p^2, D = 2p for the pole p and
    // A = k^2 (1 + q^2), B = 2 k^2 q for the zero q, through the three points
    const auto root = [] (double s)   // r with 2r / (1 + r^2) = s, |r| < 1
    {
        s = std::clamp (s, -0.999, 0.999);
        return std::abs (s) < 1e-12 ? 0.0 : (1.0 - std::sqrt (1.0 - s * s)) / s;
    };
    const double alpha = 0.5 * (atDc + atTop) - 0.5 * c * (atTop - atDc) - atMid;
    const double gamma = 0.5 * c * (atTop + atDc) - 0.5 * (atTop - atDc) - atMid * c;
    const double p = std::abs (gamma) < 1e-12 ? 0.0 : root (alpha / gamma);
    const double cc = 1.0 + p * p, dd = 2.0 * p;
    const double aa = 0.5 * (cc * (atDc + atTop) + dd * (atTop - atDc));
    const double bb = 0.5 * (cc * (atTop - atDc) + dd * (atTop + atDc));
    const double q = root (bb / aa);
    const double k = std::sqrt (aa / (1.0 + q * q));
    b.setCoefficients (k, -k * q, 0.0, -p, 0.0);
}

/** The input amp: Q1 (common emitter, NPN) into Q12 (common emitter, PNP; R30 180 in its emitter,
    R29 1.5k bypassed) into Q2 (emitter follower), with R33 120k from Q2's emitter back to Q1's,
    over R28 270 (C25 100 uF to the bias). Its open-loop gain, from Q1's base-emitter voltage to
    Q2's emitter, is an estimate from the stages as read (an assumption: the schematic gives no
    figure for it); R28's share of the output is
    the feedback. Closed, 2600 / (1 + 2600 / 445) = 380, 51.6 dB (the annotations: 390 mV at J
    from 1.04 mV at Q1's base, 51.5 dB). Flat in the band: C24, C26 and C28 compensate above it,
    and C25 with R28 turns the gain down below about 6 Hz (not modeled). */
constexpr double inputOpenLoopGain = 2600.0;
constexpr double inputFeedback = 270.0 / (270.0 + 120e3);

/** kT/q near room temperature: the scale of Q1's exponential. */
constexpr double thermalVoltage = 0.02585;

/** Q2's swing, peak: its emitter sits at 7 V on a 12.5-14 V supply. The schematic doesn't settle
    the two sides apart (that needs Q12's collector load and Q2's emitter resistor), so it's taken
    as the same both ways. Its knee is the file's other stages'. */
constexpr double inputSwing = 5.5, inputKnee = 0.85;

inline double inputClosedLoopGain() noexcept { return inputOpenLoopGain / (1.0 + inputOpenLoopGain * inputFeedback); }

/** The instrument jack to J, small signals in the band. */
inline double inputGain (double input) noexcept { return inputDivider (input) * mixDivider() * inputClosedLoopGain(); }

/** The input amp's output (J, volts) for a voltage at Q1's base. Q1's collector current is
    exponential in its base-emitter voltage u, so the open loop gives A Vt (e^(u/Vt) - 1), slope A
    at rest, and Q2's swing limits that. The feedback closes it: u is the base's voltage less R28's
    share of J. So the second harmonic comes from Q1's curve, cut by the loop (about -59 dB at
    2 V peak at J), and the top is Q2's swing, made harder by the loop. Q12, with its emitter
    resistor and a signal the loop gain smaller, is taken as linear. Solved by Newton's method on
    u, kept by bisection within the base's voltage plus or minus R28's share of the swing. */
inline double inputAmp (double base) noexcept
{
    constexpr double a = inputOpenLoopGain, b = inputFeedback, vt = thermalVoltage;
    const double start = inputKnee * inputSwing, span = inputSwing - start;
    double lo = base - b * inputSwing, hi = base + b * inputSwing;
    double u = std::clamp (base / (1.0 + a * b), lo, hi);
    for (int i = 0; i < 40; ++i)
    {
        const double e = std::exp (std::min (u / vt, 40.0));
        const double open = a * vt * (e - 1.0);
        const double y = softLimit (open, inputSwing, inputKnee);
        double slope = 1.0;   // the swing's slope at open
        if (std::abs (open) > start)
        {
            const double t = std::tanh ((std::abs (open) - start) / span);
            slope = 1.0 - t * t;
        }
        const double g = u + b * y - base;
        (g > 0.0 ? hi : lo) = u;
        const double step = g / (1.0 + b * slope * a * e);
        u -= step;
        if (std::abs (step) <= 1e-12 * vt + 1e-10 * std::abs (u))
            break;
        if (u < lo || u > hi)
            u = 0.5 * (lo + hi);
    }
    return softLimit (a * vt * (std::exp (std::min (u / vt, 40.0)) - 1.0), inputSwing, inputKnee);
}

/** Input's default: the knob's center, where a guitar at -18 dBFS rms records about 11 dB over
    the tape's nominal level, so the echoes saturate, as the maker's software model's do at its
    defaults. */
constexpr double defaultInput = 0.5;

/** The volts a full-scale sample stands for at the jack: 0 dBFS is +8 dBm (the maker's software
    model's mapping, measured). */
inline double fullScaleVolts() noexcept
{
    return 0.7746 * std::pow (10.0, 8.0 / 20.0) * std::sqrt (2.0);
}

/** The output mix at Q9's base: dry through 15k, echo through 22k, the (silent) output mixer's
    27k. */
constexpr double dryConductance = 1.0 / 15e3, echoConductance = 1.0 / 22e3, otherConductance = 1.0 / 27e3;

/** Mix (0-1) as the dry leg's share (1 at and below 50%, to 0 at 100%, as if unplugged) and
    the echo's level (0 at 0%, 1 from 50%). */
inline double dryShare (double mix) noexcept  { return mix <= 0.5 ? 1.0 : 2.0 * (1.0 - std::min (mix, 1.0)); }
inline double echoShare (double mix) noexcept { return mix >= 0.5 ? 1.0 : 2.0 * std::max (mix, 0.0); }

/** The dry's gain to the output at Mix 50%. */
inline double dryMixGain() noexcept { return dryConductance / (dryConductance + echoConductance + otherConductance); }

/** The output's gain: the dry passes at unity at the default Input and Mix 50%. */
inline double outputGain() noexcept { return 1.0 / (dryMixGain() * inputGain (defaultInput)); }

//==============================================================================
/**
    A linear circuit, solved by nodal analysis each sample (capacitors by the trapezoidal rule).
    The matrix is inverted when a part changes, so a step is a matrix-vector product. Voltage
    sources are Norton sources: a volts through a small resistance.
*/
template <int N>
class Network
{
public:
    static constexpr int ground = -1;

    int resistor (int a, int b, double ohms)
    {
        resistors.push_back ({ a, b, 1.0 / std::max (ohms, 1e-3) });
        dirty = true;
        return (int) resistors.size() - 1;
    }

    void setResistor (int index, double ohms) noexcept
    {
        const double g = 1.0 / std::max (ohms, 1e-3);
        auto& r = resistors[(size_t) index];
        if (std::abs (r.g - g) > 1e-12 * g)
        {
            r.g = g;
            dirty = true;
        }
    }

    void capacitor (int a, int b, double farads) { capacitors.push_back ({ a, b, farads }); dirty = true; }

    /** A current gm (v(plus) - v(minus)) flowing from node from to node to through the device. */
    void transconductance (int from, int to, int plus, int minus, double gm)
    {
        sinks.push_back ({ from, to, plus, minus, gm });
        dirty = true;
    }

    int source (int node, double ohms)
    {
        sources.push_back ({ node, 1.0 / ohms, 0.0 });
        dirty = true;
        return (int) sources.size() - 1;
    }

    void setSource (int index, double volts) noexcept { sources[(size_t) index].volts = volts; }

    void setTimeStep (double seconds) noexcept { dt = seconds; dirty = true; }

    void reset() noexcept
    {
        x.fill (0.0);
        for (auto& c : capacitors)
            c.v = c.current = 0.0;
    }

    void step() noexcept
    {
        if (dirty)
            invert();

        std::array<double, N> rhs {};
        for (const auto& s : sources)
            rhs[(size_t) s.node] += s.g * s.volts;
        for (const auto& c : capacitors)
        {
            const double i = 2.0 * c.farads / dt * c.v + c.current;
            if (c.a != ground) rhs[(size_t) c.a] += i;
            if (c.b != ground) rhs[(size_t) c.b] -= i;
        }

        for (int r = 0; r < N; ++r)
        {
            double sum = 0.0;
            for (int k = 0; k < N; ++k)
                sum += inverse[(size_t) r][(size_t) k] * rhs[(size_t) k];
            x[(size_t) r] = sum;
        }

        for (auto& c : capacitors)
        {
            const double v = voltage (c.a) - voltage (c.b), geq = 2.0 * c.farads / dt;
            c.current = geq * v - (geq * c.v + c.current);
            c.v = v;
        }
    }

    double voltage (int node) const noexcept { return node == ground ? 0.0 : x[(size_t) node]; }

    /** The node voltages at hz, with the sources at these (complex) volts. */
    std::array<std::complex<double>, N> response (double hz, const std::vector<std::complex<double>>& volts) const
    {
        using C = std::complex<double>;
        const C s (0.0, 2.0 * pi * hz);
        std::array<std::array<C, N + 1>, N> m {};
        const auto add = [&m] (int a, int b, C y)
        {
            if (a != ground) m[(size_t) a][(size_t) a] += y;
            if (b != ground) m[(size_t) b][(size_t) b] += y;
            if (a != ground && b != ground) { m[(size_t) a][(size_t) b] -= y; m[(size_t) b][(size_t) a] -= y; }
        };
        for (const auto& r : resistors) add (r.a, r.b, r.g);
        for (const auto& c : capacitors) add (c.a, c.b, s * c.farads);
        stampSinks ([&m] (int r, int k, double g) { m[(size_t) r][(size_t) k] += g; });
        for (size_t i = 0; i < sources.size(); ++i)
        {
            const auto& src = sources[i];
            m[(size_t) src.node][(size_t) src.node] += src.g;
            m[(size_t) src.node][N] += src.g * (i < volts.size() ? volts[i] : C {});
        }

        // Gaussian elimination with partial pivoting
        for (int col = 0; col < N; ++col)
        {
            int pivot = col;
            for (int r = col + 1; r < N; ++r)
                if (std::abs (m[(size_t) r][(size_t) col]) > std::abs (m[(size_t) pivot][(size_t) col]))
                    pivot = r;
            std::swap (m[(size_t) col], m[(size_t) pivot]);
            for (int r = 0; r < N; ++r)
            {
                if (r == col) continue;
                const C f = m[(size_t) r][(size_t) col] / m[(size_t) col][(size_t) col];
                for (int k = col; k <= N; ++k)
                    m[(size_t) r][(size_t) k] -= f * m[(size_t) col][(size_t) k];
            }
        }

        std::array<C, N> v {};
        for (int r = 0; r < N; ++r)
            v[(size_t) r] = m[(size_t) r][N] / m[(size_t) r][(size_t) r];
        return v;
    }

private:
    struct Resistor  { int a, b; double g; };
    struct Capacitor { int a, b; double farads, v = 0.0, current = 0.0; };
    struct Sink      { int from, to, plus, minus; double gm; };
    struct Source    { int node; double g, volts; };

    template <typename Add>
    void stampSinks (Add&& add) const
    {
        for (const auto& t : sinks)
            for (const auto& [row, rowSign] : { std::pair<int, double> { t.from, 1.0 }, { t.to, -1.0 } })
                for (const auto& [col, colSign] : { std::pair<int, double> { t.plus, 1.0 }, { t.minus, -1.0 } })
                    if (row != ground && col != ground)
                        add (row, col, rowSign * colSign * t.gm);
    }

    void invert() noexcept
    {
        std::array<std::array<double, 2 * N>, N> m {};
        const auto add = [&m] (int a, int b, double y)
        {
            if (a != ground) m[(size_t) a][(size_t) a] += y;
            if (b != ground) m[(size_t) b][(size_t) b] += y;
            if (a != ground && b != ground) { m[(size_t) a][(size_t) b] -= y; m[(size_t) b][(size_t) a] -= y; }
        };
        for (const auto& r : resistors) add (r.a, r.b, r.g);
        for (const auto& c : capacitors) add (c.a, c.b, 2.0 * c.farads / dt);
        for (const auto& s : sources) m[(size_t) s.node][(size_t) s.node] += s.g;
        stampSinks ([&m] (int r, int k, double g) { m[(size_t) r][(size_t) k] += g; });
        for (int r = 0; r < N; ++r)
            m[(size_t) r][(size_t) (N + r)] = 1.0;

        // Gauss-Jordan with partial pivoting
        for (int col = 0; col < N; ++col)
        {
            int pivot = col;
            for (int r = col + 1; r < N; ++r)
                if (std::abs (m[(size_t) r][(size_t) col]) > std::abs (m[(size_t) pivot][(size_t) col]))
                    pivot = r;
            std::swap (m[(size_t) col], m[(size_t) pivot]);
            const double p = m[(size_t) col][(size_t) col];
            for (auto& v : m[(size_t) col])
                v /= p;
            for (int r = 0; r < N; ++r)
            {
                if (r == col) continue;
                const double f = m[(size_t) r][(size_t) col];
                if (f == 0.0) continue;
                for (int k = 0; k < 2 * N; ++k)
                    m[(size_t) r][(size_t) k] -= f * m[(size_t) col][(size_t) k];
            }
        }

        for (int r = 0; r < N; ++r)
            for (int k = 0; k < N; ++k)
                inverse[(size_t) r][(size_t) k] = m[(size_t) r][(size_t) (N + k)];
        dirty = false;
    }

    std::vector<Resistor> resistors;
    std::vector<Capacitor> capacitors;
    std::vector<Sink> sinks;
    std::vector<Source> sources;
    std::array<std::array<double, N>, N> inverse {};
    std::array<double, N> x {};
    double dt = 1.0 / 48000.0;
    bool dirty = true;
};

//==============================================================================
/**
    The record node and the Intensity feedback. J drives the node (X) through R35 27k; the
    playback amp's output drives C56 0.1 uF into P, which the Echo pot (20k) loads; P feeds the
    Intensity pot's wiper (W) through the trimmer VR12 and R73 10k, with C61 2.2 nF from W to
    ground; the pot's ends are ground and X. X drives the record preamp's base (B) through C31
    1 uF and R36 1k; the base looks like R38 1M || C32 100p divided by the stage's gain plus one,
    in parallel with its bias resistors.
*/
struct IntensityNetwork
{
    enum Node { x, w, p, c31, base, jNode, q6Node };
    static constexpr int nodes = 7;
    using Net = Network<nodes>;

    static constexpr double potOhms = 20e3, feedOhms = 10e3;
    static constexpr double preampGain = 6.8;   // Q3's open-loop gain, for the Miller effect on R38 and C32

    static double baseOhms() noexcept
    {
        const double feedback = 1e6 / (1.0 + preampGain);
        return 1.0 / (1.0 / feedback + 1.0 / 470e3 + 1.0 / (250.0 * 1e3));
    }

    static constexpr double baseFarads() noexcept { return 100e-12 * (1.0 + preampGain); }

    IntensityNetwork() : IntensityNetwork (25e3) {}

    explicit IntensityNetwork (double trimOhms) : trim (trimOhms)
    {
        net.resistor (jNode, x, 27e3);
        upper = net.resistor (x, w, potOhms);
        lower = net.resistor (w, Net::ground, 1.0);
        net.capacitor (w, Net::ground, 2.2e-9);
        feed = net.resistor (w, p, feedOhms + trim);
        net.resistor (p, Net::ground, potOhms);
        net.capacitor (q6Node, p, 0.1e-6);
        net.capacitor (x, c31, 1e-6);
        net.resistor (c31, base, 1e3);
        net.resistor (base, Net::ground, baseOhms());
        net.capacitor (base, Net::ground, baseFarads());
        j = net.source (jNode, 1e-3);
        q6 = net.source (q6Node, 1e-3);
    }

    /** Intensity: the pot's rotation, 0 (wiper at the grounded end) to 1 (at X), and its taper
        (0: linear, as drawn; 1: the steeper law measured on the maker's software model). */
    void setIntensity (double intensity, double taper = 0.0) noexcept
    {
        const double b = 2.5 * std::clamp (taper, 0.0, 1.0), r = std::clamp (intensity, 0.0, 1.0);
        const double a = b > 1e-6 ? (std::exp (b * r) - 1.0) / (std::exp (b) - 1.0) : r;
        net.setResistor (upper, std::max (1.0, (1.0 - a) * potOhms));
        net.setResistor (lower, std::max (1.0, a * potOhms));
    }

    void setTrim (double ohms) noexcept { trim = ohms; net.setResistor (feed, feedOhms + ohms); }
    double trimOhms() const noexcept { return trim; }

    /** The base's voltage over J's (fromJ) or the playback amp's (from the playback) at hz. */
    std::complex<double> transfer (double hz, bool fromJ) const
    {
        using C = std::complex<double>;
        return net.response (hz, { fromJ ? C (1.0) : C (0.0), fromJ ? C (0.0) : C (1.0) })[base];
    }

    Net net;
    int upper = 0, lower = 0, feed = 0, j = 0, q6 = 0;
    double trim = 25e3;
};

//==============================================================================
/**
    The tone stage: a Baxandall in the feedback of a common-emitter stage (Q8 at 1.9 mA). Bass
    (VR7 100kB) with 0.039 uF across each half, Treble (VR8 100kB) through 3.9 nF and 4.7k, both
    to the junction that drives the base through 4.7 uF. Driven by the emitter follower Q7.
*/
struct ToneNetwork
{
    enum Node { in, bassTop, bassWiper, bassBottom, feedback, junction, base, emitter, collector, trebleWiper, trebleMid, source };
    static constexpr int nodes = 12;
    using Net = Network<nodes>;

    static constexpr double potOhms = 100e3;

    ToneNetwork()
    {
        constexpr double beta = 250.0, collectorAmps = 1.9e-3, thermal = 0.02585;
        const double gm = collectorAmps / thermal, rpi = beta / gm;

        net.resistor (in, Net::ground, 1e6);
        net.resistor (in, bassTop, 10e3);
        bassUpper = net.resistor (bassTop, bassWiper, 0.5 * potOhms);
        bassLower = net.resistor (bassWiper, bassBottom, 0.5 * potOhms);
        net.capacitor (bassTop, bassWiper, 0.039e-6);
        net.capacitor (bassWiper, bassBottom, 0.039e-6);
        net.resistor (bassBottom, feedback, 10e3);
        net.resistor (bassWiper, junction, 10e3);
        trebleUpper = net.resistor (in, trebleWiper, 0.5 * potOhms);
        trebleLower = net.resistor (trebleWiper, feedback, 0.5 * potOhms);
        net.capacitor (trebleWiper, trebleMid, 3.9e-9);
        net.resistor (trebleMid, junction, 4.7e3);
        net.capacitor (junction, base, 4.7e-6);
        net.resistor (base, Net::ground, 68e3 * 27e3 / (68e3 + 27e3));
        net.resistor (base, emitter, rpi);
        net.resistor (emitter, Net::ground, 2.2e3);
        net.capacitor (emitter, Net::ground, 47e-6);
        net.transconductance (collector, emitter, base, emitter, gm);
        net.resistor (collector, Net::ground, 3.9e3 * 37e3 / (3.9e3 + 37e3));
        net.capacitor (collector, feedback, 4.7e-6);
        net.resistor (source, in, 50.0);
        drive = net.source (source, 1e-3);
    }

    /** Bass and Treble: 0 full cut, 0.5 flat, 1 full boost. */
    void setControls (double bass, double treble) noexcept
    {
        const double b = std::clamp (bass, 0.0, 1.0), t = std::clamp (treble, 0.0, 1.0);
        net.setResistor (bassUpper, std::max (1.0, (1.0 - b) * potOhms));
        net.setResistor (bassLower, std::max (1.0, b * potOhms));
        net.setResistor (trebleUpper, std::max (1.0, (1.0 - t) * potOhms));
        net.setResistor (trebleLower, std::max (1.0, t * potOhms));
    }

    std::complex<double> transfer (double hz) const { return net.response (hz, { std::complex<double> (1.0) })[collector]; }

    Net net;
    int bassUpper = 0, bassLower = 0, trebleUpper = 0, trebleLower = 0, drive = 0;
};

//==============================================================================
// The record amp's pre-emphasis: Q4's emitter R47 1k || C35 0.068 uF over re ~17 ohms

constexpr double emphasisZeroHz = 1.0 / (2.0 * pi * 1e3 * 0.068e-6);
constexpr double emphasisPoleHz = 1.0 / (2.0 * pi * 17.0 * 0.068e-6);

inline std::complex<double> emphasis (double hz) noexcept
{
    const std::complex<double> s (0.0, hz);
    const auto h = [] (std::complex<double> f) { return (1.0 + f / emphasisZeroHz) / (1.0 + f / emphasisPoleHz); };
    return h (s) / std::abs (h (std::complex<double> (0.0, 1000.0)));
}

/** The playback amp's low end: its integrator runs out of open-loop gain below 33 Hz, and C55
    with R67 turns over at 27 Hz. */
constexpr double playbackLowHz = 33.0, playbackCouplingHz = 27.0;

inline std::complex<double> highPass (double hz, double corner) noexcept
{
    const std::complex<double> s (0.0, hz / corner);
    return s / (1.0 + s);
}

/** FL-7, the output's bias trap: a notch near 72 kHz, a gentle low-pass in the audio band. */
constexpr double outputTrapHz = 18000.0;

/** The dry leg: C6 0.33 uF into 15k and the mix node's other legs. */
constexpr double dryHighPassHz = 17.8;

/** The Echo pot's treble cut: C63 4.7 nF on Q7's base, fed from the wiper's resistance plus R74. */
inline double echoCutHz (double echo) noexcept
{
    const double a = std::clamp (echo, 0.0, 1.0);
    return 1.0 / (2.0 * pi * (a * (1.0 - a) * 20e3 + 1e3) * 4.7e-9);
}

//==============================================================================
/**
    The tape's losses. The first echo was measured at five speeds (dB re 1 kHz, through the whole
    unit, Intensity at zero); the electrical parts of that path (this model's networks, the
    pre-emphasis and the output) are divided out, and what's left is the tape's, at that speed.
    Tape Wear adds a dulling measured at eight steps.
*/
constexpr std::array<double, 7> lossHz { 1000.0, 2000.0, 3000.0, 5000.0, 7000.0, 10000.0, 14000.0 };

/** Head 1's delay (ms) at each measured row, so each row's speed. */
constexpr std::array<double, 5> lossRowDelaysMs { 153.0, 115.98, 92.94, 72.98, 54.96 };

constexpr std::array<std::array<double, 7>, 5> firstEchoDb { {
    { 0.0, -1.1, -2.7, -6.9, -11.5, -20.9, -40.0 },
    { 0.0, -0.7, -2.0, -5.5, -9.7, -18.8, -37.7 },
    { 0.0, -0.4, -1.3, -3.8, -7.5, -15.4, -33.4 },
    { 0.0, -0.3, -0.6, -2.1, -4.4, -9.8, -23.1 },
    { 0.0, 0.1, -0.5, -1.9, -4.5, -9.5, -21.0 },
} };

/** Tape Wear's dulling at 0, 1/8 ... 1. */
constexpr std::array<std::array<double, 7>, 9> wearDb { {
    { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 },
    { 0.0, 0.0, 0.0, -0.1, -0.3, -1.4, -2.9 },
    { 0.0, 0.0, 0.0, -0.3, -1.2, -3.7, -6.6 },
    { 0.0, 0.0, -0.1, -0.9, -3.0, -7.3, -11.0 },
    { 0.0, -0.1, -0.4, -2.8, -6.7, -12.5, -16.5 },
    { 0.0, -0.4, -1.6, -6.8, -12.3, -18.6, -22.8 },
    { -0.1, -0.8, -3.1, -9.8, -15.7, -22.1, -26.3 },
    { -0.1, -1.9, -5.8, -13.9, -20.0, -26.5, -30.7 },
    { -0.5, -4.6, -10.3, -19.2, -25.4, -31.9, -36.1 },
} };

/** A curve given at lossHz, at hz: log-frequency interpolation; below 1 kHz it fades to 0 dB at
    500 Hz; above 14 kHz it carries on at the last segment's slope; floored at -100 dB. */
inline double curveDb (const std::array<double, 7>& db, double hz) noexcept
{
    if (hz <= 500.0)
        return 0.0;
    if (hz <= lossHz[0])
        return db[0] * std::log2 (hz / 500.0);

    size_t i = 0;
    while (i + 2 < lossHz.size() && hz > lossHz[i + 1])
        ++i;
    const double u = std::log (hz / lossHz[i]) / std::log (lossHz[i + 1] / lossHz[i]);
    return std::max (-100.0, db[i] + u * (db[i + 1] - db[i]));
}

/** The electrical path's part of the measured first echo, dB re 1 kHz, at hz. */
using ElectricalDb = std::array<double, 7>;

/** Curves measured at a few speeds (rows, by head 1's delay), less an electrical part, at hz and
    speed: between rows by log speed, held above the fastest. Below the slowest, the tape's losses
    go by wavelength (gap, spacing and thickness), so the slowest row is read at hz scaled up by
    how much slower the tape is: at half speed, its curve an octave lower. */
template <size_t Rows>
inline double rowsDb (const std::array<std::array<double, 7>, Rows>& rows, const std::array<double, Rows>& rowDelaysMs,
                      const ElectricalDb& electrical, double hz, double speed) noexcept
{
    std::array<double, Rows> rowSpeed {};
    for (size_t r = 0; r < Rows; ++r)
        rowSpeed[r] = headOneDistance / (0.001 * rowDelaysMs[r]);

    if (speed < rowSpeed.front())
        hz *= rowSpeed.front() / std::max (speed, 1e-9);
    const double v = std::clamp (speed, rowSpeed.front(), rowSpeed.back());
    size_t r = 0;
    while (r + 2 < Rows && v > rowSpeed[r + 1])
        ++r;
    const double u = std::log (v / rowSpeed[r]) / std::log (rowSpeed[r + 1] / rowSpeed[r]);

    std::array<double, 7> a {}, b {};
    for (size_t k = 0; k < 7; ++k)
    {
        a[k] = rows[r][k] - electrical[k];
        b[k] = rows[r + 1][k] - electrical[k];
    }
    return curveDb (a, hz) + u * (curveDb (b, hz) - curveDb (a, hz));
}

/** The tape's loss (dB) at hz and speed (m/s), and Tape Wear's (0-1). */
inline double tapeLossDb (double hz, double speed, double wear, const ElectricalDb& electrical) noexcept
{
    const double tape = rowsDb (firstEchoDb, lossRowDelaysMs, electrical, hz, speed);

    const double w = std::clamp (wear, 0.0, 1.0) * 8.0;
    const size_t i = std::min ((size_t) 7, (size_t) w);
    const double f = w - (double) i;
    const double worn = curveDb (wearDb[i], hz) + f * (curveDb (wearDb[std::min ((size_t) 8, i + 1)], hz) - curveDb (wearDb[i], hz));
    return std::max (-100.0, tape + worn);
}

//==============================================================================
/**
    Darkening: where the tape's losses sit. At 100% they are all in the loop, as the circuit has
    them: each pass round the loop loses highs (the tape) and lows (the coupling capacitors), so
    the repeats darken and thin pass by pass. At 0% the loop is nearly flat, as measured on the
    maker's software model (the repeats keep their tone, so the tape's saturation builds up in
    them), and the rest of the losses are on the echo's way out. The first echo is the same at
    any setting.

    The loop's shape at 0%, pass to pass, dB re 1 kHz, at three speeds (head 1's delay).
*/
constexpr std::array<double, 3> flatLoopRowDelaysMs { 153.0, 92.94, 54.96 };
constexpr std::array<std::array<double, 7>, 3> flatLoopDb { {
    { 0.0, -0.8, -1.2, -1.7, -4.5, -9.1, -16.8 },
    { 0.0, -1.2, -2.1, -3.4, -5.9, -8.8, -23.8 },
    { 0.0, -0.1, -0.2, -0.5, -2.6, -7.7, -18.1 },
} };

/** At 0%, the loop's low corners (the record node's coupling and the playback amp's two) move
    down to here; the echo's way out puts them back. */
constexpr double flatLoopLowHz = 5.0;

constexpr double defaultDarkening = 0.0;

/** A first-order section (s + zero) / (s + pole), at hz. */
inline std::complex<double> section (double hz, double zeroHz, double poleHz) noexcept
{
    const std::complex<double> s (0.0, hz);
    return (s + zeroHz) / (s + poleHz);
}

//==============================================================================
/** The calibration: the record preamp's gain, VR12's setting (along Darkening), the tone stage's
    level, the electrical parts of the measured first echo and of the flat loop. Sample-rate
    independent; computed once. */
struct Calibration
{
    static constexpr int darkeningSteps = 5;

    double preamp = 6.6;          // the base's voltage to Q3's collector
    double toneGain = 1.0;        // the tone stage's output at 1 kHz flat, scaled to the annotation
    double couplingHz = 130.0;    // the record node's low corner (C56 into its load), fitted
    ElectricalDb electrical {};   // the echo's electrical path, re 1 kHz
    ElectricalDb loopElectrical {};   // the loop's, with its low corners moved down
    std::array<double, darkeningSteps> trims {};   // VR12 at Darkening 0, 1/4 ... 1

    /** Where the trimmer is set: the loop's peak gain is 1 here; with the flat loop, a little
        higher, as measured. */
    static constexpr double calibrationRate = 0.5;
    static double calibrationIntensity (double darkening) noexcept { return 0.92 - 0.17 * std::clamp (darkening, 0.0, 1.0); }

    /** Intensity's taper at a Darkening: the measured law at 0, the circuit's linear pot at 1. */
    static double taper (double darkening) noexcept { return 1.0 - std::clamp (darkening, 0.0, 1.0); }

    static double playbackGain() noexcept { return nominalPlayback / (nominalRecordPreamp * recordAmpGain); }

    /** VR12 at a Darkening. */
    double trimOhms (double darkening) const noexcept
    {
        const double x = std::clamp (darkening, 0.0, 1.0) * (darkeningSteps - 1);
        const int i = std::min (darkeningSteps - 2, (int) x);
        return trims[(size_t) i] + (x - i) * (trims[(size_t) i + 1] - trims[(size_t) i]);
    }

    /** The loop's low corners, and where Darkening moves their poles. */
    std::array<double, 3> lowCorners() const noexcept { return { couplingHz, playbackLowHz, playbackCouplingHz }; }
    static double lowPoleHz (double cornerHz, double darkening) noexcept
    {
        const double d = std::clamp (darkening, 0.0, 1.0);
        return std::pow (cornerHz, d) * std::pow (flatLoopLowHz, 1.0 - d);
    }

    /** The low shelves Darkening puts in the loop (taken out again on the echo's way out). */
    std::complex<double> loopShelf (double hz, double darkening) const noexcept
    {
        std::complex<double> h (1.0, 0.0);
        for (const double corner : lowCorners())
            h *= section (hz, corner, lowPoleHz (corner, darkening));
        return h;
    }

    /** The tape's losses in the loop (dB), at a Darkening; the rest are on the echo's way out. */
    double loopLossDb (double hz, double speed, double wear, double darkening) const noexcept
    {
        const double d = std::clamp (darkening, 0.0, 1.0);
        const double tape = tapeLossDb (hz, speed, wear, electrical);
        if (d >= 1.0)
            return tape;
        return d * tape + (1.0 - d) * rowsDb (flatLoopDb, flatLoopRowDelaysMs, loopElectrical, hz, speed);
    }

    double outputLossDb (double hz, double speed, double wear, double darkening) const noexcept
    {
        return tapeLossDb (hz, speed, wear, electrical) - loopLossDb (hz, speed, wear, darkening);
    }

    /** The loop's gain at hz, at an Intensity (set on the network), speed, Tape Wear and Darkening,
        one head, small signals. */
    std::complex<double> loopGain (const IntensityNetwork& net, double hz, double speed, double wear, double darkening) const
    {
        const double loss = std::pow (10.0, loopLossDb (hz, speed, wear, darkening) / 20.0);
        return net.transfer (hz, false) * preamp * recordAmpGain * emphasis (hz) * loss * loopShelf (hz, darkening)
             * highPass (hz, playbackLowHz) * highPass (hz, playbackCouplingHz) * playbackGain();
    }

    double peakLoopGain (const IntensityNetwork& net, double speed, double wear, double darkening) const
    {
        double peak = 0.0;
        for (int i = 0; i <= 240; ++i)
        {
            const double hz = 20.0 * std::pow (16000.0 / 20.0, i / 240.0);
            peak = std::max (peak, std::abs (loopGain (net, hz, speed, wear, darkening)));
        }
        return peak;
    }

    static const Calibration& get()
    {
        static const Calibration c = make();
        return c;
    }

private:
    static Calibration make()
    {
        Calibration c;
        IntensityNetwork net;
        net.setIntensity (0.0);
        const double baseAt1k = std::abs (net.transfer (1000.0, true));
        c.preamp = nominalRecordPreamp / nominalJ / baseAt1k;

        ToneNetwork tone;
        tone.setControls (0.5, 0.5);
        const double toneAt1k = std::abs (tone.transfer (1000.0));
        c.toneGain = nominalToneOut / nominalPlayback / toneAt1k;

        // The electrical path of the measured echo, re 1 kHz: the jack's lift (Input at full, as
        // measured), the record node, the pre-emphasis, the playback amp's low end, the tone
        // stage (flat), the output's trap
        const auto trap = [] (double hz) { return 1.0 / std::sqrt (1.0 + (hz / outputTrapHz) * (hz / outputTrapHz)); };
        const auto path = [&] (double hz)
        {
            return std::abs (net.transfer (hz, true) * emphasis (hz) * highPass (hz, playbackLowHz) * highPass (hz, playbackCouplingHz)
                             * tone.transfer (hz)) * trap (hz) * std::sqrt (inputLiftPower (hz, 1.0));
        };
        const double ref = path (1000.0);
        for (size_t k = 0; k < lossHz.size(); ++k)
            c.electrical[k] = 20.0 * std::log10 (path (lossHz[k]) / ref);

        // The loop's electrical shape at Darkening 0 depends a little on VR12, and VR12 on it: twice
        const double speed = headOneDistance / repeatRateDelay (calibrationRate);
        for (int pass = 0; pass < 2; ++pass)
        {
            net.setIntensity (calibrationIntensity (0.0), taper (0.0));
            if (pass > 0)
                net.setTrim (c.trims[0]);

            // The record node's low corner, as a first-order one, from 40 Hz
            const double r = std::abs (net.transfer (40.0, false)) / std::abs (net.transfer (1000.0, false));
            c.couplingHz = 40.0 * std::sqrt (std::max (1.0 / (r * r) - 1.0, 1e-6));

            const auto loop = [&] (double hz)
            {
                return std::abs (net.transfer (hz, false) * emphasis (hz) * highPass (hz, playbackLowHz)
                                 * highPass (hz, playbackCouplingHz) * c.loopShelf (hz, 0.0));
            };
            const double loopRef = loop (1000.0);
            for (size_t k = 0; k < lossHz.size(); ++k)
                c.loopElectrical[k] = 20.0 * std::log10 (loop (lossHz[k]) / loopRef);

            // VR12: the loop's peak gain is 1 at the calibration point (the gain falls as it rises)
            for (int i = 0; i < darkeningSteps; ++i)
            {
                const double d = (double) i / (darkeningSteps - 1);
                net.setIntensity (calibrationIntensity (d), taper (d));
                double low = 0.0, high = 200e3;
                for (int j = 0; j < 40; ++j)
                {
                    const double mid = 0.5 * (low + high);
                    net.setTrim (mid);
                    (c.peakLoopGain (net, speed, 0.0, d) > 1.0 ? low : high) = mid;
                }
                c.trims[(size_t) i] = 0.5 * (low + high);
            }
        }
        return c;
    }
};

//==============================================================================
/** The tape's hysteresis, as set for this machine: the record current and the tape's settings
    give the measured curve at 1 kHz, at the echo's output (where the tape's losses have taken
    some of the third harmonic): 1% distortion at the nominal level, 3% 6 dB over it, and about
    1 dB of compression 6 dB over it. */
struct TapeSetting
{
    /** Bias near the top: the hysteresis is almost all reversible, so its distortion falls
        steeply with level (the third harmonic about 2 dB per dB) and a fading tail cleans up,
        rather than keeping a floor of grit as an open loop does. */
    static constexpr double saturation = 0.5, bias = 1.0;
    static constexpr double fieldPerVolt = 0.188;   // the record amp's volts to the field

    /** The second harmonic, as measured: a square law on the record field, added to what the
        tape keeps (so the tape's saturation doesn't fold it into fourth harmonics). From -36 to
        -24 dBFS at full Input it tracks the measured one within about 3 dB; above that it falls
        a few dB short. The DC it records is blocked. */
    static constexpr double secondHarmonic = -0.03;

    static HysteresisParameters parameters() noexcept
    {
        HysteresisParameters p;
        p.cook (saturation, bias);
        return p;
    }

    /** The tape's small-signal gain (record amp volts in, recorded volts out) is made 1. */
    static double outputScale()
    {
        static const double scale = []
        {
            const auto p = parameters();
            Hysteresis h;
            constexpr double rate = SaturationDsp::referenceRate;
            const int perCycle = (int) std::lround (rate / 1000.0);
            // The fundamental's gain
            double in = 0.0, out = 0.0;
            for (int i = 0; i < 6 * perCycle; ++i)
            {
                const double x = 0.01 * std::sin (2.0 * pi * i / perCycle);
                const double y = h.process (fieldPerVolt * x, 1.0 / rate, p);
                if (i >= 4 * perCycle) { in += x * x; out += y * x; }
            }
            return in / (out != 0.0 ? out : 1e-30);
        }();
        return scale;
    }
};

//==============================================================================
/** The controls. Knobs are 0 to 1. */
struct Controls
{
    double input = defaultInput;
    double repeatRate = 0.5;
    double intensity = 0.4;
    double echo = 0.7;
    double bass = 0.5, treble = 0.5;
    double wear = 0.2;
    double mix = 0.5;
    double darkening = defaultDarkening;
    int mode = 0;
    bool noise = false;
    bool longTape = false;      // Long: the motor at half speed
    double syncSeconds = 0.0;   // above 0: Sync's note, head 2's delay
};

/** A minimum-phase FIR with a magnitude (dB) given by a function of hz: from the folded real
    cepstrum, on a grid fine enough for the taps. */
template <typename MagnitudeDb>
std::vector<double> lossFir (int taps, double sampleRate, MagnitudeDb&& magnitudeDb)
{
    size_t size = 2048;
    while (size < (size_t) taps * 16)
        size <<= 1;
    std::vector<std::complex<double>> a (size);
    for (size_t k = 0; k <= size / 2; ++k)
    {
        const double hz = (double) k * sampleRate / (double) size;
        a[k] = std::max (magnitudeDb (hz), -120.0) * (std::log (10.0) / 20.0);
        if (k > 0 && k < size / 2)
            a[size - k] = a[k];
    }

    SaturationDsp::fft (a, true);
    for (size_t n = 0; n < size; ++n)
    {
        const double c = a[n].real() / (double) size;
        a[n] = (n == 0 || n == size / 2) ? c : (n < size / 2 ? 2.0 * c : 0.0);
    }
    SaturationDsp::fft (a, false);
    for (auto& v : a)
        v = std::exp (v);
    SaturationDsp::fft (a, true);

    std::vector<double> h ((size_t) taps);
    for (size_t n = 0; n < h.size(); ++n)
        h[n] = a[n].real() / (double) size;
    return h;
}

//==============================================================================
/** The loss filters, the loop's and the echo's way out's: Darkening steps by speeds (log-spaced
    over the motor's range, carried on below it past Long's half speed) by Tape Wear steps. Made
    once per sample rate and kept. */
struct LossBanks
{
    static constexpr int darkenings = 3, motorSpeeds = 9, slowSpeeds = 6, speeds = motorSpeeds + slowSpeeds, wears = 9;

    int taps = 0;
    std::array<std::vector<double>, 2> kernels;

    /** The natural log of one speed step's ratio. */
    static double logStep() noexcept { return std::log (topSpeed / bottomSpeed) / (motorSpeeds - 1); }

    static double speed (int s) noexcept
    {
        return bottomSpeed * std::exp (logStep() * (double) (s - slowSpeeds));
    }

    static const LossBanks& at (double sampleRate)
    {
        static std::mutex lock;
        static std::map<double, std::unique_ptr<LossBanks>> made;
        const std::lock_guard<std::mutex> guard (lock);
        auto& banks = made[sampleRate];
        if (banks == nullptr)
            banks = std::make_unique<LossBanks> (sampleRate);
        return *banks;
    }

    explicit LossBanks (double sampleRate)
    {
        const auto& cal = Calibration::get();
        taps = std::max (16, (int) std::lround (64.0 * sampleRate / 44100.0));
        for (auto& k : kernels)
            k.assign ((size_t) (darkenings * speeds * wears * taps), 0.0);
        for (int a = 0; a < darkenings; ++a)
            for (int s = 0; s < speeds; ++s)
                for (int w = 0; w < wears; ++w)
                {
                    const double dark = (double) a / (darkenings - 1), v = speed (s), worn = (double) w / (wears - 1);
                    const auto at = (size_t) (((a * speeds + s) * wears + w) * taps);
                    const auto loop = lossFir (taps, sampleRate, [&] (double hz) { return cal.loopLossDb (hz, v, worn, dark); });
                    std::copy (loop.begin(), loop.end(), kernels[0].begin() + (ptrdiff_t) at);
                    if (dark >= 1.0)
                    {
                        kernels[1][at] = 1.0;   // nothing left for the way out
                        continue;
                    }
                    const auto out = lossFir (taps, sampleRate, [&] (double hz) { return cal.outputLossDb (hz, v, worn, dark); });
                    std::copy (out.begin(), out.end(), kernels[1].begin() + (ptrdiff_t) at);
                }
    }
};

//==============================================================================
class TapeEcho
{
public:
    static constexpr int controlInterval = 16;

    /** Below this (about 120 dB under the tape's nominal level), in and out and on the tape, for a
        second or for as long as head 3 reaches back, it sleeps until there's input. */
    static constexpr double quietVolts = 1e-6;

    TapeEcho() = default;

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        Calibration::get();           // worked out here, once, not on the audio thread
        TapeSetting::outputScale();

        smoothing = 1.0 - std::pow (1.0 - smoothingFor (0.02, sampleRate), (double) controlInterval);
        slowing = smoothingFor (slowingSeconds, sampleRate);
        speeding = smoothingFor (speedingSeconds, sampleRate);
        headSmoothing = smoothingFor (0.01, sampleRate);
        syncSmoothing = smoothingFor (0.25, sampleRate);
        controlRate = sampleRate / controlInterval;
        floorSmoothing = smoothingFor (slowingSeconds, controlRate);

        // The loss banks, shared by every instance at this rate
        banks = &LossBanks::at (sampleRate);
        taps = banks->taps;
        for (auto& k : kernels)
            k.assign ((size_t) taps, 0.0);

        // The tape: long enough for head 3 at the bottom speed, with flutter, plus margin
        size_t size = 1;
        while ((double) size < sampleRate * (std::max (longFactor * longestDelay * headRatios[2], syncLongestDelay * syncRatios[2]) * 1.2 + 0.25))
            size <<= 1;
        mask = size - 1;
        positions.assign (size, 0.0);

        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
        {
            ch.tape.assign (size, 0.0);
            ch.history.assign ((size_t) (2 * taps), 0.0);
            ch.echoHistory.assign ((size_t) (2 * taps), 0.0);
            ch.intensity.net.setTimeStep (1.0 / sampleRate);
            ch.tone.net.setTimeStep (1.0 / sampleRate);
        }

        // The rms of the band-limited noises, for their normalization
        wowNorm = noiseNorm ([this] (Biquad& b) { setLowPass (b, 1.0, 0.7071, controlRate); });
        flutterNorm = noiseNorm ([this] (Biquad& b) { setBandPass (b, 2.0, 0.7, controlRate); });
        scrapeNorm = noiseNorm ([this] (Biquad& b) { setBandPass (b, 55.0, 0.7, controlRate); });
        flickerNorm = noiseNorm ([this] (Biquad& b) { setLowPass (b, 4.0, 0.7071, controlRate); });
        setLowPass (wowFilter, 1.0, 0.7071, controlRate);
        setBandPass (flutterFilter, 2.0, 0.7, controlRate);
        setBandPass (scrapeFilter, 55.0, 0.7, controlRate);
        setLowPass (flickerFilter, 4.0, 0.7071, controlRate);

        reset();
    }

    void reset()
    {
        applyTargets();
        input.snap(); intensity.snap(); echo.snap(); bass.snap(); treble.snap(); wear.snap(); mix.snap(); darkening.snap();
        syncBlend = target.syncSeconds > 0.0 ? 1.0 : 0.0;
        lossFloor = lossFloorTarget();

        speed = targetSpeed();
        position = 0.0;
        // The tape as if it had been running at this speed (and blank) for the buffer's length
        written = mask + 1;
        const double step = speed / sampleRate;
        for (size_t i = 0; i <= mask; ++i)
            positions[i] = -(double) (mask + 1 - i) * step;
        for (size_t k = 0; k < 3; ++k)
        {
            readIndex[k] = 0;
            weights[k] = targetWeight ((int) k);
            spliceCount[k] = splicesBefore (position - headOneDistance * ratio (k));
            dip[k] = 1.0;
        }
        capstanSplice = splicesBefore (position);
        blip = 1.0;
        modulation = previousModulation = 0.0;
        pinchPhase = capstanPhase = 0.0;
        random = 0x2545F491u;
        wowFilter.reset(); flutterFilter.reset(); scrapeFilter.reset(); flickerFilter.reset();
        counter = 0;
        lampHold = 0;
        quietSamples = 0;
        asleep = false;

        for (size_t c = 0; c < channels.size(); ++c)
        {
            auto& ch = channels[c];
            // The tape's blank without clearing it (megabytes, on the audio thread as it's switched
            // back on): what was written before the reset reads as silence (see read())
            std::fill (ch.history.begin(), ch.history.end(), 0.0);
            std::fill (ch.echoHistory.begin(), ch.echoHistory.end(), 0.0);
            ch.historyPosition = 0;
            ch.os.reset();
            ch.hysteresis.reset();
            ch.intensity.net.reset();
            ch.tone.net.reset();
            ch.lift.reset(); ch.playLow.reset(); ch.playCoupling.reset(); ch.dry.reset(); ch.dc.reset();
            for (size_t i = 0; i < 3; ++i)
            {
                ch.loopLow[i].reset();
                ch.echoLow[i].reset();
            }
            ch.echoCut = ch.trap = ch.emphasisState = 0.0;
            ch.emphasisIn = 0.0;
            ch.noise = 0x9E3779B9u * (uint32_t) (c + 1);
        }
        updateFilters (true);
    }

    void setControls (const Controls& c) noexcept { target = c; }
    const Controls& controls() const noexcept { return target; }

    /** The shortest selected head's delay now, in ms, for the editor. */
    double currentDelayMs() const noexcept { return shownDelay.load(); }

    /** The peak lamp: the record level 2 dB over nominal, held briefly. */
    bool peakLamp() const noexcept { return lamp.load() > 0.5; }

    /** Whether Sync's note (head 2's delay) is within the stretched range. */
    static bool syncInRange (double seconds) noexcept
    {
        const double d = seconds / syncRatios[1];
        return d >= syncShortestDelay * 0.999 && d <= syncLongestDelay * 1.001;
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0)
            return;

        applyTargets();
        const double scale = fullScaleVolts();
        const double outScale = outputGain() / scale;
        const auto& cal = Calibration::get();
        const double play = Calibration::playbackGain();
        const double fieldPerVolt = TapeSetting::fieldPerVolt, tapeScale = TapeSetting::outputScale();
        const double period = 1.0 / (oversampling * sampleRate);
        const double lampLevel = nominalRecordPreamp * std::sqrt (2.0) * std::pow (10.0, 2.0 / 20.0);
        const double noiseLevel = target.noise ? 0.001 * nominalPlayback * std::sqrt (0.5 * sampleRate / 20000.0) : 0.0;
        const double vTarget = targetSpeed();

        // Asleep: silence in and on the tape; the transport still runs
        bool silentIn = true;
        for (int c = 0; c < count && silentIn; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (std::abs (data[c][n]) > 1e-7f) { silentIn = false; break; }
        if (asleep && silentIn && ! target.noise)
        {
            for (int n = 0; n < numSamples; ++n)
            {
                if (counter == 0)
                    controlUpdate();
                counter = (counter + 1) % controlInterval;
                advanceTransport (vTarget);
                syncBlend += syncSmoothing * ((target.syncSeconds > 0.0 ? 1.0 : 0.0) - syncBlend);
                positions[written & mask] = position;
                for (auto& ch : channels)
                    ch.tape[written & mask] = 0.0;
                ++written;
            }
            for (int c = 0; c < count; ++c)
                std::fill (data[c], data[c] + numSamples, 0.0f);
            // The delay shown still follows the controls
            shownDelay.store (1000.0 * headOneDistance * shortestRatio (target.mode, syncBlend > 0.5) / speed);
            return;
        }
        asleep = false;

        for (int n = 0; n < numSamples; ++n)
        {
            if (counter == 0)
                controlUpdate();
            counter = (counter + 1) % controlInterval;

            advanceTransport (vTarget);

            // The heads: where each reads, shared by every channel
            std::array<size_t, 3> at {};
            std::array<double, 3> frac {};
            syncBlend += syncSmoothing * ((target.syncSeconds > 0.0 ? 1.0 : 0.0) - syncBlend);
            for (size_t k = 0; k < 3; ++k)
            {
                weights[k] += headSmoothing * (targetWeight ((int) k) - weights[k]);
                const double want = position - headOneDistance * ratio (k);
                size_t i = readIndex[k];
                const size_t oldest = written - (mask - 4);
                if (written - i > mask - 4)
                    i = oldest;
                // Far behind (after a reset, or waking): the positions only increase, so searched
                // for rather than walked, which could take most of the tape in one sample
                if (i + 67 < written && positions[(i + 64) & mask] <= want)
                {
                    size_t lo = i + 64, hi = written - 2;   // positions[lo] <= want; hi is past the last allowed
                    while (hi - lo > 1)
                    {
                        const size_t mid = lo + (hi - lo) / 2;
                        if (positions[mid & mask] <= want)
                            lo = mid;
                        else
                            hi = mid;
                    }
                    i = lo;
                }
                while (i > oldest && positions[i & mask] > want)
                    --i;   // Sync moving the heads apart
                while (i + 3 < written && positions[(i + 1) & mask] <= want)
                    ++i;
                readIndex[k] = i;
                const double p0 = positions[i & mask], p1 = positions[(i + 1) & mask];
                at[k] = i;
                frac[k] = std::clamp ((want - p0) / std::max (p1 - p0, 1e-12), 0.0, 1.0);

                // The splice passing this head
                const int64_t splices = splicesBefore (want);
                if (splices != spliceCount[k])
                {
                    spliceCount[k] = splices;
                    splicePhase[k] = 0.0;
                }
                if (splicePhase[k] < 1.0)
                {
                    splicePhase[k] = std::min (1.0, splicePhase[k] + speed / (spliceLength * sampleRate));
                    const double s = std::sin (pi * splicePhase[k]);
                    dip[k] = 1.0 - spliceDepth() * s * s;
                }
                else
                {
                    dip[k] = 1.0;
                }
            }

            // The record value's position: the oversampler's few samples, inside the loop
            positions[written & mask] = position - speed * SaturationDsp::latencySamples / sampleRate;

            // The jack to Q1's base, in the band
            const double toBase = inputDivider (input.current) * mixDivider();

            double lampPeak = 0.0, quiet = 0.0;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];

                // Playback: the selected heads in parallel
                double heads = 0.0;
                for (size_t k = 0; k < 3; ++k)
                    if (weights[k] > 1e-6)
                        heads += weights[k] * dip[k] * read (ch.tape, at[k], frac[k]);

                ch.historyPosition = (ch.historyPosition == 0 ? taps : ch.historyPosition) - 1;
                ch.history[(size_t) ch.historyPosition] = ch.history[(size_t) (ch.historyPosition + taps)] = heads;
                double tape = fir (kernels[0], ch.history.data() + ch.historyPosition);
                if (noiseLevel > 0.0)
                    tape += noiseLevel / play * ModulationDsp::gaussian (ch.noise);
                double low = ch.playCoupling.process (ch.playLow.process (tape));
                for (auto& shelf : ch.loopLow)
                    low = shelf.process (low);
                const double q6 = play * low;

                // The jack (C91's lift), the pad and the Input pot into the mix node, and the
                // input amp
                const double jack = ch.lift.process (finiteOrZero (data[c][n]) * scale);
                const double j = inputAmp (toBase * jack);

                // The record node and the Intensity feedback
                auto& net = ch.intensity.net;
                net.setSource (ch.intensity.j, j);
                net.setSource (ch.intensity.q6, q6);
                net.step();
                const double base = net.voltage (IntensityNetwork::base);
                const double p = net.voltage (IntensityNetwork::p);

                // Record preamp, record amp and tape, oversampled
                double fast[oversampling];
                ch.os.up (base, fast);
                for (auto& v : fast)
                {
                    const double q3 = softLimit (cal.preamp * v, 5.0, 0.85);
                    lampPeak = std::max (lampPeak, std::abs (q3));
                    const double e = emphasize (ch, q3);
                    const double q4 = recordAmpGain * e;
                    const double drive = q4 >= 0.0 ? softLimit (q4, 7.0, 0.85) : softLimit (q4, 8.0, 0.85);
                    const double field = std::clamp (fieldPerVolt * drive, -fieldLimit, fieldLimit);
                    v = tapeScale * (ch.hysteresis.process (field, period, hysteresisParameters)
                                     + TapeSetting::secondHarmonic * field * field);
                }
                // The hysteresis holds its remanence when the signal stops; the bias doesn't let
                // the tape keep it, so no DC is recorded
                const double recorded = ch.dc.process (ch.os.down (fast));
                ch.tape[written & mask] = -recorded;   // the heads' windings: played back inverted

                // Echo: the losses Darkening keeps out of the loop, the Echo pot and its treble
                // cut, the tone stage
                ch.echoHistory[(size_t) ch.historyPosition] = ch.echoHistory[(size_t) (ch.historyPosition + taps)] = p;
                double played = fir (kernels[1], ch.echoHistory.data() + ch.historyPosition);
                for (auto& shelf : ch.echoLow)
                    played = shelf.process (played);
                ch.echoCut += echoCutCoefficient * (echo.current * played - ch.echoCut);
                ch.tone.net.setSource (ch.tone.drive, ch.echoCut);
                ch.tone.net.step();
                const double wet = cal.toneGain * ch.tone.net.voltage (ToneNetwork::collector);

                // The output mix and the trap
                const double dry = ch.dry.process (j);
                const double d = dryShare (mix.current) * dryConductance;
                const double out = (d * dry + echoShare (mix.current) * echoConductance * wet) / (d + echoConductance + otherConductance);
                ch.trap += trapCoefficient * (out - ch.trap);
                data[c][n] = (float) (ch.trap * outScale);

                quiet = std::max ({ quiet, std::abs (recorded), std::abs (ch.trap), std::abs (j) });
            }
            ++written;

            if (lampPeak > lampLevel)
                lampHold = (int) (0.15 * sampleRate);
            else if (lampHold > 0)
                --lampHold;

            quietSamples = quiet < quietVolts ? quietSamples + 1 : 0;
        }

        lamp.store (lampHold > 0 ? 1.0 : 0.0);
        shownDelay.store (1000.0 * headOneDistance * shortestRatio (target.mode, syncBlend > 0.5) / speed);
        // Quiet for longer than head 3 reaches back (and a second at least): nothing left on the tape
        const double reach = std::max (1.0, headOneDistance * ratio (2) / std::max (speed, 1e-6) + 0.25);
        if (silentIn && ! target.noise && (double) quietSamples > reach * sampleRate)
            asleep = true;
    }

    /** The motor's speed now (m/s), without wow and flutter, and the tape's, with them. */
    double motorSpeed() const noexcept { return speed; }
    double tapeSpeed() const noexcept  { return speedWithFlutter; }

    /** The speed the motor is heading for. */
    double targetSpeed() const noexcept
    {
        double delay = repeatRateDelay (target.repeatRate) * (target.longTape ? longFactor : 1.0);
        if (target.syncSeconds > 0.0)
            delay = std::clamp (target.syncSeconds / syncRatios[1], syncShortestDelay, syncLongestDelay);
        return headOneDistance / delay;
    }

private:
    /** The slowest speed the losses follow: below it they hold, as Sync stretches the motor's
        range. The bottom speed, or Long's half of it (not synced: there Long does nothing). */
    double lossFloorTarget() const noexcept
    {
        return target.longTape && target.syncSeconds <= 0.0 ? longBottomSpeed : bottomSpeed;
    }

    static constexpr int bankDarkenings = LossBanks::darkenings, bankSpeeds = LossBanks::speeds, bankWears = LossBanks::wears;

    struct Channel
    {
        std::vector<double> tape, history, echoHistory;
        int historyPosition = 0;
        Oversampler os;
        Hysteresis hysteresis;
        IntensityNetwork intensity;
        ToneNetwork tone;
        Biquad lift, playLow, playCoupling, dry, dc;
        std::array<Biquad, 3> loopLow, echoLow;   // Darkening's low shelves, and their inverses
        double echoCut = 0.0, trap = 0.0;
        double emphasisIn = 0.0, emphasisState = 0.0;
        uint32_t noise = 1;
    };

    /** How many times the splice has passed a point on the tape's path, at a tape position. */
    static int64_t splicesBefore (double tapePosition) noexcept { return (int64_t) std::floor (tapePosition / loopLength); }

    static void setLowPass (Biquad& b, double hz, double q, double rate) noexcept
    {
        const double k = std::tan (pi * hz / rate), norm = 1.0 / (1.0 + k / q + k * k);
        b.setCoefficients (k * k * norm, 2.0 * k * k * norm, k * k * norm, 2.0 * (k * k - 1.0) * norm, (1.0 - k / q + k * k) * norm);
    }

    static void setBandPass (Biquad& b, double hz, double q, double rate) noexcept
    {
        const double k = std::tan (pi * hz / rate), norm = 1.0 / (1.0 + k / q + k * k);
        b.setCoefficients (k / q * norm, 0.0, -k / q * norm, 2.0 * (k * k - 1.0) * norm, (1.0 - k / q + k * k) * norm);
    }

    static void setFirstOrderHighPass (Biquad& b, double hz, double rate) noexcept
    {
        const double k = std::tan (pi * hz / rate), norm = 1.0 / (1.0 + k);
        b.setCoefficients (norm, -norm, 0.0, (k - 1.0) * norm, 0.0);
    }

    /** The rms of a filter's output for unit white noise in, from its impulse response. */
    template <typename Set>
    double noiseNorm (Set&& set) const
    {
        Biquad b;
        set (b);
        double energy = 0.0;
        for (int i = 0; i < (int) (20.0 * controlRate); ++i)
        {
            const double y = b.process (i == 0 ? 1.0 : 0.0);
            energy += y * y;
        }
        return 1.0 / std::sqrt (std::max (energy, 1e-30));
    }

    /** The pre-emphasis, at the oversampled rate: (1 + s/wz) / (1 + s/wp), unity at 1 kHz. */
    double emphasize (Channel& ch, double x) noexcept
    {
        const double y = emphasisB0 * x + emphasisB1 * ch.emphasisIn - emphasisA1 * ch.emphasisState;
        ch.emphasisIn = x;
        ch.emphasisState = y;
        return y;
    }

    void setEmphasis() noexcept
    {
        // Bilinear, then scaled to unity at 1 kHz
        const double rate = oversampling * sampleRate, c = 2.0 * rate;
        const double tz = 1.0 / (2.0 * pi * emphasisZeroHz), tp = 1.0 / (2.0 * pi * std::min (emphasisPoleHz, 0.45 * rate));
        const double a0 = 1.0 + c * tp;
        emphasisB0 = (1.0 + c * tz) / a0;
        emphasisB1 = (1.0 - c * tz) / a0;
        emphasisA1 = (1.0 - c * tp) / a0;
        const std::complex<double> z = std::exp (std::complex<double> (0.0, -2.0 * pi * 1000.0 / rate));
        const double at1k = std::abs ((emphasisB0 + emphasisB1 * z) / (1.0 + emphasisA1 * z));
        emphasisB0 /= at1k;
        emphasisB1 /= at1k;
    }

    double targetWeight (int k) const noexcept
    {
        const int heads = modeHeads[(size_t) std::clamp (target.mode, 0, 6)];
        int n = 0;
        for (int i = 0; i < 3; ++i)
            n += (heads >> i) & 1;
        return ((heads >> k) & 1) ? 1.0 / n : 0.0;
    }

    double spliceDepth() const noexcept { return 0.16 + 0.34 * wear.current; }

    /** Head k's delay over head 1's now: Sync slides them to whole ratios. */
    double ratio (size_t k) const noexcept { return headRatios[k] + syncBlend * (syncRatios[k] - headRatios[k]); }

    double fir (const std::vector<double>& kernel, const double* h) const noexcept
    {
        double y = 0.0;
        for (int j = 0; j < taps; ++j)
            y += kernel[(size_t) j] * h[j];
        return y;
    }

    /** (s + zero) / (s + pole), bilinear. */
    static void setSection (Biquad& b, double zeroHz, double poleHz, double rate) noexcept
    {
        const double c = 2.0 * rate, z = 2.0 * pi * zeroHz, p = 2.0 * pi * poleHz;
        b.setCoefficients ((c + z) / (c + p), (z - c) / (c + p), 0.0, (p - c) / (c + p), 0.0);
    }

    /** Four-point Hermite between samples i and i + 1 of the tape. reset() starts written at the
        tape's length: what's at an index below it is from before, and is blank tape. */
    double read (const std::vector<double>& tape, size_t i, double t) const noexcept
    {
        const auto at = [&] (size_t j) { return j > mask && j < written ? tape[j & mask] : 0.0; };
        const bool all = i >= mask + 2 && i + 2 < written;
        const double y0 = all ? tape[(i - 1) & mask] : at (i - 1), y1 = all ? tape[i & mask] : at (i),
                     y2 = all ? tape[(i + 1) & mask] : at (i + 1), y3 = all ? tape[(i + 2) & mask] : at (i + 2);
        const double c1 = 0.5 * (y2 - y0);
        const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
        const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    void applyTargets() noexcept
    {
        input.target = std::clamp (target.input, 0.0, 1.0);
        intensity.target = std::clamp (target.intensity, 0.0, 1.0);
        echo.target = std::clamp (target.echo, 0.0, 1.0);
        bass.target = std::clamp (target.bass, 0.0, 1.0);
        treble.target = std::clamp (target.treble, 0.0, 1.0);
        wear.target = std::clamp (target.wear, 0.0, 1.0);
        mix.target = std::clamp (target.mix, 0.0, 1.0);
        darkening.target = std::clamp (target.darkening, 0.0, 1.0);
    }

    void updateFilters (bool all) noexcept
    {
        if (all)
        {
            for (auto& ch : channels)
            {
                setFirstOrderHighPass (ch.playLow, playbackLowHz, sampleRate);
                setFirstOrderHighPass (ch.playCoupling, playbackCouplingHz, sampleRate);
                setFirstOrderHighPass (ch.dry, dryHighPassHz, sampleRate);
                SaturationDsp::setDcBlocker (ch.dc, sampleRate);
            }
            trapCoefficient = 1.0 - std::exp (-2.0 * pi * outputTrapHz / sampleRate);
            hysteresisParameters = TapeSetting::parameters();
            setEmphasis();
        }

        echoCutCoefficient = 1.0 - std::exp (-2.0 * pi * std::min (echoCutHz (echo.current), 0.45 * sampleRate) / sampleRate);
        const auto& cal = Calibration::get();
        const auto corners = cal.lowCorners();
        const double trim = cal.trimOhms (darkening.current);
        const bool darkened = all || std::abs (darkening.current - appliedDarkening) > 1e-9;
        appliedDarkening = darkening.current;
        const bool turned = all || std::abs (input.current - appliedInput) > 1e-9;
        appliedInput = input.current;
        for (auto& ch : channels)
        {
            if (turned)
                setInputLift (ch.lift, input.current, sampleRate);
            ch.intensity.setIntensity (intensity.current, Calibration::taper (darkening.current));
            ch.tone.setControls (bass.current, treble.current);
            if (darkened)
            {
                ch.intensity.setTrim (trim);
                for (size_t i = 0; i < 3; ++i)
                {
                    const double pole = Calibration::lowPoleHz (corners[i], darkening.current);
                    setSection (ch.loopLow[i], corners[i], pole, sampleRate);
                    setSection (ch.echoLow[i], pole, corners[i], sampleRate);
                }
            }
        }
    }

    /** Every controlInterval samples: the controls' glides, the modulation, the loss kernel. */
    void controlUpdate() noexcept
    {
        bool moved = false;
        for (auto* s : { &input, &intensity, &echo, &bass, &treble, &wear, &mix, &darkening })
            if (s->moving())
            {
                s->step (smoothing);
                moved = true;
            }
        if (moved)
            updateFilters (false);

        // Wow and flutter: their total rms (as a fraction of the speed) from Tape Wear
        const double total = 0.0011 + 0.0034 * wear.current;
        const double t = 1.0 / controlRate;
        pinchPhase += speed / (pi * pinchRollerDiameter) * t;
        capstanPhase += speed / (pi * capstanDiameter) * t;
        pinchPhase -= std::floor (pinchPhase);
        capstanPhase -= std::floor (capstanPhase);
        const double wow = wowNorm * wowFilter.process (ModulationDsp::gaussian (random));
        const double band = flutterNorm * flutterFilter.process (ModulationDsp::gaussian (random));
        const double scrape = scrapeNorm * scrapeFilter.process (ModulationDsp::gaussian (random));
        const double pinch = (std::sin (2.0 * pi * pinchPhase) + 0.5 * std::sin (4.0 * pi * pinchPhase)) / std::sqrt (0.5 * 1.25);
        const double capstan = (std::sin (2.0 * pi * capstanPhase) + 0.3 * std::sin (4.0 * pi * capstanPhase)) / std::sqrt (0.5 * 1.09);
        previousModulation = modulation;
        modulation = total / std::sqrt (0.8) * (0.25 * wow + 0.55 * band + 0.5 * pinch + 0.35 * capstan + 0.25 * scrape);

        // Tape Wear's dulling flickers with the head's contact
        const double flicker = flickerNorm * flickerFilter.process (ModulationDsp::gaussian (random));
        const double worn = std::clamp (wear.current * (1.0 + 0.15 * flicker), 0.0, 1.0);

        // The loss kernels: trilinear between the banks' Darkenings, speeds and wears
        const double av = darkening.current * (bankDarkenings - 1);
        const int a0 = std::min (bankDarkenings - 2, (int) av);
        const double fa = av - a0;
        lossFloor += floorSmoothing * (lossFloorTarget() - lossFloor);
        const double sv = std::clamp (std::log (std::max (speed, lossFloor) / LossBanks::speed (0)) / LossBanks::logStep(),
                                      0.0, (double) (bankSpeeds - 1));
        const int s0 = std::min (bankSpeeds - 2, (int) sv);
        const double fs = sv - s0;
        const double wv = worn * (bankWears - 1);
        const int w0 = std::min (bankWears - 2, (int) wv);
        const double fw = wv - w0;
        std::array<size_t, 8> corner {};
        std::array<double, 8> amount {};
        for (int c = 0; c < 8; ++c)
        {
            const int da = c >> 2, ds = (c >> 1) & 1, dw = c & 1;
            corner[(size_t) c] = (size_t) ((((a0 + da) * bankSpeeds + s0 + ds) * bankWears + w0 + dw) * taps);
            amount[(size_t) c] = (da ? fa : 1.0 - fa) * (ds ? fs : 1.0 - fs) * (dw ? fw : 1.0 - fw);
        }
        for (size_t b = 0; b < 2; ++b)
        {
            auto& kernel = kernels[b];
            std::fill (kernel.begin(), kernel.end(), 0.0);
            for (size_t c = 0; c < 8; ++c)
            {
                if (amount[c] <= 0.0)
                    continue;
                const double* k = banks->kernels[b].data() + corner[c];
                for (int j = 0; j < taps; ++j)
                    kernel[(size_t) j] += amount[c] * k[j];
            }
        }
    }

    /** One sample of the transport: the motor's lag, wow and flutter, the splice's bump. */
    void advanceTransport (double vTarget) noexcept
    {
        speed += (vTarget < speed ? slowing : speeding) * (vTarget - speed);

        // The splice over the capstan: a brief catch in the speed
        const int64_t splices = splicesBefore (position);
        if (splices != capstanSplice)
        {
            capstanSplice = splices;
            blipPhase = 0.0;
        }
        blip = 1.0;
        if (blipPhase < 1.0)
        {
            blipPhase = std::min (1.0, blipPhase + speed / (3.0 * spliceLength * sampleRate));
            const double s = std::sin (pi * blipPhase);
            blip = 1.0 - (0.002 + 0.004 * wear.current) * s * s;
        }

        const double u = (double) counter / controlInterval;
        const double m = previousModulation + u * (modulation - previousModulation);
        speedWithFlutter = speed * (1.0 + m) * blip;
        position += speedWithFlutter / sampleRate;
    }

    Controls target;
    Smoothed input, intensity, echo, bass, treble, wear, mix, darkening;
    std::vector<Channel> channels;
    std::vector<double> positions;
    std::array<std::vector<double>, 2> kernels;   // the loop's losses, the echo's way out's, now
    const LossBanks* banks = nullptr;
    double syncBlend = 0.0, syncSmoothing = 0.01, appliedDarkening = 0.0, appliedInput = defaultInput;
    double lossFloor = bottomSpeed, floorSmoothing = 0.01;
    size_t mask = 0, written = 0;
    std::array<size_t, 3> readIndex {};
    std::array<int64_t, 3> spliceCount {};
    std::array<double, 3> weights {}, splicePhase { 1.0, 1.0, 1.0 }, dip { 1.0, 1.0, 1.0 };
    int64_t capstanSplice = 0;
    double blipPhase = 1.0, blip = 1.0;
    double position = 0.0, speed = 0.3, speedWithFlutter = 0.3;
    double modulation = 0.0, previousModulation = 0.0, pinchPhase = 0.0, capstanPhase = 0.0;
    double wowNorm = 1.0, flutterNorm = 1.0, scrapeNorm = 1.0, flickerNorm = 1.0;
    Biquad wowFilter, flutterFilter, scrapeFilter, flickerFilter;
    HysteresisParameters hysteresisParameters;
    double sampleRate = 48000.0, controlRate = 3000.0, smoothing = 0.0, slowing = 0.0, speeding = 0.0, headSmoothing = 0.0;
    double echoCutCoefficient = 1.0, trapCoefficient = 1.0;
    double emphasisB0 = 1.0, emphasisB1 = 0.0, emphasisA1 = 0.0;
    int taps = 64, counter = 0, lampHold = 0;
    int64_t quietSamples = 0;
    bool asleep = false;
    uint32_t random = 1;
    RelaxedValue lamp, shownDelay;
};
} // namespace TapeEchoDsp
