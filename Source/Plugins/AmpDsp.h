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

#include "AmpCircuit.h"
#include "SaturationDsp.h"

#include <memory>
#include <type_traits>

/**
    The Guitar Amp node's processing: a 100 W British lead head, its circuit solved whole. Component
    values are the maker's drawing's for the 1992 reissue, or those of a drawing from about 1967, before
    the preamp was changed for a brighter, tighter sound with more gain (see Circuit).

    The guitar goes through the jacks' resistors to one or both input triodes, each with its volume
    pot, then a gain stage and a cathode follower, the tone stack, a long-tailed phase splitter, four
    EL34s, the output transformer and a 4x12's impedance, whose voltage is fed back to the splitter
    past the Presence pot. The power supply runs beside it, on what the amp draws, so it sags.

    An attenuator can go between the amp and the speaker, its values a drawing's too: an autotransformer
    whose taps feed the speaker, and a dummy speaker that takes up the rest of the power.

    There's no cabinet: the output is the voltage at the speaker's terminals.

    What no published measurement was found for is estimated: the mains transformer and the choke, the
    height and width of the speaker's resonance, the wiring's capacitance, and the resistance of the
    attenuator's windings.
*/
namespace AmpDsp
{
using AmpCircuit::Netlist;

/** A guitar at 0 dBFS, in volts, as the Drive's pedals have it. */
constexpr double inputVolts = 3.16;

/** The attenuator's switch, -30 dB the last. */
constexpr int attenuatorNotches = 10;

/** 0 dBFS out, in volts across 8 ohms: 100 W is a 40 V peak, 12 dB below it, which leaves room for the
    peaks a speaker's coil adds. */
constexpr double outputVolts = 160.0;

/** The host samples from in to out, the same as the Saturation node's oversampling. */
constexpr int latencySamples = SaturationDsp::latencySamples;

/** Where the guitar is plugged in. brightToNormal and normalToBright use both channels: the guitar goes
    in the first one's High jack, and a cable from its Low jack to the other's High jack. */
enum class Jacks { bright, normal, brightToNormal, normalToBright };

constexpr bool isLinked (Jacks j) noexcept { return j == Jacks::brightToNormal || j == Jacks::normalToBright; }

/** Which of the maker's drawings the amp follows. The older amp's two input triodes share a cathode
    resistor, and the bright channel's coupling capacitor lets the lows through; its second stage has no
    bypass capacitor, its tone stack's values are other ones, and there's more feedback. Its drawing
    leaves out the capacitors on the bright volume and after it, which come from accounts of the lead
    amps of that year. The transformers are the reissue's, for want of the older ones' data. */
enum class Circuit { reissue, sixties };
constexpr int numCircuits = 2;

struct Controls
{
    Circuit circuit = Circuit::reissue;   // a change takes effect with the next reset
    Jacks jacks = Jacks::bright;
    bool lowSensitivity = false;       // the second jack of each pair: half the voltage; not for linked
    double volume1 = 0.5, volume2 = 0.5, bass = 0.5, middle = 0.5, treble = 0.5, presence = 0.5;   // 0 to 1
    int attenuator = 0;                // its switch: 0 for none, then 3 dB less a notch
    double inputDb = 0.0, outputDb = 0.0;
};

//==============================================================================
/** The volumes' and Bass's law: the share of an audio pot's track below its wiper. The drawing has only
    the letter, so it's measured: from captures of two later amps by the same maker, stepped through
    their 1M volume's range, about midway between the two. */
inline double audioTrack (double turn) noexcept
{
    constexpr double at[]    { 0.0, 0.2,   0.4,   0.6,  0.7,  0.8,  1.0 };
    constexpr double share[] { 0.0, 0.028, 0.094, 0.18, 0.35, 0.64, 1.0 };
    turn = std::clamp (turn, 0.0, 1.0);
    int k = 1;
    while (k < 6 && turn > at[k])
        ++k;
    return share[k - 1] + (share[k] - share[k - 1]) * (turn - at[k - 1]) / (at[k] - at[k - 1]);
}

namespace Head
{
    constexpr int numElements = 39, numPorts = 19, numVariables = 16, numSources = 7, numOutputs = 2;
    using Solver = AmpCircuit::Solver<numElements, numPorts, numVariables, numSources, numOutputs>;

    enum Source { input, reservoir, screens, splitter, second, first, bias };
    enum Output { speaker, toneStack };

    constexpr double volumePot = 1e6, bassPot = 1e6;

    /** What differs between the circuits, in ohms and farads; 0 F is a capacitor that isn't there. */
    struct Values
    {
        double treblePot, middlePot, presencePot;
        double brightCathode, brightBypass, normalCathode, normalBypass, secondBypass;   // the cathodes'
        bool sharedCathode;                  // the first two: each value is then half of what's shared
        double brightCoupling, brightCap, mixerCap;
        double trebleCap, slope, trebleToGround;
        double powerCoupling, feedback, feedbackTurns;   // the feedback's tap, to the 8 ohm one
        double biasFilter;
    };

    inline const Values& valuesOf (Circuit c) noexcept
    {
        static constexpr Values reissue { 220e3, 22e3, 4.7e3,
                                          820.0, 680e-9, 820.0, 330e-6, 680e-9,
                                          false,
                                          470e-12 + 2.2e-9, 4.7e-9 + 1e-9, 470e-12 + 120e-12,
                                          470e-12, 33e3, 220e-12,
                                          22e-9, 47e3, 1.0,
                                          10e-6 };
        // 820 ohms and 250 uF for both cathodes; feedback from the 16 ohm tap
        static constexpr Values sixties { 250e3, 25e3, 5e3,
                                          1640.0, 125e-6, 1640.0, 125e-6, 0.0,
                                          true,
                                          22e-9, 5e-9, 500e-12,
                                          250e-12, 56e3, 0.0,
                                          100e-9, 27e3, 120.0 / 85.0,
                                          8e-6 };
        return c == Circuit::sixties ? sixties : reissue;
    }

    constexpr double open = 1e9;       // no connection

    /** The variable resistors for a setting, in the netlist's order. */
    inline void resistors (const Controls& c, double (&ohms)[numVariables]) noexcept
    {
        // The jacks: guitar to bright grid, bright grid to ground, guitar to normal grid, normal grid
        // to ground, and between the grids. A High jack's two 68k are in parallel; a Low jack's halve
        // the voltage; an unused pair is grounded by its switch. Linked, the first channel's grid gets
        // the guitar through 68k, and the other's through that, 68k more and its own 34k, with 1M to
        // ground between (as a triangle): 170k, which with the triode's capacitance dulls it.
        constexpr double both = 34e3, one = 68e3;
        double jacks[5] { both, open, open, both, open };
        if (isLinked (c.jacks))
        {
            jacks[0] = one;
            jacks[1] = one + 1e6 + one * 1e6 / both;
            jacks[3] = both + 1e6 + both * 1e6 / one;
            jacks[4] = one + both + one * both / 1e6;
        }
        else if (c.lowSensitivity)
        {
            jacks[0] = jacks[1] = one;
        }
        if (c.jacks == Jacks::normal || c.jacks == Jacks::normalToBright)
        {
            std::swap (jacks[0], jacks[2]);
            std::swap (jacks[1], jacks[3]);
        }
        std::copy (jacks, jacks + 5, ohms);

        const auto pot = [] (double* two, double total, double share)   // above the wiper, and below it
        {
            const double x = std::clamp (share, 0.0, 1.0);
            two[0] = total * (1.0 - x) + 5.0;
            two[1] = total * x + 5.0;
        };
        // A channel with nothing plugged in is turned down
        pot (ohms + 5, volumePot, c.jacks == Jacks::normal ? 0.0 : audioTrack (c.volume1));
        pot (ohms + 7, volumePot, c.jacks == Jacks::bright ? 0.0 : audioTrack (c.volume2));
        const auto& values = valuesOf (c.circuit);
        pot (ohms + 9, values.treblePot, c.treble);
        ohms[11] = bassPot * audioTrack (c.bass) + 5.0;
        pot (ohms + 12, values.middlePot, c.middle);
        pot (ohms + 14, values.presencePot, c.presence);
    }

    constexpr int firstTone = 9, firstPresence = 14;   // the first nine are the jacks' and the volumes'

    /** Whether a resistor is half of a pot that turns evenly: Treble, Middle or Presence. */
    constexpr bool isLinear (int variable) noexcept { return variable == 9 || variable == 10 || variable >= 12; }

    /** The attenuator, from the amp to the node returned, for the speaker. Its switch is as for the
        16 ohm speaker, which the 8 ohm tap sees at half its impedance, so here everything's halved.
        At 0 the speaker's on the amp and nothing else is. */
    inline int attenuator (Netlist& n, int amp, int notch)
    {
        constexpr double taps[attenuatorNotches + 1] { 1.0, 0.70, 0.50, 0.35, 0.25, 0.18, 0.13, 0.09, 0.06, 0.045, 0.03 };
        const double out = taps[notch], load = notch < 3 ? 0.62 : 0.70, high = std::max (out, load), low = std::min (out, load);
        constexpr double winding = 0.6;   // estimated, as the coil's in the dummy is
        const auto ohms = [&] (double turns) { return notch == 0 ? 1e-3 : std::max (1e-3, winding * turns); };

        // The winding in three parts: down to the higher tap in use, to the lower one, and to ground
        const int top = n.node(), upper = n.node(), middle = n.node(), lower = n.node(), bottom = n.node();
        n.resistor (amp, top, ohms (1.0 - high));
        n.resistor (upper, middle, ohms (high - low));
        n.resistor (lower, bottom, ohms (low));
        n.transformer (top, upper, bottom, 0, (1.0 - high) / low);
        n.transformer (middle, lower, bottom, 0, (high - low) / low);

        // The dummy speaker: a resonance at 112 Hz, 8.2 ohms and 1 mH
        const int dummy = n.node(), coil = n.node(), resonance = n.node(), end = n.node();
        n.resistor (load > out ? upper : lower, dummy, notch == 0 ? 1e9 : 1e-3);
        n.capacitor (dummy, resonance, 2.0 * 160e-6);
        n.resistor (dummy, coil, 0.5 * 0.5);
        n.inductor (coil, resonance, 0.5 * 12.5e-3);
        n.resistor (resonance, end, 0.5 * 8.2);
        n.inductor (end, 0, 0.5 * 1e-3);
        return out > load ? upper : lower;
    }

    /** fromLoop, for the tests: the input goes straight to the phase splitter instead.
        presenceCapacitor is set to which element that is. */
    inline Netlist build (Circuit circuit = Circuit::reissue, bool fromLoop = false, int* presenceCapacitor = nullptr, int notch = 0)
    {
        const auto& values = valuesOf (circuit);
        Netlist n;
        const auto nodeOf = [&n] { return n.node(); };
        double knob[numVariables];
        Controls halfWay;
        halfWay.circuit = circuit;
        resistors (halfWay, knob);

        const int in = nodeOf(), b1 = nodeOf(), b2 = nodeOf(), b3 = nodeOf(), b4 = nodeOf(), b5 = nodeOf(), biasSupply = nodeOf();
        n.source (in, 0.0);
        n.source (b1, 0.0);
        n.source (b2, 0.0);
        n.source (b3, 0.0);
        n.source (b4, 0.0);
        n.source (b5, 0.0);
        n.source (biasSupply, 0.0);

        constexpr double gridPlate = 2.4e-12, gridCathode = 2.6e-12;   // the triodes', with some wiring
        const auto gainStage = [&] (int grid, int plate, int cathode, int supply, double cathodeOhms, double bypass)
        {
            n.triode (plate, grid, cathode);
            n.resistor (supply, plate, 100e3);
            n.resistor (cathode, 0, cathodeOhms);
            n.capacitor (cathode, 0, bypass);
            n.stray (grid, plate, gridPlate);
            n.stray (grid, cathode, gridCathode);
        };

        // The jacks and the two channels
        const int grid1 = nodeOf(), plate1 = nodeOf(), cathode1 = nodeOf(), grid2 = nodeOf(), plate2 = nodeOf(),
                  cathode2 = values.sharedCathode ? cathode1 : nodeOf();
        n.variable (in, grid1, knob[0]);
        n.variable (grid1, 0, knob[1]);
        n.variable (in, grid2, knob[2]);
        n.variable (grid2, 0, knob[3]);
        n.variable (grid1, grid2, knob[4]);
        gainStage (grid1, plate1, cathode1, b5, values.brightCathode, values.brightBypass);
        gainStage (grid2, plate2, cathode2, b5, values.normalCathode, values.normalBypass);

        const int top1 = nodeOf(), wiper1 = nodeOf(), top2 = nodeOf(), wiper2 = nodeOf(), grid3 = nodeOf();
        n.capacitor (plate1, top1, values.brightCoupling);
        n.variable (top1, wiper1, knob[5]);
        n.variable (wiper1, 0, knob[6]);
        n.capacitor (top1, wiper1, values.brightCap);
        n.resistor (wiper1, grid3, 470e3);
        n.capacitor (wiper1, grid3, values.mixerCap);
        n.capacitor (plate2, top2, 22e-9);
        n.variable (top2, wiper2, knob[7]);
        n.variable (wiper2, 0, knob[8]);
        n.resistor (wiper2, grid3, 470e3);

        // The second stage and the follower
        const int plate3 = nodeOf(), cathode3 = nodeOf(), follower = nodeOf();
        gainStage (grid3, plate3, cathode3, b4, 820.0, values.secondBypass);
        n.triode (b4, plate3, follower);
        n.resistor (follower, 0, 100e3);

        // The tone stack
        const int trebleTop = nodeOf(), slope = nodeOf(), bassTop = nodeOf(), middleWiper = nodeOf(), middleTop = nodeOf(), stack = nodeOf();
        n.capacitor (follower, trebleTop, values.trebleCap);
        n.resistor (follower, slope, values.slope);
        n.capacitor (slope, bassTop, 22e-9);
        n.capacitor (slope, middleWiper, 22e-9);
        n.variable (trebleTop, stack, knob[9]);
        n.variable (stack, bassTop, knob[10]);
        n.variable (bassTop, middleTop, knob[11]);
        n.variable (middleTop, middleWiper, knob[12]);
        n.variable (middleWiper, 0, knob[13]);
        n.capacitor (stack, 0, values.trebleToGround);

        // The phase splitter
        const int gridA = nodeOf(), gridB = nodeOf(), plateA = nodeOf(), plateB = nodeOf(), cathodes = nodeOf(), tail = nodeOf(),
                  foot = nodeOf(), presenceWiper = nodeOf(), speakerNode = nodeOf();
        n.capacitor (fromLoop ? in : stack, gridA, 22e-9);
        n.resistor (gridA, tail, 1e6);
        n.resistor (gridB, tail, 1e6);
        n.resistor (cathodes, tail, 470.0);
        n.resistor (tail, foot, 10e3);
        n.capacitor (foot, gridB, 100e-9);
        n.variable (foot, presenceWiper, knob[14]);
        n.variable (presenceWiper, 0, knob[15]);
        if (presenceCapacitor != nullptr)
            *presenceCapacitor = (int) n.elements.size();
        n.capacitor (presenceWiper, 0, 100e-9);
        int feedbackTap = speakerNode;
        if (values.feedbackTurns > 1.0)
        {
            feedbackTap = nodeOf();
            n.transformer (feedbackTap, 0, speakerNode, 0, values.feedbackTurns);
        }
        n.resistor (foot, feedbackTap, values.feedback);
        n.triode (plateA, gridA, cathodes);
        n.triode (plateB, gridB, cathodes);
        n.stray (gridA, plateA, gridPlate);
        n.stray (gridB, plateB, gridPlate);
        n.resistor (b3, plateA, 82e3);
        n.resistor (b3, plateB, 100e3);
        n.capacitor (plateA, plateB, 47e-12);

        // The EL34s: each pair as one, its grids together (one has a 1k5 stopper, which matters
        // above the audio band)
        const int powerGridA = nodeOf(), powerGridB = nodeOf(), biasNode = nodeOf(), anodeA = nodeOf(), anodeB = nodeOf(), screenA = nodeOf(), screenB = nodeOf();
        n.capacitor (plateA, powerGridA, values.powerCoupling);
        n.capacitor (plateB, powerGridB, values.powerCoupling);
        n.resistor (powerGridA, biasNode, 220e3);
        n.resistor (powerGridB, biasNode, 220e3);
        n.resistor (biasSupply, biasNode, 12e3);   // 15k beside the bias trimmer's side
        n.capacitor (biasNode, 0, values.biasFilter);
        n.stray (powerGridA, 0, 45e-12);
        n.stray (powerGridB, 0, 45e-12);
        n.stray (powerGridA, anodeA, 2.4e-12);
        n.stray (powerGridB, anodeB, 2.4e-12);
        n.powerPair (anodeA, powerGridA, screenA);
        n.powerPair (anodeB, powerGridB, screenB);
        n.resistor (b2, screenA, 500.0);
        n.resistor (b2, screenB, 500.0);

        // The output transformer: 1240 turns to the 8 ohm tap's 85, so 1.7k, on a 38 x 40 mm M6 core.
        // The rest is worked out from its windings (wire, layers and interleaving) and the core's size
        const int woundA = nodeOf(), woundB = nodeOf(), secondary = nodeOf(), leak = nodeOf();
        const double half = 620.0 / 85.0;
        n.resistor (anodeA, woundA, 16.5);
        n.resistor (woundB, anodeB, 18.5);
        n.stray (anodeA, anodeB, 0.6e-9);
        n.resistor (woundA, woundB, 15e3);   // the core's losses
        n.transformer (woundA, b1, secondary, 0, half);
        n.transformer (b1, woundB, secondary, 0, half);
        n.resistor (secondary, leak, 0.13);
        n.inductor (leak, speakerNode, 10e-6);

        // A closed 4x12: 16 ohms on the 16 ohm tap, seen from the 8 ohm one
        const int coil1 = nodeOf(), coil2 = nodeOf(), cone = nodeOf(), terminals = attenuator (n, speakerNode, notch);
        // (as one 8 ohm speaker is). The coil and the cone's mass are fitted to a speaker measured in free
        // air, the resonance is a measured cabinet's, and its height, less than in free air, is estimated
        n.resistor (terminals, coil1, 6.73);
        n.inductor (coil1, coil2, 0.455e-3);
        n.inductor (coil2, cone, 1.058e-3);
        n.resistor (coil2, cone, 10.08);
        n.resistor (cone, 0, 60.0);
        n.inductor (cone, 0, 10.4e-3);
        n.capacitor (cone, 0, 175e-6);

        n.core (woundA, woundB, 34.0, 3.3);   // last, as the solver has it
        n.output (terminals);
        n.output (stack);
        return n;
    }
}

//==============================================================================
/** The power supply: a bridge from the mains transformer into a reservoir (the plates), then a choke
    (the screens) and three dropping resistors (the splitter, the second stage and the first). */
class Supply
{
public:
    static constexpr double mainsPeak = 495.0, mainsHz = 60.0, source = 24.0;       // the transformer, estimated

    struct Parts
    {
        double choke, chokeOhms;             // the reissue's estimated
        double reservoirFarads, screenFarads, splitterFarads, stageFarads;
        double toSplitter, bleeder;          // ohms, from the screens' supply and across it
    };

    static const Parts& partsOf (Circuit c) noexcept
    {
        static constexpr Parts reissue { 4.0, 90.0, 50e-6, 50e-6, 100e-6, 50e-6, 20e3, 112e3 };
        static constexpr Parts sixties { 20.0, 690.0, 32e-6, 16e-6, 16e-6, 32e-6, 8.2e3, 1e12 };   // less filtering, so more sag
        return c == Circuit::sixties ? sixties : reissue;
    }

    explicit Supply (Circuit c = Circuit::reissue) noexcept : parts (&partsOf (c)) {}

    const Parts& getParts() const noexcept { return *parts; }

    /** Everything on its way from one sample to the next; volts by Head::Source. */
    double volts[Head::numSources] {}, chokeCurrent = 0.0, phase = 0.0;

    void step (double seconds, const double* drawn) noexcept
    {
        using namespace Head;
        phase += mainsHz * seconds;
        phase -= std::floor (phase);
        // The rectified sine: a parabola on each half cycle would do; this is one sine a sample
        const double mains = mainsPeak * std::abs (std::sin (2.0 * SaturationDsp::pi * phase)) - 1.4;
        const double charge = std::max (0.0, mains - volts[reservoir]) / source;
        advance (seconds, drawn, charge);
    }

    /** The same with the mains' average instead of its cycle, for finding where it rests. */
    void settle (double seconds, const double* drawn, double charge) noexcept { advance (seconds, drawn, charge); }

    /** The average charge of the reservoir at a voltage. */
    static double averageCharge (double reservoirVolts) noexcept
    {
        double sum = 0.0;
        constexpr int points = 2000;
        for (int k = 0; k < points; ++k)
            sum += std::max (0.0, mainsPeak * std::sin (SaturationDsp::pi * (k + 0.5) / points) - 1.4 - reservoirVolts) / source;
        return sum / points;
    }

private:
    void advance (double seconds, const double* drawn, double charge) noexcept
    {
        using namespace Head;
        const auto& p = *parts;
        chokeCurrent += seconds / p.choke * (volts[reservoir] - volts[screens] - p.chokeOhms * chokeCurrent);
        const double toSplitter = (volts[screens] - volts[splitter]) / p.toSplitter, toSecond = (volts[splitter] - volts[second]) / 10e3,
                     toFirst = (volts[second] - volts[first]) / 10e3;
        volts[reservoir] += seconds / p.reservoirFarads * (charge - drawn[reservoir] - chokeCurrent);
        volts[screens] += seconds / p.screenFarads * (chokeCurrent - drawn[screens] - toSplitter - volts[screens] / p.bleeder);
        volts[splitter] += seconds / p.splitterFarads * (toSplitter - drawn[splitter] - toSecond);
        volts[second] += seconds / p.stageFarads * (toSecond - drawn[second] - toFirst);
        volts[first] += seconds / p.stageFarads * (toFirst - drawn[first]);
    }

    const Parts* parts;
};

/** Where the whole amp rests, with the bias trimmer set for the tubes' idle current. Found once, off
    the audio thread, for each circuit; the same at every sample rate. */
struct RestingPoint
{
    static constexpr double idleCurrent = 0.036;   // each EL34's plate

    Supply supply;
    bool found = false;

    static const RestingPoint& get (Circuit c = Circuit::reissue)
    {
        static const RestingPoint reissue { Circuit::reissue }, sixties { Circuit::sixties };
        return c == Circuit::sixties ? sixties : reissue;
    }

private:
    explicit RestingPoint (Circuit circuit) : supply (circuit)
    {
        using namespace Head;
        const auto netlist = build (circuit);
        const auto& parts = supply.getParts();
        auto solver = std::make_unique<Solver>();
        if (! solver->prepare (netlist, 48000.0 * 8))
            return;
        auto state = std::make_unique<Solver::State>();
        double volts[numSources] { 0.0, 470.0, 465.0, 400.0, 360.0, 340.0, -42.0 };
        for (int round = 0; round < 200; ++round)
        {
            found = solver->rest (netlist, volts, *state);
            const double* i = state->drawn;
            const double toFirst = i[first], toSecond = toFirst + i[second], toSplitter = toSecond + i[splitter];
            const double throughChoke = toSplitter + i[screens] + volts[screens] / parts.bleeder, all = throughChoke + i[reservoir];

            // The reservoir's voltage that takes this much from the mains
            double low = 0.0, high = Supply::mainsPeak;
            for (int k = 0; k < 40; ++k)
                (Supply::averageCharge (0.5 * (low + high)) > all ? low : high) = 0.5 * (low + high);
            double next[numSources] { 0.0, low };
            next[screens] = low - parts.chokeOhms * throughChoke;
            next[splitter] = next[screens] - parts.toSplitter * toSplitter;
            next[second] = next[splitter] - 10e3 * toSecond;
            next[first] = next[second] - 10e3 * toFirst;
            next[bias] = volts[bias] - 40.0 * (i[reservoir] / 4.0 - idleCurrent) / idleCurrent * 0.2;

            double change = 0.0;
            for (int k = 0; k < numSources; ++k)
            {
                change = std::max (change, std::abs (next[k] - volts[k]));
                volts[k] += 0.6 * (next[k] - volts[k]);
            }
            supply.chokeCurrent = throughChoke;
            if (change < 1e-3)
                break;
        }
        std::copy (volts, volts + numSources, supply.volts);
    }
};

//==============================================================================
/** The amp, mono, at factor times the host rate. */
template <int factor>
class Model
{
public:
    /** Off the audio thread. */
    void prepare (double newSampleRate, bool fromLoop = false)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        smoothing = SaturationDsp::smoothingFor (0.02, sampleRate);
        ready = true;
        for (int k = 0; k < numCircuits; ++k)
        {
            const auto made = (Circuit) k;
            auto& v = versions[k];
            const auto netlist = Head::build (made, fromLoop, &v.presenceCapacitor);
            const auto& point = RestingPoint::get (made);
            ready = ready && point.found && v.solver.prepare (netlist, sampleRate * factor) && v.solver.rest (netlist, point.supply.volts, v.resting);
            for (int notch = 1; ready && notch <= attenuatorNotches; ++notch)
                v.solver.addVariant (Head::build (made, fromLoop, nullptr, notch));
        }
        SaturationDsp::setDcBlocker (blocker, sampleRate);
        reset();
    }

    /** From rest, with the circuit that the controls ask for. */
    void reset() noexcept
    {
        circuit = target.circuit;
        version = &versions[(int) circuit];
        state = version->resting;
        supply = RestingPoint::get (circuit).supply;
        std::copy (state.drawn, state.drawn + Head::numSources, drawn);
        oversampler.reset();
        blocker.reset();
        late = 0.0;
        snapControls();

        // The only capacitor whose steady voltage depends on a knob; at rest it was worked out half way
        const double* presence = current + Head::firstPresence;
        state.z[version->presenceCapacitor] *= 2.0 * presence[1] / (presence[0] + presence[1]);
    }

    /** Reset, with the input brought in from nothing: a sound begun half way through a wave would click. */
    void startSoftly() noexcept
    {
        reset();
        input.current = 0.0;
    }

    void setControls (const Controls& c) noexcept { target = c; }

    /** Goes to the controls at once. */
    void snapControls() noexcept
    {
        workOutResistors();
        std::copy (wanted, wanted + Head::numVariables, current);
        version->solver.choose (target.attenuator);
        version->solver.setVariables (current);
        input.target = SaturationDsp::gainFor (target.inputDb) * inputVolts;
        output.target = SaturationDsp::gainFor (target.outputDb) / outputVolts;
        input.snap();
        output.snap();
        moving = false;
        silent = 0;
        quietFor = (int) (3.0 * sampleRate);
    }

    /** Goes to the jacks, their volumes and the attenuator's notch at once, while the other knobs carry
        on. The notch changes only here and in snapControls. */
    void snapSwitches() noexcept
    {
        workOutResistors();
        std::copy (wanted, wanted + Head::firstTone, current);
        version->solver.choose (target.attenuator);
        version->solver.setVariables (current);
    }

    /** One channel, in place. Real-time. */
    void process (float* data, int numSamples) noexcept
    {
        if (! ready)
        {
            std::fill (data, data + numSamples, 0.0f);
            return;
        }
        workOutResistors();
        for (int k = 0; k < Head::numVariables; ++k)
            moving = moving || std::abs (wanted[k] - current[k]) > 1e-4 * current[k];
        input.target = SaturationDsp::gainFor (target.inputDb) * inputVolts;
        output.target = SaturationDsp::gainFor (target.outputDb) / outputVolts;

        for (int n = 0; n < numSamples; ++n)
        {
            // Digital silence for a while, and the amp has settled: nothing to work out until a sound
            // comes. It then goes on from where it was.
            silent = data[n] == 0.0f ? std::min (silent + 1, quietFor + 1) : 0;
            if (silent > quietFor && ! moving)
            {
                data[n] = 0.0f;
                continue;
            }
            if (moving && --untilResistors <= 0)
                moveResistors();
            input.step (smoothing);
            output.step (smoothing);

            // The supplies' next voltages, and a straight line to them
            double from[Head::numSources], slope[Head::numSources];
            std::copy (supply.volts, supply.volts + Head::numSources, from);
            supply.step (1.0 / sampleRate, drawn);
            for (int k = 1; k < Head::numSources; ++k)
                slope[k] = (supply.volts[k] - from[k]) / factor;

            double fresh[factor], sum[Head::numSources] {};
            oversampler.up (SaturationDsp::softLimit (SaturationDsp::finiteOrZero (data[n]), 16.0, 0.5) * input.current, fresh);
            for (int f = 0; f < factor; ++f)
            {
                state.source[Head::input] = fresh[f];
                for (int k = 1; k < Head::numSources; ++k)
                    state.source[k] = from[k] + slope[k] * (f + 1);
                version->solver.step (state);
                fresh[f] = state.out[Head::speaker];
                for (int k = 1; k < Head::numSources; ++k)
                    sum[k] += state.drawn[k];
            }
            for (int k = 1; k < Head::numSources; ++k)
                drawn[k] = sum[k] / factor;

            double y = blocker.process (oversampler.down (fresh)) * output.current;
            if constexpr (factor == 2)   // its round trip is a sample shorter than the others'
                std::swap (y, late);
            if (! std::isfinite (y))
            {
                reset();
                data[n] = 0.0f;
                continue;
            }
            data[n] = (float) y;
        }
    }

    const Head::Solver::State& getState() const noexcept { return state; }
    const Supply& getSupply() const noexcept { return supply; }
    Head::Solver& getSolver() noexcept { return version->solver; }   // of the circuit that's playing
    bool isReady() const noexcept { return ready; }

private:
    static constexpr int resistorInterval = 32;

    /** A circuit made ready to run. */
    struct Version
    {
        Head::Solver solver;
        Head::Solver::State resting;
        int presenceCapacitor = 0;
    };

    /** The resistors wanted, for the circuit that's playing whatever the controls ask for next. */
    void workOutResistors() noexcept
    {
        auto c = target;
        c.circuit = circuit;
        Head::resistors (c, wanted);
    }

    /** Toward the knobs' places: the volumes and Bass by ratios, as their tapers go, the others evenly.
        Presence has a steady voltage across it, as in the amp, so it moves slower, or it would click. */
    void moveResistors() noexcept
    {
        untilResistors = resistorInterval;
        const double k = 1.0 - std::pow (1.0 - smoothing, (double) resistorInterval), slow = 0.25 * k;
        moving = false;
        for (int r = 0; r < Head::numVariables; ++r)
        {
            if (Head::isLinear (r))
            {
                const double left = wanted[r] - current[r];
                const bool there = std::abs (left) < 0.5 + 1e-3 * wanted[r];
                current[r] += there ? left : left * (r >= Head::firstPresence ? slow : k);
                moving = moving || ! there;
                continue;
            }
            const double ratio = wanted[r] / current[r];
            if (std::abs (ratio - 1.0) < 1e-3)
            {
                current[r] = wanted[r];
                continue;
            }
            current[r] *= std::pow (ratio, k);
            moving = true;
        }
        version->solver.setVariables (current);
    }

    Version versions[numCircuits];
    Version* version = versions;             // the one that's playing, and which it is
    Circuit circuit = Circuit::reissue;
    Head::Solver::State state;
    Supply supply;
    SaturationDsp::Oversampler<factor> oversampler;
    SaturationDsp::Biquad blocker;
    SaturationDsp::Smoothed input, output;
    Controls target;
    double wanted[Head::numVariables] {}, current[Head::numVariables] {}, drawn[Head::numSources] {}, sampleRate = 48000.0, smoothing = 0.0, late = 0.0;
    int untilResistors = 0, silent = 0, quietFor = 0;
    bool moving = false, ready = false;
};

//==============================================================================
/** The amp, finely or lightly oversampled: to about 384 or 192 kHz, whatever the host's rate, but always
    at least 2x. The two take turns: the one switched to starts from rest, so the caller fades around
    a switch. */
class Amp
{
public:
    /** Off the audio thread. */
    void prepare (double sampleRate)
    {
        fineFactor = sampleRate < 60000.0 ? 8 : sampleRate < 120000.0 ? 4 : 2;
        lightFactor = sampleRate < 60000.0 ? 4 : 2;
        const auto make = [this, sampleRate] (auto& model, int factor)
        {
            if (factor != fineFactor && factor != lightFactor)
            {
                model.reset();
                return;
            }
            if (model == nullptr)
                model = std::make_unique<typename std::decay_t<decltype (model)>::element_type>();
            model->setControls (controls);
            model->prepare (sampleRate);
        };
        make (eight, 8);
        make (four, 4);
        make (two, 2);
    }

    void reset() noexcept               { forEach ([] (auto& m) { m.reset(); }); }

    void setControls (const Controls& c) noexcept
    {
        controls = c;
        forEach ([&c] (auto& m) { m.setControls (c); });
    }

    bool isFine() const noexcept        { return running; }

    /** How many times the host's rate it's running at. */
    int getFactor() const noexcept      { return running ? fineFactor : lightFactor; }

    /** Goes to the jacks and the attenuator's notch at once: for a change of them, under a fade. */
    void snapSwitches() noexcept        { forEach ([] (auto& m) { m.snapSwitches(); }); }

    /** From rest, with the circuit that the controls ask for. */
    void setFine (bool shouldBeFine) noexcept
    {
        running = shouldBeFine;
        withRunning ([] (auto& m) { m.startSoftly(); });
    }

    void process (float* data, int numSamples) noexcept
    {
        withRunning ([=] (auto& m) { m.process (data, numSamples); });
    }

private:
    template <typename Work>
    void forEach (Work&& work) noexcept
    {
        if (eight != nullptr) work (*eight);
        if (four != nullptr)  work (*four);
        if (two != nullptr)   work (*two);
    }

    template <typename Work>
    void withRunning (Work&& work) noexcept
    {
        const int factor = getFactor();
        if (factor == 8 && eight != nullptr)     work (*eight);
        else if (factor == 4 && four != nullptr) work (*four);
        else if (factor == 2 && two != nullptr)  work (*two);
    }

    std::unique_ptr<Model<8>> eight;
    std::unique_ptr<Model<4>> four;
    std::unique_ptr<Model<2>> two;
    Controls controls;
    int fineFactor = 8, lightFactor = 4;
    bool running = false;
};

/** The amp's response to a quiet sound, from the guitar to the speaker's terminals: decibels at count
    frequencies, evenly spaced from lowHz to highHz on a log scale. For the editor's picture; takes tens
    of milliseconds, so off the message thread. Allocates. */
inline std::vector<double> previewResponse (Controls controls, double lowHz, double highHz, int count)
{
    constexpr double rate = 48000.0;
    constexpr int length = 6000;
    controls.inputDb = controls.outputDb = 0.0;

    // A click, less the same without it, which leaves out the supply's ripple
    std::vector<float> click (length, 0.0f), nothing (length, 0.0f);
    constexpr float quiet = 1e-5f;
    click[0] = quiet;
    auto model = std::make_unique<Model<4>>();
    model->prepare (rate);
    model->setControls (controls);
    model->reset();
    model->getSolver().tolerance = 1e-3;   // now that it's the chosen circuit's
    model->process (click.data(), length);
    model->reset();
    nothing[0] = 1e-20f;   // not digital silence
    model->process (nothing.data(), length);

    std::vector<double> result;
    for (int k = 0; k < count; ++k)
    {
        const double hz = lowHz * std::pow (highHz / lowHz, (double) k / std::max (1, count - 1)), w = 2.0 * SaturationDsp::pi * hz / rate;
        const double cosine = std::cos (w), sine = std::sin (w);
        double re = 0.0, im = 0.0, c = 1.0, s = 0.0;
        for (int n = 0; n < length; ++n)
        {
            const double x = (double) (click[(size_t) n] - nothing[(size_t) n]);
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
}
