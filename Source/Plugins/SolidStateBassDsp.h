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

#include "ComboDsp.h"

//==============================================================================
/**
    The Bass Amp node's second amp, modeled as its circuit from the maker's drawings, in volts: a solid-state
    American bass head with two power amps, 300 W into 4 ohms and 100 W into 8, in its form of 1991.

    - An op-amp input stage, with a pad and Low Cut in its feedback, then Volume, with High Boost across it.
    - Contour, a filter round an op-amp that takes out the middle, a gain stage, and four tone controls round three
      more op-amps.
    - Boost, into the amp's one discrete stage, a JFET. It's what gives first as Boost is turned up.
    - An electronic crossover, a state variable filter, and a master for each power amp.
    - The power amps: an op-amp round a transistor output stage, from supplies that aren't regulated, which sag and
      ripple as they're drawn on.

    Each op-amp is ideal until its output comes to its limit, where it stays while the circuit round it goes on
    without it. Its network is solved exactly, with no iteration, as there's one op-amp in each; the JFET's stage
    is solved by Newton's method.

    The JFET's law is set by the voltages on the drawing, and the supplies' resistance by the test procedure's
    figures at clipping. Left out: the output stages' crossover distortion, of which some 34 dB of feedback leaves
    little, their current limiters, which the rated loads don't reach, and the op-amps' own bandwidth.

    The output is the voltage at the speakers, so a speaker cabinet has to follow. No allocation after prepare().
*/
namespace ComboDsp
{
/** The solid-state bass amp's controls, 0 to 1. */
struct SolidState400Controls
{
    double volume = 0.4, treble = 0.5, highMid = 0.5, lowMid = 0.5, bass = 0.5, boost = 0.4;
    double lowMaster = 0.5, highMaster = 0.5, crossover = 0.3;
    bool pad = false, lowCut = false, contour = false, highBoost = false;
    bool boostOn = true;            // off, it's as with Boost at 0
    bool biAmp = false;             // the lows from the 300 W amp and the highs from the 100 W one, not all from the first

    /** Where the crossover is: its two integrators, 33k and 4.7 nF, each on the wiper of a 50k pot with 4.7k below it. */
    static double crossoverHz (double turn) noexcept
    {
        const double below = 1.0 / (1.0 / (4.7e3 + 50e3 * turn) + 1.0 / 33e3), above = 50e3 * (1.0 - turn);
        return below / (below + above) / (2.0 * SaturationDsp::pi * 33e3 * 4.7e-9);
    }
};

//==============================================================================
/** Resistors and capacitors between a few nodes, solved ahead: each step, every wanted voltage is a weighted sum of
    what drives the network and of what its capacitors hold (trapezoidal). A drive is a voltage, at a node of its
    own, or a current into one of the others. */
template <int nodes, int drives, int caps, int wanted>
class SolvedNetwork
{
public:
    static constexpr int gnd = -1;
    using Drives = std::array<double, (size_t) drives>;

    /** The node that a drive holds. */
    static constexpr int drive (int n) noexcept { return nodes + n; }

    /** Takes the parts out, not what the capacitors hold. */
    void clear (double newRate) noexcept
    {
        rate = newRate;
        matrix = {};
        sources = {};
        numCaps = numWanted = 0;
    }

    void resistor (int a, int b, double ohms) noexcept { conductance (a, b, 1.0 / ohms); }
    /** How far the wiper is from one end towards the other. */
    void pot (int from, int wiper, int to, double turn, double ohms) noexcept
    {
        resistor (from, wiper, 1.0 + turn * ohms);
        resistor (wiper, to, 1.0 + (1.0 - turn) * ohms);
    }
    void capacitor (int a, int b, double farads) noexcept
    {
        const double g = 2.0 * farads * rate;
        conductance (a, b, g);
        ends[(size_t) numCaps] = { a, b };
        siemens[(size_t) numCaps++] = g;
    }
    void currentInto (int node, int drive) noexcept { sources[(size_t) node][(size_t) drive] += 1.0; }
    /** A voltage to work out, from the second node to the first. */
    void want (int a, int b = gnd) noexcept { pairs[(size_t) numWanted++] = { a, b }; }

    void build() noexcept
    {
        auto m = matrix;
        Square inverse {};
        for (size_t n = 0; n < size; ++n)
            inverse[n][n] = 1.0;
        for (size_t c = 0; c < size; ++c)
        {
            size_t best = c;
            for (size_t r = c + 1; r < size; ++r)
                if (std::abs (m[r][c]) > std::abs (m[best][c]))
                    best = r;
            std::swap (m[c], m[best]);
            std::swap (inverse[c], inverse[best]);
            const double scale = 1.0 / m[c][c];
            for (size_t k = 0; k < size; ++k)
            {
                m[c][k] *= scale;
                inverse[c][k] *= scale;
            }
            for (size_t r = 0; r < size; ++r)
            {
                const double f = m[r][c];
                if (r == c || f == 0.0)
                    continue;
                for (size_t k = 0; k < size; ++k)
                {
                    m[r][k] -= f * m[c][k];
                    inverse[r][k] -= f * inverse[c][k];
                }
            }
        }

        // Each node's voltage as a sum of the drives and the capacitors, then the pairs'
        std::array<Row, size> at {};
        for (size_t n = 0; n < size; ++n)
        {
            for (size_t k = 0; k < size; ++k)
                for (size_t d = 0; d < (size_t) drives; ++d)
                    at[n][d] += inverse[n][k] * sources[k][d];
            for (size_t c = 0; c < (size_t) caps; ++c)
                at[n][(size_t) drives + c] = (inside (ends[c].a) ? inverse[n][(size_t) ends[c].a] : 0.0)
                                           - (inside (ends[c].b) ? inverse[n][(size_t) ends[c].b] : 0.0);
        }
        const auto between = [&at] (const Ends& e)
        {
            Row row {};
            for (const auto& [node, sign] : { std::pair { e.a, 1.0 }, std::pair { e.b, -1.0 } })
            {
                if (inside (node))
                    for (size_t k = 0; k < row.size(); ++k)
                        row[k] += sign * at[(size_t) node][k];
                else if (node >= nodes)
                    row[(size_t) (node - nodes)] += sign;
            }
            return row;
        };
        for (size_t w = 0; w < (size_t) wanted; ++w)
            weights[w] = between (pairs[w]);
        for (size_t c = 0; c < (size_t) caps; ++c)
            capWeights[c] = between (ends[c]);
    }

    double voltage (int w, const Drives& driven) const noexcept { return sum (weights[(size_t) w], driven); }
    /** What a drive's volt, or amp, adds to a wanted voltage. */
    double weight (int w, int d) const noexcept { return weights[(size_t) w][(size_t) d]; }

    /** Moves on to the next sample. */
    void finish (const Drives& driven) noexcept
    {
        std::array<double, (size_t) caps> now;
        for (size_t c = 0; c < now.size(); ++c)
            now[c] = sum (capWeights[c], driven);
        for (size_t c = 0; c < now.size(); ++c)
            held[c] = 2.0 * siemens[c] * now[c] - held[c];
    }

    std::array<double, (size_t) caps> held {};

private:
    static constexpr size_t size = (size_t) nodes;
    struct Ends { int a = gnd, b = gnd; };
    using Square = std::array<std::array<double, size>, size>;
    using Row = std::array<double, (size_t) (drives + caps)>;

    static constexpr bool inside (int node) noexcept { return node >= 0 && node < nodes; }

    void conductance (int a, int b, double g) noexcept
    {
        for (const auto& [x, y] : { std::pair { a, b }, std::pair { b, a } })
        {
            if (! inside (x))
                continue;
            matrix[(size_t) x][(size_t) x] += g;
            if (inside (y))       matrix[(size_t) x][(size_t) y] -= g;
            else if (y >= nodes)  sources[(size_t) x][(size_t) (y - nodes)] += g;
        }
    }
    double sum (const Row& row, const Drives& driven) const noexcept
    {
        double y = 0.0;
        for (size_t d = 0; d < (size_t) drives; ++d)
            y += row[d] * driven[d];
        for (size_t c = 0; c < (size_t) caps; ++c)
            y += row[(size_t) drives + c] * held[c];
        return y;
    }

    double rate = 48000.0;
    int numCaps = 0, numWanted = 0;
    Square matrix {};
    std::array<Drives, size> sources {};
    std::array<Ends, (size_t) caps> ends {};
    std::array<double, (size_t) caps> siemens {};
    std::array<Ends, (size_t) wanted> pairs {};
    std::array<Row, (size_t) wanted> weights {};
    std::array<Row, (size_t) caps> capWeights {};
};

/** One op-amp and the network round it. The first drive is what comes in, the second its output; the first wanted
    voltage is from one of its inputs to the other, which it holds at nothing while it can. */
template <int nodes, int caps, int wanted = 1>
struct OpAmpStage
{
    static constexpr int in = nodes, out = nodes + 1;
    static constexpr double limit = 13.3;       // volts, from the 14.8 it's fed with

    double step (double x) noexcept
    {
        output = std::clamp (-network.voltage (0, { x, 0.0 }) / network.weight (0, 1), -limit, limit);
        if constexpr (wanted > 1)
            other = network.voltage (1, { x, output });
        network.finish ({ x, output });
        return output;
    }
    void reset() noexcept
    {
        network.held = {};
        output = other = 0.0;
    }

    SolvedNetwork<nodes, 2, caps, wanted> network;
    double output = 0.0, other = 0.0;           // other: the second wanted voltage
};

//==============================================================================
/** The JFET and the parts round it, from the tone controls to the crossover and the masters. */
class JfetStage
{
public:
    static constexpr double supplyVolts = 14.8;         // a 16 V Zener's, less two junctions

    /** boost: the pot, 0 to 1. load: what hangs on the output besides the crossover. */
    void build (double rate, double boost, double load) noexcept
    {
        enum { a, top, g, s, d, fed, tail, o };
        constexpr int in = Network::drive (0), plus = Network::drive (1), minus = Network::drive (2), firstHalf = Network::drive (3);
        network.clear (rate);
        network.resistor (in, a, 4.7e3 + 12e3);
        network.capacitor (a, top, 1.0 / (1.0 / 0.22e-6 + 1.0 / 0.1e-6));       // either side of the effects loop
        network.pot (gnd, g, top, (5.6e3 + 50e3 * boost) / 55.6e3, 55.6e3);
        network.resistor (g, gnd, 220e3);
        network.resistor (s, minus, 12e3);
        network.capacitor (s, tail, 10e-6);
        network.resistor (tail, gnd, 100.0);
        network.resistor (plus, fed, 1e3);
        network.capacitor (fed, gnd, 10e-6);
        network.resistor (fed, d, 4.7e3);
        network.capacitor (d, o, 0.22e-6);
        network.resistor (o, firstHalf, 44e3);          // the crossover's input, to its first integrator
        network.resistor (o, gnd, load);
        network.currentInto (g, 4);
        network.currentInto (s, 5);
        network.currentInto (d, 6);
        for (const int n : { (int) g, (int) s, (int) d, (int) o })
            network.want (n);
        network.build();
    }

    /** From rest, after build(). */
    void reset() noexcept
    {
        network.held = resting;
        v = restingVolts;
        output = 0.0;
    }

    /** Where it settles: by its own time constants, in steps of a second. Call before building it for the rate. */
    void findRest() noexcept
    {
        network.held = {};
        v = { 0.0, 1.5, 7.0 };
        build (1.0, 0.0, 25e3);
        for (int n = 0; n < 4000; ++n)
            step (0.0, 0.0);
        restingVolts = v;
    }
    /** What the capacitors hold at rest, at this rate: their voltages by twice their farads a sample, with no current. */
    void setRest (double rate) noexcept
    {
        const double fed = supplyVolts - 1e3 * (supplyVolts - restingVolts[2]) / 5.7e3;
        resting = { 0.0, 2.0 * 10e-6 * rate * restingVolts[1], 2.0 * 10e-6 * rate * fed, 2.0 * 0.22e-6 * rate * restingVolts[2] };
    }

    double step (double x, double firstIntegrator) noexcept
    {
        std::array<double, 7> driven { x, supplyVolts, -supplyVolts, firstIntegrator, 0.0, 0.0, 0.0 };
        std::array<double, 3> open;
        for (size_t n = 0; n < 3; ++n)
            open[n] = network.voltage ((int) n, driven);

        Currents i;
        bool solved = false;
        for (int round = 0; round < 40 && ! solved; ++round)
        {
            i = currents();
            // The three voltages' errors and their slopes, solved by elimination
            std::array<std::array<double, 4>, 3> m {};
            for (size_t n = 0; n < 3; ++n)
            {
                double wantedVolts = open[n];
                m[n][n] = 1.0;
                for (size_t k = 0; k < 3; ++k)
                {
                    const double z = network.weight ((int) n, 4 + (int) k);
                    wantedVolts += z * i.into[k];
                    for (size_t j = 0; j < 3; ++j)
                        m[n][j] -= z * i.slope[k][j];
                }
                m[n][3] = wantedVolts - v[n];
            }
            for (size_t c = 0; c < 3; ++c)
            {
                size_t best = c;
                for (size_t r = c + 1; r < 3; ++r)
                    if (std::abs (m[r][c]) > std::abs (m[best][c]))
                        best = r;
                std::swap (m[c], m[best]);
                for (size_t r = 0; r < 3; ++r)
                {
                    if (r == c)
                        continue;
                    const double f = m[r][c] / m[c][c];
                    for (size_t k = c; k < 4; ++k)
                        m[r][k] -= f * m[c][k];
                }
            }
            double largest = 0.0;
            for (size_t n = 0; n < 3; ++n)
            {
                const double move = m[n][3] / m[n][n];
                largest = std::max (largest, std::abs (move));
                v[n] += std::clamp (move, -1.0, 1.0);
            }
            solved = largest < 1e-7;
        }
        if (! solved)
            ++unsolved;
        i = currents();
        for (size_t k = 0; k < 3; ++k)
            driven[4 + k] = i.into[k];
        output = network.voltage (3, driven);
        network.finish (driven);
        return output;
    }

    std::array<double, 3> v { 0.0, 1.5, 7.0 }, restingVolts {};      // the gate's, the source's and the drain's
    double output = 0.0;
    int unsolved = 0;

private:
    using Network = SolvedNetwork<8, 7, 4, 4>;
    static constexpr int gnd = Network::gnd;

    // A J113, with 1.5 V from source to gate at the drawing's 1.4 mA, and the gain it has there: 1.1 V for 93 mV
    static constexpr double pinchOff = -1.87, transconductance = 9.1e-3, lengthening = 0.008;

    struct Currents
    {
        std::array<double, 3> into {};                          // the gate, the source and the drain
        std::array<std::array<double, 3>, 3> slope {};          // each one's, by each voltage
    };
    Currents currents() const noexcept
    {
        Currents c;
        // The channel, either way round
        const bool forward = v[2] >= v[1];
        const size_t s = forward ? 1 : 2, d = forward ? 2 : 1;
        const double over = v[0] - v[s] - pinchOff, across = v[d] - v[s];
        if (over > 0.0)
        {
            const bool open = across < over;
            const double base = transconductance * (open ? across * (2.0 * over - across) : over * over);
            const double byOver = transconductance * 2.0 * (open ? across : over), byAcross = transconductance * (open ? 2.0 * (over - across) : 0.0);
            const double longer = 1.0 + lengthening * across;
            const double amps = base * longer, gm = byOver * longer, gd = byAcross * longer + base * lengthening;
            c.into[s] += amps;
            c.into[d] -= amps;
            c.slope[s][0] += gm;
            c.slope[s][d] += gd;
            c.slope[s][s] -= gm + gd;
            c.slope[d][0] -= gm;
            c.slope[d][d] -= gd;
            c.slope[d][s] += gm + gd;
        }
        // Its gate's junctions, a resistance past some 10 mA
        for (const size_t n : { (size_t) 1, (size_t) 2 })
        {
            constexpr double leak = 1e-14, slope = 0.02585, knee = 0.71;
            const double x = v[0] - v[n], e = leak * std::exp (std::min (x, knee) / slope);
            const double g = e / slope, amps = e - leak + (x > knee ? g * (x - knee) : 0.0);
            c.into[0] -= amps;
            c.into[n] += amps;
            c.slope[0][0] -= g;
            c.slope[0][n] += g;
            c.slope[n][0] += g;
            c.slope[n][n] -= g;
        }
        return c;
    }

    Network network;
    std::array<double, 4> resting {};
};

//==============================================================================
/** A power amp from its master's wiper to the speakers, with its supplies. Its output stage follows its op-amp, which
    is worked out as the difference from where it rests, until the output comes as near a rail as it can. */
class TransistorPowerAmp
{
public:
    struct Values
    {
        double stageGain;           // the output stage's own, by its two resistors
        double opAmpRest;           // volts
        double emitterOhms;         // the output transistors', side by side
        double speakerOhms, rail, reservoir, supplyOhms;
    };
    explicit TransistorPowerAmp (const Values& v) : values (v) {}

    void prepare (double newRate) noexcept
    {
        rate = newRate;
        couplingS = 2.0 * 0.22e-6 * rate;
        opAmpS = 2.0 * 0.1e-6 * rate;
        shuntS = 2.0 * 10e-6 * rate;
        leadS = 2.0 * 47e-12 * rate;
        mainsStep = 2.0 * SaturationDsp::pi * 60.0 / rate;
        reset();
    }
    void reset() noexcept
    {
        coupling = opAmpHeld = shunt = lead = output = 0.0;
        positive = negative = values.rail;
        mains = 0.0;
    }

    /** volts: at Master's wiper with nothing on it, whose resistance is ohms. */
    double step (double volts, double ohms) noexcept
    {
        // What comes through the coupling capacitor and 5.6k: through less feedback x -input
        const double from = 1.0 / (ohms + 1.0 / couplingS), all = from + 1.0 / 100e3 + 1.0 / 5.6e3;
        const double source = volts - coupling / couplingS;
        const double through = source * from / all / 5.6e3, back = (1.0 - 1.0 / 5.6e3 / all) / 5.6e3;

        // The feedback, a share of the output and what its capacitors hold
        const double toShunt = 1.0 / (1e3 + 1.0 / shuntS), feedback = 1.0 / 56e3 + leadS, ground = 1.0 / 12e3 + toShunt + feedback;
        const double share = feedback / ground, held = (toShunt * shunt / shuntS - lead) / ground;

        // The op-amp's own feedback, 1M and 100 nF
        const double local = 1.0 / (1e6 + 1.0 / opAmpS), localHeld = opAmpHeld / opAmpS;
        const double grow = 1.0 + back / local;
        const auto opAmp = [&] (double input) { return input * grow - localHeld - through / local; };

        output = -values.stageGain * (held * grow - localHeld - through / local) / (1.0 + values.stageGain * share * grow);
        const double drop = 1.0 + values.emitterOhms / values.speakerOhms;
        output = std::clamp (output, -std::max (0.0, negative - stageVolts) / drop, std::max (0.0, positive - stageVolts) / drop);

        // Beyond what the output can do the op-amp runs on, to its own limit one way and to its diode the other
        double input = share * output + held;
        double drive = opAmp (input);
        const double lowest = -OpAmpStage<1, 1>::limit - values.opAmpRest;
        if (drive < lowest)
        {
            drive = lowest;
            input = (through + (localHeld + drive) * local) / (back + local);
        }
        drive = std::min (drive, input + 0.65 - values.opAmpRest);

        // On to the next sample
        const double node = (source * from + input / 5.6e3) / all;
        const double couplingAmps = (source - node) * from;
        coupling += 2.0 * couplingAmps;
        const double localAmps = (input - localHeld - drive) * local;
        opAmpHeld += 2.0 * localAmps;
        const double plus = share * output + held;
        const double shuntAmps = (plus - shunt / shuntS) * toShunt;
        shunt += 2.0 * shuntAmps;
        lead = 2.0 * leadS * (output - plus) - lead;

        // The supplies: a full-wave rectifier into each reservoir
        const double amps = output / values.speakerOhms;
        mains += mainsStep;
        if (mains > 2.0 * SaturationDsp::pi)
            mains -= 2.0 * SaturationDsp::pi;
        const double peak = values.rail * std::abs (std::sin (mains));
        const auto charge = [&] (double& rail, double taken)
        {
            rail += (std::max (0.0, peak - rail) / values.supplyOhms - std::max (0.0, taken)) / (values.reservoir * rate);
        };
        charge (positive, amps);
        charge (negative, -amps);
        return output;
    }

    double output = 0.0, positive = 0.0, negative = 0.0;

private:
    static constexpr double stageVolts = 3.0;           // what the output stage keeps of a rail: two junctions, its driver and its 100 ohms

    Values values;
    double rate = 192000.0, couplingS = 1.0, opAmpS = 1.0, shuntS = 1.0, leadS = 1.0;
    double coupling = 0.0, opAmpHeld = 0.0, shunt = 0.0, lead = 0.0;
    double mains = 0.0, mainsStep = 0.0;
};

//==============================================================================
template <int factor>
class SolidState400
{
public:
    using Controls = SolidState400Controls;
    static constexpr double ratedPeakVolts = 49.0;      // 300 W into 4 ohms

    // Each supply's resistance is what has the amp clip where the test procedure has it: 36 V RMS into 4 ohms, 28 into 8
    static constexpr TransistorPowerAmp::Values lowValues { 56.0 / 3.3, -8.8, 0.11, 4.0, 85.0, 3000e-6, 2.4 },
                                                highValues { 56.0 / 3.3, -6.7, 0.33, 8.0, 60.0, 940e-6, 1.9 };

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        fast = factor * sampleRate;
        knobAmount = 1.0 - std::exp (-controlInterval / (knobSeconds * sampleRate));
        jfet.findRest();
        jfet.setRest (fast);
        low.prepare (fast);
        high.prepare (fast);
        reset();
    }

    void setControls (const Controls& c) noexcept
    {
        const double targets[] { c.volume, c.treble, c.highMid, c.lowMid, c.bass, c.boostOn ? c.boost : 0.0, c.lowMaster, c.highMaster, c.crossover };
        for (size_t k = 0; k < knobs.size(); ++k)
            knobs[k].target = std::clamp (targets[k], 0.0, 1.0);
        controls = c;
    }

    void reset() noexcept
    {
        for (auto& k : knobs)
            k.now = k.target;
        running = controls;
        input.reset();
        voicing.reset();
        gain.reset();
        highMid.reset();
        lowMid.reset();
        ends.reset();
        buildAll();
        jfet.reset();
        firstHeld = secondHeld = firstOut = 0.0;
        low.reset();
        high.reset();
        oversampler.reset();
        countdown = 0;
        signals = {};
    }

    /** A switch changes at once, so the caller fades around it. */
    void process (double* samples, int numSamples) noexcept
    {
        if (running.pad != controls.pad || running.lowCut != controls.lowCut || running.contour != controls.contour
            || running.highBoost != controls.highBoost || running.biAmp != controls.biAmp)
        {
            running = controls;
            buildAll();
        }
        for (int n = 0; n < numSamples; ++n)
        {
            if (--countdown <= 0)
            {
                countdown = controlInterval;
                moveKnobs();
            }
            std::array<double, factor> steps;
            oversampler.up (samples[n], steps.data());
            for (auto& x : steps)
                x = step (x);
            samples[n] = oversampler.down (steps.data());
        }
        if (! std::isfinite (low.output + high.output + jfet.output))
        {
            reset();
            std::fill (samples, samples + numSamples, 0.0);
        }
    }

    /** Volts along the way as it plays, for tests: after the last sample. */
    struct Signals { double input, volume, gain, highMid, lowMid, tone, boost, jfet, low, high, lowRail, highRail; };
    Signals now() const noexcept { return signals; }

    /** The JFET at rest, as the drawings have it. */
    struct Voltages { double source, drain; };
    Voltages atRest() const noexcept { return { jfet.restingVolts[1], jfet.restingVolts[2] }; }
    int unsolvedSamples() const noexcept { return jfet.unsolved; }

private:
    static constexpr int gnd = -1;
    static constexpr double off = 1e10, on = 1.0;       // a switch

    double step (double x) noexcept
    {
        signals.input = input.step (x);
        voicing.step (signals.input);
        signals.volume = voicing.other;
        signals.gain = gain.step (signals.volume);
        signals.highMid = highMid.step (signals.gain);
        signals.lowMid = lowMid.step (signals.highMid);
        signals.tone = ends.step (signals.lowMid);
        const double y = signals.jfet = jfet.step (signals.tone, firstOut);
        signals.boost = jfet.v[0];

        // The crossover: its highs are what comes in and the first integrator's, less the second's, the lows
        const double g = crossoverAmount;
        const double highs = (y + firstHeld * (1.0 + g) - secondHeld) / (1.0 + g + g * g);
        firstOut = firstHeld - g * highs;
        const double lows = secondHeld - g * firstOut;
        firstHeld = 2.0 * firstOut - firstHeld;
        secondHeld = 2.0 * lows - secondHeld;

        const double lowTurn = knobs[lowMasterKnob].now, highTurn = knobs[highMasterKnob].now;
        const auto wiperOhms = [] (double turn) { return 1.0 + turn * (1.0 - turn) * 50e3; };
        double out = low.step (lowTurn * (running.biAmp ? lows : y), wiperOhms (lowTurn));
        // The two together cancel where they cross over, so the highs' speaker is taken as wired the other way round
        if (running.biAmp)
            out -= high.step (highTurn * highs, wiperOhms (highTurn));
        signals.low = low.output;
        signals.high = high.output;
        signals.lowRail = low.positive;
        signals.highRail = high.positive;
        return out;
    }

    //==============================================================================
    void buildInput() noexcept
    {
        enum { a, plus, minus, b, c };
        auto& n = input.network;
        constexpr int in = decltype (input)::in, out = decltype (input)::out;
        n.clear (fast);
        n.resistor (in, a, 12e3);
        n.capacitor (a, plus, 0.1e-6);
        n.capacitor (plus, gnd, 100e-12);
        n.resistor (plus, gnd, 1e6);
        n.resistor (minus, out, 33e3);
        n.resistor (minus, out, running.pad ? 4.7e3 : off);
        n.capacitor (minus, out, 560e-12);
        n.capacitor (minus, b, 10e-6);
        n.capacitor (b, c, 0.22e-6);
        n.resistor (b, c, running.lowCut ? off : on);
        n.resistor (c, gnd, 3.3e3);
        n.want (minus, plus);
        n.build();
    }

    // Volume, High Boost and Contour, whose op-amp's always across the signal. Its other voltage is the gain stage's input
    void buildVoicing() noexcept
    {
        enum { a, b, wiper, c, d, e, minus, contoured, next };
        auto& n = voicing.network;
        constexpr int in = decltype (voicing)::in, out = decltype (voicing)::out;
        n.clear (fast);
        n.pot (gnd, wiper, in, audioTrack (knobs[volumeKnob].now), 50e3);
        n.capacitor (in, a, 0.01e-6);
        n.resistor (a, b, running.highBoost ? on : 470e3);
        n.resistor (b, wiper, 5.6e3);
        n.capacitor (wiper, c, 3.3e-6);
        n.resistor (c, d, 12e3);
        n.capacitor (d, e, 4.7e-9);
        n.resistor (e, out, 33e3);
        n.capacitor (e, minus, 4.7e-9);
        n.capacitor (minus, out, 560e-12);
        n.resistor (minus, out, 220e3);
        n.resistor (d, minus, 120e3);
        n.capacitor (out, contoured, 0.22e-6);
        n.resistor (contoured, gnd, 220e3);
        n.resistor (c, next, running.contour ? off : on);
        n.resistor (contoured, next, running.contour ? on : off);
        n.resistor (next, gnd, 33e3);
        n.want (minus);
        n.want (next);
        n.build();
    }

    void buildGain() noexcept
    {
        auto& n = gain.network;
        constexpr int in = decltype (gain)::in, out = decltype (gain)::out;
        n.clear (fast);
        n.resistor (0, gnd, 4.7e3);
        n.resistor (0, out, 22e3);
        n.capacitor (0, out, 100e-12);
        n.want (0, in);
        n.build();
    }

    void buildHighMid() noexcept
    {
        enum { a, b, wiper, c, minus };
        auto& n = highMid.network;
        constexpr int in = decltype (highMid)::in, out = decltype (highMid)::out;
        n.clear (fast);
        n.resistor (in, a, 12e3);
        n.capacitor (a, c, 2.2e-9);
        n.resistor (a, b, 47e3);
        n.pot (c, wiper, b, knobs[highMidKnob].now, 50e3);
        n.resistor (c, out, 12e3);
        n.capacitor (wiper, minus, 2.2e-9);
        n.resistor (in, minus, 470e3);
        n.resistor (minus, out, 470e3);
        n.want (minus);
        n.build();
    }

    void buildLowMid() noexcept
    {
        enum { from, a, b, wiper, c, minus };
        auto& n = lowMid.network;
        constexpr int in = decltype (lowMid)::in, out = decltype (lowMid)::out;
        n.clear (fast);
        n.capacitor (in, from, 0.1e-6);
        n.resistor (from, a, 12e3);
        n.capacitor (a, c, 0.01e-6);
        n.resistor (a, b, 47e3);
        n.pot (c, wiper, b, knobs[lowMidKnob].now, 50e3);
        n.resistor (c, out, 12e3);
        n.capacitor (wiper, minus, 0.01e-6);
        n.resistor (from, minus, 470e3);
        n.resistor (minus, out, 470e3);
        n.capacitor (minus, out, 47e-12);
        n.want (minus);
        n.build();
    }

    void buildEnds() noexcept   // Bass and Treble
    {
        enum { a, b, bassWiper, c, d, trebleWiper, e, minus };
        auto& n = ends.network;
        constexpr int in = decltype (ends)::in, out = decltype (ends)::out;
        n.clear (fast);
        n.resistor (in, a, 5.6e3);
        n.capacitor (a, c, 0.1e-6);
        n.resistor (a, b, 22e3);
        n.pot (c, bassWiper, b, knobs[bassKnob].now, 50e3);
        n.resistor (c, out, 5.6e3);
        n.resistor (bassWiper, minus, 47e3);
        n.resistor (in, d, 5.6e3);
        n.pot (e, trebleWiper, d, knobs[trebleKnob].now, 50e3);
        n.resistor (e, out, 5.6e3);
        n.capacitor (trebleWiper, minus, 2.2e-9);
        n.want (minus);
        n.build();
    }

    void buildBoost() noexcept
    {
        // The two masters, each with its power amp's 100k on the wiper; the crossover drives them when they're split
        const auto master = [this] (int knob)
        {
            const double below = 50e3 * knobs[(size_t) knob].now + 1.0;
            return 50e3 + 2.0 - below + 1.0 / (1.0 / below + 1.0 / 100e3);
        };
        jfet.build (fast, knobs[boostKnob].now, running.biAmp ? 1e9 : 1.0 / (1.0 / master (lowMasterKnob) + 1.0 / master (highMasterKnob)));
    }

    void buildCrossover() noexcept
    {
        crossoverAmount = SaturationDsp::pi * Controls::crossoverHz (knobs[crossoverKnob].now) / fast;
    }

    void buildAll() noexcept
    {
        buildInput();
        buildVoicing();
        buildGain();
        buildHighMid();
        buildLowMid();
        buildEnds();
        buildBoost();
        buildCrossover();
    }

    /** Volume's audio law: a tenth of the track below the wiper midway. The others are even. */
    static double audioTrack (double turn) noexcept { return (std::pow (81.0, turn) - 1.0) / 80.0; }

    void moveKnobs() noexcept
    {
        std::array<bool, 9> moved;
        for (size_t k = 0; k < knobs.size(); ++k)
            moved[k] = knobs[k].glide (knobAmount);
        if (moved[volumeKnob])                       buildVoicing();
        if (moved[highMidKnob])                      buildHighMid();
        if (moved[lowMidKnob])                       buildLowMid();
        if (moved[bassKnob] || moved[trebleKnob])    buildEnds();
        if (moved[boostKnob] || moved[lowMasterKnob] || moved[highMasterKnob]) buildBoost();
        if (moved[crossoverKnob])                    buildCrossover();
    }

    enum { volumeKnob, trebleKnob, highMidKnob, lowMidKnob, bassKnob, boostKnob, lowMasterKnob, highMasterKnob, crossoverKnob };

    Controls controls, running;
    std::array<Knob, 9> knobs;
    double sampleRate = 48000.0, fast = 192000.0, knobAmount = 1.0;
    int countdown = 0;

    OpAmpStage<5, 5> input;
    OpAmpStage<9, 6, 2> voicing;
    OpAmpStage<1, 1> gain;
    OpAmpStage<5, 2> highMid;
    OpAmpStage<6, 4> lowMid;
    OpAmpStage<8, 2> ends;
    JfetStage jfet;
    double crossoverAmount = 0.0, firstHeld = 0.0, secondHeld = 0.0, firstOut = 0.0;

    TransistorPowerAmp low { lowValues }, high { highValues };

    Signals signals {};
    SaturationDsp::Oversampler<factor> oversampler;
};
} // namespace ComboDsp
