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
#include <cassert>
#include <cmath>
#include <utility>
#include <vector>
#include "El34Law.h"
#include "SaturationCircuit.h"

//==============================================================================
/**
    A circuit solver for the amp models: nodal analysis with trapezoidal companion models and the
    tubes solved by Newton, as SaturationCircuit, with what a whole amp needs besides: several
    inputs that move every sample (the signal, the supplies, another stage's voltages), pentodes,
    transformer windings, and an iron core.

        v  = P s + Q u + K f(v)     the devices' control voltages
        s' = A s + B u + C f(v)     capacitor and inductor history
        y  = D s + E u + F f(v)     the outputs

    A Netlist describes the circuit; a Solver, its sizes fixed at compile time, runs it. Changing a
    resistor and calling Solver::build() again allocates nothing.

    The tubes' laws are functions of one variable (after Dempwolf, Holters and Zoelzer, DAFx 2011),
    so each is read from a table by cubic interpolation, whose slope Newton uses as it is.
*/
namespace ComboCircuit
{
//==============================================================================
/** A function on an interval, from its values and slopes at even steps (cubic Hermite). */
class Table
{
public:
    template <typename Function>   // x -> { value, slope }
    Table (double from, double to, int cells, Function&& f) : low (from), high (to), scale (cells / (to - from))
    {
        points.reserve ((size_t) cells + 2);
        for (int i = 0; i <= cells + 1; ++i)
        {
            const auto [v, d] = f (from + i / scale);
            points.push_back ({ v, d / scale });
        }
    }

    /** Within [low, high]. */
    double operator() (double x, double& slope) const noexcept
    {
        const double at = (std::clamp (x, low, high) - low) * scale;
        const auto cell = (size_t) at;
        const double t = at - (double) cell;
        const auto& a = points[cell];
        const auto& b = points[cell + 1];
        const double rise = b.value - a.value;
        const double c2 = 3.0 * rise - 2.0 * a.slope - b.slope, c3 = a.slope + b.slope - 2.0 * rise;
        slope = (a.slope + t * (2.0 * c2 + 3.0 * t * c3)) * scale;
        return a.value + t * (a.slope + t * (c2 + t * c3));
    }

    const double low, high;

private:
    struct Point { double value, slope; };
    double scale;
    std::vector<Point> points;
};

/** g (ln (1 + exp (c x)) / c)^exponent: a tube's current against its effective voltage. */
class PowerLaw
{
public:
    PowerLaw (double g, double exponent, double c, double highest)
        : gain (g), power (exponent), sharpness (c),
          table (-30.0 / c, highest, (int) std::ceil ((highest + 30.0 / c) * c * 12.0), [this] (double x) { return exact (x); })
    {
    }

    double operator() (double x, double& slope) const noexcept
    {
        if (x <= table.low)
        {
            slope = 0.0;
            return 0.0;
        }
        if (x < table.high)
            return table (x, slope);
        const auto [value, d] = exact (x);
        slope = d;
        return value;
    }

    std::pair<double, double> exact (double x) const noexcept
    {
        const double cx = sharpness * x;
        const double e = cx > 30.0 ? 0.0 : std::exp (cx);
        const double soft = (cx > 30.0 ? cx : std::log1p (e)) / sharpness;
        const double p = gain * std::pow (soft, power - 1.0);
        return { p * soft, power * p * (cx > 30.0 ? 1.0 : e / (1.0 + e)) };
    }

private:
    double gain, power, sharpness;
    Table table;
};

//==============================================================================
/** A triode: the cathode's current from (vgk + vpk / mu), the grid's from vgk; the plate has the
    rest (SaturationCircuit::TriodeModel's law). */
struct Triode
{
    explicit Triode (const SaturationCircuit::TriodeModel& m)
        : mu (m.mu), cathode (m.perveance, m.exponent, m.smoothing, 40.0), grid (m.gridPerveance, m.gridExponent, m.gridSmoothing, 40.0) {}

    double mu;
    PowerLaw cathode, grid;
};

struct PentodeModel
{
    double perveance, screenMu, plateMu, smoothing, exponent;   // the cathode's current, from vgk + vsk / screenMu + vpk / plateMu
    double plateShare;                                          // the plate's part of it, above the knee
    double kneeVolts, kneeOhms, kneeSharpness;                  // the knee, at kneeVolts + kneeOhms Ik
    double screenShare;                                         // the screen's part, with the plate at 0 V
    double gridPerveance, gridExponent, gridSmoothing;
};

/** A pentode or beam tube. Above the knee the plate takes a fixed share of the cathode's current
    and the screen the rest; below it the plate's falls to nothing and the screen's rises. */
struct Pentode
{
    explicit Pentode (const PentodeModel& model)
        : m (model), cathode (m.perveance, m.exponent, m.smoothing, 120.0), grid (m.gridPerveance, m.gridExponent, m.gridSmoothing, 60.0),
          knee (0.0, 1.0, 1024, [n = m.kneeSharpness] (double w)
          {
              // S = z / (1 + z^n)^(1/n), against w = z / (1 + z)
              w = std::clamp (w, 0.0, 1.0);
              const double sum = std::pow (1.0 - w, n) + std::pow (w, n), root = std::pow (sum, -1.0 / n);
              return std::pair { w * root, root - w * root / sum * (std::pow (w, n - 1.0) - std::pow (1.0 - w, n - 1.0)) };
          }) {}

    /** v: grid, screen and plate to cathode. f: grid, screen and plate currents, df their slopes (3 x 3). */
    void evaluate (const double* v, double tubes, double* f, double* df) const noexcept
    {
        double g = 0.0, gridSlope = 0.0;
        const double ik = tubes * cathode (v[0] + v[1] / m.screenMu + v[2] / m.plateMu, g);
        g *= tubes;
        const double dk[3] { g, g / m.screenMu, g / m.plateMu };

        const double inverse = 1.0 / (m.kneeVolts + m.kneeOhms * ik / tubes), z = v[2] * inverse;
        double s, slope;
        if (z >= 0.0)
        {
            const double u = 1.0 / (1.0 + z);
            s = knee (z * u, slope);
            slope *= u * u;
        }
        else   // no current back from the plate, but a slope that leads Newton out
        {
            const double u = 1.0 / (1.0 - 50.0 * z);
            s = z * u;
            slope = u * u;
        }

        const double screenSpan = 1.0 - m.plateShare - m.screenShare;
        const double screen = m.screenShare + screenSpan * s;
        f[0] = tubes * grid (v[0], gridSlope);
        f[1] = ik * screen;
        f[2] = m.plateShare * ik * s;
        df[0] = tubes * gridSlope + 1e-12;
        df[1] = df[2] = 0.0;
        for (int c = 0; c < 3; ++c)
        {
            const double ds = slope * ((c == 2 ? inverse : 0.0) - z * m.kneeOhms * inverse * dk[c] / tubes);
            df[3 + c] = dk[c] * screen + ik * screenSpan * ds;
            df[6 + c] = m.plateShare * (dk[c] * s + ik * ds);
        }
    }

    PentodeModel m;
    PowerLaw cathode, grid;
    Table knee;
};

//==============================================================================
class Netlist
{
public:
    static constexpr int ground = 0;

    int node() { return ++nodeCount; }
    int resistor (int a, int b, double ohms)
    {
        resistors.push_back ({ a, b, ohms });
        return (int) resistors.size() - 1;
    }
    void setResistance (int index, double ohms) noexcept { resistors[(size_t) index].ohms = std::max (ohms, 0.1); }

    int capacitor (int a, int b, double farads) { return reactance ({ a, b, farads, false }); }
    int inductor (int a, int b, double henries) { return reactance ({ a, b, henries, true }); }
    /** A capacitor's farads or an inductor's henries, by the index it was added with. */
    void setReactance (int index, double value) noexcept { reactances[(size_t) index].value = value; }

    /** A voltage from ground to a new node, set every sample. Returns the node; the inputs are in the order added. */
    int input()
    {
        inputs.push_back (node());
        return nodeCount;
    }

    /** One winding (a to b) of an ideal transformer, against another from s to ground: turns to one. */
    void winding (int a, int b, int s, double turns) { windings.push_back ({ a, b, s, turns }); }

    void triode (int plate, int grid, int cathode, const Triode& t, double tubes = 1.0)
    {
        Device d;
        d.kind = Device::triode;
        d.tubes = tubes;
        d.triodeLaw = &t;
        add (d, { { grid, cathode }, { plate, cathode } }, { { grid, cathode }, { plate, cathode } });
    }

    /** A triode whose grid is never driven positive, and so takes no current: one control rather than two, the
        voltage that its cathode's current goes by. */
    void triodeWithoutGridCurrent (int plate, int grid, int cathode, const Triode& t, double tubes = 1.0)
    {
        Device d;
        d.kind = Device::cathodeOnly;
        d.tubes = tubes;
        d.gridLaw = &t.cathode;
        const int control = (int) controls.size();
        add (d, { { grid, cathode } }, { { plate, cathode } });
        alsoControls.push_back ({ control, plate, cathode, 1.0 / t.mu });
    }

    /** A grid alone, its tube in another circuit: only its current. */
    void grid (int grid, int cathode, const PowerLaw& law, double tubes = 1.0)
    {
        Device d;
        d.kind = Device::grid;
        d.tubes = tubes;
        d.gridLaw = &law;
        add (d, { { grid, cathode } }, { { grid, cathode } });
    }

    void pentode (int plate, int screen, int grid, int cathode, const Pentode& p, double tubes)
    {
        Device d;
        d.kind = Device::pentode;
        d.tubes = tubes;
        d.pentodeLaw = &p;
        add (d, { { grid, cathode }, { screen, cathode }, { plate, cathode } }, { { grid, cathode }, { screen, cathode }, { plate, cathode } });
    }

    /** EL34s side by side, their cathodes at ground: AmpCircuit's law. */
    void el34 (int plate, int screen, int grid, double tubes)
    {
        Device d;
        d.kind = Device::el34s;
        d.tubes = tubes;
        d.el34Law = &AmpCircuit::El34::Tables::get();
        add (d, { { grid, ground }, { screen, ground }, { plate, ground } }, { { grid, ground }, { screen, ground }, { plate, ground } });
    }

    /** Two silicon diodes side by side, one each way round, of the small signal kind (1N914). */
    void diodePair (int a, int b)
    {
        Device d;
        d.kind = Device::diodes;
        add (d, { { a, b } }, { { a, b } });
    }

    /** A conductance set while running (Solver::setConductance()): a photocell. */
    void conductance (int a, int b)
    {
        Device d;
        d.kind = Device::conductance;
        add (d, { { a, b } }, { { a, b } });
    }

    /** A transformer's iron, across a winding from s to ground: past the knee's flux (volt
        seconds) it takes a current rising as the flux's 9th power, kneeAmps at the knee. */
    void core (int s, double kneeFlux, double kneeAmps)
    {
        // The flux, the winding's voltage integrated: the voltage on 1 F charged by 1 A a volt,
        // over kneeFlux. The leak lets it go in seconds
        const int flux = node();
        transconductances.push_back ({ s, flux, 1.0 / kneeFlux });
        capacitor (flux, ground, 1.0);
        resistor (flux, ground, 2.0);
        Device d;
        d.kind = Device::core;
        d.tubes = kneeAmps;
        add (d, { { flux, ground } }, { { s, ground } });
    }

    int output (int n) { return output (n, ground); }
    int output (int a, int b)
    {
        outputs.push_back ({ a, b, -1 });
        return (int) outputs.size() - 1;
    }
    /** The current an input supplies to the circuit. */
    int inputCurrent (int inputIndex)
    {
        outputs.push_back ({ 0, 0, inputIndex });
        return (int) outputs.size() - 1;
    }

private:
    template <int, int, int, int> friend class Solver;

    struct Resistor { int a, b; double ohms; };
    struct Reactance { int a, b; double value; bool inductor; };
    int reactance (const Reactance& x)
    {
        reactances.push_back (x);
        return (int) reactances.size() - 1;
    }
    struct Winding { int a, b, s; double turns; };
    struct Transconductance { int from, to; double siemens; };   // volts at from, amps into to
    struct AlsoControl { int control, a, b; double share; };     // of this voltage too, in a control
    struct Output { int a, b, inputIndex; };
    using Pair = std::pair<int, int>;

    struct Device
    {
        enum Kind { triode, grid, pentode, conductance, core, diodes, cathodeOnly, el34s } kind = triode;
        double tubes = 1.0;
        const Triode* triodeLaw = nullptr;
        const PowerLaw* gridLaw = nullptr;     // or cathodeOnly's cathode's
        const Pentode* pentodeLaw = nullptr;
        const AmpCircuit::El34::Tables* el34Law = nullptr;
        int first = 0, size = 0;   // as many currents as controls

        void evaluate (const double* v, double* f, double* df) const noexcept
        {
            switch (kind)
            {
                case triode:
                {
                    double gridSlope, slope;
                    const double ig = triodeLaw->grid (v[0], gridSlope);
                    const double ik = triodeLaw->cathode (v[0] + v[1] / triodeLaw->mu, slope);
                    f[0] = tubes * ig;
                    f[1] = tubes * (ik - ig);
                    df[0] = tubes * gridSlope + 1e-12;
                    df[1] = 0.0;
                    df[2] = tubes * (slope - gridSlope);
                    df[3] = tubes * slope / triodeLaw->mu + 1e-12;
                    break;
                }
                case grid:
                case cathodeOnly:
                    f[0] = tubes * (*gridLaw) (v[0], df[0]);
                    df[0] = tubes * df[0] + 1e-12;
                    break;
                case pentode:
                    pentodeLaw->evaluate (v, tubes, f, df);
                    break;
                case el34s:
                {
                    const AmpCircuit::El34::Pair t (*el34Law, v[0], v[2], v[1]);
                    const double pairs = 0.5 * tubes;
                    f[0] = pairs * t.grid;
                    f[1] = pairs * t.screen;
                    f[2] = pairs * t.plate;
                    df[0] = pairs * t.gridByGrid;
                    df[1] = df[2] = 0.0;
                    df[3] = pairs * t.screenByGrid;
                    df[4] = pairs * t.screenByScreen;
                    df[5] = pairs * t.screenByPlate;
                    df[6] = pairs * t.plateByGrid;
                    df[7] = pairs * t.plateByScreen;
                    df[8] = pairs * t.plateByPlate;
                    break;
                }
                case conductance:
                    f[0] = tubes * v[0];
                    df[0] = tubes;
                    break;
                case core:
                {
                    const double x2 = v[0] * v[0], x8 = x2 * x2 * x2 * x2;
                    f[0] = tubes * x8 * v[0];
                    df[0] = 9.0 * tubes * x8;
                    break;
                }
                case diodes:
                {
                    // Straight on past a volt, amps up the curve
                    constexpr double leak = 2.5e-9, slopeVolts = 0.0453, most = 1.0;
                    const double x = std::clamp (v[0], -most, most);
                    const double up = std::exp (x / slopeVolts), down = 1.0 / up;
                    df[0] = leak / slopeVolts * (up + down);
                    f[0] = leak * (up - down) + df[0] * (v[0] - x);
                    break;
                }
            }
        }

        /** The most a control moves in one Newton step. */
        double largestStep (int control) const noexcept
        {
            return kind == core ? 0.25 : kind == diodes ? 0.2 : control > 0 || kind == conductance ? 400.0 : kind == pentode || kind == el34s ? 30.0 : 15.0;
        }

        /** A step this small leaves an error of about its square, microvolts at a grid: Newton stops. */
        double smallStep (int control) const noexcept { return kind == core || kind == diodes ? 1e-4 : control == 0 ? 1e-3 : 2e-2; }
    };

    void add (Device d, std::initializer_list<Pair> controlPairs, std::initializer_list<Pair> currentPairs)
    {
        d.first = (int) controls.size();
        d.size = (int) controlPairs.size();
        controls.insert (controls.end(), controlPairs);
        currents.insert (currents.end(), currentPairs);
        devices.push_back (d);
    }

    int nodeCount = 0;
    std::vector<Resistor> resistors;
    std::vector<Reactance> reactances;
    std::vector<Winding> windings;
    std::vector<Transconductance> transconductances;
    std::vector<int> inputs;
    std::vector<Device> devices;
    std::vector<Pair> controls, currents;
    std::vector<AlsoControl> alsoControls;
    std::vector<Output> outputs;
};

//==============================================================================
/** Runs a Netlist with this many states (capacitors and inductors), controls (a triode has 2, a
    pentode 3, the others 1), inputs and outputs. */
template <int NS, int NC, int NU, int NY>
class Solver
{
public:
    using Inputs = std::array<double, NU>;
    using Outputs = std::array<double, NY>;

    /** Takes the netlist and lays out for it. Allocates. */
    void prepare (Netlist list, double newSampleRate)
    {
        net = std::move (list);
        assert ((int) net.reactances.size() == NS && (int) net.controls.size() == NC);
        assert ((int) net.inputs.size() == NU && (int) net.outputs.size() == NY);
        sampleRate = newSampleRate;
        unknowns = net.nodeCount + NU + (int) net.windings.size();
        lu.assign ((size_t) (unknowns * unknowns), 0.0);
        pivot.assign ((size_t) unknowns, 0);
        column.assign ((size_t) unknowns, 0.0);
        for (size_t d = 0; d < net.devices.size(); ++d)
            for (int c = 0; c < net.devices[d].size; ++c)
            {
                const auto k = (size_t) (net.devices[d].first + c);
                largest[k] = net.devices[d].largestStep (c);
                turnsAtZero[k] = (net.devices[d].kind == Netlist::Device::pentode || net.devices[d].kind == Netlist::Device::el34s) && c == 2;
                perSmall[k] = 1.0 / net.devices[d].smallStep (c);
            }
        w.fill (0.0);
        previous.fill (0.0);
        f.fill (0.0);
        s.fill (0.0);
        build();
    }

    Netlist& netlist() noexcept { return net; }
    void setResistance (int index, double ohms) noexcept { net.setResistance (index, ohms); }
    /** Another capacitor or inductor in the place of one with nothing on it at rest. Call build() after. */
    void setReactance (int index, double value) noexcept { net.setReactance (index, value); }
    /** Another capacitor in the place of one that may be charged, which it takes on: without that, a small one in place of
        a large one would be at many times the voltage. Call build() after. */
    void changeCapacitor (int index, double farads) noexcept
    {
        const auto& x = net.reactances[(size_t) index];
        assert (! x.inductor);
        s[(size_t) index] *= farads / x.value;
        net.setReactance (index, farads);
    }
    /** Of the only conductance in the circuit. */
    void setConductance (double siemens) noexcept
    {
        for (auto& d : net.devices)
            if (d.kind == Netlist::Device::conductance)
                d.tubes = siemens;
    }

    /** Works the matrices out again, after a resistor changed: at once, or moving to them evenly
        over some samples, as a step in them is heard as a step in the sound. */
    void build (int overSamples = 0) noexcept
    {
        if (overSamples <= 0)
        {
            build (2.0 * sampleRate, running);
            gliding = 0;
            return;
        }
        build (2.0 * sampleRate, glideTo);
        const double share = 1.0 / overSamples;
        const auto part = [share] (auto& each, const auto& to, const auto& from)
        {
            for (size_t k = 0; k < each.size(); ++k)
                each[k] = share * (to[k] - from[k]);
        };
        part (glideStep.fromStates, glideTo.fromStates, running.fromStates);
        part (glideStep.fromInputs, glideTo.fromInputs, running.fromInputs);
        part (glideStep.fromCurrents, glideTo.fromCurrents, running.fromCurrents);
        gliding = overSamples;
    }

    /** Moves to the DC operating point with these inputs, from the last one found, or with the
        inputs brought up from nothing. */
    Outputs settle (const Inputs& u, bool fromNothing) noexcept
    {
        constexpr double nearlyDc = 1e-9;
        build (nearlyDc, atRest);
        Outputs y {};
        const int steps = fromNothing ? 50 : 1;
        std::array<double, NS> none {}, next {};
        for (int k = 1; k <= steps; ++k)
        {
            Inputs part = u;
            for (auto& x : part)
                x *= (double) k / steps;
            solve (atRest, none, part, next, y);
        }
        for (int k = 0; k < NS; ++k)
        {
            // From the DC solve a capacitor's voltage, an inductor's current; to running history
            const auto& x = net.reactances[(size_t) k];
            s[(size_t) k] = x.inductor ? 0.5 * next[(size_t) k]
                                       : 0.5 * next[(size_t) k] / companion (x, nearlyDc) * companion (x, 2.0 * sampleRate);
        }
        previous = w;
        factored = false;
        return y;
    }

    /** One sample. */
    void step (const Inputs& u, Outputs& y) noexcept
    {
        if (gliding > 0)
        {
            if (--gliding == 0)
            {
                running = glideTo;
            }
            else
            {
                const auto add = [] (auto& to, const auto& each)
                {
                    for (size_t k = 0; k < to.size(); ++k)
                        to[k] += each[k];
                };
                add (running.fromStates, glideStep.fromStates);
                add (running.fromInputs, glideStep.fromInputs);
                add (running.fromCurrents, glideStep.fromCurrents);
            }
        }
        for (int c = 0; c < NC; ++c)
        {
            const double now = w[(size_t) c];
            w[(size_t) c] = moved (c, now - previous[(size_t) c]);
            previous[(size_t) c] = now;
        }
        std::array<double, NS> next;
        solve (running, s, u, next, y);
        s = next;
    }

    /** The running state, to keep and return to. */
    struct State
    {
        std::array<double, NS> s;
        std::array<double, NC> w, previous, f;
    };
    State getState() const noexcept { return { s, w, previous, f }; }
    void setState (const State& st) noexcept { s = st.s; w = st.w; previous = st.previous; f = st.f; factored = false; }

    /** How small a step has to be to stop at, in smallStep()s. What's left of an answer's error is like a sound put into
        the circuit: with enough gain after it, it feeds itself, and the amp whistles with nothing played. */
    double tolerance = 1.0;

    /** Since prepare(), for tests: the most steps a sample took, and the samples left unsolved. */
    int worstIterations() const noexcept { return mostIterations; }
    int unsolvedSamples() const noexcept { return unsolved; }

private:
    static constexpr int stacked = NC + NS + NY, mostSteps = 100, carefulFrom = 6;

    struct Matrices
    {
        // By column: [P; A; D], [Q; B; E] and [K; C; F]
        std::array<double, (size_t) (stacked * NS)> fromStates {};
        std::array<double, (size_t) (stacked * NU)> fromInputs {};
        std::array<double, (size_t) (stacked * NC)> fromCurrents {};
    };

    static double companion (const Netlist::Reactance& x, double twoFs) noexcept
    {
        // At DC an inductor is 10 microohms, not nothing: next to that, the resistors would be lost in the rounding
        constexpr double most = 1e5;
        return x.inductor ? std::min (most, 1.0 / (twoFs * x.value)) : twoFs * x.value;
    }

    void build (double twoFs, Matrices& m) noexcept
    {
        const int n = unknowns;
        factored = false;
        auto& a = lu;
        std::fill (a.begin(), a.end(), 0.0);
        const auto at = [&] (int row, int col, double v)   // nodes from 1, ground 0
        {
            if (row > 0 && col > 0)
                a[(size_t) ((row - 1) * n + col - 1)] += v;
        };
        const auto stamp = [&] (int x, int y, double g) { at (x, x, g); at (y, y, g); at (x, y, -g); at (y, x, -g); };
        for (const auto& r : net.resistors)
            stamp (r.a, r.b, 1.0 / r.ohms);
        for (const auto& x : net.reactances)
            stamp (x.a, x.b, companion (x, twoFs));
        for (const auto& t : net.transconductances)
            at (t.to, t.from, -t.siemens);
        for (int k = 1; k <= net.nodeCount; ++k)
            at (k, k, 1e-12);
        int row = net.nodeCount;
        for (int node : net.inputs)
        {
            ++row;
            at (node, row, 1.0);
            at (row, node, 1.0);
        }
        for (const auto& t : net.windings)
        {
            ++row;   // its current, a to b
            at (row, t.a, 1.0);
            at (row, t.b, -1.0);
            at (row, t.s, -t.turns);
            at (t.a, row, 1.0);
            at (t.b, row, -1.0);
            at (t.s, row, -t.turns);
        }
        [[maybe_unused]] const bool solvable = SaturationCircuit::Dense::decompose (a, pivot, n);
        assert (solvable);

        const auto reduce = [&] (double* dest)
        {
            SaturationCircuit::Dense::solve (a, pivot, n, column.data());
            const auto v = [&] (int node) { return node > 0 ? column[(size_t) (node - 1)] : 0.0; };
            for (int c = 0; c < NC; ++c)
                dest[c] = v (net.controls[(size_t) c].first) - v (net.controls[(size_t) c].second);
            for (const auto& also : net.alsoControls)
                dest[also.control] += also.share * (v (also.a) - v (also.b));
            for (int k = 0; k < NS; ++k)
            {
                const auto& x = net.reactances[(size_t) k];
                dest[NC + k] = 2.0 * companion (x, twoFs) * (v (x.a) - v (x.b));
            }
            for (int k = 0; k < NY; ++k)
            {
                const auto& o = net.outputs[(size_t) k];
                dest[NC + NS + k] = o.inputIndex >= 0 ? -column[(size_t) (net.nodeCount + o.inputIndex)] : v (o.a) - v (o.b);
            }
        };
        const auto inject = [&] (int from, int to, double amps)   // a current out of one node, into another
        {
            std::fill (column.begin(), column.end(), 0.0);
            if (from > 0) column[(size_t) (from - 1)] -= amps;
            if (to > 0) column[(size_t) (to - 1)] += amps;
        };

        for (int k = 0; k < NS; ++k)
        {
            const auto& x = net.reactances[(size_t) k];
            if (x.inductor) inject (x.a, x.b, 1.0); else inject (x.b, x.a, 1.0);
            double* dest = m.fromStates.data() + k * stacked;
            reduce (dest);
            dest[NC + k] += x.inductor ? 1.0 : -1.0;
        }
        for (int k = 0; k < NU; ++k)
        {
            std::fill (column.begin(), column.end(), 0.0);
            column[(size_t) (net.nodeCount + k)] = 1.0;
            reduce (m.fromInputs.data() + k * stacked);
        }
        for (int k = 0; k < NC; ++k)
        {
            inject (net.currents[(size_t) k].first, net.currents[(size_t) k].second, 1.0);
            reduce (m.fromCurrents.data() + k * stacked);
        }
    }

    /** Adds a matrix's product with x to the sums, from one row to another: sixteen rows at a time, each block's
        sums kept in registers across the columns, rather than read and written again for each. */
    template <int stride, int columns, int from, int to>
    static void addProduct (double* __restrict sums, const double* __restrict matrix, const double* __restrict x) noexcept
    {
        constexpr int left = to - from, block = left >= 16 ? 16 : left >= 8 ? 8 : left >= 4 ? 4 : left >= 2 ? 2 : 1;
        double part[block];
        for (int r = 0; r < block; ++r)
            part[r] = sums[from + r];
        for (int c = 0; c < columns; ++c)
        {
            const double* const column = matrix + c * stride + from;
            const double by = x[c];
            for (int r = 0; r < block; ++r)
                part[r] += column[r] * by;
        }
        for (int r = 0; r < block; ++r)
            sums[from + r] = part[r];
        if constexpr (left > block)
            addProduct<stride, columns, from + block, to> (sums, matrix, x);
    }

    void solve (const Matrices& m, const std::array<double, NS>& history, const Inputs& u,
                std::array<double, NS>& next, Outputs& y) noexcept
    {
        std::array<double, stacked> z {};
        addProduct<stacked, NS, 0, stacked> (z.data(), m.fromStates.data(), history.data());
        addProduct<stacked, NU, 0, stacked> (z.data(), m.fromInputs.data(), u.data());

        const double* K = m.fromCurrents.data();
        std::array<double, 3 * NC> slopes;
        bool solved = false;
        double before = 0.0, baseLength = 0.0, length = 0.0;
        std::array<double, NC> base {}, direction {};
        int iteration = 0;
        for (; iteration < mostSteps && ! solved; ++iteration)
        {
            // r = v - p - K f(v)
            std::array<double, NC> res, amps;
            for (int c = 0; c < NC; ++c)
                res[(size_t) c] = w[(size_t) c] - z[(size_t) c];
            for (const auto& d : net.devices)
            {
                double df[9];
                d.evaluate (w.data() + d.first, f.data() + d.first, df);
                for (int j = 0; j < d.size; ++j)
                {
                    amps[(size_t) (d.first + j)] = -f[(size_t) (d.first + j)];
                    for (int c = 0; c < d.size; ++c)
                        slopes[(size_t) (3 * (d.first + c) + j)] = df[j * d.size + c];
                }
            }
            addProduct<stacked, NC, 0, NC> (res.data(), K, amps.data());

            // Many steps in, it's going to and fro across a corner: from here a step is halved
            // unless the next one, by the same Jacobian, would be shorter (Deuflhard's test)
            const bool careful = iteration >= carefulFrom;
            if (careful)
            {
                if (iteration > carefulFrom && length > 1e-3)
                {
                    auto following = res;
                    factors.solve (following);
                    if (! (lengthOf (following) < (1.0 - 0.25 * length) * baseLength))
                    {
                        length *= 0.5;
                        for (int c = 0; c < NC; ++c)
                            w[(size_t) c] = base[(size_t) c] - length * direction[(size_t) c];
                        continue;
                    }
                }
                factored = false;
            }

            // Its Jacobian, I - K df. The last one's factors do, from earlier samples too, for as
            // long as each step is much shorter than the one before
            const bool fresh = ! factored;
            if (! factored)
            {
                for (const auto& d : net.devices)
                    for (int c = 0; c < d.size; ++c)
                    {
                        double* col = factors.m.data() + (d.first + c) * NC;
                        for (int r = 0; r < NC; ++r)
                            col[r] = 0.0;
                        for (int j = 0; j < d.size; ++j)
                        {
                            const double g = slopes[(size_t) (3 * (d.first + c) + j)];
                            if (g == 0.0)
                                continue;
                            const double* k = K + (d.first + j) * stacked;
                            for (int r = 0; r < NC; ++r)
                                col[r] -= k[r] * g;
                        }
                        col[d.first + c] += 1.0;
                    }
                if (! factors.decompose())
                    break;
                factored = true;
            }
            factors.solve (res);

            double furthest = 0.0, sum = 0.0;   // in steps small enough to stop at
            for (int c = 0; c < NC; ++c)
            {
                const double step = std::abs (res[(size_t) c]) * perSmall[(size_t) c];
                furthest = std::max (furthest, step);
                sum += step;
            }
            if (! std::isfinite (sum))   // furthest passes over what isn't a number
                break;
            solved = furthest < tolerance * (fresh ? 1.0 : 0.1);
            if (! solved && (furthest > 1000.0 || iteration >= 4 || (iteration > 0 && furthest > 0.1 * before)))
                factored = false;
            before = furthest;
            if (solved)   // the last step, the currents by the tangent
                for (const auto& d : net.devices)
                    for (int c = 0; c < d.size; ++c)
                        for (int j = 0; j < d.size; ++j)
                            f[(size_t) (d.first + j)] -= slopes[(size_t) (3 * (d.first + c) + j)] * res[(size_t) (d.first + c)];

            if (careful && ! solved)
            {
                // All of the step by one factor, so that it still points downhill
                length = 1.0;
                for (int c = 0; c < NC; ++c)
                    length = std::min (length, largest[(size_t) c] / std::max (std::abs (res[(size_t) c]), 1e-9));
                base = w;
                direction = res;
                baseLength = lengthOf (res);
                for (int c = 0; c < NC; ++c)
                    w[(size_t) c] -= length * res[(size_t) c];
            }
            else
            {
                for (int c = 0; c < NC; ++c)
                    w[(size_t) c] = moved (c, -res[(size_t) c]);
            }
        }
        if (! solved)
        {
            ++unsolved;
            factored = false;
        }
        mostIterations = std::max (mostIterations, iteration);

        addProduct<stacked, NC, NC, stacked> (z.data(), K, f.data());
        for (int k = 0; k < NS; ++k)
            next[(size_t) k] = z[(size_t) (NC + k)];
        for (int k = 0; k < NY; ++k)
            y[(size_t) k] = z[(size_t) (NC + NS + k)];
    }

    /** A control after a step, no longer than its longest, and, at a pentode's plate, not across 0 V:
        its current, flat on both sides, turns there, and a step from one side overshoots on the other. */
    double moved (int control, double by) const noexcept
    {
        const double from = w[(size_t) control], limit = largest[(size_t) control];
        const double to = from + std::clamp (by, -limit, limit);
        return turnsAtZero[(size_t) control] && from * to < 0.0 ? 0.0 : to;
    }

    /** A step's, in largest steps. */
    double lengthOf (const std::array<double, NC>& step) const noexcept
    {
        double sum = 0.0;
        for (int c = 0; c < NC; ++c)
        {
            const double e = step[(size_t) c] / largest[(size_t) c];
            sum += e * e;
        }
        return std::sqrt (sum);
    }

    /** A matrix, by column, and in its place its inverse (Gauss and Jordan's elimination, with partial pivoting).
        That takes twice the sums of LU factors, but each solution is then a product, in which nothing waits for
        the unknown before it. Every loop is a whole column, so that it compiles to vector instructions with no
        remainder worked out as it runs. */
    struct Factors
    {
        std::array<double, NC * NC> m;

        /** Turns m into its inverse. False if it has none. */
        bool decompose() noexcept
        {
            std::array<int, NC> swaps;
            for (int k = 0; k < NC; ++k)
            {
                double* const pivotColumn = m.data() + k * NC;
                int best = k;
                for (int i = k + 1; i < NC; ++i)
                    if (std::abs (pivotColumn[i]) > std::abs (pivotColumn[best]))
                        best = i;
                if (! (std::abs (pivotColumn[best]) > 1e-300))   // a NaN too
                    return false;
                swaps[(size_t) k] = best;
                if (best != k)
                    for (int c = 0; c < NC; ++c)
                        std::swap (m[(size_t) (c * NC + k)], m[(size_t) (c * NC + best)]);

                const double inverse = 1.0 / pivotColumn[k];
                double share[NC];
                for (int i = 0; i < NC; ++i)
                    share[i] = -pivotColumn[i] * inverse;
                share[k] = inverse;
                for (int i = 0; i < NC; ++i)
                    pivotColumn[i] = 0.0;
                pivotColumn[k] = 1.0;
                for (int c = 0; c < NC; ++c)
                {
                    double* const col = m.data() + c * NC;
                    const double top = col[k];
                    col[k] = 0.0;
                    for (int i = 0; i < NC; ++i)
                        col[i] += share[i] * top;
                }
            }
            for (int k = NC - 1; k >= 0; --k)   // rows swapped before are columns swapped after
                if (swaps[(size_t) k] != k)
                    for (int i = 0; i < NC; ++i)
                        std::swap (m[(size_t) (k * NC + i)], m[(size_t) (swaps[(size_t) k] * NC + i)]);
            return true;
        }

        void solve (std::array<double, NC>& r) const noexcept
        {
            const auto right = r;
            r.fill (0.0);
            addProduct<NC, NC, 0, NC> (r.data(), m.data(), right.data());
        }
    };

    Netlist net;
    double sampleRate = 48000.0;
    int unknowns = 0, mostIterations = 0, unsolved = 0;
    Matrices running, atRest, glideTo, glideStep;
    int gliding = 0;
    Factors factors;
    bool factored = false;
    std::array<double, NS> s {};
    std::array<double, NC> w {}, previous {}, f {}, largest {}, perSmall {};
    std::array<bool, NC> turnsAtZero {};
    std::vector<double> lu, column;
    std::vector<int> pivot;
};
} // namespace ComboCircuit
