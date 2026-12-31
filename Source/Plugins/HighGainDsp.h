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
    The Guitar Amp node's high gain amp, modeled as its circuit from the maker's drawings, in volts, with
    ComboDsp's solver and parts: a 1990s 100 W American amp of two channels with two modes each, five
    12AX7 stages before the tone controls, a master volume, four 6L6GCs with fixed bias, a spring reverb and
    a tremolo.

    The modes are switches in one circuit:

    - Clean and Blues take the cathodes' bypass capacitors out, and double the speaker's feedback. Clean also
      takes the highest path into Gain only.
    - Vintage and Modern have the bypass capacitors in. Vintage has the feedback, Modern none.
    - Presence is round the phase inverter, except in Modern, where it's a cut of the highs at Master.

    The circuit is cut at two grids that aren't driven positive and at the master volume's wiper, which hardly
    notices what it feeds. The stage after the master, the phase inverter, the power tubes, the output
    transformer, the speakers' impedance and the feedback are one circuit.

    What the drawings don't give is assumed, and marked so here: the transformers, the choke, the optical
    switches' and the tremolo cell's resistance, the orange Master's law, and the reverb tank.

    The output is the voltage at the speakers, so a speaker cabinet has to follow. No allocation after
    prepare().
*/
namespace ComboDsp
{
/** The high gain amp's controls, 0 to 1. Each channel has its own on the amp; here they're the chosen one's. */
struct American100Controls
{
    enum Mode { clean, vintage, blues, modern };   // the first two the orange channel's, the others the red one's
    int mode = vintage;
    double gain = 0.5, treble = 0.5, middle = 0.5, bass = 0.5, presence = 0.5, master = 0.3, reverb = 0.0, speed = 0.5, depth = 0.5;
    bool tubeRectifier = false, tremolo = false;
};

template <int factor>
class American100
{
public:
    using Controls = American100Controls;
    static constexpr double ratedPeakVolts = 40.0;      // 100 W into 8 ohms

    /** A closed cabinet of four 12-inch speakers, 8 ohms in all, as usually played with this amp: fitted to a
        measurement of one, within 0.6 dB (rms) from 25 Hz to 12 kHz. Set before prepare(). */
    Speakers load { 9.04, 0.387e-3, 11.05, 0.766e-3, 106.2, 7.61, 69.0 };

    /** The 555's: 3.3 uF through 10k, 22k and the Speed pot. */
    static double speedHz (double speed) noexcept
    {
        const auto [high, low] = tremoloTimes (speed);
        return 1.0 / (high + low);
    }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const double fast = factor * sampleRate;
        dt = 1.0 / fast;
        knobAmount = 1.0 - std::exp (-controlInterval / (knobSeconds * sampleRate));

        first.tolerance = second.tolerance = 0.01;   // for all the gain after them: at 1, it whistles once played
        first.prepare (buildFirst(), fast);
        second.prepare (buildSecond(), fast);
        driver.prepare (buildDriver(), sampleRate);
        recovery.prepare (buildRecovery(), sampleRate);
        power.prepare (buildPower(), fast);
        tank.prepare (sampleRate);
        power.setConductance (dark);
        for (int k = 0; k < 2; ++k)
            findRest (k);
        reset();
    }

    void setControls (const Controls& c) noexcept
    {
        const double targets[] { c.gain, c.treble, c.middle, c.bass, c.presence, c.master, c.reverb };
        for (size_t k = 0; k < knobs.size(); ++k)
            knobs[k].target = std::clamp (targets[k], 0.0, 1.0);
        controls = c;
    }

    void reset() noexcept
    {
        for (auto& k : knobs)
            k.now = k.target;
        const auto& q = resting[controls.tubeRectifier ? 1 : 0];
        first.setState (q.first);
        second.setState (q.second);
        driver.setState (q.driver);
        recovery.setState (q.recovery);
        power.setState (q.power);
        supply = q.supply; railC = q.railC; railD = q.railD; railE = q.railE;
        a = q.a; b = q.b; d = q.d; r = q.r; p = q.p;
        tank.reset();
        oversampler.reset();
        ledAmps = leastLedAmps;
        cell = 0.0;
        tremoloAt = 0.0;
        wetFrom = wetTo = 0.0;
        countdown = 0;
        runningMode = controls.mode;
        applyAll();
    }

    void process (double* samples, int numSamples) noexcept
    {
        if (runningMode != controls.mode)
        {
            runningMode = controls.mode;
            applyAll();
        }
        for (int n = 0; n < numSamples; ++n)
        {
            if (--countdown <= 0)
            {
                countdown = controlInterval;
                moveKnobs();
            }
            power.setConductance (dark + moveTremolo());

            std::array<double, factor> steps;
            oversampler.up (samples[n], steps.data());
            double bus = 0.0, along = 0.0;
            for (auto& x : steps)
            {
                along += 1.0 / factor;
                const double wet = wetFrom + along * (wetTo - wetFrom);
                first.step ({ x, railE, railD }, a);
                second.step ({ a[thirdGrid], railD, railC }, b);
                power.step ({ b[masterWiper], wet, supply.first, supply.second, railC, bias }, p);
                bus += b[masterWiper];

                const double toC = (supply.second - railC) / railOhmsC, toD = (railC - railD) / railOhmsD, toE = (railC - railE) / railOhmsE;
                supply.step (p[plateAmps], p[screenAmps] + d[driverAmps] + toC, dt);
                railC += dt / railFarads * (toC - toD - toE - b[secondAmpsC] - p[inverterAmps] - loopAmps);
                railD += dt / railFarads * (toD - a[firstAmpsD] - b[secondAmpsD]);
                railE += dt / railFarads * (toE - a[firstAmpsE] - r[recoveryAmps]);
                x = p[speaker];
            }
            samples[n] = oversampler.down (steps.data());

            // The reverb at the host's rate: nothing in it is above 5 kHz
            driver.step ({ bus / factor, supply.second }, d);
            recovery.step ({ tankVolts * tank.process (d[coilVolts]), railE }, r);
            wetFrom = wetTo;
            wetTo = r[reverbTop];
        }

        if (! std::isfinite (p[speaker]))
        {
            reset();
            std::fill (samples, samples + numSamples, 0.0);
        }
    }

    /** Volts at rest, for tests, as the drawing has them. */
    struct Voltages
    {
        double supply, screens, railC, railD, railE, plate1, plate2, plate3, cathode3, plate4, follower, plate5, driverPlate, recoveryPlate,
               inverterPlateA, inverterPlateB, inverterCathode, powerAmps;
    };
    Voltages atRest (bool tubeRectifier = false) const noexcept
    {
        const auto& q = resting[tubeRectifier ? 1 : 0];
        return { q.supply.first, q.supply.second, q.railC, q.railD, q.railE, q.a[firstPlate], q.a[secondPlate], q.b[thirdPlate], q.b[thirdCathode],
                 q.b[fourthPlate], q.b[follower], q.p[fifthPlate], q.d[driverPlate], q.r[recoveryPlate], q.p[inverterA], q.p[inverterB],
                 q.p[inverterCathode], q.p[plateAmps] };
    }

    int worstIterations() const noexcept
    {
        return std::max ({ first.worstIterations(), second.worstIterations(), driver.worstIterations(), recovery.worstIterations(), power.worstIterations() });
    }
    int unsolvedSamples() const noexcept
    {
        return first.unsolvedSamples() + second.unsolvedSamples() + driver.unsolvedSamples() + recovery.unsolvedSamples() + power.unsolvedSamples();
    }

private:
    static constexpr int gnd = Netlist::ground;
    static constexpr double bias = -51.0;
    static constexpr double railOhmsC = 2.7e3, railOhmsD = 15e3, railOhmsE = 22e3, railFarads = 30e-6;
    static constexpr double loopAmps = 3.2e-3;          // the effects loop's two triodes, which aren't in the sound
    static constexpr double off = 1e10, on = 100.0;     // an optical switch, lit: assumed
    static constexpr double padGrid = 12e-12;           // the third stage's grid: little gain there, so little capacitance
    static constexpr double dark = 1e-9;
    // The tank's output for a volt across the driving coil's resistance: assumed, for a reverb about as loud
    // as the dry sound with Reverb a little past the middle
    static constexpr double tankVolts = 0.19;

    bool isRed() const noexcept      { return runningMode >= Controls::blues; }
    bool isHighGain() const noexcept { return runningMode == Controls::vintage || runningMode == Controls::modern; }

    // The first two stages, with Gain between. In: the jack, rails E and D
    enum { thirdGrid, firstPlate, secondPlate, firstAmpsE, firstAmpsD };
    Netlist buildFirst()
    {
        Netlist c;
        const int in = c.input(), railE1 = c.input(), railD1 = c.input();
        const int k1 = c.node(), p1 = c.node(), b1 = c.node(), x = c.node(), y = c.node(), pad = c.node(), wiper = c.node();
        c.triode (p1, in, k1, Tubes::ecc83);
        c.resistor (k1, gnd, 1.8e3);
        c.capacitor (k1, b1, 1e-6);
        bypass1 = c.resistor (b1, gnd, 47e3);
        c.resistor (railE1, p1, 220e3);
        c.capacitor (p1, x, 0.02e-6);
        c.resistor (x, gnd, 2.2e6);
        c.resistor (x, y, 2.2e6);
        c.capacitor (x, y, 120e-12);
        c.resistor (x, pad, 680e3);
        c.capacitor (x, pad, 0.002e-6);
        padSwitch = c.resistor (pad, y, off);

        gainPot = Pot::add (c, gnd, wiper, y, 250e3);
        c.capacitor (y, wiper, 0.001e-6);
        const int bright = c.node();
        c.capacitor (y, bright, 680e-12);
        brightSwitch = c.resistor (bright, wiper, off);

        const int g2 = c.node(), k2 = c.node(), p2 = c.node(), b2 = c.node(), z = c.node(), g3 = c.node();
        c.resistor (wiper, g2, 470e3);
        c.capacitor (g2, gnd, 20e-12);
        c.triode (p2, g2, k2, Tubes::ecc83);
        c.capacitor (g2, p2, Tubes::gridToPlate);
        c.resistor (k2, gnd, 1.8e3);
        c.capacitor (k2, b2, 1e-6);
        bypass2 = c.resistor (b2, gnd, 47e3);
        c.resistor (railD1, p2, 100e3);
        c.capacitor (p2, z, 0.02e-6);
        c.resistor (z, g3, 470e3);
        c.resistor (g3, gnd, 1e6);
        c.capacitor (g3, gnd, padGrid);

        c.output (g3);
        c.output (p1);
        c.output (p2);
        c.inputCurrent (1);
        c.inputCurrent (2);
        return c;
    }

    // The third stage, biased near its cutoff, the fourth and its follower, the tone controls and Master. In: the
    // third's grid, rails D and C
    enum { masterWiper, thirdPlate, thirdCathode, fourthPlate, follower, secondAmpsD, secondAmpsC };
    Netlist buildSecond()
    {
        Netlist c;
        const int g3 = c.input(), railD1 = c.input(), railC1 = c.input();
        const int k3 = c.node(), p3 = c.node(), x = c.node(), g4 = c.node(), k4 = c.node(), b4 = c.node(), p4 = c.node(), out = c.node();
        c.triode (p3, g3, k3, Tubes::ecc83);
        c.resistor (k3, gnd, 39e3);
        c.resistor (railD1, p3, 100e3);
        c.capacitor (railD1, p3, 0.001e-6);
        c.capacitor (p3, x, 0.02e-6);
        c.resistor (x, gnd, 330e3);
        c.resistor (x, g4, 220e3);
        c.triode (p4, g4, k4, Tubes::ecc83);
        c.capacitor (g4, p4, Tubes::gridToPlate);
        c.resistor (k4, gnd, 1.8e3);
        c.capacitor (k4, b4, 1e-6);
        bypass4 = c.resistor (b4, gnd, 47e3);
        c.resistor (railC1, p4, 220e3);
        c.triode (railC1, p4, out, Tubes::ecc83);
        c.resistor (out, gnd, 100e3);

        const int slope = c.node(), top = c.node(), top2 = c.node(), wiper = c.node(), low = c.node(), mid = c.node(), middle = c.node();
        c.capacitor (out, top, 500e-12);
        c.capacitor (out, top2, 180e-12);
        trebleSwitch = c.resistor (top2, top, off);
        treblePot = Pot::add (c, low, wiper, top, 250e3);
        c.resistor (out, slope, 47e3);
        c.capacitor (slope, low, 0.02e-6);
        bassResistor = c.resistor (low, mid, 1e6);
        middlePot = Pot::add (c, gnd, middle, mid, 25e3);
        c.capacitor (slope, middle, 0.02e-6);

        const int bus = c.node(), s1 = c.node(), s2 = c.node(), v = c.node();
        masterPot = Pot::add (c, gnd, bus, wiper, 1e6);
        masterBypass = c.resistor (wiper, bus, off);
        c.resistor (wiper, s1, 22e3);
        c.capacitor (s1, s2, 0.003e-6);
        shunt = c.resistor (s2, gnd, 10e3);
        // What it feeds: the reverb, and the next stage
        c.resistor (bus, gnd, 1e6 + 220e3);
        c.resistor (bus, v, 470e3 + 180e3);
        c.capacitor (v, gnd, 250e-12);
        c.resistor (bus, gnd, 3.3e6);

        c.output (bus);
        c.output (p3);
        c.output (k3);
        c.output (p4);
        c.output (out);
        c.inputCurrent (1);
        c.inputCurrent (2);
        return c;
    }

    // The reverb's driver and its transformer into the tank's coil (both assumed, as American85's). In: Master's
    // wiper and the supply. The coil's force goes with its current: the volts across its resistance
    enum { coilVolts, driverPlate, driverAmps };
    Netlist buildDriver()
    {
        Netlist c;
        const int in = c.input(), ht = c.input();
        const int g = c.node(), v = c.node(), k = c.node(), pl = c.node(), low = c.node(), out = c.node(), coil = c.node();
        c.resistor (in, g, 1e6);
        c.resistor (in, v, 470e3);
        c.capacitor (v, g, 250e-12);
        c.resistor (g, gnd, 220e3);
        c.triode (pl, g, k, Tubes::ecc83);
        c.capacitor (pl, k, 0.001e-6);
        c.resistor (k, gnd, 2.2e3);
        c.capacitor (k, gnd, 3.3e-6);
        constexpr double ratio = 25e3 / 8.0;
        c.resistor (ht, low, 22e3);
        c.winding (low, pl, out, std::sqrt (ratio));
        c.inductor (out, gnd, 15.0 / ratio);
        c.inductor (out, coil, 1.27e-3);
        c.resistor (coil, gnd, 0.81);

        c.output (coil);
        c.output (pl);
        c.inputCurrent (1);
        return c;
    }

    // The reverb's recovery stage and Reverb, whose wiper is on the stage. In: the tank and rail E
    enum { reverbTop, recoveryPlate, recoveryAmps };
    Netlist buildRecovery()
    {
        Netlist c;
        const int g = c.input(), rail = c.input();
        const int k = c.node(), pl = c.node(), wiper = c.node(), top = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.resistor (k, gnd, 1.5e3);
        c.resistor (rail, pl, 100e3);
        c.capacitor (pl, wiper, 0.005e-6);
        c.capacitor (wiper, gnd, 0.002e-6);
        reverbPot = Pot::add (c, gnd, wiper, top, 100e3);
        reverbLoad = c.resistor (top, gnd, 120e3 + 75e3);

        c.output (top);
        c.output (pl);
        c.inputCurrent (1);
        return c;
    }

    // The stage after Master, the tremolo's cell, the phase inverter, power tubes, output transformer and feedback.
    // In: Master's wiper, the reverb, the supply either side of the choke, rail C and the bias
    enum { speaker, plateAmps, screenAmps, inverterAmps, fifthPlate, inverterA, inverterB, inverterCathode };
    Netlist buildPower()
    {
        Netlist c;
        const int bus = c.input(), wet = c.input(), ht = c.input(), screens = c.input(), rail = c.input(), biasNode = c.input();
        const int g5 = c.node(), v = c.node(), k5 = c.node(), p5 = c.node(), g1 = c.node(), lit = c.node();
        c.resistor (bus, g5, 3.3e6);
        c.capacitor (bus, v, 20e-12);
        sparkleSwitch = c.resistor (v, g5, off);
        c.resistor (g5, gnd, 100e3);
        reverbMix = c.resistor (wet, g5, 120e3);
        otherReverb = c.resistor (g5, gnd, 320e3);
        c.triode (p5, g5, k5, Tubes::ecc83);
        c.capacitor (g5, p5, Tubes::gridToPlate);
        c.resistor (k5, gnd, 2.2e3);
        c.capacitor (k5, gnd, 15e-6);
        c.resistor (rail, p5, 120e3);
        c.capacitor (p5, g1, 1.0 / (1.0 / 0.047e-6 + 1.0 / 0.02e-6));
        c.capacitor (g1, lit, 0.1e-6);
        c.conductance (lit, gnd);

        const int g2 = c.node(), k = c.node(), tail = c.node(), fb = c.node(), p1 = c.node(), p2 = c.node(), out = c.node(), back = c.node(), pres = c.node();
        c.resistor (g1, tail, 1e6);
        c.resistor (g2, tail, 1e6);
        c.triode (p1, g1, k, Tubes::ecc83);
        c.triode (p2, g2, k, Tubes::ecc83);
        c.resistor (k, tail, 470.0);
        c.resistor (tail, fb, 10e3);
        c.resistor (fb, gnd, 4.7e3);
        c.capacitor (fb, g2, 0.1e-6);
        c.capacitor (out, back, 0.1e-6);
        feedbackResistor = c.resistor (back, fb, 47e3);
        c.capacitor (fb, pres, 0.1e-6);
        presenceResistor = c.resistor (pres, gnd, 25e3);
        c.resistor (rail, p1, 82e3);
        c.capacitor (rail, p1, 120e-12);
        c.resistor (rail, p2, 90e3);
        c.capacitor (rail, p2, 120e-12);
        c.capacitor (p1, p2, 75e-12);

        const int plateA = c.node(), plateB = c.node();
        for (int side = 0; side < 2; ++side)   // each pair of tubes as one
        {
            const int x = c.node(), grid = c.node(), screen = c.node();
            c.capacitor (side == 0 ? p1 : p2, x, 0.047e-6);
            c.resistor (x, biasNode, 220e3);
            c.resistor (x, grid, 0.5 * 1.5e3);
            c.capacitor (grid, gnd, 40e-12);
            c.resistor (screens, screen, 0.5 * 1e3);
            c.pentode (side == 0 ? plateA : plateB, screen, grid, gnd, Tubes::sixL6GC, 2.0);
        }
        // Assumed: 2k plate to plate, and the rest as American85's at twice the load
        OutputTransformer { 2000.0, 8.0, 11.4, 0.65e-3, 0.3, 12.0, 600e-12, 0.184 }.add (c, plateA, plateB, ht, out);
        load.add (c, out);

        c.output (out);
        c.inputCurrent (2);
        c.inputCurrent (3);
        c.inputCurrent (4);
        c.output (p5);
        c.output (p1);
        c.output (p2);
        c.output (k);
        return c;
    }

    /** Where it all rests, with one rectifier or the other. */
    void findRest (int rectifier)
    {
        // The first capacitor's volts with nothing played, and how they fall with the current: from a simulation of
        // the drawing's 350-0-350 V winding into it, 32 ohms a side for the drawing's 460 V with the silicon
        // rectifier, and the data sheet's 44 V at 225 mA for each plate of the two 5U4GBs
        const double idleVolts = rectifier == 0 ? 460.0 : 412.0;
        supply = { rectifier == 0 ? 120.0 : 220.0, 110e-6, 4.0, 150.0, 30e-6 };
        supply.settle (idleVolts, 0.12, 0.03);
        railC = 422.0;
        railD = 406.0;
        railE = 380.0;
        for (int round = 0; round < 80; ++round)
        {
            const bool fresh = round == 0;
            a = first.settle ({ 0.0, railE, railD }, fresh);
            b = second.settle ({ 0.0, railD, railC }, fresh);
            d = driver.settle ({ 0.0, supply.second }, fresh);
            r = recovery.settle ({ 0.0, railE }, fresh);
            p = power.settle ({ 0.0, 0.0, supply.first, supply.second, railC, bias }, fresh);
            const double dAmps = a[firstAmpsD] + b[secondAmpsD], eAmps = a[firstAmpsE] + r[recoveryAmps];
            const double cAmps = dAmps + eAmps + b[secondAmpsC] + p[inverterAmps] + loopAmps;
            const double before = supply.second + railC + railD + railE;
            supply.settle (idleVolts, p[plateAmps], p[screenAmps] + d[driverAmps] + cAmps);
            railC = 0.5 * (railC + supply.second - railOhmsC * cAmps);
            railD = 0.5 * (railD + railC - railOhmsD * dAmps);
            railE = 0.5 * (railE + railC - railOhmsE * eAmps);
            if (round > 8 && std::abs (supply.second + railC + railD + railE - before) < 1e-7)
                break;
        }
        resting[(size_t) rectifier] = { first.getState(), second.getState(), driver.getState(), recovery.getState(), power.getState(),
                                        supply, railC, railD, railE, a, b, d, r, p };
    }

    //==============================================================================
    enum { gainKnob, trebleKnob, middleKnob, bassKnob, presenceKnob, masterKnob, reverbKnob };

    /** An audio pot's law: the share of its track below the wiper, with this much midway. */
    static double audioTrack (double turn, double midway) noexcept
    {
        const double root = (1.0 - midway) / midway;   // the law's whole span is this squared
        return (std::pow (root, 2.0 * turn) - 1.0) / (root * root - 1.0);
    }
    static constexpr double gainMidway = 0.05;         // the maker's part has 5% there
    static constexpr double usualMidway = 0.10;        // Bass. Treble and Middle are even
    static constexpr double masterMidway = 0.20;       // the red one's part. The orange one's law isn't known: taken as the same

    /** The red Presence's and Depth's part has the law the other way round, 10% midway: the share of its track above
        the wiper. */
    static double reverseTrack (double turn) noexcept { return audioTrack (1.0 - turn, usualMidway); }

    void applyFirst (int overSamples = 0) noexcept
    {
        const double cathode = isHighGain() ? on : 47e3;
        first.setResistance (bypass1, cathode);
        first.setResistance (bypass2, cathode);
        first.setResistance (padSwitch, runningMode == Controls::clean ? off : on);
        first.setResistance (brightSwitch, isRed() ? off : 1.0);
        gainPot.set (first, audioTrack (knobs[gainKnob].now, gainMidway));
        first.build (overSamples);
    }
    void applySecond (int overSamples = 0) noexcept
    {
        second.setResistance (bypass4, isHighGain() ? on : 47e3);
        second.setResistance (trebleSwitch, isRed() ? 1.0 : off);
        second.setResistance (masterBypass, isHighGain() ? off : 82e3);
        second.setResistance (shunt, runningMode == Controls::modern ? 100e3 * (1.0 - reverseTrack (knobs[presenceKnob].now))
                                     : runningMode == Controls::blues ? 1.0 : 10e3);
        treblePot.set (second, knobs[trebleKnob].now);
        middlePot.set (second, knobs[middleKnob].now);
        second.setResistance (bassResistor, 1e6 * audioTrack (knobs[bassKnob].now, usualMidway));
        masterPot.set (second, audioTrack (knobs[masterKnob].now, masterMidway));
        second.build (overSamples);
    }
    void applyPower (int overSamples = 0) noexcept
    {
        power.setResistance (sparkleSwitch, runningMode == Controls::clean ? on : off);
        power.setResistance (reverbMix, isRed() ? 220e3 : 120e3);
        power.setResistance (otherReverb, isRed() ? 220e3 : 320e3);
        power.setResistance (feedbackResistor, runningMode == Controls::modern ? off : isHighGain() ? 47e3 : 23.5e3);
        // Blues has the red Presence here. In Modern the orange one still is, with nothing fed back to it: at its middle
        const double turn = runningMode == Controls::modern ? 0.5 : knobs[presenceKnob].now;
        power.setResistance (presenceResistor, runningMode == Controls::blues ? 100e3 * reverseTrack (turn) : 25e3 * (1.0 - turn));
        power.build (overSamples);
    }
    void applyReverb (int overSamples = 0) noexcept
    {
        reverbPot.set (recovery, knobs[reverbKnob].now);
        recovery.setResistance (reverbLoad, (isRed() ? 220e3 : 120e3) + 75e3);
        recovery.build (overSamples);
    }
    void applyAll() noexcept
    {
        applyFirst();
        applySecond();
        applyPower();
        applyReverb();
    }

    void moveKnobs() noexcept
    {
        std::array<bool, 7> moved;
        for (size_t k = 0; k < knobs.size(); ++k)
            moved[k] = knobs[k].glide (knobAmount);
        constexpr int overSamples = factor * controlInterval;
        const bool modern = runningMode == Controls::modern;
        if (moved[gainKnob])
            applyFirst (overSamples);
        if (moved[trebleKnob] || moved[middleKnob] || moved[bassKnob] || moved[masterKnob] || (moved[presenceKnob] && modern))
            applySecond (overSamples);
        if (moved[presenceKnob] && ! modern)
            applyPower (overSamples);
        if (moved[reverbKnob])
            applyReverb (controlInterval);   // at the host's rate
    }

    //==============================================================================
    static std::pair<double, double> tremoloTimes (double speed) noexcept
    {
        const double pot = 22e3 + 100e3 * (1.0 - std::clamp (speed, 0.0, 1.0));
        return { 0.6931 * 3.3e-6 * (10e3 + pot), 0.6931 * 3.3e-6 * pot };
    }

    /** One host sample of the tremolo: the 555's square wave, through Depth, into a lamp with 100 uF across it, which
        rounds it off, and the cell it shines on. Returns the cell's conductance. */
    double moveTremolo() noexcept
    {
        const double seconds = 1.0 / sampleRate;
        double drive = 0.0;
        if (controls.tremolo)
        {
            const auto [high, low] = tremoloTimes (controls.speed);
            tremoloAt += seconds;
            if (tremoloAt >= high + low)
                tremoloAt -= std::floor (tremoloAt / (high + low)) * (high + low);
            if (tremoloAt >= high)   // the lamp is from the supply to the 555's output
                drive = 10.0 / (10e3 + 100e3 * reverseTrack (std::clamp (controls.depth, 0.0, 1.0)));
        }
        else
        {
            tremoloAt = 0.0;
        }
        // The lamp's current is the exponential of its voltage, so it changes in proportion to itself
        constexpr double slopeVolts = 0.05, farads = 100e-6;
        ledAmps = std::clamp (ledAmps + seconds * ledAmps * (drive - ledAmps) / (slopeVolts * farads), leastLedAmps, 2e-3);
        // The cell: 5k at 1 mA, faster to light than to darken. Assumed
        const double target = ledAmps <= leastLedAmps ? 0.0 : ledAmps / (1e-3 * 5e3);
        cell += (target - cell) * std::min (1.0, seconds / (target > cell ? 0.004 : 0.02));
        return cell;
    }

    static constexpr double leastLedAmps = 1e-7;

    Controls controls;
    std::array<Knob, 7> knobs;
    double sampleRate = 48000.0, dt = 1.0, knobAmount = 1.0;
    int countdown = 0, runningMode = Controls::vintage;

    Pot gainPot, treblePot, middlePot, masterPot, reverbPot;
    int bypass1 = 0, bypass2 = 0, bypass4 = 0, padSwitch = 0, brightSwitch = 0, trebleSwitch = 0, bassResistor = 0, masterBypass = 0, shunt = 0,
        reverbLoad = 0, sparkleSwitch = 0, reverbMix = 0, otherReverb = 0, feedbackResistor = 0, presenceResistor = 0;

    using FirstCircuit = Solver<11, 4, 3, 5>;
    using SecondCircuit = Solver<10, 6, 3, 7>;
    using DriverCircuit = Solver<5, 2, 2, 3>;
    using RecoveryCircuit = Solver<2, 2, 2, 3>;
    using PowerCircuit = Solver<24, 14, 6, 8>;
    FirstCircuit first;
    SecondCircuit second;
    DriverCircuit driver;
    RecoveryCircuit recovery;
    PowerCircuit power;
    ReverbDsp::SpringTank tank;
    Supply supply { 120.0, 110e-6, 4.0, 150.0, 30e-6 };

    typename FirstCircuit::Outputs a {};
    typename SecondCircuit::Outputs b {};
    typename DriverCircuit::Outputs d {};
    typename RecoveryCircuit::Outputs r {};
    typename PowerCircuit::Outputs p {};
    double railC = 422.0, railD = 406.0, railE = 380.0, wetFrom = 0.0, wetTo = 0.0;
    double ledAmps = leastLedAmps, cell = 0.0, tremoloAt = 0.0;

    struct Resting
    {
        typename FirstCircuit::State first {};
        typename SecondCircuit::State second {};
        typename DriverCircuit::State driver {};
        typename RecoveryCircuit::State recovery {};
        typename PowerCircuit::State power {};
        Supply supply { 120.0, 110e-6, 4.0, 150.0, 30e-6 };
        double railC = 0.0, railD = 0.0, railE = 0.0;
        typename FirstCircuit::Outputs a {};
        typename SecondCircuit::Outputs b {};
        typename DriverCircuit::Outputs d {};
        typename RecoveryCircuit::Outputs r {};
        typename PowerCircuit::Outputs p {};
    };
    std::array<Resting, 2> resting;
    SaturationDsp::Oversampler<factor> oversampler;
};
} // namespace ComboDsp
