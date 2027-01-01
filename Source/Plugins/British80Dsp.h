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
    The Guitar Amp node's 1970s British amp with two EL34s, modeled as its circuit from the maker's drawings,
    in volts, with ComboDsp's solver and parts: two triode stages with separate Bass and Treble between them,
    a switch of coupling capacitors that takes out lows, a driver with Boost and the speaker's feedback at its
    cathode, and a split-load phase inverter.

    Two of the drawings are here:

    - early: 1972. The driver feeds the inverter through a capacitor, and Boost has a small coil.
    - later: undated, of the middle 1970s. The driver, with a much larger plate resistor, feeds the inverter
      directly, and the tone controls have other capacitors.

    Both are of the 120 W amp; this one is the same, by the maker's note, but for two EL34s in place of four
    and another output transformer.

    Master isn't on the drawings. Later amps had one after the inverter; this is a neater form of it: the
    power tubes' bias resistors are a double pot, so that at 10 the amp is as if it weren't there.

    The circuit is cut at the driver's grid, whose current the stage before has as a load. The driver, the
    inverter, the power tubes, the output transformer, the speakers' impedance and the feedback are one circuit.

    What the drawings don't give is assumed, and marked so here: the transformers, the choke, the speakers and
    the pots' laws beyond "log".

    The output is the voltage at the speakers, so a speaker cabinet has to follow. No allocation after
    prepare().
*/
namespace ComboDsp
{
/** The amp's controls, 0 to 1. */
struct British80Controls
{
    enum Circuit { early, later };
    static constexpr int numLowCuts = 6;                    // the switch's places: none, then a capacitor more each time
    int circuit = later, lowCut = 0;
    double volume = 0.3, bass = 0.5, treble = 0.5, boost = 0.3, master = 1.0;
};

template <int factor>
class British80
{
public:
    using Controls = British80Controls;
    static constexpr double ratedPeakVolts = 33.5;          // about 70 W into 8 ohms, where it starts to clip

    /** A closed cabinet of four 12-inch speakers, 8 ohms in all: assumed the same as British 100's (see AmpDsp).
        Set before prepare(). */
    Speakers load { 6.73, 0.455e-3, 10.08, 1.058e-3, 118.0, 7.78, 60.0 };

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const double fast = factor * sampleRate;
        dt = 1.0 / fast;
        knobAmount = 1.0 - std::exp (-controlInterval / (knobSeconds * sampleRate));
        for (int k = 0; k < 2; ++k)
        {
            auto& v = versions[(size_t) k];
            v.preamp.tolerance = 0.01;                      // for all the gain after it
            v.preamp.prepare (buildPreamp (v, k == Controls::early), fast);
            v.power.prepare (buildPower (v, k == Controls::early), fast);
            findRest (v, k == Controls::early);
        }
        reset();
    }

    void setControls (const Controls& c) noexcept
    {
        const double targets[] { c.volume, c.bass, c.treble, c.boost, c.master };
        for (size_t k = 0; k < knobs.size(); ++k)
            knobs[k].target = std::clamp (targets[k], 0.0, 1.0);
        controls = c;
    }

    /** From rest, with the circuit that the controls ask for. Allocates nothing. */
    void reset() noexcept
    {
        for (auto& k : knobs)
            k.now = k.target;
        version = &versions[controls.circuit == Controls::early ? 0 : 1];
        version->preamp.setState (version->restingPreamp);
        version->power.setState (version->restingPower);
        rails = version->restingRails;
        a = version->restA;
        p = version->restP;
        oversampler.reset();
        countdown = 0;
        applyPreamp();
        applyPower();
    }

    /** Another circuit takes a reset(). The low cut changes at once, so the caller fades around it. */
    void process (double* samples, int numSamples) noexcept
    {
        if (runningLowCut != controls.lowCut)
            applyPreamp();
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
            {
                version->preamp.step ({ x, rails.preamp, p[driverCathode] }, a);
                version->power.step ({ a[driverGrid], rails.supply.first, rails.supply.second, rails.inverter, version->bias }, p);
                rails.step (p, a[preampAmps], dt);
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
        double plates, screens, inverterRail, preampRail, plate1, cathode1, plate2, driverPlate, driverCathode, inverterPlate, inverterCathode, bias, tubeAmps;
    };
    Voltages atRest (int circuit) const noexcept
    {
        const auto& v = versions[(size_t) circuit];
        return { v.restingRails.supply.first, v.restingRails.supply.second, v.restingRails.inverter, v.restingRails.preamp, v.restA[firstPlate], v.restA[firstCathode],
                 v.restA[secondPlate], v.restP[driverPlate], v.restP[driverCathode], v.restP[inverterPlate], v.restP[inverterCathode], v.bias, 0.5 * v.restP[plateAmps] };
    }

    /** Volts along the way as it plays, for tests: after the last sample. */
    struct Signals { double driverGrid, driverPlate, inverterPlate, inverterCathode; };
    Signals now() const noexcept { return { a[driverGrid], p[driverPlate], p[inverterPlate], p[inverterCathode] }; }

    int worstIterations() const noexcept { return std::max (version->preamp.worstIterations(), version->power.worstIterations()); }
    int unsolvedSamples() const noexcept { return version->preamp.unsolvedSamples() + version->power.unsolvedSamples(); }

private:
    static constexpr int gnd = Netlist::ground;
    static constexpr double off = 1e10, on = 1.0;           // a switch
    static constexpr double none = 1e-15;                   // a capacitor or inductor that isn't there
    static constexpr double idleAmps = 0.036;               // each EL34's plate, which the bias is set for: assumed

    using PreampCircuit = Solver<13, 5, 3, 5>;
    using PowerCircuit = Solver<18, 11, 5, 8>;

    /** The supplies: the rectifier into the first capacitors, for the plates, the choke, for the screens, then 33k and
        33k more to the inverter's and the first tube's. */
    struct Rails
    {
        Supply supply { 150.0, 50e-6, 5.0, 200.0, 16e-6 };  // the regulation and the choke assumed
        double inverter = 370.0, preamp = 330.0;

        void step (const typename PowerCircuit::Outputs& y, double firstAmps, double seconds) noexcept
        {
            const double toInverter = (supply.second - inverter) / dropOhms, toPreamp = (inverter - preamp) / dropOhms;
            supply.step (y[plateAmps], y[screenAmps] + toInverter, seconds);
            inverter += seconds / railFarads * (toInverter - toPreamp - y[inverterAmps]);
            preamp += seconds / railFarads * (toPreamp - firstAmps);
        }

        static constexpr double dropOhms = 33e3, railFarads = 16e-6;
    };

    /** One of the drawings, made ready to run. */
    struct Version
    {
        PreampCircuit preamp;
        PowerCircuit power;
        Pot volumePot, bassPot, treblePot, boostPot, masterPotA, masterPotB;
        int lowCutCapacitor = 0, lowCutSwitch = 0;
        double bias = -40.0;

        typename PreampCircuit::State restingPreamp {};
        typename PowerCircuit::State restingPower {};
        Rails restingRails;
        typename PreampCircuit::Outputs restA {};
        typename PowerCircuit::Outputs restP {};
    };

    // The first two stages, the tone controls and Volume between them, and the low cut. In: the jack, their rail and
    // the driver's cathode
    enum { driverGrid, firstPlate, firstCathode, secondPlate, preampAmps };
    static Netlist buildPreamp (Version& v, bool isEarly)
    {
        Netlist c;
        const int in = c.input(), rail = c.input(), driver = c.input();
        const int g1 = c.node(), k1 = c.node(), p1 = c.node(), top = c.node();
        c.resistor (in, g1, 34e3);                          // the jack's two 68k, side by side
        c.resistor (g1, gnd, 220e3);
        c.triode (p1, g1, k1, Tubes::ecc83);
        c.capacitor (g1, p1, Tubes::gridToPlate);
        c.resistor (k1, gnd, 2.2e3);
        c.capacitor (k1, gnd, 47e-6);
        c.resistor (rail, p1, 220e3);
        c.capacitor (p1, top, 0.068e-6);

        const int bassTop = c.node(), bassWiper = c.node(), bassFoot = c.node(), trebleTop = c.node(), wiper = c.node(), trebleFoot = c.node();
        c.resistor (top, bassTop, 100e3);
        v.bassPot = Pot::add (c, bassFoot, bassWiper, bassTop, 1e6);
        c.capacitor (bassTop, bassWiper, 0.0022e-6);
        c.capacitor (bassWiper, bassFoot, isEarly ? 0.022e-6 : 0.01e-6);
        c.resistor (bassFoot, gnd, 22e3);
        c.resistor (bassWiper, wiper, 100e3);
        c.capacitor (top, trebleTop, isEarly ? 0.0015e-6 : 330e-12);
        v.treblePot = Pot::add (c, trebleFoot, wiper, trebleTop, 1e6);
        c.capacitor (trebleFoot, gnd, isEarly ? 0.01e-6 : 0.0022e-6);

        const int g2 = c.node(), k2 = c.node(), p2 = c.node();
        v.volumePot = Pot::add (c, gnd, g2, wiper, 1e6);
        c.capacitor (wiper, g2, 330e-12);
        c.triode (p2, g2, k2, Tubes::ecc83);
        c.capacitor (g2, p2, Tubes::gridToPlate);
        c.resistor (k2, gnd, 2.2e3);
        c.capacitor (k2, gnd, 47e-6);
        c.resistor (rail, p2, 220e3);

        // The low cut's capacitors as one, in series with the coupling one, which keeps all the steady voltage
        const int x = c.node(), y = c.node(), g3 = c.node();
        c.capacitor (p2, x, 0.068e-6);
        v.lowCutCapacitor = c.capacitor (x, y, 0.0047e-6);
        v.lowCutSwitch = c.resistor (x, y, on);
        c.resistor (y, g3, 100e3);
        c.resistor (g3, gnd, 220e3);
        c.capacitor (g3, gnd, Tubes::gridLoad);
        c.grid (g3, driver, Tubes::ecc83.grid);

        c.output (g3);
        c.output (p1);
        c.output (k1);
        c.output (p2);
        c.inputCurrent (1);
        return c;
    }

    // The driver, the inverter, the power tubes, output transformer and feedback. In: the driver's grid, the supply either
    // side of the choke, the inverter's rail and the bias
    enum { speaker, plateAmps, screenAmps, inverterAmps, driverPlate, driverCathode, inverterPlate, inverterCathode };
    Netlist buildPower (Version& v, bool isEarly) const
    {
        Netlist c;
        const int g3 = c.input(), ht = c.input(), screens = c.input(), rail = c.input(), biasNode = c.input();
        const int k3 = c.node(), p3 = c.node(), boost = c.node(), coil = c.node(), out = c.node(), tap16 = c.node();
        c.triode (p3, g3, k3, Tubes::ecc83);
        c.resistor (rail, p3, isEarly ? 100e3 : 390e3);
        c.capacitor (rail, p3, 0.001e-6);
        c.resistor (k3, gnd, isEarly ? 15e3 : 1.5e3);
        v.boostPot = Pot::add (c, gnd, boost, k3, 1e3);
        c.inductor (boost, coil, isEarly ? 2e-3 : 1e-9);
        c.capacitor (coil, gnd, 0.47e-6);
        c.winding (tap16, gnd, out, std::sqrt (2.0));       // the feedback's, from the 16 ohm tap
        c.resistor (tap16, k3, 15e3);

        // The inverter: early, through a capacitor, its grid's resistor to a tap on the cathode's
        const int g4 = isEarly ? c.node() : p3, k4 = c.node(), low = isEarly ? c.node() : k4, p4 = c.node();
        c.capacitor (p3, isEarly ? g4 : gnd, isEarly ? 0.068e-6 : none);
        if (isEarly)
        {
            c.resistor (g4, low, 1e6);
            c.resistor (k4, low, 1.5e3);
        }
        c.triode (p4, g4, k4, Tubes::ecc83);
        c.capacitor (g4, p4, Tubes::gridToPlate);
        c.resistor (rail, p4, 100e3);
        c.resistor (low, gnd, 100e3);

        // The driver's cathode follows its grid, and so does the output, as the feedback has to: the inverter's
        // cathode is on plateA's side
        const int plateA = c.node(), plateB = c.node();
        for (int side = 0; side < 2; ++side)
        {
            const int coupled = c.node(), wiper = c.node(), grid = c.node(), screen = c.node();
            c.capacitor (side == 0 ? low : p4, coupled, 0.068e-6);
            (side == 0 ? v.masterPotA : v.masterPotB) = Pot::add (c, biasNode, wiper, coupled, 220e3);
            c.resistor (wiper, grid, 2.2e3);
            c.capacitor (grid, gnd, 45e-12);
            c.resistor (screens, screen, 1e3);
            c.el34 (side == 0 ? plateA : plateB, screen, grid, 1.0);
        }
        // Assumed: 3.5k plate to plate, usual for two EL34s at this voltage, and the rest between American 100's and
        // British 30's
        OutputTransformer { 3500.0, 8.0, 35.0, 1.5e-3, 0.35, 18.0, 500e-12, 0.14 }.add (c, plateA, plateB, ht, out);
        load.add (c, out);

        c.output (out);
        c.inputCurrent (1);
        c.inputCurrent (2);
        c.inputCurrent (3);
        c.output (p3);
        c.output (k3);
        c.output (p4);
        c.output (k4);
        return c;
    }

    void findRest (Version& v, bool isEarly)
    {
        // The first capacitor's: the later drawing's voltage, and for the early one as much more as its winding has
        const double plates = isEarly ? 480.0 * 190.0 / 180.0 : 480.0;
        auto& y = v.restingRails;
        y.supply.settle (plates, 0.08, 0.02);
        for (int round = 0; round < 400; ++round)
        {
            const bool fresh = round == 0;
            v.restA = v.preamp.settle ({ 0.0, y.preamp, v.restP[driverCathode] }, fresh);
            v.restP = v.power.settle ({ v.restA[driverGrid], y.supply.first, y.supply.second, y.inverter, v.bias }, fresh);
            const double first = v.restA[preampAmps], both = first + v.restP[inverterAmps];
            const double before = y.supply.second + y.inverter + y.preamp + v.bias;
            y.supply.settle (plates, v.restP[plateAmps], v.restP[screenAmps] + both);
            y.inverter = 0.5 * (y.inverter + y.supply.second - Rails::dropOhms * both);
            y.preamp = 0.5 * (y.preamp + y.inverter - Rails::dropOhms * first);
            v.bias -= 4.0 * (0.5 * v.restP[plateAmps] - idleAmps) / idleAmps;
            if (round > 8 && std::abs (y.supply.second + y.inverter + y.preamp + v.bias - before) < 1e-7)
                break;
        }
        v.restingPreamp = v.preamp.getState();
        v.restingPower = v.power.getState();
    }

    //==============================================================================
    enum { volumeKnob, bassKnob, trebleKnob, boostKnob, masterKnob };

    void applyPreamp (int overSamples = 0) noexcept
    {
        // In series: 4.7 nF, 4.7 nF, 2.2 nF, 1 nF, 330 pF
        static constexpr double farads[Controls::numLowCuts] { 4.7e-9, 4.7e-9, 2.35e-9, 1.1363e-9, 531.9e-12, 203.6e-12 };
        auto& v = *version;
        runningLowCut = controls.lowCut;
        const int place = std::clamp (runningLowCut, 0, Controls::numLowCuts - 1);
        v.preamp.changeCapacitor (v.lowCutCapacitor, farads[place]);
        v.preamp.setResistance (v.lowCutSwitch, place == 0 ? on : off);
        v.volumePot.set (v.preamp, audioTaper (knobs[volumeKnob].now));
        v.bassPot.set (v.preamp, audioTaper (knobs[bassKnob].now));
        v.treblePot.set (v.preamp, audioTaper (knobs[trebleKnob].now));
        v.preamp.build (overSamples);
    }
    void applyPower (int overSamples = 0) noexcept
    {
        auto& v = *version;
        v.boostPot.set (v.power, knobs[boostKnob].now);
        for (auto* pot : { &v.masterPotA, &v.masterPotB })
            pot->set (v.power, audioTaper (knobs[masterKnob].now));
        v.power.build (overSamples);
    }

    void moveKnobs() noexcept
    {
        std::array<bool, 5> moved;
        for (size_t k = 0; k < knobs.size(); ++k)
            moved[k] = knobs[k].glide (knobAmount);
        constexpr int overSamples = factor * controlInterval;
        if (moved[volumeKnob] || moved[bassKnob] || moved[trebleKnob])
            applyPreamp (overSamples);
        if (moved[boostKnob] || moved[masterKnob])
            applyPower (overSamples);
    }

    Controls controls;
    std::array<Knob, 5> knobs;
    double sampleRate = 48000.0, dt = 1.0, knobAmount = 1.0;
    int countdown = 0, runningLowCut = 0;

    std::array<Version, 2> versions;
    Version* version = &versions[1];
    Rails rails;
    typename PreampCircuit::Outputs a {};
    typename PowerCircuit::Outputs p {};
    SaturationDsp::Oversampler<factor> oversampler;
};
} // namespace ComboDsp
