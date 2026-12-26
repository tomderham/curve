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

#include "SaturationCircuit.h"
#include "SaturationDsp.h"
#include <algorithm>
#include <limits>
#include <memory>

//==============================================================================
/**
    Drive pedals modeled as whole circuits with SaturationCircuit: each is a netlist and a mapping
    from the knobs to its pots. CircuitPedal runs one at the oversampled rate, with the same Drive,
    level match and Level as the hand-derived Overdrive and Distortion.

    The op-amp pedals are drawn around their bias (the 4.5 V rail is ground): their coupling
    capacitors make the bias irrelevant to the signal, and the op-amps' rails become a symmetric
    swing.
*/
namespace SaturationDsp
{
namespace Pedals
{
using SaturationCircuit::Circuit;
using SaturationCircuit::DiodeModel;

/** Every knob a circuit pedal might have, 0-1 clockwise; and its switches. */
struct Knobs
{
    double gain = 0.5, tone = 0.5, bass = 0.5, mid = 0.5, treble = 0.5, contour = 0.5;
    int clip = 0;
    double driveDb = 0.0, levelDb = 0.0;
};

/** A pot: the resistance from pin 1 to the wiper and from the wiper to pin 3. Clockwise moves the
    wiper from pin 1 to pin 3. */
struct Pot
{
    int toWiper = -1, fromWiper = -1;
    double ohms = 0.0;
};

inline Pot pot (Circuit& c, int pin1, int wiper, int pin3, double ohms)
{
    return { c.resistor (pin1, wiper, 0.5 * ohms), c.resistor (wiper, pin3, 0.5 * ohms), ohms };
}

/** A pot wired as a variable resistor between a and b: setPot's share is its resistance over ohms. */
inline Pot rheostat (Circuit& c, int a, int b, double ohms)
{
    return { c.resistor (a, b, 0.5 * ohms), -1, ohms };
}

/** share: the fraction of the track from pin 1 to the wiper (after the taper). */
inline void setPot (Circuit& c, const Pot& p, double share) noexcept
{
    share = std::clamp (share, 0.0, 1.0);
    c.setResistance (p.toWiper, p.ohms * share);
    if (p.fromWiper >= 0)
        c.setResistance (p.fromWiper, p.ohms * (1.0 - share));
}

inline double linearTaper (double x) noexcept { return std::clamp (x, 0.0, 1.0); }
inline double audioTaper (double x) noexcept { return Pedal::audioTaper (x); }
inline double reverseAudioTaper (double x) noexcept { return 1.0 - Pedal::audioTaper (1.0 - x); }

inline const DiodeModel silicon { 2.52e-9, 1.752, 0.568 };        // 1N914 / 1N4148 class (the usual SPICE model)
inline const DiodeModel redLed { 1e-22, 1.5, 6.0 };               // a common SPICE red LED: 1.69 V at 1 mA, 1.84 V at 10 mA
inline const DiodeModel germanium { 2e-7, 1.3, 60.0 };            // 1N34A class: 0.22 V at 0.1 mA, 0.35 V at 1 mA, 0.64 V at 5 mA

/** A TL072 on 9 V about a 4.5 V bias: its output gets within about 1.5 V of each rail. */
constexpr double tl072Swing = 3.0;

//==============================================================================
/** What a design's knobs and switches move: its pots, and diode strings whose count a switch
    changes. */
struct Wiring
{
    std::vector<Pot> pots;
    std::vector<int> diodes;
};

/** A pedal's netlist and knob mapping. build() lays out the circuit and records its wiring;
    set() moves it for the knobs. settleCycles: how many cycles of the level match's reference sine
    to run before measuring, for circuits whose bias moves with the signal (large coupling and
    bypass caps on transistor stages). */
/** A faster way to run a design at the oversampled rate than its Circuit: the whole circuit as a
    Circuit::Fixed (Whole), or split into stages where an op-amp's output isolates what follows.
    The design's circuit still sets the level match. Each channel has its own state. */
class Engine
{
public:
    virtual ~Engine() = default;
    /** Builds it at this rate, with these knobs; whole is the design's circuit, finished at that
        rate and set to them. False if it can't run this circuit. Allocates. */
    virtual bool prepare (double fastRate, int channels, const Knobs&, const Circuit& whole) = 0;
    /** After the knobs move, and the whole circuit's update(): takes up its matrices. Allocates
        nothing. */
    virtual void setKnobs (const Knobs&, const Circuit& whole) noexcept = 0;
    virtual void reset (int channel) noexcept = 0;
    virtual void copy (int from, int to) noexcept = 0;
    virtual double step (int channel, double in) noexcept = 0;
    /** Remembers the channel's state, for moved(). */
    virtual void mark (int channel) noexcept = 0;
    /** How far the channel's state has moved since mark(), in volts (as Circuit::distance()). */
    virtual double moved (int channel) const noexcept = 0;
    /** How far apart two channels' states are, in volts. */
    virtual double apart (int a, int b) const noexcept = 0;
};

struct Design
{
    void (*build) (Circuit&, Wiring&);
    void (*set) (Circuit&, const Wiring&, const Knobs&);
    int settleCycles = 0;
    std::unique_ptr<Engine> (*engine)() = nullptr;   // runs it faster, if it has one
    /** The level match holds the level as Drive moves, but not as the knobs do: at Drive 0 dB it
        has the circuit's own gain, as a boost pedal's knob raises the level. */
    bool realGain = false;
    /** The level match plays Pedal::guitar, as the drive pedals' do; false: the 1 kHz sine at
        -12 dBFS, as the studio models'. */
    bool guitarMatch = true;
};

/** A design's whole circuit as a Circuit::Fixed of these sizes. */
template <int states, int controls, int injections, int inputs, int outputs>
class Whole final : public Engine
{
public:
    bool prepare (double, int numChannels, const Knobs&, const Circuit& whole) override
    {
        if (! solver.bind (whole))
            return false;
        channels.assign ((size_t) std::max (1, numChannels), State {});
        marks.assign (channels.size(), State {});
        for (auto& ch : channels)
            solver.reset (ch);
        return true;
    }

    void setKnobs (const Knobs&, const Circuit& whole) noexcept override { solver.load (whole); }
    void reset (int c) noexcept override { solver.reset (channels[(size_t) c]); }
    void copy (int from, int to) noexcept override { channels[(size_t) to] = channels[(size_t) from]; }

    double step (int c, double in) noexcept override
    {
        double y[outputs];
        solver.step (channels[(size_t) c], in, y);
        return y[0];
    }

    void mark (int c) noexcept override { marks[(size_t) c] = channels[(size_t) c]; }
    double moved (int c) const noexcept override { return solver.distance (channels[(size_t) c], marks[(size_t) c]); }
    double apart (int a, int b) const noexcept override { return solver.distance (channels[(size_t) a], channels[(size_t) b]); }

private:
    using Solver = Circuit::Fixed<states, controls, injections, inputs, outputs>;
    using State = typename Solver::State;
    Solver solver;
    std::vector<State> channels, marks;
};

/** Makes a Whole: a Design's engine. */
template <int states, int controls, int injections, int inputs, int outputs>
std::unique_ptr<Engine> whole() { return std::make_unique<Whole<states, controls, injections, inputs, outputs>>(); }

/** A one-pole high-pass by the trapezoidal rule, as a capacitor into a resistance. */
struct CouplingHighPass
{
    double a = 0.0, b = 0.0;   // y = a (x - x1) + b y1
    void set (double ohms, double farads, double rate) noexcept
    {
        const double twoFs = 2.0 * rate, w = 1.0 / (ohms * farads);
        a = twoFs / (twoFs + w);
        b = (twoFs - w) / (twoFs + w);
    }
    double process (double x, double& x1, double& y1) const noexcept
    {
        y1 = a * (x - x1) + b * y1;
        x1 = x;
        return y1;
    }
};

//==============================================================================
/** A two-stage LED distortion: two op-amp gain stages ganged on one Gain pot, red LEDs to
    ground, and a passive three-band tone stack. */
namespace ThreeBand
{
    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const int in = c.node(), p1 = c.node(), m1 = c.node(), x = c.node(), o1 = c.node(), g3 = c.node(), y = c.node(),
                  m2 = c.node(), o2 = c.node(), z = c.node(), l = c.node(), n1 = c.node(), n2 = c.node(), b1 = c.node(),
                  mw = c.node(), mp1 = c.node(), my = c.node(), tr = c.node(), tw = c.node(), vw = c.node(), out = c.node();
        c.input (in);
        c.capacitor (in, p1, 10e-9);
        c.resistor (p1, Circuit::ground, 1e6);
        // First stage: non-inverting, the Gain pot's pin 1 - wiper section its feedback
        c.resistor (m1, x, 2.2e3);
        c.capacitor (x, Circuit::ground, 100e-9);
        c.capacitor (o1, m1, 120e-12);
        c.clippingOpAmp (p1, m1, o1, tl072Swing);
        pots.push_back (pot (c, m1, o1, g3, 100e3));   // 0: Gain (wiper at the output)
        // Second stage: inverting, the Gain pot's wiper - pin 3 section in its input resistor
        c.capacitor (g3, y, 68e-9);
        c.resistor (y, m2, 10e3);
        c.resistor (m2, o2, 680e3);
        c.capacitor (m2, o2, 220e-12);
        c.clippingOpAmp (Circuit::ground, m2, o2, tl072Swing);
        // LEDs to ground
        c.capacitor (o2, z, 220e-9);
        c.resistor (z, l, 1e3);
        c.diodes (l, Circuit::ground, redLed, 1, 1);
        // Tone stack
        c.resistor (l, n1, 1.5e3);
        c.capacitor (l, tr, 4.7e-9);
        c.capacitor (n1, n2, 100e-9);
        c.resistor (n2, Circuit::ground, 680.0);
        pots.push_back (pot (c, b1, n2, Circuit::ground, 10e3));   // 1: Bass
        c.resistor (n1, b1, 680.0);
        c.capacitor (n1, mw, 220e-9);
        pots.push_back (pot (c, mp1, mw, Circuit::ground, 10e3));  // 2: Mid
        c.resistor (mp1, my, 100.0);
        c.capacitor (my, tr, 10e-9);
        c.capacitor (b1, Circuit::ground, 68e-9);
        pots.push_back (pot (c, b1, tw, tr, 10e3));                // 3: Treble
        pots.push_back (pot (c, Circuit::ground, vw, tw, 100e3));  // 4: Volume, fixed
        c.resistor (vw, out, 22e3);
        c.capacitor (out, Circuit::ground, 470e-12);
        c.resistor (out, Circuit::ground, 1e6);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        const auto& pots = w.pots;
        setPot (c, pots[0], linearTaper (k.gain));
        setPot (c, pots[1], audioTaper (k.bass));
        setPot (c, pots[2], 1.0 - audioTaper (k.mid));   // clockwise moves the wiper to pin 1: more mids
        setPot (c, pots[3], audioTaper (k.treble));
        setPot (c, pots[4], 0.5);
    }

    inline const Design design { build, set, 0, whole<12, 3, 3, 1, 1> };
}

//==============================================================================
/** A two-stage distortion with a contour control: the same ganged two-stage gain, silicon
    diodes to ground, a bass and treble stage with gain, and a contour (mid-scoop) network. */
namespace Contour
{
    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), p1 = n(), m1 = n(), x = n(), o1 = n(), g3 = n(), y = n(), m2 = n(), o2 = n(), z = n(),
                  l = n(), m = n(), t3 = n(), j = n(), k = n(), p3 = n(), m3 = n(), x3 = n(), o3 = n(), a = n(), b = n(),
                  d = n(), cp1 = n(), cp3 = n(), e = n(), m4 = n(), o4 = n(), out = n();
        c.input (in);
        c.capacitor (in, p1, 10e-9);
        c.resistor (p1, Circuit::ground, 1e6);
        c.resistor (m1, x, 3.3e3);
        c.capacitor (x, Circuit::ground, 47e-9);
        c.capacitor (o1, m1, 100e-12);
        c.clippingOpAmp (p1, m1, o1, tl072Swing);
        pots.push_back (pot (c, m1, o1, g3, 100e3));               // 0: Gain
        c.capacitor (g3, y, 39e-9);
        c.resistor (y, m2, 8.2e3);
        c.resistor (m2, o2, 680e3);
        c.capacitor (m2, o2, 47e-12);
        c.clippingOpAmp (Circuit::ground, m2, o2, tl072Swing);
        c.capacitor (o2, z, 100e-9);
        c.resistor (z, l, 10e3);
        c.diodes (l, Circuit::ground, silicon, 1, 1);
        // Bass and treble, then a gain stage
        c.resistor (l, m, 6.8e3);
        c.capacitor (l, t3, 22e-9);
        c.capacitor (m, j, 220e-9);
        c.capacitor (m, k, 22e-9);
        pots.push_back (pot (c, j, p3, t3, 25e3));                 // 1: Treble
        pots.push_back (rheostat (c, j, k, 100e3));                // 2: Bass
        c.resistor (k, Circuit::ground, 1e3);
        c.resistor (m3, x3, 47e3);
        c.capacitor (x3, Circuit::ground, 220e-9);
        c.resistor (m3, o3, 220e3);
        c.capacitor (m3, o3, 2.2e-9);
        c.clippingOpAmp (p3, m3, o3, tl072Swing);
        // Contour
        c.resistor (o3, a, 100.0);
        c.resistor (a, b, 33e3);
        c.resistor (b, d, 33e3);
        c.capacitor (a, d, 1e-9);
        c.capacitor (a, cp1, 100e-9);
        c.capacitor (b, cp3, 47e-9);
        pots.push_back (pot (c, cp1, Circuit::ground, cp3, 100e3)); // 3: Contour
        c.capacitor (d, e, 220e-9);
        c.resistor (e, m4, 100e3);
        c.resistor (m4, o4, 100e3);
        c.capacitor (m4, o4, 1e-9);
        c.clippingOpAmp (Circuit::ground, m4, o4, tl072Swing);
        c.capacitor (o4, out, 220e-9);
        c.resistor (out, Circuit::ground, 1e6);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        const auto& pots = w.pots;
        setPot (c, pots[0], linearTaper (k.gain));
        setPot (c, pots[1], linearTaper (k.treble));
        setPot (c, pots[2], audioTaper (k.bass));
        setPot (c, pots[3], linearTaper (k.contour));
    }

    inline const Design design { build, set, 0, whole<17, 5, 5, 1, 1> };
}

//==============================================================================
/** A transparent overdrive: one op-amp with diodes in its feedback (a three-way switch picks
    how many each way), a bass control in its gain leg, a treble roll-off and a gain-of-two
    buffer. */
namespace Transparent
{
    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), p = n(), m = n(), o = n(), gw = n(), j = n(), bc = n(), t1 = n(), t2 = n(), m2 = n(),
                  o2 = n(), out = n();
        c.input (in);
        c.capacitor (in, p, 39e-9);
        c.resistor (p, Circuit::ground, 510e3);
        c.clippingOpAmp (p, m, o, tl072Swing);
        c.capacitor (o, m, 100e-12);
        pots.push_back (pot (c, o, gw, m, 1e6));                   // 0: Gain
        c.resistor (m, gw, 3.3e3);
        w.diodes.push_back (c.diodes (m, o, silicon, 1, 1));       // the clip switch's strings
        // Gain leg: the trimmer at its stock 3k3, a cap, and the bass rheostat to a larger cap
        c.resistor (m, j, 3.3e3);
        c.capacitor (j, Circuit::ground, 39e-9);
        pots.push_back (rheostat (c, j, bc, 50e3));                // 1: Bass
        c.capacitor (bc, Circuit::ground, 1e-6);
        // Treble: a variable low-pass, then a gain-of-two stage
        pots.push_back (rheostat (c, o, t1, 50e3));                // 2: Treble
        c.resistor (t1, t2, 1e3);
        c.capacitor (t2, Circuit::ground, 10e-9);
        c.resistor (m2, Circuit::ground, 10e3);
        c.resistor (m2, o2, 10e3);
        c.capacitor (m2, o2, 2.2e-9);
        c.clippingOpAmp (t2, m2, o2, tl072Swing);
        c.capacitor (o2, out, 1e-6);
        c.resistor (out, Circuit::ground, 25e3);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        const auto& pots = w.pots;
        setPot (c, pots[0], audioTaper (k.gain));
        setPot (c, pots[1], 1.0 - reverseAudioTaper (k.bass));    // less resistance: more bass into the clip
        setPot (c, pots[2], 1.0 - linearTaper (k.treble));
        // Clip switch: 0 one diode each way, 1 two each way, 2 one forward and two reverse
        static constexpr int forward[] { 1, 2, 1 }, reverse[] { 1, 2, 2 };
        const int mode = std::clamp (k.clip, 0, 2);
        c.setDiodes (w.diodes[0], forward[mode], reverse[mode]);
    }

    inline const Design design { build, set, 0, whole<7, 3, 3, 1, 1> };
}

//==============================================================================
/** A clean-blend overdrive: a buffer, a gain stage clipping into germanium diodes, a clean path
    the Gain pot's second gang turns down as it turns the gain up, a summing amp and an active
    treble control. */
namespace CleanBlend
{
    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), i1 = n(), i2 = n(), bf = n(), p = n(), q = n(), r10 = n(), g = n(), nm = n(), o1 = n(),
                  c9 = n(), d = n(), e = n(), c11 = n(), t = n(), c12 = n(), c16 = n(), x = n(), c6 = n(), s = n(),
                  a = n(), tb = n(), tt = n(), tw = n(), c14 = n(), mm = n(), o3 = n(), c15 = n(), out = n();
        c.input (in);
        c.resistor (in, i1, 10e3);
        c.capacitor (i1, i2, 100e-9);
        c.resistor (i2, Circuit::ground, 1e6);
        c.opAmp (i2, bf, bf);                                      // input buffer
        // Gain path
        c.capacitor (bf, p, 100e-9);
        c.resistor (p, q, 10e3);
        c.capacitor (p, q, 68e-9);
        pots.push_back (pot (c, q, Circuit::ground, r10, 100e3));  // 0: Gain, gang a
        c.resistor (r10, g, 2e3);
        c.resistor (g, nm, 15e3);
        c.capacitor (g, nm, 82e-9);
        c.resistor (nm, o1, 422e3);
        c.capacitor (nm, o1, 390e-12);
        c.clippingOpAmp (q, nm, o1, tl072Swing);
        c.capacitor (o1, c9, 1e-6);
        c.resistor (c9, d, 1e3);
        c.diodes (d, Circuit::ground, germanium, 1, 1);
        c.capacitor (d, e, 1e-6);
        c.resistor (e, s, 47e3);
        c.capacitor (e, c11, 2.2e-9);
        c.resistor (c11, t, 22e3);
        c.resistor (t, s, 27e3);
        c.capacitor (t, c12, 27e-9);
        c.resistor (c12, s, 12e3);
        c.resistor (p, c16, 1.5e3);
        c.capacitor (c16, Circuit::ground, 1e-6);
        c.resistor (c16, s, 15e3);
        // Clean path
        c.resistor (bf, x, 5.1e3);
        c.capacitor (bf, x, 68e-9);
        c.resistor (x, Circuit::ground, 1.5e3);
        c.capacitor (x, c6, 390e-9);
        c.resistor (c6, Circuit::ground, 1e3);
        pots.push_back (pot (c, x, t, Circuit::ground, 100e3));    // 1: Gain, gang b
        // Summing amp (on its own higher rails: never clips here)
        c.resistor (s, a, 392e3);
        c.capacitor (s, a, 820e-12);
        c.opAmp (Circuit::ground, s, a);
        // Treble
        c.resistor (a, mm, 100e3);
        c.resistor (mm, o3, 100e3);
        c.resistor (a, tb, 1.8e3);
        pots.push_back (pot (c, tt, tw, tb, 10e3));                // 2: Treble
        c.resistor (tt, o3, 4.7e3);
        c.capacitor (tw, c14, 3.9e-9);
        c.resistor (c14, mm, 0.01);
        c.opAmp (Circuit::ground, mm, o3);
        // Output
        c.capacitor (o3, c15, 4.7e-6);
        c.resistor (c15, out, 560.0);
        c.resistor (out, Circuit::ground, 10e3);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        const auto& pots = w.pots;
        setPot (c, pots[0], linearTaper (k.gain));
        setPot (c, pots[1], linearTaper (k.gain));
        setPot (c, pots[2], linearTaper (k.treble));
    }

    inline const Design design { build, set, 0, whole<15, 2, 2, 1, 1> };
}

//==============================================================================
/** A compact distortion: an emitter follower, a transistor booster, an op-amp gain stage,
    silicon diodes to the bias and a low-pass/high-pass blend tone control. Drawn with its real
    bias, for the transistors. */
namespace Scooped
{
    inline const SaturationCircuit::TransistorModel smallSignal { 2e-14, 300.0, 4.0, 1.0, false };

    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), vcc = n(), vb = n(), i1 = n(), b1 = n(), e1 = n(), c2 = n(), j = n(), b2 = n(), c2c = n(),
                  e2 = n(), p = n(), m = n(), r13 = n(), x = n(), o = n(), c9 = n(), l = n(), t8 = n(), c11 = n(),
                  t7 = n(), tw = n(), c13 = n(), b3 = n(), e3 = n(), out = n();
        c.input (in);
        c.supply (vcc, 9.0);
        c.supply (vb, 4.5);
        // Emitter follower
        c.resistor (in, i1, 1e3);
        c.capacitor (i1, b1, 47e-9);
        c.resistor (b1, vb, 470e3);
        c.transistor (vcc, b1, e1, smallSignal);
        c.resistor (e1, Circuit::ground, 10e3);
        c.capacitor (e1, c2, 0.47e-6);
        c.resistor (c2, vb, 100e3);
        c.capacitor (c2, j, 47e-9);
        // Booster
        c.resistor (j, b2, 0.01);
        c.resistor (b2, Circuit::ground, 100e3);
        c.resistor (c2c, b2, 470e3);
        c.capacitor (c2c, b2, 250e-12);
        c.resistor (vcc, c2c, 10e3);
        c.transistor (c2c, b2, e2, smallSignal);
        c.resistor (e2, Circuit::ground, 22.0);
        // Op-amp gain stage, about the bias
        c.capacitor (c2c, p, 0.47e-6);
        c.resistor (p, vb, 100e3);
        pots.push_back (pot (c, o, m, r13, 100e3));                // 0: Dist (wiper to the - input)
        c.capacitor (o, m, 250e-12);
        c.resistor (r13, x, 4.7e3);
        c.capacitor (x, Circuit::ground, 1e-6);
        c.clippingOpAmp (p, m, o, tl072Swing, 4.5);
        // Diodes to the bias
        c.resistor (o, c9, 2.2e3);
        c.capacitor (c9, l, 0.47e-6);
        c.diodes (l, vb, silicon, 1, 1);
        c.capacitor (l, vb, 10e-9);
        // Tone: a low-pass and a high-pass, blended; all returned to the bias
        c.resistor (l, t8, 6.8e3);
        c.capacitor (t8, vb, 100e-9);
        c.capacitor (l, c11, 22e-9);
        c.resistor (c11, t7, 2.2e3);
        c.resistor (t7, vb, 6.8e3);
        pots.push_back (pot (c, t8, tw, t7, 20e3));                // 1: Tone
        // Level (at full), into the output emitter follower (taken as a perfect buffer)
        c.resistor (tw, vb, 100e3);
        c.resistor (tw, c13, 10e3);
        c.resistor (c13, vb, 1e6);
        c.capacitor (c13, b3, 47e-9);
        c.resistor (b3, vb, 1e6);
        c.opAmp (b3, e3, e3);
        c.capacitor (e3, out, 1e-6);
        c.resistor (out, Circuit::ground, 100e3);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        const auto& pots = w.pots;
        setPot (c, pots[0], linearTaper (k.gain));
        setPot (c, pots[1], linearTaper (k.tone));
    }

    /** The same circuit in three stages, split where the op-amps' outputs isolate what follows:
        the input follower and the booster (their two transistors solved together), the op-amp
        stage, and the diodes with the tone control. The output buffer's coupling is a one-pole
        high-pass. The op-amp stage and what follows are drawn around the bias. */
    class Staged final : public Engine
    {
    public:
        bool prepare (double fastRate, int numChannels, const Knobs& k, const Circuit&) override
        {
            rate = fastRate;
            booster = Circuit {};
            buildBooster (booster);
            booster.finish (rate);
            bool bound = boosterStage.bind (booster);

            gainCircuit = Circuit {};
            distPot = buildGainStage (gainCircuit);
            setPot (gainCircuit, distPot, linearTaper (k.gain));
            gainCircuit.finish (rate);
            bound = gainStage.bind (gainCircuit) && bound;

            clipCircuit = Circuit {};
            tonePot = buildClipper (clipCircuit);
            setPot (clipCircuit, tonePot, linearTaper (k.tone));
            clipCircuit.finish (rate);
            bound = clipStage.bind (clipCircuit) && bound;

            output.set (100e3, 1e-6, rate);
            channels.assign ((size_t) std::max (1, numChannels), Channel {});
            marks.assign (channels.size(), Channel {});
            for (int c = 0; c < (int) channels.size(); ++c)
                reset (c);
            return bound;
        }

        void setKnobs (const Knobs& k, const Circuit&) noexcept override
        {
            setPot (gainCircuit, distPot, linearTaper (k.gain));
            if (gainCircuit.isStale())
            {
                gainCircuit.update();
                gainStage.load (gainCircuit);
            }
            setPot (clipCircuit, tonePot, linearTaper (k.tone));
            if (clipCircuit.isStale())
            {
                clipCircuit.update();
                clipStage.load (clipCircuit);
            }
        }

        void reset (int c) noexcept override
        {
            auto& ch = channels[(size_t) c];
            ch = {};
            boosterStage.reset (ch.booster);
            gainStage.reset (ch.gain);
            clipStage.reset (ch.clip);
        }

        void copy (int from, int to) noexcept override { channels[(size_t) to] = channels[(size_t) from]; }

        double step (int c, double in) noexcept override
        {
            auto& ch = channels[(size_t) c];
            double p, o, b3;
            boosterStage.step (ch.booster, in, &p);
            gainStage.step (ch.gain, p - 4.5, &o);
            clipStage.step (ch.clip, o, &b3);
            return output.process (b3, ch.outX, ch.outY);
        }

        void mark (int c) noexcept override { marks[(size_t) c] = channels[(size_t) c]; }
        double moved (int c) const noexcept override { return distance (channels[(size_t) c], marks[(size_t) c]); }
        double apart (int a, int b) const noexcept override { return distance (channels[(size_t) a], channels[(size_t) b]); }

    private:
        using Booster = Circuit::Fixed<5, 4, 6, 3, 1>;
        using GainStage = Circuit::Fixed<2, 1, 1, 2, 1>;
        using Clipper = Circuit::Fixed<5, 1, 1, 1, 1>;

        struct Channel
        {
            Booster::State booster;
            GainStage::State gain;
            Clipper::State clip;
            double outX = 0.0, outY = 0.0;
        };

        double distance (const Channel& a, const Channel& b) const noexcept
        {
            return std::max ({ boosterStage.distance (a.booster, b.booster), gainStage.distance (a.gain, b.gain),
                               clipStage.distance (a.clip, b.clip), std::abs (a.outY - b.outY) });
        }

        /** The input follower and the booster, to the op-amp's + input. */
        static void buildBooster (Circuit& c)
        {
            const auto n = [&c] { return c.node(); };
            const int in = n(), vcc = n(), vb = n(), i1 = n(), b1 = n(), e1 = n(), c2 = n(), b2 = n(), c2c = n(), e2 = n(), p = n();
            c.input (in);
            c.supply (vcc, 9.0);
            c.supply (vb, 4.5);
            c.resistor (in, i1, 1e3);
            c.capacitor (i1, b1, 47e-9);
            c.resistor (b1, vb, 470e3);
            c.transistor (vcc, b1, e1, smallSignal);
            c.resistor (e1, Circuit::ground, 10e3);
            c.capacitor (e1, c2, 0.47e-6);
            c.resistor (c2, vb, 100e3);
            c.capacitor (c2, b2, 47e-9);
            c.resistor (b2, Circuit::ground, 100e3);
            c.resistor (c2c, b2, 470e3);
            c.capacitor (c2c, b2, 250e-12);
            c.resistor (vcc, c2c, 10e3);
            c.transistor (c2c, b2, e2, smallSignal);
            c.resistor (e2, Circuit::ground, 22.0);
            c.capacitor (c2c, p, 0.47e-6);
            c.resistor (p, vb, 100e3);
            c.output (p);
        }

        /** The op-amp stage, about the bias: ground is a supply at -4.5 V. */
        static Pot buildGainStage (Circuit& c)
        {
            const auto n = [&c] { return c.node(); };
            const int in = n(), o = n(), m = n(), r13 = n(), x = n(), g = n();
            c.input (in);
            c.supply (g, -4.5);
            const Pot dist = pot (c, o, m, r13, 100e3);
            c.capacitor (o, m, 250e-12);
            c.resistor (r13, x, 4.7e3);
            c.capacitor (x, g, 1e-6);
            c.clippingOpAmp (in, m, o, tl072Swing);
            c.output (o);
            return dist;
        }

        /** The diodes and the tone control, about the bias, to the output buffer's input. */
        static Pot buildClipper (Circuit& c)
        {
            const auto n = [&c] { return c.node(); };
            const int in = n(), c9 = n(), l = n(), t8 = n(), c11 = n(), t7 = n(), tw = n(), c13 = n(), b3 = n();
            const int gnd = Circuit::ground;
            c.input (in);
            c.resistor (in, c9, 2.2e3);
            c.capacitor (c9, l, 0.47e-6);
            c.diodes (l, gnd, silicon, 1, 1);
            c.capacitor (l, gnd, 10e-9);
            c.resistor (l, t8, 6.8e3);
            c.capacitor (t8, gnd, 100e-9);
            c.capacitor (l, c11, 22e-9);
            c.resistor (c11, t7, 2.2e3);
            c.resistor (t7, gnd, 6.8e3);
            const Pot tone = pot (c, t8, tw, t7, 20e3);
            c.resistor (tw, gnd, 100e3);
            c.resistor (tw, c13, 10e3);
            c.resistor (c13, gnd, 1e6);
            c.capacitor (c13, b3, 47e-9);
            c.resistor (b3, gnd, 1e6);
            c.output (b3);
            return tone;
        }

        double rate = 384000.0;
        Circuit booster, gainCircuit, clipCircuit;
        Pot distPot, tonePot;
        Booster boosterStage;
        GainStage gainStage;
        Clipper clipStage;
        CouplingHighPass output;
        std::vector<Channel> channels, marks;
    };

    inline std::unique_ptr<Engine> makeEngine() { return std::make_unique<Staged>(); }

    inline const Design design { build, set, 20, makeEngine };
}

//==============================================================================
/** A two-path overdrive built from discrete op-amps (a JFET pair driving a PNP output transistor,
    each). Normal: one stage with one diode forward and two reverse in its feedback, then a
    1 kHz low-pass. Turbo: two cascaded stages without diodes, clipping at their own swing, with a
    mid-band emphasis. Both share a ganged Drive pot and a passive tone control; on the pedal JFET
    switches pick the path. Here each setting is its own circuit, without the path switched off
    (beyond its input network, which still loads the input): normal and turbo.

    The discrete op-amps have little open-loop gain (a few hundred, from the JFET pair's
    transconductance into the output transistor and its load), which matters at high Drive: each
    is a clipping op-amp with that gain and its own, slightly off-centre swing. */
namespace TurboDrive
{
    // Open-loop gains estimated from the parts: gm of the pair (about 1.6-2 mA/V differential)
    // times the output transistor's beta, its base share and its load
    constexpr double firstGain = 250.0, secondGain = 280.0, clipperGain = 400.0;
    constexpr double switchOhms = 400.0;   // the JFET switch that is on

    inline void build (Circuit& c, Wiring& w, bool turbo)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), i1 = n(), g = n(), s = n(), a = n(), p1 = n(), p3 = n(), j = n(), t3 = n(), t1 = n(), tw = n(),
                  w1 = n(), w2 = n(), b = n(), e = n(), out = n();
        c.input (in);
        // Input: a JFET source follower (taken as a perfect buffer), then the effect switch
        c.resistor (in, i1, 10e3);
        c.capacitor (i1, g, 22e-9);
        c.resistor (g, Circuit::ground, 1e6);
        c.opAmp (g, s, s);
        c.capacitor (s, a, 1e-6);
        c.resistor (a, Circuit::ground, 500e3);
        // Both paths' inputs
        c.capacitor (a, p1, 18e-9);
        c.resistor (p1, Circuit::ground, 100e3);
        c.capacitor (a, p3, 18e-9);
        c.resistor (p3, Circuit::ground, 100e3);

        if (turbo)
        {
            const int m1 = n(), x1 = n(), o1 = n(), q = n(), r = n(), p2 = n(), m2 = n(), x2 = n(), o2 = n(), t = n(),
                      u = n(), v = n();
            // First stage: non-inverting, the Drive pot's first gang its feedback
            c.clippingOpAmp (p1, m1, o1, 2.7, 0.1, firstGain);
            pots.push_back (rheostat (c, o1, m1, 250e3));           // 0: Drive
            c.capacitor (o1, m1, 100e-12);
            c.resistor (m1, x1, 4.7e3);
            c.capacitor (x1, Circuit::ground, 100e-9);
            c.resistor (o1, Circuit::ground, 2.2e3);
            // Band-pass into the second stage
            c.capacitor (o1, q, 22e-9);
            c.resistor (q, Circuit::ground, 100e3);
            c.resistor (q, r, 10e3);
            c.capacitor (r, Circuit::ground, 6.8e-9);
            c.capacitor (r, p2, 18e-9);
            c.resistor (p2, Circuit::ground, 100e3);
            // Second stage: fixed gain 1 + 270k/4k7, output divided down and low-passed
            c.clippingOpAmp (p2, m2, o2, 2.7, 0.1, secondGain);
            c.resistor (m2, o2, 270e3);
            c.capacitor (m2, o2, 100e-12);
            c.resistor (m2, x2, 4.7e3);
            c.capacitor (x2, Circuit::ground, 150e-9);
            c.resistor (o2, t, 1.8e3);
            c.resistor (t, Circuit::ground, 560.0);
            c.resistor (t, u, 10e3);
            c.capacitor (u, Circuit::ground, 10e-9);
            c.capacitor (u, v, 1e-6);
            c.resistor (v, Circuit::ground, 1e6);
            c.resistor (v, j, switchOhms);
        }
        else
        {
            const int m3 = n(), x3 = n(), o3 = n(), y = n(), z = n();
            // Non-inverting, the Drive pot's second gang and the diodes its feedback
            c.clippingOpAmp (p3, m3, o3, 4.0, -0.1, clipperGain);
            pots.push_back (rheostat (c, o3, m3, 250e3));           // 0: Drive
            c.capacitor (o3, m3, 47e-12);
            c.diodes (m3, o3, silicon, 1, 2);
            c.resistor (m3, x3, 1e3);
            c.capacitor (x3, Circuit::ground, 220e-9);
            c.resistor (o3, Circuit::ground, 2.2e3);
            c.resistor (o3, y, 10e3);
            c.capacitor (y, Circuit::ground, 15e-9);
            c.capacitor (y, z, 1e-6);
            c.resistor (z, Circuit::ground, 1e6);
            c.resistor (z, j, switchOhms);
        }

        // Tone: the wiper toward the coupling cap is brighter, toward the cap to ground darker
        c.resistor (j, Circuit::ground, 1e6);
        c.capacitor (j, t3, 18e-9);
        pots.push_back (pot (c, t1, tw, t3, 10e3));                 // 1: Tone
        c.capacitor (t1, Circuit::ground, 22e-9);
        // Level (at full) and the output emitter follower (a perfect buffer)
        c.resistor (tw, Circuit::ground, 100e3);
        c.resistor (tw, w1, 47e3);
        c.capacitor (w1, w2, 47e-9);
        c.resistor (w2, Circuit::ground, 500e3);
        c.capacitor (w2, b, 47e-9);
        c.resistor (b, Circuit::ground, 470e3);
        c.opAmp (b, e, e);
        c.capacitor (e, out, 1e-6);
        c.resistor (out, Circuit::ground, 100e3);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        setPot (c, w.pots[0], audioTaper (k.gain));
        setPot (c, w.pots[1], linearTaper (k.tone));
    }

    inline const Design normal { [] (Circuit& c, Wiring& w) { build (c, w, false); }, set, 0, whole<13, 2, 2, 1, 1> };
    inline const Design boosted { [] (Circuit& c, Wiring& w) { build (c, w, true); }, set, 0, whole<18, 2, 2, 1, 1> };
}

//==============================================================================
/** The passive pickup the fuzz circuits assume in front of them: their input impedance is low
    enough that the source shapes their tone and how they clean up. A single coil: 6k5 and 2.5 H,
    with 470 pF of coil and cable capacitance. Returns the node the pedal's input connects to. */
inline int pickup (Circuit& c)
{
    const int emf = c.node(), coil = c.node(), jack = c.node();
    c.input (emf);
    c.resistor (emf, coil, 6.5e3);
    c.inductor (coil, jack, 2.5);
    c.capacitor (jack, Circuit::ground, 470e-12);
    return jack;
}

//==============================================================================
/** A two-transistor germanium fuzz: PNP germanium transistors on a negative supply, direct
    coupled, with DC feedback from the second's emitter to the first's base. The Fuzz pot sets how
    much of the second's emitter resistor a large cap bypasses; the output comes off a divider in
    its collector load. */
namespace GermaniumFuzz
{
    // Germanium PNPs: a low Vbe (about 0.24 V at 1 mA) and a first transistor with less gain than
    // the second, as these circuits were usually built
    inline const SaturationCircuit::TransistorModel first { 5e-7, 75.0, 2.0, 1.2, true };
    inline const SaturationCircuit::TransistorModel second { 5e-7, 120.0, 2.0, 1.2, true };
    // Collector-base leakage, which germanium has and which moves the bias: a few uA at 9 V
    constexpr double leakageOhms = 2e6;

    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int vee = n(), b1 = n(), c1 = n(), c2 = n(), e2 = n(), fw = n(), tap = n(), out = n();
        const int jack = pickup (c);
        c.supply (vee, -9.0);
        c.capacitor (jack, b1, 2.2e-6);
        c.transistor (c1, b1, Circuit::ground, first);
        c.resistor (c1, b1, leakageOhms);
        c.resistor (vee, c1, 33e3);
        c.transistor (c2, c1, e2, second);
        c.resistor (c2, c1, leakageOhms);
        c.resistor (e2, b1, 100e3);
        pots.push_back (pot (c, Circuit::ground, fw, e2, 1e3));    // 0: Fuzz (clockwise bypasses more)
        c.capacitor (fw, Circuit::ground, 20e-6);
        c.resistor (vee, tap, 470.0);
        c.resistor (tap, c2, 8.2e3);
        // Volume (at full) into the amp
        c.capacitor (tap, out, 100e-9);
        c.resistor (out, Circuit::ground, 500e3);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        setPot (c, w.pots[0], linearTaper (k.gain));
    }

    inline const Design design { build, set, 20, whole<5, 4, 6, 2, 1> };
}

//==============================================================================
/** A two-stage silicon fuzz: two NPN common-emitter stages, each biased by collector-base
    feedback (the second starved, near saturation), and a Fuzz pot that blends the first stage's
    output with the second's into a passive output filter. */
namespace TwoStageFuzz
{
    // Small-signal silicon NPNs of the gain these were built with (hFE about 150-250): higher gain
    // starves the second stage further, for a nastier, more gated fuzz
    inline const SaturationCircuit::TransistorModel npn { 1e-14, 200.0, 4.0, 1.0, false };

    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int vcc = n(), b1 = n(), c1 = n(), b2 = n(), c2 = n(), d = n(), f1 = n(), f3 = n(), fw = n(),
                  k = n(), out = n();
        const int jack = pickup (c);
        c.supply (vcc, 9.0);
        c.capacitor (jack, b1, 47e-9);
        c.resistor (c1, b1, 2.2e6);
        c.capacitor (c1, b1, 1e-9);
        c.resistor (vcc, c1, 22e3);
        c.transistor (c1, b1, Circuit::ground, npn);
        c.capacitor (c1, b2, 47e-9);
        c.resistor (c2, b2, 1.2e6);
        c.resistor (c2, d, 47e3);
        c.resistor (d, vcc, 100e3);
        c.capacitor (d, vcc, 47e-9);
        c.transistor (c2, b2, Circuit::ground, npn);
        // Fuzz: the first stage into the wiper, the second into pin 3, pin 1 to the output filter
        c.capacitor (c1, fw, 2.2e-9);
        c.capacitor (c2, f3, 3.3e-9);
        pots.push_back (pot (c, f1, fw, f3, 50e3));                 // 0: Fuzz
        c.resistor (f1, k, 10e3);
        c.capacitor (f1, out, 1e-9);
        c.resistor (out, k, 15e3);
        c.capacitor (k, Circuit::ground, 100e-9);
        // Volume (at full)
        c.resistor (out, Circuit::ground, 50e3);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        setPot (c, w.pots[0], linearTaper (k.gain));
    }

    inline const Design design { build, set, 20, whole<10, 4, 6, 2, 1> };
}

//==============================================================================
/** A germanium treble booster: one PNP germanium transistor in common emitter, its emitter
    resistor bypassed by a large cap, a small input cap that passes only the treble (a Range
    switch adds caps beside it, for the mids or the full range), and the collector load a pot that
    is the output level. Behind a passive pickup, whose impedance shapes it. */
namespace TrebleBooster
{
    // An OC44-class germanium PNP: low Vbe, and the gain (hFE 70-110) these were picked for
    inline const SaturationCircuit::TransistorModel pnp { 5e-7, 90.0, 2.0, 1.2, true };
    constexpr double leakageOhms = 2e6;          // collector-base leakage, as GermaniumFuzz
    constexpr double switchOn = 100.0, switchOff = 1e9;   // a switch closed (a little contact and wiring), open

    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int vee = n(), b = n(), mid = n(), full = n(), e = n(), col = n(), wiper = n(), out = n();
        const int jack = pickup (c);
        // Positive ground: the emitter's rail is ground, the other -9 V
        c.supply (vee, -9.0);
        c.capacitor (jack, b, 5.6e-9);
        // Range: 6.8 nF or 15 nF beside it, each through a switch
        c.capacitor (jack, mid, 6.8e-9);
        pots.push_back ({ c.resistor (mid, b, switchOff), -1, 1.0 });    // 0: the Mid switch
        c.capacitor (jack, full, 15e-9);
        pots.push_back ({ c.resistor (full, b, switchOff), -1, 1.0 });   // 1: the Full switch
        c.resistor (b, vee, 470e3);
        c.resistor (b, Circuit::ground, 68e3);
        c.transistor (col, b, e, pnp);
        c.resistor (col, b, leakageOhms);
        c.resistor (e, Circuit::ground, 3.9e3);
        c.capacitor (e, Circuit::ground, 47e-6);
        pots.push_back (pot (c, vee, wiper, col, 10e3));                // 2: Boost, the collector load
        c.capacitor (wiper, out, 10e-9);
        // 1M to ground at the jack, and the amp's 1M
        c.resistor (out, Circuit::ground, 500e3);
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        // clip: the Range switch, Treble (the input cap alone), Mid, Full
        c.setResistance (w.pots[0].toWiper, k.clip == 1 ? switchOn : switchOff);
        c.setResistance (w.pots[1].toWiper, k.clip == 2 ? switchOn : switchOff);
        setPot (c, w.pots[2], audioTaper (k.gain));
    }

    inline const Design design { build, set, 20, whole<7, 2, 3, 2, 1>, true };
}

//==============================================================================
/** An op-amp clean boost: a non-inverting stage whose gain, 1 + 56k / (Gain + 2k7), runs from
    unity to about 27 dB, the Gain pot a 500k reverse-audio rheostat. A 47 pF cap across the
    feedback rolls off the far treble at high gain. */
namespace OpAmpBooster
{
    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), a = n(), plus = n(), minus = n(), o = n(), r = n(), q = n(), x = n(), out = n();
        c.input (in);
        c.resistor (in, Circuit::ground, 22e6);
        c.capacitor (in, a, 100e-9);
        c.resistor (a, Circuit::ground, 10e6);   // to the 4.5 V bias
        c.resistor (a, plus, 1e3);
        c.clippingOpAmp (plus, minus, o, tl072Swing);   // a TL061: the same output stage
        c.resistor (o, minus, 56e3);
        c.capacitor (o, minus, 47e-12);
        pots.push_back (rheostat (c, minus, r, 500e3));   // 0: Gain
        c.resistor (r, q, 2.7e3);
        c.capacitor (q, Circuit::ground, 4.7e-6);
        c.capacitor (o, x, 15e-6);
        c.resistor (x, out, 470.0);
        c.resistor (out, Circuit::ground, 10e3);
        c.resistor (out, Circuit::ground, 1e6);   // the amp
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        // Reverse audio: clockwise takes the resistance down, fastest at first
        setPot (c, w.pots[0], 1.0 - reverseAudioTaper (k.gain));
    }

    inline const Design design { build, set, 0, whole<4, 1, 1, 1, 1>, true };
}

//==============================================================================
/** A JFET boost: a common-source JFET stage, its source resistor bypassed through the Boost pot
    (a 10k reverse-audio rheostat in series with a large cap), into a low-pass and an emitter
    follower, then an output divider. Bright shorts part of the low-pass's resistance; the second
    switch shorts the divider's series resistor, for a few dB more. */
namespace JfetBooster
{
    // A 2N5457-class n-channel JFET (Idss about 2 mA, pinch-off -1.4 V), the common SPICE model
    inline const SaturationCircuit::JfetModel jfet { 1.125e-3, -1.372, 2.3e-3, 1.813e-13, 1.0, false };
    // A BC849C: a small-signal NPN of high gain
    inline const SaturationCircuit::TransistorModel npn { 2e-14, 500.0, 4.0, 1.0, false };
    constexpr double shorted = 1.0;

    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), raw = n(), va = n(), vb = n(), g1 = n(), g = n(), d = n(), s = n(), t = n(), y = n(), z = n(),
                  b = n(), e = n(), h = n(), k = n(), out = n();
        c.input (in);
        // The supply: 9 V less a Schottky's drop, through 390R, with 47 uF; half of it for the
        // follower's bias
        c.supply (raw, 8.8);
        c.resistor (raw, va, 390.0);
        c.capacitor (va, Circuit::ground, 47e-6);
        c.resistor (va, vb, 10e3);
        c.resistor (vb, Circuit::ground, 10e3);
        c.capacitor (vb, Circuit::ground, 47e-6);

        c.resistor (in, Circuit::ground, 1e6);
        c.capacitor (in, g1, 47e-9);
        c.resistor (g1, g, 33e3);
        c.resistor (g, Circuit::ground, 1e6);
        c.jfet (d, g, s, jfet);
        c.resistor (va, d, 8.2e3);
        c.resistor (s, Circuit::ground, 4.7e3);
        c.capacitor (s, t, 10e-6);
        pots.push_back (rheostat (c, t, Circuit::ground, 10e3));   // 0: Boost

        c.capacitor (d, y, 10e-6);
        c.resistor (y, z, 1e3);
        pots.push_back ({ c.resistor (z, b, 15e3), -1, 15e3 });   // 1: shorted by Bright
        c.resistor (b, vb, 1e6);
        c.capacitor (b, Circuit::ground, 3.3e-9);
        c.transistor (va, b, e, npn);
        c.resistor (e, Circuit::ground, 10e3);
        c.capacitor (e, h, 10e-6);
        c.resistor (h, k, 100.0);
        pots.push_back ({ c.resistor (k, out, 18e3), -1, 18e3 });   // 2: shorted by the second switch
        c.resistor (out, Circuit::ground, 47e3);
        c.resistor (out, Circuit::ground, 1e6);   // the amp
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        setPot (c, w.pots[0], 1.0 - reverseAudioTaper (k.gain));
        // clip: bit 0 Bright, bit 1 the extra boost
        c.setResistance (w.pots[1].toWiper, (k.clip & 1) != 0 ? shorted : 15e3);
        c.setResistance (w.pots[2].toWiper, (k.clip & 2) != 0 ? shorted : 18e3);
    }

    inline const Design design { build, set, 20, whole<7, 4, 6, 2, 1>, true };
}

//==============================================================================
/** A tube boost: one 12AX7 stage, on 190 V with a 100k plate resistor, as the clean path of a tube
    echo pedal, its echo turned down. The small cap across the cathode resistor lets the full gain
    through above about 2 kHz only, for a lift in the treble. The Boost pot is after the tube: it
    sets the level, not how hard the tube works. */
namespace TubeBooster
{
    inline const SaturationCircuit::TriodeModel triode {};

    inline void build (Circuit& c, Wiring& w)
    {
        const auto n = [&c] { return c.node(); };
        const int in = n(), g = n(), p = n(), k = n(), ht = n(), a = n(), r = n(), x = n(), v = n(), out = n();
        c.input (in);
        c.supply (ht, 190.0);
        c.resistor (in, g, 47e3);
        c.resistor (g, Circuit::ground, 1e6);
        c.capacitor (g, Circuit::ground, 100e-12);   // the triode's own, grid to plate, as its gain magnifies it
        c.triode (p, g, k, triode);
        c.resistor (ht, p, 100e3);
        c.resistor (k, Circuit::ground, 2.2e3);
        c.capacitor (k, Circuit::ground, 47e-9);
        c.capacitor (p, a, 100e-9);
        // What the echo's input takes from the plate
        c.capacitor (a, r, 220e-12);
        c.resistor (r, Circuit::ground, 33e3);
        c.resistor (a, Circuit::ground, 520e3);   // 470k, and its Drive control about halfway
        // The mixer, all the way to clean: the echo's side is at ground
        c.resistor (a, x, 220e3);
        c.capacitor (a, x, 100e-12);
        c.resistor (x, Circuit::ground, 500e3);
        c.resistor (x, v, 220e3);
        c.resistor (v, Circuit::ground, 220e3);
        w.pots.push_back (pot (c, Circuit::ground, out, v, 500e3));   // 0: Boost
        c.resistor (out, Circuit::ground, 1e6);   // the amp
        c.output (out);
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k) { setPot (c, w.pots[0], linearTaper (k.gain)); }

    inline const Design design { build, set, 20, whole<5, 2, 3, 2, 1>, true };
}

//==============================================================================
/** The Saturation plug-in's Tube: a line-level preamp of two common-cathode triode stages, 250 V
    on 100k plates. The input is padded so that at Drive 0 dB the first stage is nearly clean and
    the second works; the second's cathode resistor is Character, which sets its bias from hot (the
    grid soon conducts on the peaks: compression, and a bias that shifts on loud notes) to cold
    (one side cut off). Knobs::gain is Character. */
namespace TubePreamp
{
    inline const SaturationCircuit::TriodeModel triode {};
    constexpr double hotOhms = 680.0, coldOhms = 6800.0;   // the second cathode resistor's range

    inline void build (Circuit& c, Wiring& w)
    {
        auto& pots = w.pots;
        const auto n = [&c] { return c.node(); };
        const int in = n(), pad = n(), g1 = n(), p1 = n(), k1 = n(), ht = n(), a = n(), b = n(), g2 = n(), p2 = n(), k2 = n(),
                  o = n(), out = n();
        c.input (in);
        c.supply (ht, 250.0);
        // The pad, and a grid stopper
        c.resistor (in, pad, 750e3);
        c.resistor (pad, Circuit::ground, 250e3);
        c.resistor (pad, g1, 10e3);
        c.triode (p1, g1, k1, triode);
        c.resistor (ht, p1, 100e3);
        c.resistor (k1, Circuit::ground, 1.5e3);
        c.capacitor (k1, Circuit::ground, 25e-6);
        // Between the stages: a divider, then a coupling cap the second grid's current charges on
        // peaks, which its leak resistor then lets go slowly
        c.capacitor (p1, a, 33e-9);
        c.resistor (a, b, 1e6);
        c.resistor (b, Circuit::ground, 56e3);
        c.capacitor (b, g2, 22e-9);
        c.resistor (g2, Circuit::ground, 1e6);
        c.capacitor (g2, Circuit::ground, 100e-12);   // the triode's own, grid to plate, as its gain magnifies it
        c.triode (p2, g2, k2, triode);
        c.resistor (ht, p2, 100e3);
        pots.push_back (rheostat (c, k2, Circuit::ground, coldOhms));   // 0: Character
        c.capacitor (k2, Circuit::ground, 25e-6);
        // Out, padded back to about the input's level
        c.capacitor (p2, o, 33e-9);
        c.resistor (o, out, 1e6);
        c.resistor (out, Circuit::ground, 27e3);
        c.output (out);
        c.trackOperatingPoint();
    }

    inline void set (Circuit& c, const Wiring& w, const Knobs& k)
    {
        const double ohms = hotOhms * std::pow (coldOhms / hotOhms, std::clamp (k.gain, 0.0, 1.0));
        c.setResistance (w.pots[0].toWiper, ohms);
    }

    inline const Design design { build, set, 20, whole<6, 4, 6, 2, 1>, false, false };
}

//==============================================================================
/** Runs a Design at factor x the host rate, with the round-1 pedals' Drive, level match and
    Level. Knob changes rebuild the circuit's matrices every controlInterval host samples while
    they move. */
template <int factor>
class CircuitPedal
{
public:
    explicit CircuitPedal (const Design& d) : design (d), engine (d.engine != nullptr ? d.engine() : nullptr) {}

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        smoothing = smoothingFor (0.02, sampleRate);

        fast = Circuit {};
        fastWiring = {};
        design.build (fast, fastWiring);
        design.set (fast, fastWiring, target);
        fast.finish (factor * sampleRate);

        reference = Circuit {};
        referenceWiring = {};
        design.build (reference, referenceWiring);
        design.set (reference, referenceWiring, target);
        reference.finish (referenceRate);
        reference.prepare (referenceState);

        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
        {
            fast.prepare (ch.state);
            ch.restS = ch.state.s;
            ch.restW = ch.state.w;
        }
        if (engine == nullptr && design.engine != nullptr)
            engine = design.engine();
        if (engine != nullptr && ! engine->prepare (factor * sampleRate, (int) channels.size(), target, fast))
            engine.reset();   // runs the circuit itself
        matchedOnce = false;
        measurement.active = false;
        reset();
        updateLevelMatch (std::numeric_limits<int>::max());
        appear.snap();
    }

    /** Starts afresh. On the audio thread too (a switch to this circuit, or bypass switched off):
        the level match made for these Drive, Gain and Clip settings is kept. When there isn't one
        it's measured over the next blocks, too much work for one, and the sound fades in at it. */
    void reset()
    {
        applyTargets();
        gain.snap(); tone.snap(); bass.snap(); mid.snap(); treble.snap(); contour.snap(); level.snap();
        applyKnobs();
        const bool matchKept = matchedOnce && ! measurement.active && ! moved (matched.driveDb, target.driveDb)
                            && ! moved (matched.gain, target.gain) && matched.clip == target.clip;
        if (! matchKept)
        {
            matchedOnce = false;
            measurement.active = false;
        }
        appear.target = matchKept ? 1.0 : 0.0;
        appear.snap();
        drive.snap();
        levelMatch.snap();
        updateScales();
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.copying = false;
            ch.resting = false;
            ch.inSync = true;
        }
        for (int c = 0; c < (int) channels.size(); ++c)
            resetChannel (c);
        countdown = 0;
    }

    void setControls (const Knobs& k) noexcept { target = k; }
    const Knobs& controls() const noexcept { return target; }
    /** Whether it runs the design's engine (false: its circuit, by the general solver). */
    bool runsEngine() const noexcept { return engine != nullptr; }

    /** The reference's gain through the whole pedal at these controls, its tone knobs at
        Pedal::matchedTone. For a guitarMatch design, Pedal::guitar's, in loudness, over its last
        period; otherwise the sine's: the design's settling cycles, then four, measured over the
        last two (as SaturationDsp::referenceGain). Runs the reference circuit, interrupting any level match
        in progress: for tests. */
    double referenceGainFor (const Knobs& k) noexcept
    {
        startMeasurement (k);
        while (! advanceMeasurement (std::numeric_limits<int>::max())) {}
        return measurement.gain;
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        knobsMoved = false;   // before applyTargets(), which may move them this block
        applyTargets();
        updateLevelMatch (std::max (stepsPerBlock, 3 * numSamples));
        const int count = std::min (numChannels, (int) channels.size());

        // A channel whose input this block is the same as the first's (a mono source on a stereo
        // track) copies the first's output rather than running the circuit again, while its circuit
        // is where the first's is: since a reset, or since both settled at rest in the same place.
        // Otherwise the same input (silence from both, say) would cut its own tail short. One that
        // has been copying, and now differs, takes up the first's state, which is what its own would be.
        for (int c = 1; c < count; ++c)
        {
            auto& ch = channels[(size_t) c];
            const bool same = std::equal (data[c], data[c] + numSamples, data[0]);
            if (ch.copying && ! same)
            {
                ch.os = channels[0].os;
                if (engine != nullptr)
                    engine->copy (0, c);
                else
                    ch.state = channels[0].state;   // the same sizes: no allocation
                ch.resting = channels[0].resting;
            }
            if (! same)
                ch.inSync = false;
            ch.copying = same && ch.inSync;
        }

        // A channel given silence (an input with nothing connected, or the guitar's off), once its
        // circuit has settled, rests: it gives silence without running the circuit, which is held
        // as it is until there's input again, or a knob moves (applyKnobs()). Settled is quiet,
        // and barely moving over a block: a slow bias still recovering from clipping can take
        // many seconds to settle, and is held on the way, inaudibly.
        for (int c = 0; c < count; ++c)
        {
            auto& ch = channels[(size_t) c];
            ch.silentInput = std::all_of (data[c], data[c] + numSamples, [] (float x) { return x == 0.0f; });
            ch.resting = ch.resting && ch.silentInput;
            ch.peak = 0.0;
            if (ch.silentInput && ! ch.resting && ! ch.copying)
            {
                if (engine != nullptr)
                    engine->mark (c);
                else
                {
                    ch.restS = ch.state.s;   // the same sizes: no allocation
                    ch.restW = ch.state.w;
                }
            }
        }

        for (int n = 0; n < numSamples; ++n)
        {
            if (drive.moving() || levelMatch.moving())
            {
                drive.step (smoothing);
                levelMatch.step (smoothing);
                updateScales();
            }
            appear.step (smoothing);
            level.step (smoothing);
            if (--countdown <= 0)
            {
                countdown = controlInterval;
                if (knobsMoving())
                {
                    for (auto* s : { &gain, &tone, &bass, &mid, &treble, &contour })
                        s->step (1.0 - std::pow (1.0 - smoothing, controlInterval));
                    applyKnobs();
                }
            }

            const double in = inputScale;
            const double out = outputScale * appear.current * level.current;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                if (ch.copying)
                {
                    data[c][n] = data[0][n];
                    continue;
                }
                if (ch.resting)
                {
                    data[c][n] = 0.0f;
                    continue;
                }
                const double x = std::clamp (in * finiteOrZero (data[c][n]), -Pedal::inputLimit, Pedal::inputLimit);
                double up[factor];
                ch.os.up (x, up);
                if (engine != nullptr)
                {
                    for (auto& v : up)
                        v = engine->step (c, v);
                }
                else
                {
                    double y = 0.0;
                    for (auto& v : up)
                    {
                        fast.step (ch.state, v, &y);
                        v = y;
                    }
                }
                double volts = ch.os.down (up);
                if (! std::isfinite (volts))   // NaN in the state (a solve gone wrong): start afresh
                {
                    resetChannel (c);
                    ch.os.reset();
                    volts = 0.0;
                }
                ch.peak = std::max (ch.peak, std::abs (volts));
                data[c][n] = (float) (volts * out);
            }
        }

        for (int c = 0; c < count; ++c)
        {
            auto& ch = channels[(size_t) c];
            if (! ch.copying && ! ch.resting && ch.silentInput && ! knobsMoved && ch.peak < restingVolts
                && (engine != nullptr ? engine->moved (c) : fast.distance (ch.state, ch.restS, ch.restW)) < settledVolts)
                ch.resting = true;
        }

        // Both at rest, their circuits where each other's are: the same input from here gives the
        // same output, so it can be copied again
        for (int c = 1; c < count; ++c)
        {
            auto& ch = channels[(size_t) c];
            if (! ch.inSync && ch.resting && channels[0].resting
                && (engine != nullptr ? engine->apart (c, 0) : fast.distance (ch.state, channels[0].state.s, channels[0].state.w)) < restingVolts)
                ch.inSync = true;
        }
    }

private:
    static constexpr int controlInterval = 32;
    static constexpr int stepsPerBlock = 384;          // reference samples of a level match per block, at least
    static constexpr double referenceRate = Pedal::GuitarReference::rate;
    static constexpr double restingVolts = 1e-6;       // the output a silent channel rests below: -130 dBFS
    static constexpr double settledVolts = 1e-7;       // the most its circuit may move in a block to rest

    bool knobsMoved = false;   // this block: no channel starts resting

    void resetChannel (int c) noexcept
    {
        if (engine != nullptr)
            engine->reset (c);
        else
            fast.reset (channels[(size_t) c].state);
    }

    struct Channel
    {
        Oversampler<factor> os;
        Circuit::State state;
        bool copying = false;   // copying the first channel's output (the same input)
        bool inSync = true;     // its circuit where the first channel's is, so it may copy it
        bool resting = false;   // silent, its circuit held where it settled
        bool silentInput = false;
        double peak = 0.0;      // this block's largest output, in volts before Level
        std::vector<double> restS, restW;   // the circuit's history and controls at the block's start
    };

    bool knobsMoving() const noexcept
    {
        return gain.moving() || tone.moving() || bass.moving() || mid.moving() || treble.moving() || contour.moving();
    }

    void applyTargets() noexcept
    {
        level.target = gainFor (target.levelDb);
        gain.target = std::clamp (target.gain, 0.0, 1.0);
        tone.target = std::clamp (target.tone, 0.0, 1.0);
        bass.target = std::clamp (target.bass, 0.0, 1.0);
        mid.target = std::clamp (target.mid, 0.0, 1.0);
        treble.target = std::clamp (target.treble, 0.0, 1.0);
        contour.target = std::clamp (target.contour, 0.0, 1.0);
        if (target.clip != applied.clip)
            applyKnobs();
    }

    void applyKnobs() noexcept
    {
        applied = target;
        applied.gain = gain.current; applied.tone = tone.current; applied.bass = bass.current;
        applied.mid = mid.current; applied.treble = treble.current; applied.contour = contour.current;
        design.set (fast, fastWiring, applied);
        fast.update();
        if (engine != nullptr)
            engine->setKnobs (applied, fast);
        knobsMoved = true;
        for (auto& ch : channels)
            ch.resting = false;
    }

    /** A level match in progress on the reference circuit, run a few cycles per block so that a
        design that needs many settling cycles doesn't load one block with all of them. */
    struct Measurement
    {
        bool active = false;
        int step = 0, total = 0, perCycle = 1;
        double drive = 1.0, in = 0.0, out = 0.0, sum = 0.0, gain = 1.0;
        bool second = false;   // a real-gain design's: at Drive, after the first at 0 dB
        double unity = 1.0;    // ... which measured this
        Pedal::LoudnessWeighting weighting { referenceRate };
    };

    void startMeasurement (const Knobs& k) noexcept
    {
        Knobs m = k;
        m.tone = m.bass = m.mid = m.treble = m.contour = Pedal::matchedTone;
        design.set (reference, referenceWiring, m);
        reference.update();
        reference.reset (referenceState);
        auto& r = measurement;
        r.active = true;
        if (design.guitarMatch)
        {
            r.perCycle = Pedal::GuitarReference::period;
            r.total = (design.settleCycles > 0 ? 4 : 2) * r.perCycle;
            r.weighting = Pedal::LoudnessWeighting (referenceRate);
        }
        else
        {
            r.perCycle = std::max (8, (int) std::lround (referenceRate / referenceHz));
            r.total = (design.settleCycles + 4) * r.perCycle;
        }
        r.step = 0;
        r.drive = gainFor (k.driveDb) * Pedal::voltsAtFullScale;
        r.in = r.out = r.sum = 0.0;
    }

    /** Runs up to maxSteps of the measurement; true when it has finished (its gain is set). */
    bool advanceMeasurement (int maxSteps) noexcept
    {
        auto& r = measurement;
        const int measureFrom = r.total - (design.guitarMatch ? 1 : 2) * r.perCycle;
        double y = 0.0;
        for (int n = 0; n < maxSteps && r.step < r.total; ++n, ++r.step)
        {
            const int at = r.step % r.perCycle;
            const double x = design.guitarMatch ? Pedal::guitar.samples[(size_t) at]
                                                : referenceAmplitude * std::sin (2.0 * pi * (double) at / (double) r.perCycle);
            reference.step (referenceState, std::clamp (r.drive * x, -Pedal::inputLimit, Pedal::inputLimit), &y);
            y /= Pedal::voltsAtFullScale;
            if (design.guitarMatch)
                y = r.weighting.process (y);
            if (r.step >= measureFrom)
            {
                r.in += x * x;
                r.out += y * y;
                r.sum += y;
            }
        }
        if (r.step < r.total)
            return false;
        if (design.guitarMatch)
        {
            r.gain = std::sqrt (r.out / Pedal::guitar.power);
            r.active = false;
            return true;
        }
        // Without the DC a settling bias leaves
        const double out = r.out - r.sum * r.sum / (2.0 * r.perCycle);
        r.gain = std::sqrt (std::max (out, 0.0) / std::max (r.in, 1e-30));
        r.active = false;
        return true;
    }

    /** A level match measured: Drive goes where it was measured, and the level with it. Never Drive
        ahead of its match, which would be as loud as Drive is far for the blocks a match takes. */
    void setLevelMatch (double match) noexcept
    {
        levelMatch.target = std::log (std::max (match, 1e-9));
        drive.target = std::log (gainFor (matched.driveDb));
        if (appear.target < 1.0)   // the first since a reset, from silence
        {
            appear.target = 1.0;
            drive.snap();
            levelMatch.snap();
        }
        updateScales();
    }

    void updateScales() noexcept
    {
        inputScale = std::exp (drive.current) * Pedal::voltsAtFullScale;
        outputScale = std::exp (levelMatch.current) / Pedal::voltsAtFullScale;
    }

    /** Starts a level match when Drive, Gain or a switch has moved since the last, and runs the one
        in progress for up to maxSteps reference samples. One finishing before the controls move on
        is followed by another.

        A real-gain design's match is the gain at Drive 0 dB over the gain at Drive, both at the
        knobs: two measurements, the second in the blocks after the first (none at 0 dB). */
    void updateLevelMatch (int maxSteps) noexcept
    {
        if (! measurement.active)
        {
            if (matchedOnce && ! moved (matched.driveDb, target.driveDb) && ! moved (matched.gain, target.gain)
                && matched.clip == target.clip)
                return;
            matched = target;
            matchedOnce = true;
            measurement.second = false;
            if (design.realGain && ! moved (target.driveDb, 0.0))
            {
                setLevelMatch (1.0);
                return;
            }
            Knobs first = target;
            if (design.realGain)
                first.driveDb = 0.0;
            startMeasurement (first);
        }
        while (advanceMeasurement (maxSteps))
        {
            if (! design.realGain)
            {
                setLevelMatch (Pedal::levelMatchFor (measurement.gain));
                return;
            }
            if (! measurement.second)
            {
                const double unity = measurement.gain;
                startMeasurement (matched);
                measurement.second = true;
                measurement.unity = unity;
                if (maxSteps != std::numeric_limits<int>::max())
                    return;
                continue;
            }
            // Pedal::levelMatchFor() bounds it; a circuit turned all the way down has neither
            const double tiny = 1e-6;
            setLevelMatch (measurement.unity < tiny || measurement.gain < tiny
                               ? 1.0 : Pedal::levelMatchFor (measurement.gain / measurement.unity));
            return;
        }
    }

    const Design& design;
    std::unique_ptr<Engine> engine;   // the design's faster way to run, if it has one
    Circuit fast, reference;
    Wiring fastWiring, referenceWiring;
    Circuit::State referenceState;
    std::vector<Channel> channels;
    Knobs target, applied, matched;
    bool matchedOnce = false;
    Measurement measurement;
    int countdown = 0;
    double sampleRate = 48000.0, smoothing = 0.01;
    Smoothed gain, tone, bass, mid, treble, contour, level;
    Smoothed drive, levelMatch;   // natural logs, so as one rises the other falls as much, all the way
    Smoothed appear;              // 0 until there's a level match, then 1
    double inputScale = 1.0, outputScale = 1.0;
};
} // namespace Pedals
} // namespace SaturationDsp
