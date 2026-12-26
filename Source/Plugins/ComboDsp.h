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
#include <memory>
#include <type_traits>
#include <vector>
#include "ComboCircuit.h"
#include "TremoloDsp.h"

//==============================================================================
/**
    The Guitar Amp node's two combo amps, modeled as their circuits from the makers' drawings, in volts:

    - British30: a 1960s 30 W British combo with a top boost, by the drawing of its 1990s reissue:
      Bright, Normal and Vib/Trem channels, EL84s with cathode bias, no feedback.
    - American85: a 1960s 85 W American combo: Normal and Vibrato channels, the spring reverb
      and the photocell tremolo, 6L6GCs with fixed bias, feedback from the speaker.

    The 100 W lead head is AmpDsp's: one circuit, solved whole.

    A preamp is cut into circuits at its tubes' grids. A grid takes no current until it's driven
    positive, so what's before it doesn't see what's after: the circuit before has the grid's
    current (and capacitance) as a load, the one after takes its voltage as an input. The phase
    inverter, the power tubes, the output transformer, the speakers' impedance and the feedback
    round them are one circuit, with no delay in the loop. Where two circuits do load each other
    (the mixing resistors), each sees the other's voltage a step late, at the oversampled rate.

    From the tubes' datasheets: the 6L6GC (General Electric ET-T1515A), EL84, ECC81/12AT7 and
    ECC82/12AU7 (Philips), fitted to their tables and curves; the 12AX7/ECC83 is Dempwolf's,
    measured. The American combo's speakers are a data sheet's, the
    British one's a measurement's. What the drawings don't give is
    assumed, and marked so here: the transformers' inductances, the
    supplies' regulation, the reverb tank and the photocell.

    The output is the voltage at the speakers, so a speaker cabinet has to follow. No allocation
    after prepare().
*/
namespace ComboDsp
{
using ComboCircuit::Netlist;
using ComboCircuit::Solver;
using ModulationDsp::audioTaper;

//==============================================================================
namespace Tubes
{
    inline const ComboCircuit::Triode ecc83 { SaturationCircuit::TriodeModel {} };
    // The grids' currents aren't in the datasheets: taken as the 12AX7's
    inline const ComboCircuit::Triode ecc81 { { 3.2389e-3, 57.94, 1.3927, 1.3007, 6.177e-4, 1.314, 9.901 } };
    inline const ComboCircuit::Triode ecc82 { { 1.1153e-3, 17.643, 1.3144, 1.414, 6.177e-4, 1.314, 9.901 } };

    inline const ComboCircuit::Pentode el84 { { 8.2017e-3, 22.89, 460.24, 0.49117, 1.2441, 0.89899, 1.6515, 96.348, 1.6523, 0.40, 1.5e-3, 1.2, 6.0 } };
    inline const ComboCircuit::Pentode sixL6GC { { 5.3083e-4, 7.8769, 169.06, 0.14554, 1.6726, 0.94613, 3.4816, 207.4, 2.9145, 0.55369, 1.25e-3, 1.05, 6.0 } };

    // Grid to plate; and the load a grid puts on the stage before it: its capacitance to the
    // cathode and, magnified by the gain, to the plate, with some for the wiring
    constexpr double gridToPlate = 1.7e-12, gridLoad = 110e-12;
}

/** Two 12-inch speakers together: the coils' resistance and (semi-)inductance, and the cones'
    resonance as a parallel RLC. */
struct Speakers
{
    double coilOhms, coilHenries, eddyOhms, eddyHenries, resonanceHz, resonanceQ, resonanceOhms;

    /** A test load: as good as only its resistance. */
    static constexpr Speakers resistor (double ohms) { return { ohms, 1e-9, 1e-3, 1e-9, 100.0, 1.0, 1e-3 }; }

    /** From a node to ground: four reactances. */
    void add (Netlist& c, int from) const
    {
        const int a = c.node(), b = c.node(), m = c.node();
        c.resistor (from, a, coilOhms);
        c.inductor (a, b, coilHenries);
        c.resistor (b, m, eddyOhms);
        c.inductor (b, m, eddyHenries);
        const double w = 2.0 * TremoloDsp::pi * resonanceHz;
        c.resistor (m, Netlist::ground, resonanceOhms);
        c.inductor (m, Netlist::ground, resonanceOhms / (w * resonanceQ));
        c.capacitor (m, Netlist::ground, resonanceQ / (w * resonanceOhms));
    }
};

/** A push-pull output transformer with its tubes' plates at plateA and plateB. Seven reactances
    with core() (its flux). The voltage at the speakers rises as plateA does. */
struct OutputTransformer
{
    double plateToPlateOhms, loadOhms;                          // the drawing's impedances: the turns
    double primaryOhms, leakageHenries, secondaryOhms;          // each half's; a maker's sheets for today's replacements
    double primaryHenries, windingFarads, kneeFlux;             // assumed; the sheets have 15.2 and 2.5 H, but at 1 kHz, less than in the bass

    void add (Netlist& c, int plateA, int plateB, int supply, int speaker) const
    {
        const double ratio = plateToPlateOhms / loadOhms, turns = 0.5 * std::sqrt (ratio);
        const int inner = c.node();
        for (int plate : { plateA, plateB })
        {
            const int r = c.node(), top = c.node();
            c.resistor (plate, r, primaryOhms);
            c.inductor (r, top, leakageHenries);
            if (plate == plateA) c.winding (top, supply, inner, turns);
            else                 c.winding (supply, top, inner, turns);
        }
        c.capacitor (plateA, plateB, windingFarads);
        c.inductor (inner, Netlist::ground, primaryHenries / ratio);
        c.core (inner, kneeFlux, 0.1 * std::sqrt (2.0 * 40.0 / loadOhms));
        c.resistor (inner, speaker, secondaryOhms);
    }
};

struct Pot
{
    int lower = -1, upper = -1;
    double ohms = 0.0;

    static Pot add (Netlist& c, int bottom, int wiper, int top, double ohms)
    {
        return { c.resistor (bottom, wiper, 0.5 * ohms), c.resistor (wiper, top, 0.5 * ohms), ohms };
    }

    template <typename Circuit>
    void set (Circuit& c, double share) const noexcept   // the track below the wiper
    {
        c.setResistance (lower, ohms * share);
        c.setResistance (upper, ohms * (1.0 - share));
    }
};

/** A pot's track in straight pieces: how far it's turned, and the share below the wiper there. */
using PotTrack = std::array<std::array<double, 2>, 5>;
inline double alongTrack (const PotTrack& track, double turn) noexcept
{
    size_t k = 1;
    while (k + 1 < track.size() && turn > track[k][0])
        ++k;
    const auto &from = track[k - 1], &to = track[k];
    return from[1] + (to[1] - from[1]) * (turn - from[0]) / (to[0] - from[0]);
}

/** A knob, 0 to 1, that glides to where it's set. */
struct Knob
{
    double target = 0.5, now = 0.5;

    /** One control interval on; whether it moved. */
    bool glide (double amount) noexcept
    {
        if (! (std::abs (target - now) > 0.0))
            return false;
        now += amount * (target - now);
        if (std::abs (target - now) < 1e-4)
            now = target;
        return true;
    }
};

constexpr int controlInterval = 32;             // host samples between a moving knob's steps
constexpr double knobSeconds = 0.02;
constexpr int switchSamples = 256;              // and over which Bright's switch closes, for no click
/** A full-scale sample at the input jack, as at the Drive plug-in's pedals. */
constexpr double voltsAtFullScale = SaturationDsp::Pedal::voltsAtFullScale;
constexpr double levelAtRated = 0.25;           // the output for the rated power's peak voltage

/** The high voltage supply: a rectifier's average current through its regulation (assumed) into
    the first capacitor, then the choke and the second. */
struct Supply
{
    double regulationOhms, firstFarads, chokeHenries, chokeOhms, secondFarads;
    double open = 0.0, first = 0.0, choke = 0.0, second = 0.0;

    void settle (double firstVolts, double firstAmps, double secondAmps) noexcept
    {
        first = firstVolts;
        choke = secondAmps;
        second = first - chokeOhms * choke;
        open = first + regulationOhms * (firstAmps + secondAmps);
    }

    void step (double firstAmps, double secondAmps, double dt) noexcept
    {
        first += dt / firstFarads * (std::max (0.0, open - first) / regulationOhms - firstAmps - choke);
        choke += dt / chokeHenries * (first - second - chokeOhms * choke);
        second += dt / secondFarads * (choke - secondAmps);
    }
};

//==============================================================================
/** The British combo's controls, 0 to 1. */
struct British30Controls
{
    // The linked two: the guitar in the first one's first jack, a cable from its second to the other's first
    enum Channel { brilliant, normal, brilliantToNormal, normalToBrilliant, vibTrem };
    enum Speed { slow, medium, fast };
    int channel = brilliant;
    double normalVolume = 0.4, brilliantVolume = 0.3, treble = 0.5, bass = 0.5, vibTremVolume = 0.4, cut = 0.3;
    double depth = 100.0 / 470.0;                           // the preset inside, which later amps had as a fixed 100k
    bool tremolo = false;                                   // Vib/Trem's switch: tremolo rather than vibrato
    bool bypassCap = true;                                  // the top boost stage's, which amps of about 1968 on were without
    int speed = medium;
};

template <int factor>
class British30
{
public:
    using Controls = British30Controls;
    static constexpr double ratedPeakVolts = 31.0;      // 30 W into 16 ohms
    static constexpr double idleSupply = 330.0;         // assumed, for the 320 V that a drawing of the top boost has after the choke

    Speakers load { 12.12, 0.79e-3, 17.5, 1.95e-3, 79.9, 2.46, 60.0 };
    // Two of 8 ohms in series, fitted to one measured in free air, but for the resonance's height: 263 ohms there,
    // and far too much bass against captures of these amps, so taken as a cabinet damps it. Set before prepare()

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const double fast = factor * sampleRate;
        dt = 1.0 / fast;
        knobAmount = 1.0 - std::exp (-controlInterval / (knobSeconds * sampleRate));
        lfoInterval = std::max (1, (int) std::floor (fast / 8000.0));

        input.prepare (buildInput(), fast);
        tone.prepare (buildTone(), fast);
        vibrato.prepare (buildVibrato(), fast);
        lfo.prepare (buildLfo(), fast / lfoInterval);
        power.prepare (buildPower(), fast);

        // The operating point: each circuit's, with the others' voltages, until none moves
        supply.settle (idleSupply, 0.2, 0.03);
        for (int round = 0; round < 60; ++round)
        {
            const bool first = round == 0;
            i = input.settle ({ 0.0, supply.second, t[toneCathode], p[mixNode] }, first);
            t = tone.settle ({ i[brilliantWiper], supply.second, p[mixNode] }, first);
            v = vibrato.settle ({ 0.0, supply.second, l[0], l[1] }, first);
            l = lfo.settle ({ v[vibratoRail] }, first);
            vibrato.setResistance (lfoDraw, v[vibratoRail] / std::max (l[2], 1e-4));
            p = power.settle ({ 0.0, 0.0, 0.0, supply.first, supply.second }, first);
            preampAmps = i[inputAmps] + t[toneAmps] + v[vibratoAmps];
            const double before = supply.second;
            supply.settle (idleSupply, p[plateAmps], p[screenAmps] + preampAmps);
            if (round > 8 && std::abs (supply.second - before) < 1e-7)
                break;
        }
        restingInput = input.getState();
        restingTone = tone.getState();
        restingVibrato = vibrato.getState();
        restingPower = power.getState();
        restingSupply = supply;
        restI = i; restT = t; restV = v; restP = p;

        // The oscillator, started and run until it's steady
        lfoRest = l;
        auto kick = lfo.getState();
        kick.w[0] += 0.5;
        kick.s[0] *= 1.02;
        lfo.setState (kick);
        for (int n = 0; n < (int) (4.0 * fast / lfoInterval); ++n)
            lfo.step ({ restV[vibratoRail] }, l);
        // and on to where it passes its rest, so that starting the channel makes no thump
        for (int n = 0; n < (int) (fast / lfoInterval); ++n)
        {
            const double before = l[0] - lfoRest[0];
            restingLfo = lfo.getState();
            lfo.step ({ restV[vibratoRail] }, l);
            if (before < 0.0 && l[0] >= lfoRest[0])
                break;
        }
        reset();
    }

    void setControls (const Controls& c) noexcept
    {
        const double targets[] { c.normalVolume, c.brilliantVolume, c.treble, c.bass, c.vibTremVolume, c.cut, c.depth };
        for (size_t k = 0; k < knobs.size(); ++k)
            knobs[k].target = std::clamp (targets[k], 0.0, 1.0);
        controls = c;
    }

    /** Starts from rest. Allocates nothing. */
    void reset() noexcept
    {
        for (auto& k : knobs)
            k.now = k.target;
        input.setState (restingInput);
        tone.setState (restingTone);
        vibrato.setState (restingVibrato);
        lfo.setState (restingLfo);
        power.setState (restingPower);
        supply = restingSupply;
        i = restI; t = restT; v = restV; p = restP;
        lfoFrom = lfoTo = lfoRest;
        lfoCount = 0;
        runningChannel = -1;
        runningSpeed = -1;
        runningTremolo = -1;
        runningBypassCap = -1;
        applyInput(); applyTone(); applyVibTremVolume(); applyCut(); applyDepth();
        vibTremStep = 0.0;
        applySwitches();
        power.build();
        oversampler.reset();
        countdown = 0;
    }

    /** Volts at the jack in, volts at the speakers out. */
    void process (double* samples, int numSamples) noexcept
    {
        applySwitches();
        const bool vibTrem = controls.channel == Controls::vibTrem;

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
                double treble = 0.0, normal = 0.0, vib = 0.0;
                if (vibTrem)
                {
                    stepLfo();
                    const double a = (double) lfoCount / lfoInterval;
                    vibrato.step ({ x, supply.second, lfoFrom[0] + a * (lfoTo[0] - lfoFrom[0]), lfoFrom[1] + a * (lfoTo[1] - lfoFrom[1]) }, v);
                    vibTremShare += vibTremStep;
                    vib = vibTremShare * v[vibratoTop];
                }
                else
                {
                    input.step ({ x, supply.second, t[toneCathode], p[mixNode] }, i);
                    tone.step ({ i[brilliantWiper], supply.second, p[mixNode] }, t);
                    treble = t[trebleWiper];
                    normal = i[normalWiper];
                }
                power.step ({ treble, normal, vib, supply.first, supply.second }, p);
                supply.step (p[plateAmps], p[screenAmps] + preampAmps, dt);
                x = p[speaker];
            }
            samples[n] = oversampler.down (steps.data());
        }

        if (! std::isfinite (p[speaker]))   // a solve gone wrong: start afresh
        {
            reset();
            std::fill (samples, samples + numSamples, 0.0);
        }
    }

    /** The oscillator's rate, measured, at a speed: for tests and the window. */
    double measureLfoHz (int speed)
    {
        auto c = lfo;
        c.setResistance (speedResistor, speedOhms[(size_t) speed]);
        c.build();
        const double rate = factor * sampleRate / lfoInterval;
        LfoOutputs y {};
        double before = 0.0;
        int crossings = 0, from = 0, to = 0;
        for (int n = 0; n < (int) (5.0 * rate); ++n)
        {
            c.step ({ restV[vibratoRail] }, y);
            const double x = y[0] - lfoRest[0];
            if (n > (int) rate && before < 0.0 && x >= 0.0)
            {
                if (crossings++ == 0) from = n;
                to = n;
            }
            before = x;
        }
        return crossings > 1 ? (crossings - 1) * rate / (to - from) : 0.0;
    }

    /** Volts at rest, for tests: the names are the drawings'. */
    struct Voltages
    {
        double supply, afterChoke, v8Plate, v8Cathode, v7Plate, v7Cathode, followerCathode, inverterPlateA, inverterPlateB, inverterCathode, powerCathode, powerAmps;
    };
    Voltages atRest() const noexcept
    {
        return { restingSupply.first, restingSupply.second, restI[inputPlate], restI[inputCathode], restT[tonePlate], restT[toneCathode], restT[follower],
                 restP[inverterA], restP[inverterB], restP[inverterCathode], restP[powerCathode], restP[plateAmps] };
    }

    int worstIterations() const noexcept
    {
        return std::max ({ input.worstIterations(), tone.worstIterations(), vibrato.worstIterations(), power.worstIterations() });
    }
    int unsolvedSamples() const noexcept { return input.unsolvedSamples() + tone.unsolvedSamples() + vibrato.unsolvedSamples() + power.unsolvedSamples(); }

private:
    static constexpr double jackResistor = 68e3, jackOhms = 0.5 * jackResistor, open = 1e12;   // the first jack goes through two
    static constexpr int gnd = Netlist::ground;

    // V8: Brilliant's and Normal's first stages, on one cathode. In: the guitar, the supply,
    // V7's cathode and the mixing node. The resistors from the jacks are as applyJacks() sets them
    enum { brilliantWiper, normalWiper, inputCathode, inputPlate, inputAmps };
    Netlist buildInput()
    {
        Netlist c;
        const int in = c.input(), ht = c.input(), nextCathode = c.input(), mix = c.input();
        const int g1 = c.node(), g2 = c.node(), k = c.node(), p1 = c.node(), p2 = c.node(), rail = c.node();
        const int cable = c.node();
        jacks = { c.resistor (in, g1, jackOhms), c.resistor (in, g2, open), c.resistor (g1, gnd, open), c.resistor (g2, gnd, jackOhms),
                  c.resistor (g1, cable, open), c.resistor (g2, cable, open) };
        c.resistor (cable, gnd, 1e6);               // R29 or R32, at the second channel's jack
        c.triode (p1, g1, k, Tubes::ecc83);
        c.triode (p2, g2, k, Tubes::ecc83);
        c.capacitor (g1, p1, Tubes::gridToPlate);
        c.capacitor (g2, p2, Tubes::gridToPlate);
        c.resistor (k, gnd, 1.5e3);                 // R10
        c.capacitor (k, gnd, 22e-6);                // C10
        c.resistor (ht, rail, 22e3);                // R59
        c.capacitor (rail, gnd, 10e-6);             // C37
        c.resistor (rail, p1, 220e3);               // R57
        c.resistor (rail, p2, 220e3);               // R58

        const int top = c.node(), wiper = c.node();
        c.capacitor (p1, top, 470e-12);             // C9
        brilliantPot = Pot::add (c, gnd, wiper, top, 470e3);   // VR4
        c.capacitor (top, wiper, 120e-12);          // C8
        c.grid (wiper, nextCathode, Tubes::ecc83.grid);
        c.capacitor (wiper, gnd, Tubes::gridLoad);

        const int normalTop = c.node(), normalOut = c.node();
        c.capacitor (p2, normalTop, 47e-9);         // C11
        normalPot = Pot::add (c, gnd, normalOut, normalTop, 470e3);   // VR5
        c.resistor (normalOut, mix, 220e3);         // R6

        c.output (wiper);
        c.output (normalOut);
        c.output (k);
        c.output (p1);
        c.inputCurrent (1);
        return c;
    }

    // V7: the the top boost's gain stage, cathode follower and tone stack. In: V7's grid, the supply
    // and the mixing node
    enum { trebleWiper, toneCathode, tonePlate, follower, toneAmps };
    Netlist buildTone()
    {
        Netlist c;
        const int g = c.input(), ht = c.input(), mix = c.input();
        const int k = c.node(), pl = c.node(), rail = c.node(), f = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.resistor (k, gnd, 1.5e3);                 // R9
        const int cap = c.node();
        c.capacitor (k, cap, 22e-6);                // C7, which can be switched out: it keeps its charge, so there's no thump
        bypassSwitch = c.resistor (cap, gnd, 1.0);
        c.resistor (ht, rail, 10e3);                // R56
        c.capacitor (rail, gnd, 33e-6);             // C36
        c.resistor (rail, pl, 100e3);               // R55
        c.capacitor (pl, gnd, 10e-12);              // the follower's grid, and wiring
        c.triode (rail, pl, f, Tubes::ecc83);
        c.resistor (f, gnd, 56e3);                  // R8

        const int trebleTop = c.node(), wiper = c.node(), middle = c.node(), slope = c.node(), low = c.node();
        c.capacitor (f, trebleTop, 47e-12);         // C6
        treblePot = Pot::add (c, middle, wiper, trebleTop, 1e6);   // VR3
        c.resistor (f, slope, 100e3);               // R35
        c.capacitor (slope, middle, 22e-9);         // C4
        c.capacitor (slope, low, 22e-9);            // C5
        c.resistor (low, gnd, 10e3);                // R7
        bassPot = Pot::add (c, middle, low, gnd, 1e6);             // VR2, its wiper on R7
        c.resistor (wiper, mix, 220e3);             // R5

        c.output (wiper);
        c.output (k);
        c.output (pl);
        c.output (f);
        c.inputCurrent (1);
        return c;
    }

    // V10 and V9: Vib/Trem. V10's second half drives two phase shift networks from its plate and
    // cathode; V9's halves, their grids moved opposite ways by the oscillator, fade between the
    // two, which moves the phase: vibrato. Switched to Trem, one network is shorted out, and what's
    // left goes up and down. In: the jack, the supply and the oscillator's two sides
    enum { vibratoTop, vibratoRail, vibratoAmps };
    Netlist buildVibrato()
    {
        Netlist c;
        const int in = c.input(), ht = c.input(), sideA = c.input(), sideB = c.input();
        const int g1 = c.node(), k1 = c.node(), p1 = c.node(), x = c.node(), rail = c.node();
        c.resistor (in, g1, jackOhms);
        c.triode (p1, g1, k1, Tubes::ecc83);
        c.resistor (k1, gnd, 2.2e3);                // R24
        c.capacitor (k1, gnd, 22e-6);               // C23
        c.resistor (p1, x, 47e3);                   // R80
        c.resistor (x, rail, 100e3);                // R62
        c.resistor (ht, rail, 22e3);                // R60
        c.capacitor (rail, gnd, 33e-6);             // C38
        lfoDraw = c.resistor (rail, gnd, 60e3);     // what the oscillator takes, set to its own

        const int g2 = c.node(), k2 = c.node(), y = c.node(), p2 = c.node();
        c.capacitor (x, g2, 10e-9);                 // C30
        c.resistor (g2, y, 1e6);                    // R25
        c.triode (p2, g2, k2, Tubes::ecc83);
        c.resistor (k2, y, 2.2e3);                  // R42
        c.resistor (y, gnd, 22e3);                  // R23
        c.resistor (p2, rail, 22e3);                // R61

        const int n1 = c.node(), e1 = c.node(), n2 = c.node(), e2 = c.node();
        c.resistor (n1, gnd, 180e3);                // R20
        c.capacitor (n1, gnd, 220e-12);             // C20
        c.resistor (y, n1, 330e3);                  // R22
        c.capacitor (y, n1, 100e-12);               // C22
        c.capacitor (p2, e1, 470e-12);              // C39
        c.resistor (e1, n1, 68e3);                  // R40
        c.resistor (n2, gnd, 180e3);                // R19
        c.capacitor (n2, gnd, 690e-12);             // C18 and C19
        c.resistor (y, n2, 330e3);                  // R21
        c.capacitor (y, n2, 470e-12);               // C21
        c.capacitor (p2, e2, 2.2e-9);               // C40
        c.resistor (e2, n2, 68e3);                  // R41

        const int ga = c.node(), gb = c.node(), ha = c.node(), hb = c.node(), sw = c.node();
        c.capacitor (n1, ga, 100e-9);               // C27
        c.capacitor (n2, gb, 100e-9);               // C17
        c.capacitor (n2, sw, 100e-9);               // C16
        tremoloSwitch = c.resistor (sw, gnd, 1e9);
        c.resistor (ga, ha, 470e3);                 // R15
        c.resistor (ha, gnd, 1e6);                  // R16
        c.capacitor (sideA, ha, 100e-9);            // C28
        c.resistor (gb, hb, 470e3);                 // R17
        c.resistor (hb, gnd, 1e6);                  // R18
        c.capacitor (sideB, hb, 100e-9);            // C29

        const int k9 = c.node(), pa = c.node(), pb = c.node(), q = c.node(), out = c.node();
        c.triode (pa, ga, k9, Tubes::ecc82);
        c.triode (pb, gb, k9, Tubes::ecc82);
        c.resistor (k9, gnd, 1.5e3);                // R14
        c.resistor (pa, q, 10e3);                   // R39
        c.resistor (pb, q, 10e3);                   // R38
        c.resistor (q, out, 47e3);                  // R37
        c.capacitor (q, out, 47e-9);                // C26, as the 1960s amps had it: the drawings have 4.7n, an old mistake
        c.resistor (out, rail, 15e3);               // R36

        const int f1 = c.node(), f2 = c.node(), f3 = c.node(), top = c.node();
        c.capacitor (out, f1, 4.7e-9);              // C15 to C12, R13 to R11: takes the
        c.resistor (f1, gnd, 1e6);                  // oscillator's own rate out
        c.capacitor (f1, f2, 4.7e-9);
        c.resistor (f2, gnd, 1e6);
        c.capacitor (f2, f3, 4.7e-9);
        c.resistor (f3, gnd, 1e6);
        c.capacitor (f3, top, 4.7e-9);
        c.resistor (top, gnd, 470e3);               // VR6, its wiper in the power circuit

        c.output (top);
        c.output (rail);
        c.inputCurrent (1);
        return c;
    }

    // V11: the phase shift oscillator, and a splitter for its two sides. Runs at about 8 kHz
    static constexpr std::array<double, 3> speedOhms { 1e6, 560e3, 330e3 };   // R49, R48, R47: slow to fast (see lfo tests)
    Netlist buildLfo()
    {
        Netlist c;
        const int rail = c.input();
        const int g = c.node(), k = c.node(), pl = c.node(), a = c.node(), b = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.capacitor (k, gnd, 22e-6);                // C44
        c.resistor (k, gnd, 3.9e3);                 // R69
        c.resistor (pl, rail, 270e3);               // R66
        c.capacitor (pl, a, 10e-9);                 // C32
        c.resistor (a, gnd, 1e6);                   // R46
        c.capacitor (a, b, 10e-9);                  // C33
        speedResistor = c.resistor (b, gnd, speedOhms[1]);
        c.capacitor (b, g, 10e-9);                  // C34
        c.resistor (g, gnd, 1e6);                   // R45

        const int e = c.node(), h = c.node(), d = c.node(), g2 = c.node(), k2 = c.node(), y = c.node(), p2 = c.node();
        c.resistor (pl, e, 220e3);                  // R67
        c.capacitor (e, gnd, 100e-9);               // C43
        c.capacitor (e, h, 100e-9);                 // C41
        c.resistor (h, d, 750e3);                   // R65
        depthResistor = c.resistor (d, gnd, depthOhms (Controls().depth));   // R68 and RV1
        c.capacitor (d, gnd, 22e-9);                // C41 (the drawing has two)
        c.capacitor (d, g2, 100e-9);                // C31
        c.resistor (g2, y, 560e3);                  // R44
        c.triode (p2, g2, k2, Tubes::ecc83);
        c.resistor (k2, y, 1.5e3);                  // R43
        c.resistor (y, gnd, 22e3);                  // R64
        c.resistor (p2, rail, 22e3);                // R63

        c.output (p2);
        c.output (y);
        c.inputCurrent (0);
        return c;
    }

    // V6, V2 to V5 and the output transformer. In: Treble's and Normal's wipers, Vib/Trem's, and
    // the supply either side of the choke
    enum { speaker, plateAmps, screenAmps, mixNode, inverterA, inverterB, inverterCathode, powerCathode };
    Netlist buildPower()
    {
        Netlist c;
        const int treble = c.input(), normal = c.input(), vib = c.input(), ht = c.input(), screens = c.input();
        const int mix = c.node(), g1 = c.node(), g2 = c.node(), k = c.node(), tail = c.node(), p1 = c.node(), p2 = c.node(), rail = c.node();
        c.resistor (treble, mix, 220e3);            // R5
        c.resistor (normal, mix, 220e3);            // R6
        c.capacitor (mix, g1, 47e-9);               // C3
        c.resistor (g1, tail, 1e6);                 // R4
        const int wiper = c.node();
        vibTremSource = c.resistor (vib, wiper, 100.0);   // VR6, as seen from its wiper
        c.capacitor (wiper, g2, 47e-9);             // C2
        c.resistor (g2, tail, 1e6);                 // R2
        c.triode (p1, g1, k, Tubes::ecc83);
        c.triode (p2, g2, k, Tubes::ecc83);
        c.resistor (k, tail, 1.2e3);                // R3
        c.resistor (tail, gnd, 47e3);               // R1
        c.resistor (screens, rail, 22e3);           // R54
        c.capacitor (rail, gnd, 10e-6);             // C35
        c.resistor (rail, p1, 100e3);               // R52
        c.resistor (rail, p2, 100e3);               // R51

        const int a = c.node(), b = c.node(), cutNode = c.node();
        c.capacitor (p1, a, 100e-9);                // C25
        c.capacitor (p2, b, 100e-9);                // C24
        cutResistor = c.resistor (b, cutNode, 220e3);   // VR1
        c.capacitor (cutNode, a, 4.7e-9);           // C1
        c.resistor (a, gnd, 220e3);                 // R53
        c.resistor (b, gnd, 220e3);                 // R50

        const int cathodes = c.node(), plateA = c.node(), plateB = c.node();
        c.resistor (cathodes, gnd, 50.0);           // R70 and R71
        c.capacitor (cathodes, gnd, 220e-6);        // C47
        for (int side = 0; side < 2; ++side)
        {
            const int grid = c.node(), screen = c.node();
            c.resistor (side == 0 ? a : b, grid, 0.5 * 1.5e3);
            c.capacitor (grid, gnd, 45e-12);
            c.resistor (screens, screen, 0.5 * 100.0);
            c.pentode (side == 0 ? plateA : plateB, screen, grid, cathodes, Tubes::el84, 2.0);
        }
        const int out = c.node();
        OutputTransformer { 4000.0, 16.0, 57.0, 2.3e-3, 0.52, 25.0, 400e-12, 0.10 }.add (c, plateA, plateB, ht, out);
        load.add (c, out);

        c.output (out);
        c.inputCurrent (3);
        c.inputCurrent (4);
        c.output (mix);
        c.output (p1);
        c.output (p2);
        c.output (k);
        c.output (cathodes);
        return c;
    }

    //==============================================================================
    enum { normalKnob, brilliantKnob, trebleKnob, bassKnob, vibTremKnob, cutKnob, depthKnob };

    void applyInput (int overSamples = 0) noexcept
    {
        normalPot.set (input, volumeTaper (knobs[normalKnob].now));
        brilliantPot.set (input, volumeTaper (knobs[brilliantKnob].now));
        input.build (overSamples);
    }
    void applyTone (int overSamples = 0) noexcept
    {
        treblePot.set (tone, audioTaper (knobs[trebleKnob].now));
        bassPot.set (tone, audioTaper (knobs[bassKnob].now));
        tone.build (overSamples);
    }
    /** The three volumes' law: an audio pot's, its track in pieces, through what captures of one of these
        amps with its volumes at 3, 5, 7 and 10 give. */
    static double volumeTaper (double turn) noexcept
    {
        constexpr PotTrack track { { { 0.0, 0.0 }, { 0.3, 0.04 }, { 0.5, 0.15 }, { 0.7, 0.37 }, { 1.0, 1.0 } } };
        return alongTrack (track, turn);
    }

    void applyVibTremVolume() noexcept
    {
        vibTremShare = volumeTaper (knobs[vibTremKnob].now);
        power.setResistance (vibTremSource, 470e3 * vibTremShare * (1.0 - vibTremShare));
    }
    /** Clockwise takes the resistance out: more of the highs cancel between the two sides. */
    static constexpr double depthOhms (double knob) noexcept { return 150e3 + 470e3 * knob; }
    void applyDepth() noexcept
    {
        lfo.setResistance (depthResistor, depthOhms (knobs[depthKnob].now));
        lfo.build();
    }

    void applyCut() noexcept { power.setResistance (cutResistor, 220e3 * audioTaper (1.0 - knobs[cutKnob].now)); }

    /** Where the guitar goes. A channel with nothing in it has its first jack to ground. With the two
        linked, the cable takes the guitar from the first one's grid, through the resistor of its second
        jack, on to the other's first jack: past 68k, 68k and 34k, which costs it some highs. */
    void applyJacks() noexcept
    {
        const bool toBoth = controls.channel == Controls::brilliantToNormal || controls.channel == Controls::normalToBrilliant;
        const bool normalFirst = controls.channel == Controls::normal || controls.channel == Controls::normalToBrilliant;
        const auto set = [this] (int k, double ohms) { input.setResistance (jacks[(size_t) k], ohms); };
        const int first = normalFirst ? 1 : 0, other = 1 - first;
        set (first, toBoth ? jackResistor : jackOhms);
        set (other, open);
        set (2 + first, open);
        set (2 + other, toBoth ? open : jackOhms);
        set (4 + first, toBoth ? jackResistor : open);
        set (4 + other, toBoth ? jackOhms : open);
        input.build();
    }

    void applySwitches() noexcept
    {
        if (runningChannel != controls.channel)
        {
            runningChannel = controls.channel;
            applyJacks();
        }
        if (runningSpeed != controls.speed)
        {
            runningSpeed = std::clamp (controls.speed, 0, 2);
            lfo.setResistance (speedResistor, speedOhms[(size_t) runningSpeed]);
            lfo.build();
        }
        if (runningTremolo != (controls.tremolo ? 1 : 0))
        {
            runningTremolo = controls.tremolo ? 1 : 0;
            vibrato.setResistance (tremoloSwitch, controls.tremolo ? 1.0 : 1e9);
            vibrato.build();
        }
        if (runningBypassCap != (controls.bypassCap ? 1 : 0))
        {
            runningBypassCap = controls.bypassCap ? 1 : 0;
            tone.setResistance (bypassSwitch, controls.bypassCap ? 1.0 : 1e9);
            tone.build();
        }
    }

    void moveKnobs() noexcept
    {
        std::array<bool, 7> moved;
        for (size_t k = 0; k < knobs.size(); ++k)
            moved[k] = knobs[k].glide (knobAmount);
        constexpr int overSamples = factor * controlInterval;
        if (moved[normalKnob] || moved[brilliantKnob])
            applyInput (overSamples);
        if (moved[trebleKnob] || moved[bassKnob])
            applyTone (overSamples);
        vibTremStep = 0.0;
        if (moved[vibTremKnob])
        {
            const double from = vibTremShare;
            applyVibTremVolume();
            vibTremStep = (vibTremShare - from) / overSamples;
            vibTremShare = from;
        }
        if (moved[cutKnob])
            applyCut();
        if (moved[depthKnob])
            applyDepth();
        if (moved[vibTremKnob] || moved[cutKnob])
            power.build (overSamples);
    }

    void stepLfo() noexcept
    {
        if (++lfoCount >= lfoInterval)
        {
            lfoCount = 0;
            lfoFrom = lfoTo;
            lfo.step ({ restV[vibratoRail] }, lfoTo);
        }
    }

    Controls controls;
    std::array<Knob, 7> knobs;
    double sampleRate = 48000.0, dt = 1.0, knobAmount = 1.0, vibTremShare = 0.0, vibTremStep = 0.0, preampAmps = 0.0;
    int countdown = 0, lfoInterval = 1, lfoCount = 0, runningChannel = -1, runningSpeed = -1, runningTremolo = -1, runningBypassCap = -1;

    Pot brilliantPot, normalPot, treblePot, bassPot;
    std::array<int, 6> jacks {};   // the guitar to each grid, each grid to ground, each grid to the cable
    int tremoloSwitch = 0, bypassSwitch = 0, speedResistor = 0, depthResistor = 0, vibTremSource = 0, cutResistor = 0, lfoDraw = 0;

    using InputCircuit = Solver<8, 5, 4, 5>;
    using ToneCircuit = Solver<6, 4, 3, 5>;
    using VibratoCircuit = Solver<19, 8, 4, 3>;
    using LfoCircuit = Solver<8, 4, 1, 3>;
    using PowerCircuit = Solver<18, 11, 5, 8>;
    using LfoOutputs = typename LfoCircuit::Outputs;
    InputCircuit input;
    ToneCircuit tone;
    VibratoCircuit vibrato;
    LfoCircuit lfo;
    PowerCircuit power;
    Supply supply { 150.0, 47e-6, 10.0, 200.0, 22e-6 }, restingSupply = supply;   // C45, the choke, C46

    typename InputCircuit::Outputs i {}, restI {};
    typename ToneCircuit::Outputs t {}, restT {};
    typename VibratoCircuit::Outputs v {}, restV {};
    typename PowerCircuit::Outputs p {}, restP {};
    LfoOutputs l {}, lfoRest {}, lfoFrom {}, lfoTo {};
    typename InputCircuit::State restingInput;
    typename ToneCircuit::State restingTone;
    typename VibratoCircuit::State restingVibrato;
    typename LfoCircuit::State restingLfo;
    typename PowerCircuit::State restingPower;
    SaturationDsp::Oversampler<factor> oversampler;
};

//==============================================================================
/** A reverb tank's springs: each a long line that delays the highs more than the lows, up to its
    cutoff, and sends what arrives back again (after Valimaki, Parker and Abel, "Parametric
    Spring Reverberation Effect", JAES 2010). The drawing has only "Reverb Unit": the lengths, decay
    and cutoffs are those of the long-decay tank the amp came with, about. */
class SpringTank
{
public:
    void prepare (double sampleRate)
    {
        springs[0].prepare (sampleRate, 0.033, 4300.0, 2.6);
        springs[1].prepare (sampleRate, 0.041, 4000.0, 2.9);
        reset();
    }
    void reset() noexcept
    {
        for (auto& s : springs)
            s.reset();
    }
    double process (double x) noexcept { return 0.5 * (springs[0].process (x) - springs[1].process (x)); }

private:
    static constexpr int sections = 80;
    static constexpr double coefficient = 0.62;

    struct Spring
    {
        void prepare (double sampleRate, double seconds, double cutoff, double decaySeconds)
        {
            // Each section an all-pass of a stretched unit delay, K samples, so that the chirp's end is at the cutoff
            const double k = std::max (1.5, sampleRate / (2.0 * cutoff));
            stretch = std::max (1, (int) std::floor (k - 0.5));
            const double part = k - stretch;
            fraction = (1.0 - part) / (1.0 + part);
            lines.assign ((size_t) (sections * stretch), 0.0);
            const double lowDelay = sections * k * (1.0 - coefficient) / (1.0 + coefficient);
            const int oneWay = std::max (1, (int) std::round (seconds * sampleRate - lowDelay));
            arrival.assign ((size_t) oneWay, 0.0);
            loop.assign ((size_t) std::max (1, (int) std::round (2.0 * seconds * sampleRate - lowDelay)), 0.0);
            feedback = -std::pow (10.0, -3.0 * 2.0 * seconds / decaySeconds);
            const double q[3] { 0.5176, 0.7071, 1.9319 };
            for (size_t n = 0; n < 3; ++n)
                lowPass[n].setLowPass (0.95 * cutoff, q[n], sampleRate);
            highPass.setHighPass (90.0, 0.7071, sampleRate);
        }
        void reset() noexcept
        {
            for (auto* line : { &lines, &arrival, &loop })
                std::fill (line->begin(), line->end(), 0.0);
            inner.fill ({});
            for (auto& b : lowPass)
                b.reset();
            highPass.reset();
            at = arriving = looping = 0;
        }
        double process (double x) noexcept
        {
            double y = highPass.process (x) + feedback * loop[(size_t) looping];
            double* slot = lines.data() + at * sections;
            for (int n = 0; n < sections; ++n)
            {
                // (a + A(z) z^-K) / (1 + a A(z) z^-K), A the fraction's all-pass
                auto& f = inner[(size_t) n];
                const double late = slot[n];
                const double delayed = fraction * late + f.x - fraction * f.y;
                f.x = late;
                f.y = delayed;
                const double w = y - coefficient * delayed;
                slot[n] = w;
                y = coefficient * w + delayed;
            }
            if (++at >= stretch)
                at = 0;
            for (auto& b : lowPass)
                y = b.process (y);
            loop[(size_t) looping] = y;
            if (++looping >= (int) loop.size())
                looping = 0;
            const double out = arrival[(size_t) arriving];
            arrival[(size_t) arriving] = y;
            if (++arriving >= (int) arrival.size())
                arriving = 0;
            return out;
        }

        struct Inner { double x = 0.0, y = 0.0; };
        std::vector<double> lines, arrival, loop;
        std::array<Inner, sections> inner {};
        std::array<SaturationDsp::Biquad, 3> lowPass;
        SaturationDsp::Biquad highPass;
        int stretch = 1, at = 0, arriving = 0, looping = 0;
        double fraction = 0.0, feedback = 0.0;
    };
    std::array<Spring, 2> springs;
};

//==============================================================================
/** The American combo's controls, 0 to 1. Each channel has its own on the amp; here they're the chosen one's. */
struct American85Controls
{
    enum Channel { vibrato, normal };
    int channel = vibrato;
    double volume = 0.3, treble = 0.6, middle = 0.5, bass = 0.4, reverb = 0.3, speed = 0.5, intensity = 0.5;
    bool bright = false, vibratoOn = false;   // the switch, and the pedal
};

template <int factor>
class American85
{
public:
    using Controls = American85Controls;
    static constexpr double ratedPeakVolts = 26.1;      // 85 W into 4 ohms
    static constexpr double idleSupply = 460.0, bias = -52.0;
    using Oscillator = TremoloDsp::AmpOscillator<TremoloDsp::OpticalDesignAt<458>>;

    /** Two of 8 ohms in parallel, by the data sheet of a 12-inch ceramic speaker of the kind: 6.05 ohms,
        a resonance at 113 Hz with a Q of 7.52 and 42.5 ohms, and 0.9 mH at 1 kHz. The resonance's height is
        10 ohms here, as captures of a real one have about 3 dB less near 100 Hz than the data sheet's gives.
        Set before prepare(). */
    Speakers load { 3.03, 0.09e-3, 7.0, 0.35e-3, 113.0, 1.77, 5.0 };

    static double speedHz (double speed) noexcept { return Oscillator::speedHz (speed); }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const double fast = factor * sampleRate;
        dt = 1.0 / fast;
        knobAmount = 1.0 - std::exp (-controlInterval / (knobSeconds * sampleRate));
        cellAmount = 1.0 - std::exp (-1.0 / (0.05 * fast));

        input.prepare (buildInput(), fast);
        second.prepare (buildSecond(), fast);
        mixer.prepare (buildMixer(), fast);
        normal.prepare (buildNormal(), fast);
        driver.prepare (buildDriver(), fast);
        recovery.prepare (buildRecovery(), sampleRate);
        power.prepare (buildPower(), fast);
        tank.prepare (sampleRate);
        oscillator.prepare (fast);
        mixer.setConductance (dark);

        supply.settle (idleSupply, 0.1, 0.03);
        railC = 450.0;
        railD = 410.0;
        for (int round = 0; round < 60; ++round)
        {
            const bool first = round == 0;
            i = input.settle ({ 0.0, railD, s[secondCathode] }, first);
            s = second.settle ({ 0.0, railD, 0.0, d[driverCathode], m[mixerCathode] }, first);
            m = mixer.settle ({ 0.0, railD }, first);
            o = normal.settle ({ 0.0, railD }, first);
            d = driver.settle ({ 0.0, supply.second }, first);
            r = recovery.settle ({ 0.0, railD }, first);
            p = power.settle ({ 0.0, 0.0, supply.first, supply.second, railC, bias }, first);

            // Four stages and the reverb's two on rail D; in use, the chosen channel's are
            // followed, and the others taken as they are at rest
            const double dAmps = 2.0 * i[inputAmps] + s[secondAmps] + o[normalAmps] + m[mixerAmps] + r[recoveryAmps];
            const double cAmps = dAmps + p[inverterAmps];
            const double before = supply.second + railC + railD;
            supply.settle (idleSupply, p[plateAmps], p[screenAmps] + d[driverAmps] + cAmps);
            railC = 0.5 * (railC + supply.second - railOhmsC * cAmps);
            railD = 0.5 * (railD + railC - railOhmsD * dAmps);
            othersVibrato = i[inputAmps] + o[normalAmps] + r[recoveryAmps];
            othersNormal = i[inputAmps] + s[secondAmps] + m[mixerAmps] + r[recoveryAmps];
            if (round > 8 && std::abs (supply.second + railC + railD - before) < 1e-7)
                break;
        }
        resting = { input.getState(), second.getState(), mixer.getState(), normal.getState(), driver.getState(), recovery.getState(), power.getState(),
                    supply, railC, railD, i, s, m, o, d, r, p };
        reset();
    }

    void setControls (const Controls& c) noexcept
    {
        const double targets[] { c.volume, c.treble, c.middle, c.bass, c.reverb, c.intensity };
        for (size_t k = 0; k < knobs.size(); ++k)
            knobs[k].target = std::clamp (targets[k], 0.0, 1.0);
        controls = c;
        oscillator.setRate (c.speed, 0.0);
    }

    void reset() noexcept
    {
        for (auto& k : knobs)
            k.now = k.target;
        input.setState (resting.input);
        second.setState (resting.second);
        mixer.setState (resting.mixer);
        normal.setState (resting.normal);
        driver.setState (resting.driver);
        recovery.setState (resting.recovery);
        power.setState (resting.power);
        supply = resting.supply; railC = resting.railC; railD = resting.railD;
        i = resting.i; s = resting.s; m = resting.m; o = resting.o; d = resting.d; r = resting.r; p = resting.p;
        tank.reset();
        oscillator.reset();
        oversampler.reset();
        cell = dark;
        reverbFrom = reverbTo = 0.0;
        countdown = 0;
        runningBright = controls.bright;
        runningChannel = -1;
        applyInput();
        applyReverb();
        applyIntensity();
        applyChannel();
    }

    void process (double* samples, int numSamples) noexcept
    {
        if (runningBright != controls.bright)
        {
            runningBright = controls.bright;
            applyInput (factor * switchSamples);
        }
        applyChannel();
        const bool onNormal = runningChannel == Controls::normal;
        const auto never = [] (double&) { return false; };

        for (int n = 0; n < numSamples; ++n)
        {
            if (--countdown <= 0)
            {
                countdown = controlInterval;
                moveKnobs();
            }

            std::array<double, factor> steps;
            oversampler.up (samples[n], steps.data());
            double coil = 0.0, along = 0.0;
            for (auto& x : steps)
            {
                double fromVibrato = 0.0, fromNormal = 0.0, dAmps;
                if (onNormal)
                {
                    input.step ({ x, railD, o[normalCathode] }, i);
                    normal.step ({ i[volumeWiper], railD }, o);
                    fromNormal = o[normalOut];
                    dAmps = i[inputAmps] + o[normalAmps] + othersNormal;
                }
                else
                {
                    along += 1.0 / factor;
                    const double wet = reverbFrom + along * (reverbTo - reverbFrom);
                    input.step ({ x, railD, s[secondCathode] }, i);
                    second.step ({ i[volumeWiper], railD, wet, d[driverCathode], m[mixerCathode] }, s);
                    driver.step ({ s[driverGrid], supply.second }, d);
                    coil += d[coilVolts];

                    // The photocell; with the pedal off it goes dark
                    const double lit = oscillator.next (never)[0];
                    cell += cellAmount * ((controls.vibratoOn ? 1.0 : 0.0) - cell);
                    mixer.setConductance (dark + cell * (lit - dark));
                    mixer.step ({ s[mixerGrid], railD }, m);
                    fromVibrato = m[mixerOut];
                    dAmps = s[secondAmps] + m[mixerAmps] + i[inputAmps] + othersVibrato;
                }
                power.step ({ fromVibrato, fromNormal, supply.first, supply.second, railC, bias }, p);

                const double toD = (railC - railD) / railOhmsD, toC = (supply.second - railC) / railOhmsC;
                supply.step (p[plateAmps], p[screenAmps] + d[driverAmps] + toC, dt);
                railC += dt / railFarads * (toC - toD - p[inverterAmps]);
                railD += dt / railFarads * (toD - dAmps);
                x = p[speaker];
            }
            samples[n] = oversampler.down (steps.data());

            if (! onNormal)
            {
                // The tank and its recovery stage, at the host's rate: nothing in them is above 5 kHz
                recovery.step ({ tankVolts * tank.process (coil / factor), railD }, r);
                reverbFrom = reverbTo;
                reverbTo = r[reverbWiper];
            }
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
        double supply, screens, railC, railD, inputPlate, inputCathode, secondPlate, secondCathode, mixerPlate, driverCathode, recoveryPlate,
               inverterPlateA, inverterPlateB, inverterCathode, powerAmps;
    };
    Voltages atRest() const noexcept
    {
        const auto& q = resting;
        return { q.supply.first, q.supply.second, q.railC, q.railD, q.i[inputPlate], q.i[inputCathode], q.s[secondPlate], q.s[secondCathode], q.m[mixerPlate],
                 q.d[driverCathode], q.r[recoveryPlate], q.p[inverterA], q.p[inverterB], q.p[inverterCathode], q.p[plateAmps] };
    }

    int worstIterations() const noexcept
    {
        return std::max ({ input.worstIterations(), second.worstIterations(), mixer.worstIterations(), normal.worstIterations(),
                           driver.worstIterations(), power.worstIterations() });
    }
    int unsolvedSamples() const noexcept
    {
        return input.unsolvedSamples() + second.unsolvedSamples() + mixer.unsolvedSamples() + normal.unsolvedSamples()
             + driver.unsolvedSamples() + recovery.unsolvedSamples() + power.unsolvedSamples();
    }

private:
    static constexpr int gnd = Netlist::ground;
    static constexpr double jackOhms = 34e3;            // 68k and 68k
    static constexpr double railOhmsC = 1e3, railOhmsD = 4.7e3, railFarads = 20e-6;
    // Two triodes share each 820 ohms and 25 uF; with one of them playing, 1640 ohms each gives its bias
    static constexpr double sharedCathodeOhms = 2.0 * 820.0;
    static constexpr double dark = 1.0 / TremoloDsp::OpticalDesign::cellDark;
    // The tank's output for a volt across the driving coil's resistance: assumed, for a reverb as loud
    // as the dry sound with Reverb a little past the middle
    static constexpr double tankVolts = 0.15;

    // A channel's first stage and tone stack. In: the jack, rail D and the next cathode
    enum { volumeWiper, inputCathode, inputPlate, inputAmps };
    Netlist buildInput()
    {
        Netlist c;
        const int in = c.input(), rail = c.input(), nextCathode = c.input();
        const int g = c.node(), k = c.node(), pl = c.node();
        c.resistor (in, g, jackOhms);
        c.triode (pl, g, k, Tubes::ecc83);
        c.capacitor (g, pl, Tubes::gridToPlate);
        c.resistor (k, gnd, 1.5e3);
        c.capacitor (k, gnd, 25e-6);
        c.resistor (rail, pl, 100e3);

        const int slope = c.node(), trebleTop = c.node(), wiper = c.node(), low = c.node(), mid = c.node();
        c.capacitor (pl, trebleTop, 250e-12);
        treblePot = Pot::add (c, low, wiper, trebleTop, 250e3);
        c.resistor (pl, slope, 100e3);
        c.capacitor (slope, low, 0.1e-6);
        c.capacitor (slope, mid, 0.047e-6);
        bassResistor = c.resistor (low, mid, 125e3);
        middleResistor = c.resistor (mid, gnd, 5e3);

        const int next = c.node(), b = c.node();
        volumePot = Pot::add (c, gnd, next, wiper, 1e6);
        c.capacitor (wiper, b, 120e-12);
        brightSwitch = c.resistor (b, next, 1e10);
        c.grid (next, nextCathode, Tubes::ecc83.grid);
        c.capacitor (next, gnd, Tubes::gridLoad);

        c.output (next);
        c.output (k);
        c.output (pl);
        c.inputCurrent (1);
        return c;
    }

    // Vibrato's second stage, which feeds the reverb and the mixer. In: its grid, rail D, the
    // reverb's wiper, and the driver's and the mixer's cathodes
    enum { driverGrid, mixerGrid, secondCathode, secondPlate, secondAmps };
    Netlist buildSecond()
    {
        Netlist c;
        const int g = c.input(), rail = c.input(), wet = c.input(), driverK = c.input(), mixerK = c.input();
        const int k = c.node(), pl = c.node(), x = c.node(), dg = c.node(), mg = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.resistor (k, gnd, sharedCathodeOhms);
        c.capacitor (k, gnd, 25e-6);
        c.resistor (rail, pl, 100e3);
        c.capacitor (pl, x, 0.02e-6);
        c.capacitor (x, dg, 500e-12);
        c.resistor (dg, gnd, 1e6);
        c.grid (dg, driverK, Tubes::ecc81.grid, 2.0);
        c.capacitor (dg, gnd, 2.0 * Tubes::gridLoad);
        c.resistor (x, mg, 3.3e6);
        c.capacitor (x, mg, 10e-12);
        c.resistor (mg, gnd, 220e3);
        c.resistor (mg, wet, 470e3);
        c.grid (mg, mixerK, Tubes::ecc83.grid);
        c.capacitor (mg, gnd, Tubes::gridLoad);

        c.output (dg);
        c.output (mg);
        c.output (k);
        c.output (pl);
        c.inputCurrent (1);
        return c;
    }

    // What a channel's output works into: its 220k, and the other channel's
    static constexpr double mixingLoad = 220e3 + 250e3;

    // The dry and wet mixer, with Intensity and the photocell. In: its grid and rail D
    enum { mixerOut, mixerCathode, mixerPlate, mixerAmps };
    Netlist buildMixer()
    {
        Netlist c;
        const int g = c.input(), rail = c.input();
        const int k = c.node(), pl = c.node(), out = c.node(), wiper = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.resistor (k, gnd, sharedCathodeOhms);
        c.capacitor (k, gnd, 25e-6);
        c.resistor (rail, pl, 100e3);
        c.capacitor (pl, out, 0.1e-6);
        intensityPot = Pot::add (c, gnd, wiper, out, TremoloDsp::Optical::intensityPot);
        c.conductance (wiper, gnd);
        c.resistor (out, gnd, mixingLoad);

        c.output (out);
        c.output (k);
        c.output (pl);
        c.inputCurrent (1);
        return c;
    }

    // Normal's second stage. In: its grid and rail D
    enum { normalOut, normalCathode, normalPlate, normalAmps };
    Netlist buildNormal()
    {
        Netlist c;
        const int g = c.input(), rail = c.input();
        const int k = c.node(), pl = c.node(), out = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.resistor (k, gnd, sharedCathodeOhms);
        c.capacitor (k, gnd, 25e-6);
        c.resistor (rail, pl, 100e3);
        c.capacitor (pl, out, 0.047e-6);
        c.resistor (out, gnd, mixingLoad);

        c.output (out);
        c.output (k);
        c.output (pl);
        c.inputCurrent (1);
        return c;
    }

    // The reverb's driver, both halves of a 12AT7, and its transformer into the tank's coil. In:
    // its grid and the supply. The coil's force goes with its current: the volts across its resistance
    enum { coilVolts, driverCathode, driverAmps };
    Netlist buildDriver()
    {
        Netlist c;
        const int g = c.input(), ht = c.input();
        const int k = c.node(), pl = c.node(), a = c.node(), b = c.node(), out = c.node(), coil = c.node();
        c.triode (pl, g, k, Tubes::ecc81, 2.0);
        c.resistor (k, gnd, 2.2e3);
        c.capacitor (k, gnd, 25e-6);
        constexpr double ratio = 25e3 / 8.0;            // assumed, as are the rest of the transformer and the coil
        c.capacitor (pl, gnd, 200e-12);
        c.resistor (ht, a, 1.5e3);
        c.inductor (a, b, 0.15);
        c.winding (b, pl, out, std::sqrt (ratio));
        c.inductor (out, gnd, 15.0 / ratio);
        c.inductor (out, coil, 1.27e-3);                // 8 ohms at 1 kHz
        c.resistor (coil, gnd, 0.81);

        c.output (coil);
        c.output (k);
        c.inputCurrent (1);
        return c;
    }

    // The reverb's recovery stage and Reverb. In: the tank and rail D
    enum { reverbWiper, recoveryPlate, recoveryAmps };
    Netlist buildRecovery()
    {
        Netlist c;
        const int g = c.input(), rail = c.input();
        const int k = c.node(), pl = c.node(), top = c.node(), wiper = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.resistor (k, gnd, sharedCathodeOhms);
        c.capacitor (k, gnd, 25e-6);
        c.resistor (rail, pl, 100e3);
        c.capacitor (pl, top, 0.003e-6);
        reverbPot = Pot::add (c, gnd, wiper, top, 100e3);
        c.resistor (wiper, gnd, 470e3 + 200e3);

        c.output (wiper);
        c.output (pl);
        c.inputCurrent (1);
        return c;
    }

    // The phase inverter, power tubes, output transformer and feedback. In: the two channels, the
    // supply either side of the choke, rail C and the bias
    enum { speaker, plateAmps, screenAmps, inverterAmps, inverterA, inverterB, inverterCathode };
    Netlist buildPower()
    {
        Netlist c;
        const int vib = c.input(), norm = c.input(), ht = c.input(), screens = c.input(), rail = c.input(), biasNode = c.input();
        const int mix = c.node(), g1 = c.node(), g2 = c.node(), k = c.node(), tail = c.node(), fb = c.node(), p1 = c.node(), p2 = c.node(), out = c.node();
        vibratoMix = c.resistor (vib, mix, 220e3);
        normalMix = c.resistor (norm, mix, 220e3);
        c.capacitor (mix, g1, 0.001e-6);
        c.resistor (g1, tail, 1e6);
        c.triode (p1, g1, k, Tubes::ecc81);
        c.triode (p2, g2, k, Tubes::ecc81);
        c.resistor (k, tail, 470.0);
        c.resistor (tail, fb, 22e3);
        c.resistor (g2, tail, 1e6);
        c.capacitor (fb, g2, 0.1e-6);
        c.resistor (fb, gnd, 100.0);
        c.resistor (out, fb, 820.0);
        c.resistor (rail, p1, 82e3);
        c.resistor (rail, p2, 100e3);

        const int plateA = c.node(), plateB = c.node();
        for (int side = 0; side < 2; ++side)
        {
            const int a = c.node(), grid = c.node(), screen = c.node();
            c.capacitor (side == 0 ? p1 : p2, a, 0.1e-6);
            c.resistor (a, biasNode, 220e3);
            c.resistor (a, grid, 0.5 * 1.5e3);
            c.capacitor (grid, gnd, 40e-12);
            c.resistor (screens, screen, 0.5 * 470.0);
            c.pentode (side == 0 ? plateA : plateB, screen, grid, gnd, Tubes::sixL6GC, 2.0);
        }
        OutputTransformer { 2000.0, 4.0, 11.4, 0.65e-3, 0.41, 12.0, 600e-12, 0.13 }.add (c, plateA, plateB, ht, out);
        load.add (c, out);

        c.output (out);
        c.inputCurrent (2);
        c.inputCurrent (3);
        c.inputCurrent (4);
        c.output (p1);
        c.output (p2);
        c.output (k);
        return c;
    }

    //==============================================================================
    enum { volumeKnob, trebleKnob, middleKnob, bassKnob, reverbKnob, intensityKnob };

    // Volume's and Treble's pots are marked 2-35 on the drawing: a faster audio taper, 30% at the middle (its
    // shape either side is assumed). Bass and Middle are ordinary audio pots, their law fitted to Middle's in
    // 20 captures of a later one of these amps with its knobs at known places
    static constexpr PotTrack fastTrack { { { 0.0, 0.0 }, { 0.25, 0.12 }, { 0.5, 0.3 }, { 0.75, 0.58 }, { 1.0, 1.0 } } };
    static constexpr PotTrack audioTrack { { { 0.0, 0.0 }, { 0.5, 0.11 }, { 0.7, 0.26 }, { 0.8, 0.5 }, { 1.0, 1.0 } } };

    void applyInput (int overSamples = 0) noexcept
    {
        volumePot.set (input, alongTrack (fastTrack, knobs[volumeKnob].now));
        treblePot.set (input, alongTrack (fastTrack, knobs[trebleKnob].now));
        input.setResistance (middleResistor, 10e3 * alongTrack (audioTrack, knobs[middleKnob].now));
        input.setResistance (bassResistor, 250e3 * alongTrack (audioTrack, knobs[bassKnob].now));
        input.setResistance (brightSwitch, runningBright ? 1.0 : 1e10);
        input.build (overSamples);
    }
    void applyReverb (int overSamples = 0) noexcept
    {
        reverbPot.set (recovery, knobs[reverbKnob].now);
        recovery.build (overSamples);
    }
    void applyIntensity (int overSamples = 0) noexcept
    {
        intensityPot.set (mixer, TremoloDsp::Optical::wiperToGround (knobs[intensityKnob].now) / TremoloDsp::Optical::intensityPot);
        mixer.build (overSamples);
    }
    /** The channel that isn't played is its 220k, and its last plate's 38k, to ground. */
    void applyChannel() noexcept
    {
        if (runningChannel == controls.channel)
            return;
        runningChannel = controls.channel;
        const bool onNormal = runningChannel == Controls::normal;
        power.setResistance (vibratoMix, onNormal ? 240e3 : 220e3);   // Intensity's 50k is across it
        power.setResistance (normalMix, onNormal ? 220e3 : 258e3);
        power.build();
    }

    void moveKnobs() noexcept
    {
        std::array<bool, 6> moved;
        for (size_t k = 0; k < knobs.size(); ++k)
            moved[k] = knobs[k].glide (knobAmount);
        constexpr int overSamples = factor * controlInterval;
        if (moved[volumeKnob] || moved[trebleKnob] || moved[middleKnob] || moved[bassKnob])
            applyInput (overSamples);
        if (moved[reverbKnob])
            applyReverb (controlInterval);   // at the host's rate
        if (moved[intensityKnob])
            applyIntensity (overSamples);
    }

    Controls controls;
    std::array<Knob, 6> knobs;
    double sampleRate = 48000.0, dt = 1.0, knobAmount = 1.0, cellAmount = 1.0;
    int countdown = 0, runningChannel = -1;
    bool runningBright = false;

    Pot volumePot, treblePot, intensityPot, reverbPot;
    int bassResistor = 0, middleResistor = 0, brightSwitch = 0, vibratoMix = 0, normalMix = 0;

    using InputCircuit = Solver<7, 3, 3, 4>;
    using SecondCircuit = Solver<6, 4, 5, 5>;
    using MixerCircuit = Solver<2, 3, 2, 4>;
    using NormalCircuit = Solver<2, 2, 2, 4>;
    using DriverCircuit = Solver<5, 2, 2, 3>;
    using RecoveryCircuit = Solver<2, 2, 2, 3>;
    using PowerCircuit = Solver<15, 11, 6, 7>;
    InputCircuit input;
    SecondCircuit second;
    MixerCircuit mixer;
    NormalCircuit normal;
    DriverCircuit driver;
    RecoveryCircuit recovery;
    PowerCircuit power;
    SpringTank tank;
    Oscillator oscillator;
    Supply supply { 130.0, 35e-6, 4.0, 80.0, 20e-6 };

    typename InputCircuit::Outputs i {};
    typename SecondCircuit::Outputs s {};
    typename MixerCircuit::Outputs m {};
    typename NormalCircuit::Outputs o {};
    typename DriverCircuit::Outputs d {};
    typename RecoveryCircuit::Outputs r {};
    typename PowerCircuit::Outputs p {};
    double railC = 450.0, railD = 410.0, cell = 0.0, reverbFrom = 0.0, reverbTo = 0.0;
    double othersVibrato = 0.0, othersNormal = 0.0;    // rail D's current for the stages that aren't run

    struct Resting
    {
        typename InputCircuit::State input;
        typename SecondCircuit::State second;
        typename MixerCircuit::State mixer;
        typename NormalCircuit::State normal;
        typename DriverCircuit::State driver;
        typename RecoveryCircuit::State recovery;
        typename PowerCircuit::State power;
        Supply supply;
        double railC, railD;
        typename InputCircuit::Outputs i;
        typename SecondCircuit::Outputs s;
        typename MixerCircuit::Outputs m;
        typename NormalCircuit::Outputs o;
        typename DriverCircuit::Outputs d;
        typename RecoveryCircuit::Outputs r;
        typename PowerCircuit::Outputs p;
    } resting { {}, {}, {}, {}, {}, {}, {}, supply, 450.0, 410.0, {}, {}, {}, {}, {}, {}, {} };
    SaturationDsp::Oversampler<factor> oversampler;
};

//==============================================================================
/** One of the amps, finely or lightly oversampled, to about 384 or 192 kHz whatever the host's rate, as
    AmpDsp::Amp is; mono, and with the levels in and out. The two take turns: the one switched to starts
    from rest, so the caller fades around a switch. */
template <template <int> class AmpAt>
class Combo
{
public:
    using Controls = typename AmpAt<4>::Controls;

    /** Off the audio thread. */
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        fineFactor = sampleRate < 60000.0 ? 8 : sampleRate < 120000.0 ? 4 : 2;
        lightFactor = sampleRate < 60000.0 ? 4 : 2;
        smoothing = SaturationDsp::smoothingFor (0.02, sampleRate);
        const auto make = [this] (auto& amp, int factor)
        {
            if (factor != fineFactor && factor != lightFactor)
            {
                amp.reset();
                return;
            }
            if (amp == nullptr)
                amp = std::make_unique<typename std::decay_t<decltype (amp)>::element_type>();
            amp->setControls (controls);
            amp->prepare (sampleRate);
        };
        make (eight, 8);
        make (four, 4);
        make (two, 2);
        reset();
    }

    void reset() noexcept
    {
        withRunning ([] (auto& amp) { amp.reset(); });
        input.snap();
        output.snap();
        late = 0.0;
        quiet = 0;
    }

    void setControls (const Controls& c, double inputDb, double outputDb) noexcept
    {
        controls = c;
        input.target = SaturationDsp::gainFor (inputDb) * voltsAtFullScale;
        output.target = SaturationDsp::gainFor (outputDb) * levelAtRated / AmpAt<4>::ratedPeakVolts;
        withRunning ([&c] (auto& amp) { amp.setControls (c); });
    }

    /** Starts from rest with these controls, the sound brought in from nothing. */
    void startSoftly (bool shouldBeFine) noexcept
    {
        fine = shouldBeFine;
        withRunning ([this] (auto& amp) { amp.setControls (controls); });
        reset();
        input.current = 0.0;
    }

    bool isFine() const noexcept     { return fine; }
    int getFactor() const noexcept   { return fine ? fineFactor : lightFactor; }

    /** In place. Real-time. */
    void process (float* data, int numSamples) noexcept
    {
        std::array<double, 64> piece;
        for (int start = 0; start < numSamples; start += (int) piece.size())
        {
            const int length = std::min ((int) piece.size(), numSamples - start);
            float* const x = data + start;

            // Silence in for a second, and nothing left coming out: it stays as it is until there's a sound
            const bool silentIn = std::all_of (x, x + length, [] (float v) { return std::abs (v) < 1e-7f; });
            if (! silentIn)
                quiet = 0;
            else if (quiet > sampleRate)
            {
                std::fill (x, x + length, 0.0f);
                continue;
            }

            for (int n = 0; n < length; ++n)
            {
                input.step (smoothing);
                piece[(size_t) n] = SaturationDsp::softLimit (SaturationDsp::finiteOrZero (x[n]), 16.0, 0.5) * input.current;
            }
            withRunning ([&] (auto& amp) { amp.process (piece.data(), length); });

            float loudest = 0.0f;
            for (int n = 0; n < length; ++n)
            {
                output.step (smoothing);
                double y = piece[(size_t) n] * output.current;
                if (getFactor() == 2)   // its round trip is a sample shorter than the others'
                    std::swap (y, late);
                x[n] = (float) y;
                loudest = std::max (loudest, std::abs (x[n]));
            }
            if (silentIn)
                quiet = loudest < 1e-5f ? quiet + length : 0;
        }
    }

private:
    template <typename Work>
    void withRunning (Work&& work) noexcept
    {
        const int factor = getFactor();
        if (factor == 8 && eight != nullptr)     work (*eight);
        else if (factor == 4 && four != nullptr) work (*four);
        else if (factor == 2 && two != nullptr)  work (*two);
    }

    std::unique_ptr<AmpAt<8>> eight;
    std::unique_ptr<AmpAt<4>> four;
    std::unique_ptr<AmpAt<2>> two;
    Controls controls;
    SaturationDsp::Smoothed input, output;
    double sampleRate = 48000.0, smoothing = 0.0, late = 0.0;
    int fineFactor = 8, lightFactor = 4, quiet = 0;
    bool fine = false;
};

/** An amp's response to a quiet sound, from the guitar to the speakers' terminals: decibels at count
    frequencies, evenly spaced from lowHz to highHz on a log scale. For the editor's picture, off the
    message thread. Allocates. */
template <template <int> class AmpAt>
std::vector<double> previewResponse (const typename AmpAt<4>::Controls& controls, double lowHz, double highHz, int count)
{
    constexpr double rate = 48000.0, quiet = 3e-5;
    constexpr int length = 6000;
    auto amp = std::make_unique<AmpAt<4>>();
    amp->setControls (controls);
    amp->prepare (rate);
    std::vector<double> click ((size_t) length, 0.0), nothing ((size_t) length, 0.0);
    click[0] = quiet;
    amp->process (click.data(), length);
    amp->reset();
    amp->process (nothing.data(), length);

    std::vector<double> result;
    for (int k = 0; k < count; ++k)
    {
        const double w = 2.0 * SaturationDsp::pi * lowHz * std::pow (highHz / lowHz, (double) k / std::max (1, count - 1)) / rate;
        const double cosine = std::cos (w), sine = std::sin (w);
        double re = 0.0, im = 0.0, c = 1.0, s = 0.0;
        for (size_t n = 0; n < click.size(); ++n)
        {
            const double x = click[n] - nothing[n];
            re += x * c;
            im += x * s;
            const double next = c * cosine - s * sine;
            s = s * cosine + c * sine;
            c = next;
        }
        result.push_back (20.0 * std::log10 (std::max (1e-9, std::sqrt (re * re + im * im) / quiet)));
    }
    return result;
}
} // namespace ComboDsp
