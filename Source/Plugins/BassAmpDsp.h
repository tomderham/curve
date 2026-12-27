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
    The Bass Amp node's amp, modeled as its circuit from the maker's drawings, in volts, with ComboDsp's
    solver and parts: a 300 W American all-tube bass head, in its 1990s form.

    - Two 12AX7 stages with Gain and the Ultra Low filter between them, and Ultra High round the second's cathode.
    - Bass and Treble, then a third stage with a tapped coil and five capacitors: Middle moves the resonance they
      make between the stage's cathode, where it lifts the middle, and its output, where it cuts it.
    - Master, a cathode follower, and two diodes that hold the power amp's input to about 0.6 V either way.
    - The power amp: a gain stage, a split load phase inverter, two 12AU7 drivers with a cathode follower each,
      and six 6550s with fixed bias. Its feedback comes from the speakers, to the first stage's cathode.

    The circuit is cut at Master's wiper, which hardly notices the follower, and at the power amp's first grid,
    which the diodes keep from being driven positive. All of the power amp, the output transformer, the speakers'
    impedance and the feedback are one circuit, with no delay in the loop.

    The output transformer's turns come from the signal voltages on the drawing, and the 6550's law from its data
    sheet (General Electric, 1972). What the drawings don't give is assumed, and marked so here: the rest of the
    transformer, the supplies' regulation and the coil's resistance.

    The output is the voltage at the speakers, so a speaker cabinet has to follow. No allocation after
    prepare().
*/
namespace ComboDsp
{
namespace Tubes
{
    // Fitted to its plate, screen and transfer curves. The grid's current isn't in them: taken as the 6L6GC's
    inline const ComboCircuit::Pentode beam6550 { { 1.2219e-3, 8.2515, 147.92, 0.19797, 1.6359, 0.95, 12.534, 89.655, 4.6953, 0.9, 1.25e-3, 1.05, 6.0 } };
}

/** The bass amp's controls, 0 to 1. */
struct American300Controls
{
    static constexpr int numFrequencies = 5;                // 220, 450 and 800 Hz, 1.6 and 3 kHz
    double gain = 0.4, bass = 0.5, middle = 0.5, treble = 0.5, master = 0.4;
    int frequency = 2;                                      // Middle's
    bool ultraLow = false, ultraHigh = false;
    enum Input { normal, bright, low };
    int input = normal;                                     // the jack: low is the -15 dB one
    bool clamp = true;                                      // the diodes, which the first amps were without
};

template <int factor>
class American300
{
public:
    using Controls = American300Controls;
    static constexpr double ratedPeakVolts = 49.0;      // 300 W into 4 ohms

    /** A closed cabinet of eight 10-inch speakers, 4 ohms in all, as usually played with this amp: from the data
        sheet of a speaker made for it (32 ohms, 27.5 of it the coil's, 52 Hz, Q 0.68, 2.34 cubic feet), in an
        estimated cubic foot each. How far the coils stray from an inductance, and the Q of 6 that the box leaves the
        cones, are assumed. Set before prepare(). */
    Speakers load { 3.44, 0.130e-3, 2.88, 0.302e-3, 94.0, 6.0, 16.8, 30.0 };

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const double fast = factor * sampleRate;
        dt = 1.0 / fast;
        knobAmount = 1.0 - std::exp (-controlInterval / (knobSeconds * sampleRate));

        preamp.prepare (buildPreamp(), fast);
        line.prepare (buildLine(), fast);
        power.prepare (buildPower(), fast);
        findRest();
        reset();
    }

    void setControls (const Controls& c) noexcept
    {
        const double targets[] { c.gain, c.bass, c.middle, c.treble, c.master };
        for (size_t k = 0; k < knobs.size(); ++k)
            knobs[k].target = std::clamp (targets[k], 0.0, 1.0);
        controls = c;
    }

    void reset() noexcept
    {
        for (auto& k : knobs)
            k.now = k.target;
        preamp.setState (resting.preamp);
        line.setState (resting.line);
        power.setState (resting.power);
        rails = resting.rails;
        a = resting.a; b = resting.b; p = resting.p;
        oversampler.reset();
        countdown = 0;
        running = controls;
        applyPreamp();
        applyClamp();
    }

    /** A switch changes at once, so the caller fades around it. */
    void process (double* samples, int numSamples) noexcept
    {
        if (running.input != controls.input || running.frequency != controls.frequency || running.ultraLow != controls.ultraLow || running.ultraHigh != controls.ultraHigh)
        {
            running = controls;
            applyPreamp();
        }
        if (running.clamp != controls.clamp)
        {
            running.clamp = controls.clamp;
            applyClamp();
        }
        // The -15 dB jack's 100k and 22k; the 0 dB one has them side by side, the same source for the grid
        const double jack = running.input == Controls::low ? 22.0 / 122.0 : 1.0;

        for (int n = 0; n < numSamples; ++n)
        {
            if (--countdown <= 0)
            {
                countdown = controlInterval;
                moveKnobs();
            }
            std::array<double, factor> steps;
            oversampler.up (jack * samples[n], steps.data());
            for (auto& x : steps)
            {
                preamp.step ({ x, rails.preamp }, a);
                line.step ({ a[masterWiper], rails.preamp }, b);
                power.step ({ b[powerGrid], rails.plates, rails.screens, rails.drivers, rails.inverter, bias, negative }, p);
                rails.step (p, a[preampAmps] + b[lineAmps], dt);
                x = p[speaker];
            }
            samples[n] = oversampler.down (steps.data());
        }

        if (! std::isfinite (p[speaker]))
        {
            reset();
            std::fill (samples, samples + numSamples, 0.0);
        }
    }

    /** Volts at rest, for tests, as the drawings have them. */
    struct Voltages
    {
        double plates, screens, drivers, middleRail, inverterRail, preampRail, plate1, plate2, plate3, follower,
               powerPlate1, inverterPlate, driverPlateA, driverPlateB, gridsA, gridsB, tubeAmps, bias;
    };
    Voltages atRest() const noexcept
    {
        const auto& q = resting;
        return { q.rails.plates, q.rails.screens, q.rails.drivers, q.rails.middle, q.rails.inverter, q.rails.preamp, q.a[firstPlate], q.a[secondPlate],
                 q.a[thirdPlate], q.b[followerCathode], q.p[inputPlate], q.p[inverterPlate], q.p[driverPlateA], q.p[driverPlateB], q.p[gridsA], q.p[gridsB],
                 q.p[cathodeA] / tubeCathodeOhms, bias };
    }

    /** Volts along the way as it plays, for tests: after the last sample. */
    struct Signals { double plate1, plate2, plate3, preampOut, inverterGridSide, driverGrid, powerGrids, plateA, plateB; };
    Signals now() const noexcept
    {
        return { a[firstPlate], a[secondPlate], a[thirdPlate], b[powerGrid], p[inputPlate], p[inverterPlate], p[gridsA], p[platesA], p[platesB] };
    }

    int worstIterations() const noexcept { return std::max ({ preamp.worstIterations(), line.worstIterations(), power.worstIterations() }); }
    int unsolvedSamples() const noexcept { return preamp.unsolvedSamples() + line.unsolvedSamples() + power.unsolvedSamples(); }

private:
    static constexpr int gnd = Netlist::ground;
    static constexpr double off = 1e10, on = 1.0;               // a switch
    static constexpr double noFarads = 1e-15;
    static constexpr double negative = -180.0;
    static constexpr double tubeCathodeOhms = 10.0;             // each 6550's
    static constexpr double tubeIdleAmps = 0.024;               // which the bias is set for: 0.24 V across that

    // The preamp, to Master. In: the jack, the preamp's rail
    enum { masterWiper, firstPlate, secondPlate, thirdPlate, preampAmps };
    Netlist buildPreamp()
    {
        Netlist c;
        const int in = c.input(), rail = c.input();
        const int g1 = c.node(), k1 = c.node(), p1 = c.node(), rail1 = c.node(), out1 = c.node();
        jackSeries = c.resistor (in, g1, on);
        jackLift = c.capacitor (in, g1, noFarads);
        jackLoad = c.resistor (g1, gnd, off);
        c.resistor (g1, gnd, 3.3e6);
        c.triode (p1, g1, k1, Tubes::ecc83);
        c.capacitor (g1, p1, Tubes::gridToPlate);
        c.resistor (k1, gnd, 1.5e3);
        c.capacitor (k1, gnd, 22e-6);
        c.resistor (rail, rail1, 4.7e3);
        c.capacitor (rail1, gnd, 10e-6);
        c.resistor (rail1, p1, 100e3);
        c.capacitor (p1, out1, 0.1e-6);
        c.capacitor (out1, gnd, 56e-12);

        // Ultra Low out: 220k into 330k, on to Gain. In: 220k into 4.7 nF and another 220k on, with the highs past them
        const int n = c.node(), top = c.node(), high = c.node(), high2 = c.node(), low = c.node(), wiper = c.node();
        c.resistor (out1, n, 220e3);
        c.resistor (n, top, 220e3);
        lowOut = c.resistor (n, top, on);
        lowOutLoad = c.resistor (n, gnd, 330e3);
        c.capacitor (n, low, 0.0047e-6);
        c.resistor (low, gnd, 3.3e6);
        lowIn = c.resistor (low, gnd, off);
        c.resistor (out1, high, 100e3);
        c.capacitor (high, high2, 470e-12);
        c.resistor (high2, gnd, 3.3e6);
        lowInHighs = c.resistor (high2, top, off);
        gainPot = Pot::add (c, gnd, wiper, top, 1e6);

        const int g2 = c.node(), k2 = c.node(), tail2 = c.node(), p2 = c.node(), up = c.node(), t = c.node();
        c.capacitor (wiper, g2, 0.1e-6);
        c.resistor (g2, tail2, 1e6);
        c.triode (p2, g2, k2, Tubes::ecc83);
        c.capacitor (g2, p2, Tubes::gridToPlate);
        c.resistor (k2, tail2, 1.5e3);
        c.resistor (tail2, gnd, 1.5e3);
        c.capacitor (k2, up, 0.033e-6);
        c.resistor (up, gnd, 100e3);
        highIn = c.resistor (up, gnd, off);
        c.resistor (rail, p2, 100e3);
        c.capacitor (p2, t, 0.1e-6);

        const int bassTop = c.node(), bassWiper = c.node(), bassLow = c.node(), trebleTop = c.node(), trebleWiper = c.node(), trebleLow = c.node();
        c.resistor (t, bassTop, 220e3);
        bassPot = Pot::add (c, bassLow, bassWiper, bassTop, 1e6);
        c.capacitor (bassTop, bassWiper, 0.001e-6);
        c.capacitor (bassWiper, bassLow, 0.01e-6);
        c.resistor (bassLow, gnd, 22e3);
        c.capacitor (t, trebleTop, 470e-12);
        treblePot = Pot::add (c, trebleLow, trebleWiper, trebleTop, 1e6);
        c.capacitor (trebleLow, gnd, 0.0047e-6);
        c.resistor (bassWiper, trebleWiper, 100e3);

        const int x = c.node(), g3 = c.node(), k3 = c.node(), tail3 = c.node(), p3 = c.node(), y = c.node(), bus = c.node();
        c.resistor (trebleWiper, x, 100e3);
        c.capacitor (x, g3, 0.1e-6);
        c.resistor (g3, tail3, 470e3);
        c.triode (p3, g3, k3, Tubes::ecc83);
        c.capacitor (g3, p3, Tubes::gridToPlate);
        c.resistor (k3, tail3, 1.5e3);
        c.resistor (tail3, gnd, 2.2e3);
        c.resistor (rail, p3, 100e3);
        c.capacitor (p3, y, 0.1e-6);
        c.resistor (y, bus, 100e3);
        c.resistor (bus, gnd, 8.2e3);

        // Middle, from the output's end to the cathode's, its wiper on the coil
        const int cut = c.node(), lift = c.node(), m = c.node(), coil = c.node(), end = c.node();
        c.resistor (bus, cut, 470.0);
        c.capacitor (k3, lift, 10e-6);
        middlePot = Pot::add (c, cut, m, lift, 50e3);
        coilResistor = c.resistor (m, coil, 45.0);
        coilInductor = c.inductor (coil, end, 0.3);
        coilCapacitor = c.capacitor (end, gnd, 0.1e-6);
        c.resistor (end, gnd, 470e3);

        const int out = c.node();
        masterPot = Pot::add (c, gnd, out, bus, 50e3);

        c.output (out);
        c.output (p1);
        c.output (p2);
        c.output (p3);
        c.inputCurrent (1);
        return c;
    }

    // The cathode follower and the diodes. In: Master's wiper, the preamp's rail
    enum { powerGrid, followerCathode, lineAmps };
    Netlist buildLine()
    {
        Netlist c;
        const int in = c.input(), rail = c.input();
        const int g = c.node(), k = c.node(), tail = c.node(), out = c.node(), grid = c.node(), d = c.node();
        c.capacitor (in, g, 0.1e-6);
        c.resistor (g, tail, 220e3);
        c.triode (rail, g, k, Tubes::ecc83);
        c.resistor (k, tail, 4.7e3);
        c.resistor (tail, gnd, 220e3);
        c.capacitor (k, out, 0.1e-6);
        c.resistor (out, gnd, 1e6);
        c.resistor (out, grid, 1e3);
        c.resistor (grid, gnd, 470e3);
        clampSwitch = c.resistor (grid, d, on);
        c.diodePair (d, gnd);

        c.output (grid);
        c.output (k);
        c.inputCurrent (1);
        return c;
    }

    // The power amp. In: its grid, the plates', screens', drivers' and inverter's rails, the bias and the negative rail
    enum { speaker, plateAmps, screenAmps, driverAmps, inverterAmps, inputPlate, inverterPlate, driverPlateA, driverPlateB, gridsA, gridsB, cathodeA, platesA, platesB };
    Netlist buildPower()
    {
        Netlist c;
        const int g = c.input(), ht = c.input(), screens = c.input(), rail = c.input(), rail1 = c.input(), biasNode = c.input(), minus = c.input();
        const int k1 = c.node(), fb = c.node(), p1 = c.node(), g2 = c.node(), k2 = c.node(), tail = c.node(), p2 = c.node(), out = c.node();
        c.triodeWithoutGridCurrent (p1, g, k1, Tubes::ecc83);
        c.resistor (k1, fb, 1e3);
        c.resistor (fb, gnd, 220.0);
        c.resistor (fb, out, 68e3);
        c.capacitor (fb, out, 100e-12);
        c.resistor (rail1, p1, 100e3);
        c.capacitor (p1, g2, 0.1e-6);
        c.resistor (g2, tail, 1e6);
        c.triode (p2, g2, k2, Tubes::ecc83);
        c.capacitor (g2, p2, 50e-12);
        c.resistor (k2, tail, 820.0);
        c.resistor (tail, gnd, 68e3);
        c.resistor (rail1, p2, 68e3);

        const int plateA = c.node(), plateB = c.node();
        std::array<int, 2> driverPlates {}, drives {}, cathodes {};
        for (size_t side = 0; side < 2; ++side)   // each three tubes as one. A is the inverter's plate's
        {
            const int dg = c.node(), dk = c.node(), dp = c.node(), v = c.node(), fg = c.node(), drive = c.node();
            c.capacitor (side == 0 ? p2 : k2, dg, 0.1e-6);
            c.resistor (dg, gnd, 470e3);
            c.triode (dp, dg, dk, Tubes::ecc82);
            c.resistor (dk, gnd, 1.8e3);
            c.resistor (rail, dp, 47e3);
            c.capacitor (dp, v, 0.047e-6);
            c.resistor (v, biasNode, 150e3 + 55e3);     // and the bias trimmer's own resistance
            c.resistor (v, fg, 150e3);
            c.triodeWithoutGridCurrent (screens, fg, drive, Tubes::ecc82);
            c.resistor (drive, minus, 47e3);

            const int grid = c.node(), screen = c.node(), cathode = c.node();
            c.resistor (drive, grid, 47e3 / 3.0);
            c.capacitor (grid, gnd, 3.0 * 25e-12);      // the data sheet's 15 pF, and 0.8 to the plate, by the gain
            c.resistor (screens, screen, 220.0 / 3.0);
            c.resistor (cathode, gnd, tubeCathodeOhms / 3.0);
            c.pentode (side == 0 ? plateA : plateB, screen, grid, cathode, Tubes::beam6550, 3.0);
            driverPlates[side] = dp;
            drives[side] = drive;
            cathodes[side] = cathode;
        }
        // 1845 ohms plate to plate into 4: the drawing's 372 V at each side's plates for 300 W. The rest is assumed,
        // for its size, and as much flux as 300 W at 30 Hz takes. With 1 nF rather than 3 across it, the feedback
        // breaks into a tone above 80 kHz as the tubes near clipping; from 2 to 5 it doesn't
        OutputTransformer { 1845.0, 4.0, 10.0, 0.5e-3, 0.08, 20.0, 3000e-12, 0.26 }.add (c, plateA, plateB, ht, out);
        load.add (c, out);

        c.output (out);
        c.inputCurrent (1);
        c.inputCurrent (2);
        c.inputCurrent (3);
        c.inputCurrent (4);
        c.output (p1);
        c.output (p2);
        c.output (driverPlates[0]);
        c.output (driverPlates[1]);
        c.output (drives[0]);
        c.output (drives[1]);
        c.output (cathodes[0]);
        c.output (plateA);
        c.output (plateB);
        return c;
    }

    using PreampCircuit = Solver<22, 6, 2, 5>;
    using LineCircuit = Solver<2, 3, 2, 3>;
    using PowerCircuit = Solver<18, 16, 7, 14>;

    /** The high voltages and their capacitors. */
    struct Rails
    {
        // The rectifiers' and windings' resistance, for a supply that gives about a tenth at full power: assumed
        static constexpr double platesOhms = 80.0, screensOhms = 150.0;
        double openPlates = 0.0, openScreens = 0.0;
        // Two rails rest where the drawing has them, which takes more current than the tubes and resistors on it: the
        // rest is taken as steady
        double middleRest = 0.0, preampRest = 0.0;
        double plates = 660.0, middle = 470.0, preamp = 343.0, inverter = 345.0, screens = 380.0, drivers = 365.0;

        void step (const typename PowerCircuit::Outputs& y, double preampLoad, double seconds) noexcept
        {
            const double toMiddle = (plates - middle) / 15e3, toPreamp = (middle - preamp) / 18e3, toInverter = (middle - inverter) / 47e3;
            const double toDrivers = (screens - drivers) / 2.2e3;
            plates += seconds / 50e-6 * (std::max (0.0, openPlates - plates) / platesOhms - y[plateAmps] - toMiddle - plates / 300e3);
            middle += seconds / 23.5e-6 * (toMiddle - toPreamp - toInverter - middleRest);
            preamp += seconds / 47e-6 * (toPreamp - preampLoad - preampRest);
            inverter += seconds / 100e-6 * (toInverter - y[inverterAmps]);
            screens += seconds / 47e-6 * (std::max (0.0, openScreens - screens) / screensOhms - y[screenAmps] - toDrivers);
            drivers += seconds / 47e-6 * (toDrivers - y[driverAmps]);
        }

        /** Where they rest: the inverter's and drivers' from their currents, the others as the drawing has them. */
        void settle (const typename PowerCircuit::Outputs& y, double preampLoad) noexcept
        {
            preampRest = (middle - preamp) / 18e3 - preampLoad;
            middleRest = (plates - middle) / 15e3 - (middle - preamp) / 18e3 - y[inverterAmps];
            inverter = 0.5 * (inverter + middle - 47e3 * y[inverterAmps]);
            drivers = 0.5 * (drivers + screens - 2.2e3 * y[driverAmps]);
            openPlates = plates + platesOhms * (y[plateAmps] + (plates - middle) / 15e3 + plates / 300e3);
            openScreens = screens + screensOhms * (y[screenAmps] + (screens - drivers) / 2.2e3);
        }
    };

    /** Where it all rests, with the bias set as the drawing says to. */
    void findRest()
    {
        rails = {};
        bias = -64.0;
        for (int round = 0; round < 150; ++round)
        {
            const bool fresh = round == 0;
            a = preamp.settle ({ 0.0, rails.preamp }, fresh);
            b = line.settle ({ 0.0, rails.preamp }, fresh);
            p = power.settle ({ 0.0, rails.plates, rails.screens, rails.drivers, rails.inverter, bias, negative }, fresh);
            const double before = rails.middle + rails.preamp + rails.inverter + rails.drivers + bias;
            rails.settle (p, a[preampAmps] + b[lineAmps]);
            const double missing = tubeIdleAmps - p[cathodeA] / tubeCathodeOhms;
            bias += std::clamp (missing / 5e-3, -2.0, 2.0);    // each volt is some 4 mA
            if (round > 8 && std::abs (rails.middle + rails.preamp + rails.inverter + rails.drivers + bias - before) < 1e-6)
                break;
        }
        resting = { preamp.getState(), line.getState(), power.getState(), rails, a, b, p };
    }

    //==============================================================================
    enum { gainKnob, bassKnob, middleKnob, trebleKnob, masterKnob };

    /** Gain's, Bass's and Treble's audio law: a tenth of the track below the wiper midway, where 10 nF against 1,
        and 4.7 against 0.47, make both tone controls level. Middle and Master are even. */
    static double audioTrack (double turn) noexcept { return (std::pow (81.0, turn) - 1.0) / 80.0; }

    void applyPreamp (int overSamples = 0) noexcept
    {
        // This amp has a 0 and a -15 dB jack. Bright is from the earlier design, with two channels, by the drawings of
        // its reissue: 100k with 4.7 nF across it, and the empty jack beside it holding its own 47.5k to ground
        const bool bright = running.input == Controls::bright;
        preamp.setResistance (jackSeries, bright ? 100e3 : 1.0 / (1.0 / 22e3 + 1.0 / 100e3));
        preamp.setReactance (jackLift, bright ? 0.0047e-6 : noFarads);
        preamp.setResistance (jackLoad, bright ? 47.5e3 : off);
        preamp.setResistance (lowOut, running.ultraLow ? off : on);
        preamp.setResistance (lowOutLoad, running.ultraLow ? off : 330e3);
        preamp.setResistance (lowIn, running.ultraLow ? on : off);
        preamp.setResistance (lowInHighs, running.ultraLow ? on : off);
        preamp.setResistance (highIn, running.ultraHigh ? on : off);

        // The coil's taps, and the capacitor that the switch puts from each to ground
        static constexpr double henries[] { 0.8, 0.8, 0.3, 0.3, 0.1 }, farads[] { 0.68e-6, 0.15e-6, 0.1e-6, 0.033e-6, 0.033e-6 };
        const int f = std::clamp (running.frequency, 0, Controls::numFrequencies - 1);
        preamp.setReactance (coilInductor, henries[f]);
        preamp.setReactance (coilCapacitor, farads[f]);
        preamp.setResistance (coilResistor, 45.0 * std::sqrt (henries[f] / 0.8));   // assumed; it goes with the turns

        gainPot.set (preamp, audioTrack (knobs[gainKnob].now));
        bassPot.set (preamp, audioTrack (knobs[bassKnob].now));
        middlePot.set (preamp, knobs[middleKnob].now);
        treblePot.set (preamp, audioTrack (knobs[trebleKnob].now));
        masterPot.set (preamp, knobs[masterKnob].now);
        preamp.build (overSamples);
    }
    void applyClamp() noexcept
    {
        line.setResistance (clampSwitch, running.clamp ? on : off);
        line.build();
    }

    void moveKnobs() noexcept
    {
        bool moved = false;
        for (auto& k : knobs)
            moved = k.glide (knobAmount) || moved;
        if (moved)
            applyPreamp (factor * controlInterval);
    }

    Controls controls, running;
    std::array<Knob, 5> knobs;
    double sampleRate = 48000.0, dt = 1.0, knobAmount = 1.0, bias = -64.0;
    int countdown = 0;

    Pot gainPot, bassPot, middlePot, treblePot, masterPot;
    int jackSeries = 0, jackLift = 0, jackLoad = 0, lowOut = 0, lowOutLoad = 0, lowIn = 0, lowInHighs = 0, highIn = 0, coilResistor = 0, coilInductor = 0, coilCapacitor = 0, clampSwitch = 0;

    PreampCircuit preamp;
    LineCircuit line;
    PowerCircuit power;
    Rails rails;
    typename PreampCircuit::Outputs a {};
    typename LineCircuit::Outputs b {};
    typename PowerCircuit::Outputs p {};

    struct Resting
    {
        typename PreampCircuit::State preamp {};
        typename LineCircuit::State line {};
        typename PowerCircuit::State power {};
        Rails rails;
        typename PreampCircuit::Outputs a {};
        typename LineCircuit::Outputs b {};
        typename PowerCircuit::Outputs p {};
    } resting;
    SaturationDsp::Oversampler<factor> oversampler;
};
} // namespace ComboDsp
