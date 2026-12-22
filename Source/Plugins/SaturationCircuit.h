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
#include <complex>
#include <cstdint>
#include <vector>

// Full unrolling of the fixed-size solver's loops, where the compiler takes the hint
#if defined (__clang__)
 #define SATURATION_CIRCUIT_UNROLL _Pragma ("clang loop unroll(full)")
#else
 #define SATURATION_CIRCUIT_UNROLL
#endif

//==============================================================================
/**
    A general circuit solver for the Saturation node's pedal models: nodal analysis with
    trapezoidal companion models and the nonlinear parts solved by Newton (the DK method).

    Build a netlist (resistors, capacitors, inductors, an input source and DC supplies, ideal
    op-amps, op-amps that clip at their swing, diode pairs, bipolar transistors, JFETs, triodes), then
    finish() it at a sample rate. The linear part is reduced to small matrices:

        v  = P s + Q u + K i     the nonlinear parts' control voltages
        s' = A s + B u + C i     capacitor and inductor history
        y  = D s + E u + F i     the outputs

    where u holds the input and the supplies and i the nonlinear parts' currents (or, for a
    clipping op-amp, its output voltage). Each sample solves v = P s + Q u + K f(v) by Newton. The
    parts are split into groups that don't depend on each other's currents (an op-amp's output
    isolates what follows it), solved in order, so most solves are one-dimensional.

    Resistances can change (pots): setResistance() marks the matrices stale and update() rebuilds
    them. The rebuild allocates nothing; call it at a control rate while a knob moves.

    A circuit with one nonlinear part can also run as a Circuit::Fixed, its sizes fixed at compile
    time: the same equations, several times cheaper per sample. A pedal split into such stages,
    where an op-amp's output isolates what follows it, runs much faster than as one circuit.

    Circuits with transistors or triodes need a DC operating point: finish() finds it (Newton on the
    circuit with capacitors open, the supplies ramped up), and reset() starts from it. A circuit
    whose knobs move its bias calls trackOperatingPoint(), and update() then finds it again; states
    already running drift to it as the circuit would.
*/
namespace SaturationCircuit
{
constexpr double thermalVoltage = 0.02585;

/** Newton stops at a junction step this small (volts), taking the step and the current from the
    tangent: what is left is about step^2 / nVt, under 1 uV. Where an op-amp shares the group, its
    feedback makes the answer more sensitive, and the junctions are held to closeJunctionStep. */
constexpr double junctionStep = 1e-4, closeJunctionStep = 1e-6;

struct DiodeModel
{
    double saturationCurrent = 2.52e-9;
    double emission = 1.752;
    double seriesOhms = 0.0;   // bulk and contact resistance, per diode
};

/** Ebers-Moll transport model. Germanium parts have a large saturation current (leakage). */
struct TransistorModel
{
    double saturationCurrent = 1e-14;
    double forwardBeta = 100.0;
    double reverseBeta = 2.0;
    double emission = 1.0;
    bool pnp = false;
};

/** A JFET: the square law (Shichman-Hodges) in the channel, symmetric in drain and source, and
    the gate's junctions to each as diodes. threshold is the pinch-off voltage (negative for an
    n-channel part); Idss = beta threshold^2. */
struct JfetModel
{
    double beta = 1e-3;          // A/V^2
    double threshold = -1.5;     // V
    double lambda = 0.0;         // channel-length modulation, 1/V
    double gateSaturationCurrent = 1e-14;
    double gateEmission = 1.0;
    bool pChannel = false;
};

/** A triode, after Dempwolf, Holters and Zoelzer (DAFx 2011), "A physically-motivated triode model
    for circuit simulations": the cathode's and the grid's currents are smooth power laws, cut off
    gradually, of the grid's and the plate's voltages. The defaults are their measured 12AX7. */
struct TriodeModel
{
    double perveance = 2.242e-3, mu = 103.2, exponent = 1.26, smoothing = 3.40;            // cathode current
    double gridPerveance = 6.177e-4, gridExponent = 1.314, gridSmoothing = 9.901;          // grid current
};

//==============================================================================
/** Dense linear algebra on row-major std::vector storage, sized before use. */
namespace Dense
{
    /** LU with partial pivoting, in place; false if singular. */
    inline bool decompose (std::vector<double>& a, std::vector<int>& pivot, int n) noexcept
    {
        for (int k = 0; k < n; ++k)
        {
            int best = k;
            double biggest = std::abs (a[(size_t) (k * n + k)]);
            for (int r = k + 1; r < n; ++r)
            {
                const double v = std::abs (a[(size_t) (r * n + k)]);
                if (v > biggest) { biggest = v; best = r; }
            }
            if (! (biggest > 1e-300))    // a NaN too
                return false;
            pivot[(size_t) k] = best;
            if (best != k)
                for (int c = 0; c < n; ++c)
                    std::swap (a[(size_t) (k * n + c)], a[(size_t) (best * n + c)]);
            const double inv = 1.0 / a[(size_t) (k * n + k)];
            for (int r = k + 1; r < n; ++r)
            {
                const double f = (a[(size_t) (r * n + k)] *= inv);
                if (f != 0.0)
                    for (int c = k + 1; c < n; ++c)
                        a[(size_t) (r * n + c)] -= f * a[(size_t) (k * n + c)];
            }
        }
        return true;
    }

    /** Solves in place for one right-hand side x (length n). */
    inline void solve (const std::vector<double>& lu, const std::vector<int>& pivot, int n, double* x) noexcept
    {
        for (int k = 0; k < n; ++k)
            if (pivot[(size_t) k] != k)
                std::swap (x[k], x[pivot[(size_t) k]]);
        for (int r = 1; r < n; ++r)
        {
            double sum = x[r];
            for (int c = 0; c < r; ++c)
                sum -= lu[(size_t) (r * n + c)] * x[c];
            x[r] = sum;
        }
        for (int r = n - 1; r >= 0; --r)
        {
            double sum = x[r];
            for (int c = r + 1; c < n; ++c)
                sum -= lu[(size_t) (r * n + c)] * x[c];
            x[r] = sum / lu[(size_t) (r * n + r)];
        }
    }
}

//==============================================================================
class Circuit
{
public:
    static constexpr int ground = 0;

    //==========================================================================
    // Building

    int node() { return ++nodeCount; }

    /** Returns the resistor's index, for setResistance(). */
    int resistor (int a, int b, double ohms)
    {
        resistors.push_back ({ a, b, ohms });
        return (int) resistors.size() - 1;
    }

    void capacitor (int a, int b, double farads) { reactances.push_back ({ a, b, farads, false }); }
    void inductor (int a, int b, double henries) { reactances.push_back ({ a, b, henries, true }); }

    /** The audio input: a voltage source from ground to the node. One per circuit. */
    void input (int n) { sources.insert (sources.begin(), { n, 0.0 }); hasInput = true; }

    /** A DC supply from ground to the node. */
    void supply (int n, double volts) { sources.push_back ({ n, volts }); }

    /** An ideal op-amp: infinite gain and bandwidth, never clips. */
    void opAmp (int plus, int minus, int out) { idealOpAmps.push_back ({ plus, minus, out }); }

    /** An op-amp that clips: its output is centre + swing tanh (gain (v+ - v-) / swing). In a model
        drawn around the bias (AC ground), centre is 0. */
    void clippingOpAmp (int plus, int minus, int out, double swing, double centre = 0.0, double gain = 1e5)
    {
        Part p;
        p.kind = Part::opAmp;
        p.nodes = { plus, minus, out };
        p.swing = swing;
        p.centre = centre;
        p.gain = gain;
        parts.push_back (p);
    }

    /** Diodes from a to b: forward in series conducting a to b, reverse in series b to a.
        Returns the part's index, for setDiodes(). */
    int diodes (int a, int b, const DiodeModel& model, int forward, int reverse)
    {
        // Series resistance: one resistor for the strings, the longer string's total (the counts
        // can change later; the resistor stays)
        if (model.seriesOhms > 0.0)
        {
            const int inner = node();
            resistor (inner, b, model.seriesOhms * std::max (forward, reverse));
            b = inner;
        }
        Part p;
        p.kind = Part::diodes;
        p.nodes = { a, b };
        p.diode = model;
        p.setCounts (forward, reverse);
        parts.push_back (p);
        return (int) parts.size() - 1;
    }

    void transistor (int collector, int base, int emitter, const TransistorModel& model)
    {
        Part p;
        p.kind = Part::transistor;
        p.nodes = { collector, base, emitter };
        p.bjt = model;
        p.setJunctions();
        parts.push_back (p);
    }

    void jfet (int drain, int gate, int source, const JfetModel& model)
    {
        Part p;
        p.kind = Part::jfet;
        p.nodes = { drain, gate, source };
        p.fet = model;
        p.setJunctions();
        parts.push_back (p);
    }

    void triode (int plate, int grid, int cathode, const TriodeModel& model)
    {
        Part p;
        p.kind = Part::triode;
        p.nodes = { plate, grid, cathode };
        p.tube = model;
        parts.push_back (p);
    }

    /** Before finish(): update() finds the DC operating point again, for a circuit whose knobs move
        its bias. */
    void trackOperatingPoint() noexcept { tracking = true; }

    /** Returns the output's index. */
    int output (int n) { outputs.push_back (n); return (int) outputs.size() - 1; }

    void setResistance (int index, double ohms) noexcept
    {
        auto& r = resistors[(size_t) index].ohms;
        if (std::abs (r - ohms) > 0.0) { r = ohms; stale = true; }
    }

    /** Changes how many diodes conduct each way (a switch between strings of the same diode). */
    void setDiodes (int index, int forward, int reverse) noexcept
    {
        parts[(size_t) index].setCounts (forward, reverse);
    }

    double resistance (int index) const noexcept { return resistors[(size_t) index].ohms; }

    //==========================================================================
    /** Lays out the matrices at this rate and finds the DC operating point. Allocates. */
    void finish (double newSampleRate)
    {
        sampleRate = newSampleRate;
        operatingReady = false;
        layOut();
        stale = true;
        update();
        prepareOperatingPoint();
        findOperatingPoint (operatingSteps);
    }

    /** Rebuilds the matrices if a resistance changed. Allocates nothing. */
    void update() noexcept
    {
        if (! stale)
            return;
        stale = false;
        build (2.0 * sampleRate, matrices);
        if (tracking && operatingReady)
            findOperatingPoint (1);   // from the last one, the supplies already up
        else
            rebuildOperatingHistory();
    }

    bool isStale() const noexcept { return stale; }

    int numOutputs() const noexcept { return (int) outputs.size(); }
    int numStates() const noexcept { return ns; }

    //==========================================================================
    struct State
    {
        std::vector<double> s, w, previous, injections, u, scratch, jacobian, residual, targets, local, partials;
        std::vector<int> pivot;
    };

    /** Sizes a state and sets it to the operating point. Allocates. */
    void prepare (State& st) const
    {
        st.s.assign ((size_t) ns, 0.0);
        st.w.assign ((size_t) nv, 0.0);
        st.previous.assign ((size_t) nv, 0.0);
        st.injections.assign ((size_t) ni, 0.0);
        st.u.assign ((size_t) nu, 0.0);
        st.scratch.assign ((size_t) std::max (padded (nv + ns + ny), nv + padded (ns + ny)), 0.0);
        sizeSolver (st, largestGroup);
        reset (st);
    }

    void reset (State& st) const noexcept
    {
        st.s = operatingHistory;
        st.w = operatingControls;
        st.previous = operatingControls;
        st.injections = operatingInjections;
        for (int k = 0; k < nu; ++k)
            st.u[(size_t) k] = k < (int) sources.size() ? sources[(size_t) k].volts : 0.0;
        if (hasInput)
            st.u[0] = 0.0;
    }

    /** One sample: the input voltage in, the outputs out (out has numOutputs() entries). */
    void step (State& st, double in, double* out) const noexcept
    {
        const auto& m = matrices;
        if (hasInput)
            st.u[0] = in;

        // The control voltages' linear part, and the history's and outputs' parts from the
        // states and inputs, in one pass: z = [P; A; D] s + [Q; B; E] u
        double* z = st.scratch.data();
        const int rows = padded (nv + ns + ny);
        std::fill (z, z + rows, 0.0);
        addProduct (m.fromStates.data(), rows, ns, st.s.data(), z);
        addProduct (m.fromInputs.data(), rows, nu, st.u.data(), z);

        for (const auto& g : groups)
            solveGroup (st, g, z);

        // History and outputs: add [C; F] i
        double* next = z + nv;
        addProduct (m.fromInjections.data(), padded (ns + ny), ni, st.injections.data(), next);
        for (int k = 0; k < ny; ++k)
            out[k] = next[ns + k];
        for (int r = 0; r < ns; ++r)
            st.s[(size_t) r] = next[r];
    }

    //==========================================================================
    /** The small-signal response from the input to an output at the operating point, by a complex
        nodal solve (no discretization): for tests. */
    std::complex<double> response (double hz, int outputIndex) const
    {
        using cd = std::complex<double>;
        const int n = unknowns;
        std::vector<cd> a ((size_t) (n * n), cd {});
        std::vector<cd> rhs ((size_t) n, cd {});
        const cd jw (0.0, 2.0 * 3.14159265358979323846 * hz);

        auto at = [&] (int r, int c) -> cd& { return a[(size_t) (r * n + c)]; };
        auto stampAdmittance = [&] (int x, int y, cd g)
        {
            if (x > 0) at (x - 1, x - 1) += g;
            if (y > 0) at (y - 1, y - 1) += g;
            if (x > 0 && y > 0) { at (x - 1, y - 1) -= g; at (y - 1, x - 1) -= g; }
        };
        for (const auto& r : resistors)
            stampAdmittance (r.a, r.b, 1.0 / std::max (r.ohms, minimumOhms));
        for (const auto& x : reactances)
            stampAdmittance (x.a, x.b, x.inductor ? 1.0 / (jw * x.value) : jw * x.value);
        stampSourcesAndOpAmps ([&] (int r, int c, double v) { at (r, c) += v; });
        for (int k = 0; k < nodeCount; ++k)
            at (k, k) += 1e-12;
        if (hasInput)
            rhs[(size_t) sourceRow (0)] = 1.0;

        // Nonlinear parts linearized at the operating point: injection = J control
        std::vector<double> jac;
        for (size_t pi = 0; pi < parts.size(); ++pi)
        {
            const auto& part = parts[pi];
            jac.assign ((size_t) (part.numInjections() * part.numControls()), 0.0);
            std::vector<double> currents ((size_t) part.numInjections());
            part.evaluate (&operatingControls[(size_t) part.firstControl], currents.data(), jac.data());
            for (int k = 0; k < part.numInjections(); ++k)
                for (int c = 0; c < part.numControls(); ++c)
                {
                    const double g = jac[(size_t) (k * part.numControls() + c)];
                    if (g == 0.0)
                        continue;
                    // injection column (Bn) times g times control row (Cn), moved to the left
                    const int col = part.firstInjection + k, row = part.firstControl + c;
                    for (const auto& [ir, iv] : injectionStamps[(size_t) col])
                        for (const auto& [cr, cv] : controlStamps[(size_t) row])
                            at (ir, cr) -= iv * g * cv;
                }
        }

        // Gaussian elimination with partial pivoting
        for (int k = 0; k < n; ++k)
        {
            int best = k;
            for (int r = k + 1; r < n; ++r)
                if (std::abs (at (r, k)) > std::abs (at (best, k))) best = r;
            if (best != k)
            {
                for (int c = 0; c < n; ++c) std::swap (at (k, c), at (best, c));
                std::swap (rhs[(size_t) k], rhs[(size_t) best]);
            }
            for (int r = k + 1; r < n; ++r)
            {
                const cd f = at (r, k) / at (k, k);
                if (f == cd {}) continue;
                for (int c = k; c < n; ++c) at (r, c) -= f * at (k, c);
                rhs[(size_t) r] -= f * rhs[(size_t) k];
            }
        }
        for (int r = n - 1; r >= 0; --r)
        {
            cd sum = rhs[(size_t) r];
            for (int c = r + 1; c < n; ++c) sum -= at (r, c) * rhs[(size_t) c];
            rhs[(size_t) r] = sum / at (r, r);
        }
        const int node = outputs[(size_t) outputIndex];
        return node > 0 ? rhs[(size_t) (node - 1)] : cd {};
    }

    /** How far a state has moved from an earlier one's history and control voltages (st.s and
        st.w, copied), in volts: the largest change of a nonlinear part's control voltage, or of a
        reactance's history over its companion conductance (a capacitor's voltage; an inductor's
        current times 2L/T). */
    double distance (const State& st, const std::vector<double>& s0, const std::vector<double>& w0) const noexcept
    {
        double worst = 0.0;
        const double twoFs = 2.0 * sampleRate;
        for (int k = 0; k < ns; ++k)
            worst = std::max (worst, std::abs (st.s[(size_t) k] - s0[(size_t) k]) / companion (reactances[(size_t) k], twoFs));
        for (int k = 0; k < nv; ++k)
            worst = std::max (worst, std::abs (st.w[(size_t) k] - w0[(size_t) k]));
        return worst;
    }

    /** The operating point's voltage at a node: for tests. */
    double operatingVoltage (int n) const noexcept { return n > 0 ? operatingNodes[(size_t) (n - 1)] : 0.0; }

private:
    static constexpr double minimumOhms = 0.01;

    struct Resistor { int a, b; double ohms; };
    struct Reactance { int a, b; double value; bool inductor; };
    struct Source { int node; double volts; };
    struct IdealOpAmp { int plus, minus, out; };

    struct Part
    {
        enum Kind { diodes, opAmp, transistor, jfet, triode } kind = diodes;
        std::array<int, 3> nodes {};
        DiodeModel diode;
        TransistorModel bjt;
        JfetModel fet;
        TriodeModel tube;
        int forward = 1, reverse = 1;
        double swing = 1.0, centre = 0.0, gain = 1.0;
        int firstControl = 0, firstInjection = 0;
        int sourceIndex = 0;   // op-amp: its output equation's row offset among op-amp outputs
        double nvtF = 1.0, nvtR = 1.0, kneeF = 1.0, kneeR = 1.0;   // diodes: from the counts

        /** Diodes: the series strings' n Vt, and where junction limiting starts (SPICE's vcrit). */
        void setCounts (int newForward, int newReverse) noexcept
        {
            forward = newForward;
            reverse = newReverse;
            nvtF = std::max (1, forward) * diode.emission * thermalVoltage;
            nvtR = std::max (1, reverse) * diode.emission * thermalVoltage;
            kneeF = nvtF * std::log (nvtF / (1.41421356 * diode.saturationCurrent));
            kneeR = nvtR * std::log (nvtR / (1.41421356 * diode.saturationCurrent));
        }

        /** A transistor or JFET: both junctions' n Vt and knee. */
        void setJunctions() noexcept
        {
            const bool isFet = kind == jfet;
            nvtF = nvtR = (isFet ? fet.gateEmission : bjt.emission) * thermalVoltage;
            kneeF = kneeR = nvtF * std::log (nvtF / (1.41421356 * (isFet ? fet.gateSaturationCurrent : bjt.saturationCurrent)));
        }

        bool twoControls() const noexcept { return kind == transistor || kind == jfet || kind == triode; }

        /** Junction limiting (SPICE's pnjlim): a move of a control from v to next that goes up a
            junction's exponential past its knee is taken in the log of the current instead, so
            Newton never lands far up the curve (from where it would come down only about n Vt
            an iteration). A diode string conducts both ways; a transistor's junctions forward. */
        double limit (double v, double next) const noexcept
        {
            if (kind == opAmp || kind == triode)   // a triode's power laws need none
                return next;
            if (next > v && next > kneeF && (twoControls() || forward > 0))
                return v + nvtF * std::log1p ((next - v) / nvtF);
            if (kind == diodes && next < v && next < -kneeR && reverse > 0)
                return v - nvtR * std::log1p ((v - next) / nvtR);
            return next;
        }

        /** The most a control moves in one Newton step, volts: a junction half a volt; a triode's
            grid to cathode a few, and its grid to plate, which swings hundreds, far more. */
        double largestStep (int control) const noexcept { return kind != triode ? 0.5 : control == 0 ? 5.0 : 100.0; }

        int numControls() const noexcept { return twoControls() ? 2 : 1; }
        int numInjections() const noexcept { return twoControls() ? 3 : 1; }

        /** A triode's current: g (ln (1 + exp (c x)) / c)^exponent, and its slope. */
        static double powerLaw (double x, double g, double exponent, double c, double& slope) noexcept
        {
            const double cx = c * x;
            if (cx < -30.0)   // 1e-13 V into the power: nothing
            {
                slope = 0.0;
                return 0.0;
            }
            const double e = cx > 30.0 ? 0.0 : std::exp (cx);
            const double soft = (cx > 30.0 ? cx : std::log1p (e)) / c, sigmoid = cx > 30.0 ? 1.0 : e / (1.0 + e);
            const double power = g * std::pow (soft, exponent - 1.0);
            slope = exponent * power * sigmoid;
            return power * soft;
        }

        /** Currents (or the op-amp's output voltage) and their derivatives (row-major,
            injections x controls) at these control voltages. */
        void evaluate (const double* v, double* f, double* df) const noexcept
        {
            switch (kind)
            {
                case diodes:
                {
                    const double nvt = diode.emission * thermalVoltage;
                    double i = 0.0, g = 0.0;
                    if (forward > 0)
                    {
                        const double e = std::exp (std::min (v[0] / (forward * nvt), 80.0));
                        i += diode.saturationCurrent * (e - 1.0);
                        g += diode.saturationCurrent * e / (forward * nvt);
                    }
                    if (reverse > 0)
                    {
                        const double e = std::exp (std::min (-v[0] / (reverse * nvt), 80.0));
                        i -= diode.saturationCurrent * (e - 1.0);
                        g += diode.saturationCurrent * e / (reverse * nvt);
                    }
                    f[0] = i;
                    df[0] = g + 1e-12;   // a tiny leak keeps the Jacobian regular
                    break;
                }
                case opAmp:
                {
                    const double t = std::tanh (gain * v[0] / swing);
                    f[0] = centre + swing * t;
                    df[0] = gain * (1.0 - t * t) + 1e-9;
                    break;
                }
                case transistor:
                {
                    // Controls: base-emitter and base-collector, both made positive-forward for a PNP
                    const double vt = bjt.emission * thermalVoltage, is = bjt.saturationCurrent;
                    const double ef = std::exp (std::min (v[0] / vt, 80.0));
                    const double er = std::exp (std::min (v[1] / vt, 80.0));
                    const double iF = is * (ef - 1.0), iR = is * (er - 1.0);
                    const double gF = is * ef / vt, gR = is * er / vt;
                    f[0] = iF / bjt.forwardBeta;   // base to emitter
                    f[1] = iR / bjt.reverseBeta;   // base to collector
                    f[2] = iF - iR;                // collector to emitter
                    df[0] = gF / bjt.forwardBeta + 1e-12; df[1] = 0.0;
                    df[2] = 0.0;                          df[3] = gR / bjt.reverseBeta + 1e-12;
                    df[4] = gF;                           df[5] = -gR;
                    break;
                }
                case jfet:
                {
                    // Controls: gate-source and gate-drain, made positive-forward for a p-channel
                    // part. The channel's current, drain to source, is beta ((vgs - Vt)+^2 -
                    // (vgd - Vt)+^2): saturation where only the first is above threshold, the
                    // triode region where both are, and the same reversed
                    const double vt = fet.gateEmission * thermalVoltage, is = fet.gateSaturationCurrent;
                    const double es = std::exp (std::min (v[0] / vt, 80.0));
                    const double ed = std::exp (std::min (v[1] / vt, 80.0));
                    f[0] = is * (es - 1.0);
                    f[1] = is * (ed - 1.0);
                    const double ps = std::max (v[0] - fet.threshold, 0.0), pd = std::max (v[1] - fet.threshold, 0.0);
                    const double vds = v[0] - v[1];
                    const double modulation = 1.0 + fet.lambda * std::abs (vds);
                    const double square = fet.beta * (ps * ps - pd * pd);
                    const double slope = fet.lambda * (vds >= 0.0 ? 1.0 : -1.0) * fet.beta * (ps * ps - pd * pd);
                    f[2] = square * modulation;
                    df[0] = is * es / vt + 1e-12; df[1] = 0.0;
                    df[2] = 0.0;                  df[3] = is * ed / vt + 1e-12;
                    df[4] = 2.0 * fet.beta * ps * modulation + slope + 1e-12;
                    df[5] = -2.0 * fet.beta * pd * modulation - slope - 1e-12;
                    break;
                }
                case triode:
                {
                    // Controls: grid to cathode and grid to plate; the plate is their difference
                    // above the cathode. What the grid takes of the cathode's current the plate doesn't
                    double gridSlope, cathodeSlope;
                    const double grid = powerLaw (v[0], tube.gridPerveance, tube.gridExponent, tube.gridSmoothing, gridSlope);
                    const double cathode = powerLaw (v[0] + (v[0] - v[1]) / tube.mu, tube.perveance, tube.exponent, tube.smoothing, cathodeSlope);
                    f[0] = grid;             // grid to cathode
                    f[1] = 0.0;              // grid to plate
                    f[2] = cathode - grid;   // plate to cathode
                    df[0] = gridSlope + 1e-12; df[1] = 0.0;
                    df[2] = 0.0;               df[3] = 1e-12;
                    df[4] = cathodeSlope * (1.0 + 1.0 / tube.mu) - gridSlope;
                    df[5] = -cathodeSlope / tube.mu - 1e-12;
                    break;
                }
            }
        }
    };

    struct Matrices
    {
        std::vector<double> P, Q, K, A, B, C, D, E, F;

        // For step(): [P; A; D] and [Q; B; E] stacked (rows nv + ns + ny) and [C; F] (rows
        // ns + ny), each stored by column, so each product is a sum of independent column
        // updates the compiler can vectorize (a row-by-row dot product is one serial chain)
        std::vector<double> fromStates, fromInputs, fromInjections;
    };

    /** A group of parts solved together; ordered so each depends only on earlier ones. */
    struct Group
    {
        std::vector<int> parts;
        std::vector<int> controls;     // control indices, in order
        std::vector<int> injections;   // its parts' injections, in order
        std::vector<int> outside;      // other parts' injections its controls depend on
        std::vector<double> inside;    // K for its controls and its injections (row-major)
        std::vector<double> across;    // K for its controls and the outside injections
    };

    /** Sizes a group's K blocks (its parts, controls and outside injections set). */
    void sizeGroup (Group& g) const
    {
        g.injections.clear();
        for (int a : g.parts)
            for (int k = 0; k < parts[(size_t) a].numInjections(); ++k)
                g.injections.push_back (parts[(size_t) a].firstInjection + k);
        g.inside.assign (g.controls.size() * g.injections.size(), 0.0);
        g.across.assign (g.controls.size() * g.outside.size(), 0.0);
    }

    /** Copies a group's K blocks from the matrices. */
    void refreshGroup (Group& g, const Matrices& m) const noexcept
    {
        const size_t count = g.injections.size(), others = g.outside.size();
        for (size_t row = 0; row < g.controls.size(); ++row)
        {
            const double* k = m.K.data() + (size_t) g.controls[row] * (size_t) ni;
            for (size_t j = 0; j < count; ++j) g.inside[row * count + j] = k[g.injections[j]];
            for (size_t j = 0; j < others; ++j) g.across[row * others + j] = k[g.outside[j]];
        }
    }

    /** Sizes a state's solver workspace for groups of up to size controls. Allocates. */
    void sizeSolver (State& st, int size) const
    {
        const int block = std::max (1, size);
        st.jacobian.assign ((size_t) (block * block), 0.0);
        st.residual.assign ((size_t) block, 0.0);
        st.targets.assign ((size_t) block, 0.0);
        st.pivot.assign ((size_t) block, 0);
        st.local.assign ((size_t) std::max (1, ni), 0.0);
        st.partials.assign ((size_t) std::max (1, (int) parts.size()) * 6, 0.0);
    }

    //==========================================================================
    int sourceRow (int sourceIndex) const noexcept { return nodeCount + sourceIndex; }
    int idealOpAmpRow (int index) const noexcept { return nodeCount + (int) sources.size() + index; }
    int clippingOpAmpRow (int index) const noexcept { return nodeCount + (int) sources.size() + (int) idealOpAmps.size() + index; }

    template <typename Stamp>
    void stampSourcesAndOpAmps (Stamp&& stamp) const
    {
        // A voltage source: its current enters the node's equation; its row sets the node's voltage
        for (size_t k = 0; k < sources.size(); ++k)
        {
            const int row = sourceRow ((int) k), n = sources[k].node;
            if (n > 0) { stamp (n - 1, row, 1.0); stamp (row, n - 1, 1.0); }
        }
        // An ideal op-amp (nullor): its output current is free, its row holds v+ = v-
        for (size_t k = 0; k < idealOpAmps.size(); ++k)
        {
            const auto& o = idealOpAmps[k];
            const int row = idealOpAmpRow ((int) k);
            if (o.out > 0) stamp (o.out - 1, row, 1.0);
            if (o.plus > 0) stamp (row, o.plus - 1, 1.0);
            if (o.minus > 0) stamp (row, o.minus - 1, -1.0);
        }
        // A clipping op-amp: a voltage source at its output, its value an injection
        int k = 0;
        for (const auto& part : parts)
        {
            if (part.kind != Part::opAmp)
                continue;
            const int row = clippingOpAmpRow (k++), out = part.nodes[2];
            if (out > 0) { stamp (out - 1, row, 1.0); stamp (row, out - 1, 1.0); }
        }
    }

    void layOut()
    {
        int opAmpCount = 0;
        nv = 0;
        ni = 0;
        for (auto& part : parts)
        {
            part.firstControl = nv;
            part.firstInjection = ni;
            nv += part.numControls();
            ni += part.numInjections();
            if (part.kind == Part::opAmp)
                part.sourceIndex = opAmpCount++;
        }
        unknowns = nodeCount + (int) sources.size() + (int) idealOpAmps.size() + opAmpCount;
        ns = (int) reactances.size();
        nu = (int) sources.size();
        ny = (int) outputs.size();

        // Where each injection enters, and what each control reads, as sparse stamps
        injectionStamps.assign ((size_t) ni, {});
        controlStamps.assign ((size_t) nv, {});
        acrossStamps.assign ((size_t) ns, {});
        for (int k = 0; k < ns; ++k)
        {
            const auto& x = reactances[(size_t) k];
            if (x.a > 0) acrossStamps[(size_t) k].push_back ({ x.a - 1, 1.0 });
            if (x.b > 0) acrossStamps[(size_t) k].push_back ({ x.b - 1, -1.0 });
        }
        auto pair = [] (std::vector<std::pair<int, double>>& v, int a, int b, double sign)
        {
            if (a > 0) v.push_back ({ a - 1, sign });
            if (b > 0) v.push_back ({ b - 1, -sign });
        };
        for (const auto& part : parts)
        {
            const int c = part.firstControl, i = part.firstInjection;
            switch (part.kind)
            {
                case Part::diodes:
                    // A current from a to b leaves a: on the right-hand side, -1 at a, +1 at b
                    pair (injectionStamps[(size_t) i], part.nodes[0], part.nodes[1], -1.0);
                    pair (controlStamps[(size_t) c], part.nodes[0], part.nodes[1], 1.0);
                    break;
                case Part::opAmp:
                    injectionStamps[(size_t) i].push_back ({ clippingOpAmpRow (part.sourceIndex), 1.0 });
                    pair (controlStamps[(size_t) c], part.nodes[0], part.nodes[1], 1.0);
                    break;
                case Part::transistor:
                case Part::jfet:
                case Part::triode:
                {
                    // A JFET's drain, gate and source, or a triode's plate, grid and cathode, stand
                    // where a transistor's collector, base and emitter do
                    const int col = part.nodes[0], base = part.nodes[1], em = part.nodes[2];
                    const double pol = (part.kind == Part::jfet ? part.fet.pChannel : part.kind == Part::transistor && part.bjt.pnp) ? -1.0 : 1.0;
                    pair (controlStamps[(size_t) c], base, em, pol);
                    pair (controlStamps[(size_t) (c + 1)], base, col, pol);
                    pair (injectionStamps[(size_t) i], base, em, -pol);
                    pair (injectionStamps[(size_t) (i + 1)], base, col, -pol);
                    pair (injectionStamps[(size_t) (i + 2)], col, em, -pol);
                    break;
                }
            }
        }

        const int n = unknowns;
        work.lu.assign ((size_t) (n * n), 0.0);
        work.pivot.assign ((size_t) n, 0);
        work.column.assign ((size_t) n, 0.0);
        work.zs.assign ((size_t) (n * ns), 0.0);
        work.zu.assign ((size_t) (n * nu), 0.0);
        work.zi.assign ((size_t) (n * ni), 0.0);
        for (auto* m : { &matrices, &dcMatrices })
        {
            m->P.assign ((size_t) (nv * ns), 0.0); m->Q.assign ((size_t) (nv * nu), 0.0); m->K.assign ((size_t) (nv * ni), 0.0);
            m->A.assign ((size_t) (ns * ns), 0.0); m->B.assign ((size_t) (ns * nu), 0.0); m->C.assign ((size_t) (ns * ni), 0.0);
            m->D.assign ((size_t) (ny * ns), 0.0); m->E.assign ((size_t) (ny * nu), 0.0); m->F.assign ((size_t) (ny * ni), 0.0);
            m->fromStates.assign ((size_t) (padded (nv + ns + ny) * ns), 0.0);
            m->fromInputs.assign ((size_t) (padded (nv + ns + ny) * nu), 0.0);
            m->fromInjections.assign ((size_t) (padded (ns + ny) * ni), 0.0);
        }
        operatingNodes.assign ((size_t) nodeCount, 0.0);
        operatingControls.assign ((size_t) nv, 0.0);
        operatingInjections.assign ((size_t) ni, 0.0);
        operatingReactances.assign ((size_t) ns, 0.0);
        operatingHistory.assign ((size_t) ns, 0.0);

        layOutGroups();
    }

    /** The companion conductance: 2C/T for a capacitor, T/(2L) for an inductor (twoFs = 2/T). */
    double companion (const Reactance& x, double twoFs) const noexcept
    {
        return x.inductor ? 1.0 / (twoFs * x.value) : twoFs * x.value;
    }

    /** Builds the reduced matrices for companion models at twoFs = 2/T. */
    void build (double twoFs, Matrices& m) noexcept
    {
        const int n = unknowns;
        auto& a = work.lu;
        std::fill (a.begin(), a.end(), 0.0);
        auto stampG = [&] (int x, int y, double g)
        {
            if (x > 0) a[(size_t) ((x - 1) * n + x - 1)] += g;
            if (y > 0) a[(size_t) ((y - 1) * n + y - 1)] += g;
            if (x > 0 && y > 0) { a[(size_t) ((x - 1) * n + y - 1)] -= g; a[(size_t) ((y - 1) * n + x - 1)] -= g; }
        };
        for (const auto& r : resistors)
            stampG (r.a, r.b, 1.0 / std::max (r.ohms, minimumOhms));
        for (const auto& x : reactances)
            stampG (x.a, x.b, companion (x, twoFs));
        stampSourcesAndOpAmps ([&] (int r, int c, double v) { a[(size_t) (r * n + c)] += v; });

        // A tiny conductance from every node to ground keeps floating nodes regular
        for (int k = 0; k < nodeCount; ++k)
            a[(size_t) (k * n + k)] += 1e-12;

        Dense::decompose (a, work.pivot, n);

        // Solve for each history, source and injection column
        auto solveColumn = [&] (auto fill, std::vector<double>& dest, int cols, int col)
        {
            std::fill (work.column.begin(), work.column.end(), 0.0);
            fill (work.column);
            Dense::solve (a, work.pivot, n, work.column.data());
            for (int r = 0; r < n; ++r)
                dest[(size_t) (r * cols + col)] = work.column[(size_t) r];
        };
        for (int k = 0; k < ns; ++k)
        {
            const auto& x = reactances[(size_t) k];
            // A capacitor's history current enters a (+), leaves b; an inductor's the other way
            const double sign = x.inductor ? -1.0 : 1.0;
            solveColumn ([&] (std::vector<double>& col)
            {
                if (x.a > 0) col[(size_t) (x.a - 1)] += sign;
                if (x.b > 0) col[(size_t) (x.b - 1)] -= sign;
            }, work.zs, ns, k);
        }
        for (int k = 0; k < nu; ++k)
            solveColumn ([&] (std::vector<double>& col) { col[(size_t) sourceRow (k)] = 1.0; }, work.zu, nu, k);
        for (int k = 0; k < ni; ++k)
            solveColumn ([&] (std::vector<double>& col)
            {
                for (const auto& [r, v] : injectionStamps[(size_t) k])
                    col[(size_t) r] += v;
            }, work.zi, ni, k);

        // Controls: rows of Cn applied to the solutions
        auto reduce = [&] (const std::vector<std::pair<int, double>>& rowStamp, const std::vector<double>& z, int cols, double* dest)
        {
            for (int c = 0; c < cols; ++c)
            {
                double sum = 0.0;
                for (const auto& [r, v] : rowStamp)
                    sum += v * z[(size_t) (r * cols + c)];
                dest[c] = sum;
            }
        };
        for (int r = 0; r < nv; ++r)
        {
            reduce (controlStamps[(size_t) r], work.zs, ns, m.P.data() + (r * ns));
            reduce (controlStamps[(size_t) r], work.zu, nu, m.Q.data() + (r * nu));
            reduce (controlStamps[(size_t) r], work.zi, ni, m.K.data() + (r * ni));
        }

        // History: s' = 2 g v_x + sign s, with v_x the reactance's voltage (a - b); sign -1 for a
        // capacitor (h' = 2 g v - h), +1 for an inductor (h' = 2 g v + h)
        for (int k = 0; k < ns; ++k)
        {
            const auto& x = reactances[(size_t) k];
            const double g2 = 2.0 * companion (x, twoFs);
            const auto& across = acrossStamps[(size_t) k];
            auto row = [&] (const std::vector<double>& z, int cols, double* dest)
            {
                for (int c = 0; c < cols; ++c)
                {
                    double sum = 0.0;
                    for (const auto& [r, v] : across)
                        sum += v * z[(size_t) (r * cols + c)];
                    dest[c] = g2 * sum;
                }
            };
            row (work.zs, ns, m.A.data() + (k * ns));
            m.A[(size_t) (k * ns + k)] += x.inductor ? 1.0 : -1.0;
            row (work.zu, nu, m.B.data() + (k * nu));
            row (work.zi, ni, m.C.data() + (k * ni));
        }

        for (int k = 0; k < ny; ++k)
        {
            const int nodeIndex = outputs[(size_t) k] - 1;
            for (int c = 0; c < ns; ++c) m.D[(size_t) (k * ns + c)] = nodeIndex >= 0 ? work.zs[(size_t) (nodeIndex * ns + c)] : 0.0;
            for (int c = 0; c < nu; ++c) m.E[(size_t) (k * nu + c)] = nodeIndex >= 0 ? work.zu[(size_t) (nodeIndex * nu + c)] : 0.0;
            for (int c = 0; c < ni; ++c) m.F[(size_t) (k * ni + c)] = nodeIndex >= 0 ? work.zi[(size_t) (nodeIndex * ni + c)] : 0.0;
        }

        const int rows = padded (nv + ns + ny), later = padded (ns + ny);
        auto stack = [] (std::vector<double>& dest, int stackedRows, int cols, int firstRow, const std::vector<double>& src, int srcRows)
        {
            for (int r = 0; r < srcRows; ++r)
                for (int c = 0; c < cols; ++c)
                    dest[(size_t) (c * stackedRows + firstRow + r)] = src[(size_t) (r * cols + c)];
        };
        stack (m.fromStates, rows, ns, 0, m.P, nv);
        stack (m.fromStates, rows, ns, nv, m.A, ns);
        stack (m.fromStates, rows, ns, nv + ns, m.D, ny);
        stack (m.fromInputs, rows, nu, 0, m.Q, nv);
        stack (m.fromInputs, rows, nu, nv, m.B, ns);
        stack (m.fromInputs, rows, nu, nv + ns, m.E, ny);
        stack (m.fromInjections, later, ni, 0, m.C, ns);
        stack (m.fromInjections, later, ni, ns, m.F, ny);

        if (&m == &matrices)
            for (auto& g : groups)
                refreshGroup (g, m);
    }

    /** Rows rounded up to a multiple of 4, for addProduct. */
    static int padded (int rows) noexcept { return (rows + 3) & ~3; }

    /** y += M x, M stored by column (rows, a multiple of 4, x cols): four rows at a time, which
        compiles to vector instructions with no scalar remainder. */
    static void addProduct (const double* __restrict m, int rows, int cols, const double* __restrict x, double* __restrict y) noexcept
    {
        for (int c = 0; c < cols; ++c)
        {
            const double xc = x[c];
            const double* __restrict column = m + (size_t) c * (size_t) rows;
            for (int r = 0; r < rows; r += 4)
            {
                y[r] += column[r] * xc;
                y[r + 1] += column[r + 1] * xc;
                y[r + 2] += column[r + 2] * xc;
                y[r + 3] += column[r + 3] * xc;
            }
        }
    }

    /** Groups parts that depend on each other's injections (strongly connected), in an order
        where each group depends only on earlier ones. Uses the structure (not the values) of K,
        from a build with every resistance at its laid-out value. */
    void layOutGroups()
    {
        const int count = (int) parts.size();
        groups.clear();
        largestGroup = 0;
        if (count == 0)
            return;

        build (2.0 * sampleRate, matrices);
        std::vector<std::vector<bool>> dependsOn ((size_t) count, std::vector<bool> ((size_t) count, false));
        double scale = 1e-30;
        for (double v : matrices.K) scale = std::max (scale, std::abs (v));
        for (int a = 0; a < count; ++a)
            for (int b = 0; b < count; ++b)
            {
                if (a == b) continue;
                const auto& pa = parts[(size_t) a];
                const auto& pb = parts[(size_t) b];
                for (int c = 0; c < pa.numControls(); ++c)
                    for (int i = 0; i < pb.numInjections(); ++i)
                    {
                        const double k = matrices.K[(size_t) ((pa.firstControl + c) * ni + pb.firstInjection + i)];
                        if (std::abs (k) > 1e-12 * scale)
                            dependsOn[(size_t) a][(size_t) b] = true;
                    }
            }

        // Transitive closure, then strongly connected components in dependency order
        auto reach = dependsOn;
        for (int k = 0; k < count; ++k)
            for (int a = 0; a < count; ++a)
                if (reach[(size_t) a][(size_t) k])
                    for (int b = 0; b < count; ++b)
                        if (reach[(size_t) k][(size_t) b])
                            reach[(size_t) a][(size_t) b] = true;
        std::vector<int> component ((size_t) count, -1);
        std::vector<std::vector<int>> members;
        for (int a = 0; a < count; ++a)
        {
            if (component[(size_t) a] >= 0) continue;
            std::vector<int> group { a };
            component[(size_t) a] = (int) members.size();
            for (int b = a + 1; b < count; ++b)
                if (component[(size_t) b] < 0 && reach[(size_t) a][(size_t) b] && reach[(size_t) b][(size_t) a])
                {
                    group.push_back (b);
                    component[(size_t) b] = (int) members.size();
                }
            members.push_back (group);
        }
        // Order: a group goes after every group it depends on
        std::vector<bool> placed (members.size(), false);
        for (size_t done = 0; done < members.size();)
        {
            for (size_t g = 0; g < members.size(); ++g)
            {
                if (placed[g]) continue;
                bool ready = true;
                for (int a : members[g])
                    for (int b = 0; b < count; ++b)
                        if (dependsOn[(size_t) a][(size_t) b] && component[(size_t) b] != (int) g && ! placed[(size_t) component[(size_t) b]])
                            ready = false;
                if (! ready) continue;
                Group group;
                group.parts = members[g];
                for (int a : group.parts)
                    for (int c = 0; c < parts[(size_t) a].numControls(); ++c)
                        group.controls.push_back (parts[(size_t) a].firstControl + c);
                for (int b = 0; b < count; ++b)
                {
                    if (component[(size_t) b] == (int) g) continue;
                    bool needed = false;
                    for (int a : group.parts)
                        needed = needed || dependsOn[(size_t) a][(size_t) b];
                    if (needed)
                        for (int k = 0; k < parts[(size_t) b].numInjections(); ++k)
                            group.outside.push_back (parts[(size_t) b].firstInjection + k);
                }
                sizeGroup (group);
                refreshGroup (group, matrices);
                largestGroup = std::max (largestGroup, (int) group.controls.size());
                groups.push_back (group);
                placed[g] = true;
                ++done;
            }
        }
    }

    /** Solves one group's controls: v = p + K f(v), with p the linear part plus earlier groups. */
    void solveGroup (State& st, const Group& g, const double* p) const noexcept
    {
        const int size = (int) g.controls.size(), others = (int) g.outside.size();

        // Newton starts from the controls extrapolated from the last two samples (oversampled,
        // they move smoothly, and one step usually lands), limited as a Newton step would be
        for (int a : g.parts)
        {
            const auto& part = parts[(size_t) a];
            for (int c = part.firstControl; c < part.firstControl + part.numControls(); ++c)
            {
                const double w = st.w[(size_t) c];
                st.w[(size_t) c] = part.limit (w, 2.0 * w - st.previous[(size_t) c]);
                st.previous[(size_t) c] = w;
            }
        }

        // The linear part, with the other parts' injections as they now stand
        double* target = st.targets.data();
        for (int k = 0; k < size; ++k)
        {
            double sum = p[g.controls[(size_t) k]];
            const double* across = g.across.data() + k * others;
            for (int j = 0; j < others; ++j)
                sum += across[j] * st.injections[(size_t) g.outside[(size_t) j]];
            target[k] = sum;
        }

        if (size == 1)
            solveOne (st, g, target[0]);
        else
            solveMany (st, g, target);
    }

    /** One control: r(v) = v - t - k f(v), increasing for a passive or negative-feedback loop,
        bracketed by 0 and t (f(0) = 0 and f keeps v's sign). Newton, bisecting if it leaves. */
    void solveOne (State& st, const Group& g, double t) const noexcept
    {
        const auto& part = parts[(size_t) g.parts[0]];
        const int c = part.firstControl, i = part.firstInjection;
        const double k = std::min (g.inside[0], 0.0);
        if (part.kind == Part::opAmp)
        {
            solveOpAmp (st, part, t, k);
            return;
        }
        double lo = std::min (0.0, t), hi = std::max (0.0, t);
        double v = std::clamp (st.w[(size_t) c], lo, hi);
        double f = 0.0, df = 0.0;
        bool fresh = false;   // f is the current at v
        for (int iteration = 0; iteration < 60; ++iteration)
        {
            part.evaluate (&v, &f, &df);
            const double r = v - t - k * f;
            const double slope = 1.0 - k * df;
            const double step = -r / slope;
            // A step this small leaves an error of about step^2 / nVt: take it, and the current
            // from the tangent, without evaluating again
            if (std::abs (step) < junctionStep)
            {
                v += step;
                f += df * step;
                fresh = true;
                break;
            }
            if (r > 0.0) hi = v; else lo = v;
            double next = v + step;
            next = part.limit (v, next);
            if (! (next > lo && next < hi))
                next = 0.5 * (lo + hi);
            v = next;
        }
        if (! fresh)
            part.evaluate (&v, &f, &df);
        st.w[(size_t) c] = v;
        st.injections[(size_t) i] = f;
    }

    /** An op-amp alone: solved for its output y = centre + swing tanh (gain (t + k y) / swing),
        bounded by its swing, increasing in y for negative feedback (k <= 0). In its linear region
        the residual is nearly linear and Newton lands in a step; clipped, the slope is about 1. */
    void solveOpAmp (State& st, const Part& part, double t, double k) const noexcept
    {
        const int c = part.firstControl, i = part.firstInjection;
        double lo = part.centre - part.swing, hi = part.centre + part.swing;
        const double a = part.gain / part.swing;
        // Start from the linear solution (tanh taken as linear), just inside the rails: the
        // gain is so high that the answer is within microvolts of that, or of a rail
        double y = (part.centre + part.gain * t) / (1.0 - part.gain * k);
        y = std::clamp (y, lo + 1e-12 * part.swing, hi - 1e-12 * part.swing);
        for (int iteration = 0; iteration < 40; ++iteration)
        {
            const double th = std::tanh (a * (t + k * y));
            const double r = y - part.centre - part.swing * th;
            const double slope = 1.0 - part.swing * a * k * (1.0 - th * th);
            const double step = -r / slope;
            if (std::abs (step) < 1e-7 * part.swing)   // what is left is about step^2: take it and stop
            {
                y += step;
                break;
            }
            if (r > 0.0) hi = y; else lo = y;
            double next = y + step;
            if (! (next > lo && next < hi))
                next = 0.5 * (lo + hi);
            y = next;
        }
        st.injections[(size_t) i] = y;
        st.w[(size_t) c] = t + k * y;
    }

    /** Several controls: Newton with each junction's step limited. A junction's unknowns are its
        control voltages; an op-amp's is its output (its injection), bounded by its swing. */
    void solveMany (State& st, const Group& g, const double* target) const noexcept
    {
        const int size = (int) g.controls.size(), count = (int) g.injections.size();
        const double* inside = g.inside.data();
        double* jac = st.jacobian.data();
        double* res = st.residual.data();
        double* f = st.local.data();          // the group's injections, in its order
        double* partials = st.partials.data(); // [part in group][injection][unknown]: d injection / d unknown

        auto evaluate = [&]
        {
            double df[6];
            int io = 0, gp = 0;
            for (int a : g.parts)
            {
                const auto& part = parts[(size_t) a];
                if (part.kind == Part::opAmp)
                {
                    f[io] = st.injections[(size_t) part.firstInjection];   // its injection is its unknown
                    partials[gp * 6] = 1.0;
                }
                else
                {
                    part.evaluate (&st.w[(size_t) part.firstControl], f + io, df);
                    for (int k = 0; k < part.numInjections(); ++k)
                        for (int c = 0; c < part.numControls(); ++c)
                            partials[(gp * 3 + k) * 2 + c] = df[k * part.numControls() + c];
                }
                io += part.numInjections();
                ++gp;
            }
        };

        auto linearPart = [&] (int row)
        {
            double sum = target[row];
            const double* k = inside + row * count;
            for (int j = 0; j < count; ++j)
                sum += k[j] * f[j];
            return sum;
        };

        // Each op-amp starts from its linear solution with the other parts' currents as they
        // stand: clipped, Newton would swing it rail to rail, the feedback unseen
        evaluate();
        {
            int row = 0, io = 0;
            for (int a : g.parts)
            {
                const auto& owner = parts[(size_t) a];
                if (owner.kind == Part::opAmp)
                {
                    const double k = std::min (inside[row * count + io], 0.0);
                    const double t = linearPart (row) - inside[row * count + io] * f[io];
                    const double edge = (1.0 - 1e-6) * owner.swing;
                    st.injections[(size_t) owner.firstInjection] = std::clamp ((owner.centre + owner.gain * t) / (1.0 - owner.gain * k),
                                                                               owner.centre - edge, owner.centre + edge);
                }
                row += owner.numControls();
                io += owner.numInjections();
            }
        }

        double previousWorst = 1e300;
        bool fresh = false;   // f holds the junctions' currents at the answer
        bool withOpAmp = false;
        for (int a : g.parts)
            withOpAmp = withOpAmp || parts[(size_t) a].kind == Part::opAmp;
        const double stepTolerance = withOpAmp ? closeJunctionStep : junctionStep;
        for (int iteration = 0; iteration < 100; ++iteration)
        {
            evaluate();
            double worst = 0.0;
            int row = 0;
            for (int a : g.parts)
            {
                const auto& owner = parts[(size_t) a];
                for (int oc = 0; oc < owner.numControls(); ++oc, ++row)
                {
                    const double sum = linearPart (row);

                    // The row: a junction's w - (t + K f); an op-amp's vd - atanh (u) / a, with
                    // vd = t + K f and u = (y - centre) / swing: y = centre + swing tanh (a vd)
                    // turned round, so the residual is in input volts. Linear, it reads vd and
                    // sees the feedback; near a rail, y hardly moves (where y - tanh would swing
                    // from rail to rail, the feedback unseen)
                    double diagonal = 1.0, sign = -1.0;
                    if (owner.kind == Part::opAmp)
                    {
                        st.w[(size_t) owner.firstControl] = sum;
                        const double u = (st.injections[(size_t) owner.firstInjection] - owner.centre) / owner.swing;
                        const double slope = owner.gain * (1.0 - u * u);   // dy / dvd
                        res[row] = sum - std::atanh (u) * owner.swing / owner.gain;
                        diagonal = -1.0 / slope;
                        sign = 1.0;
                        worst = std::max (worst, 1e-3 * std::abs (res[row]) * slope);   // as an error in y
                    }
                    else
                    {
                        res[row] = st.w[(size_t) (owner.firstControl + oc)] - sum;
                        worst = std::max (worst, std::abs (res[row]));
                    }

                    // d K f / d unknown: each part's injections depend only on its own unknowns
                    const double* k = inside + row * count;
                    int col = 0, io = 0, gp = 0;
                    for (int b : g.parts)
                    {
                        const auto& part = parts[(size_t) b];
                        const int partUnknowns = part.kind == Part::opAmp ? 1 : part.numControls();
                        for (int c = 0; c < partUnknowns; ++c, ++col)
                        {
                            double d = 0.0;
                            for (int j = 0; j < part.numInjections(); ++j)
                                d += k[io + j] * partials[(gp * 3 + j) * 2 + c];
                            jac[row * size + col] = (row == col ? diagonal : 0.0) + sign * d;
                        }
                        io += part.numInjections();
                        ++gp;
                    }
                }
            }

            // Converged; or stalled at a tiny residual (rounding, or an op-amp pinned at its rail)
            if (worst < 1e-11 || (worst < 1e-8 && worst > 0.5 * previousWorst))
            {
                fresh = true;
                break;
            }
            previousWorst = worst;

            if (! Dense::decompose (st.jacobian, st.pivot, size))
                break;
            Dense::solve (st.jacobian, st.pivot, size, res);

            // Steps this small leave an error of about their square: take them, the junctions'
            // currents from the tangent, and stop without evaluating again
            bool small = true;
            {
                int idx = 0;
                for (int a : g.parts)
                {
                    const auto& part = parts[(size_t) a];
                    if (part.kind == Part::opAmp)
                        small = small && std::abs (res[idx++]) < 1e-7 * part.swing;
                    else
                        for (int c = 0; c < part.numControls(); ++c)
                            small = small && std::abs (res[idx++]) < stepTolerance;
                }
            }
            if (small)
            {
                int idx = 0, io = 0, gp = 0;
                for (int a : g.parts)
                {
                    const auto& part = parts[(size_t) a];
                    if (part.kind == Part::opAmp)
                    {
                        // Within the rails, as the full step below keeps it
                        double& y = st.injections[(size_t) part.firstInjection];
                        const double closest = 1e-14 * part.swing;
                        y = std::clamp (y - res[idx++], part.centre - part.swing + closest, part.centre + part.swing - closest);
                    }
                    else
                    {
                        for (int j = 0; j < part.numInjections(); ++j)
                            for (int c = 0; c < part.numControls(); ++c)
                                f[io + j] -= partials[(gp * 3 + j) * 2 + c] * res[idx + c];
                        for (int c = 0; c < part.numControls(); ++c)
                            st.w[(size_t) (part.firstControl + c)] -= res[idx + c];
                        idx += part.numControls();
                    }
                    io += part.numInjections();
                    ++gp;
                }
                fresh = true;
                break;
            }

            int idx = 0;
            for (int a : g.parts)
            {
                const auto& part = parts[(size_t) a];
                if (part.kind == Part::opAmp)
                {
                    // Toward a rail, past half the way there, the step is taken in the log of the
                    // distance to it, where the residual is about linear (as pnjlim for a junction)
                    double& y = st.injections[(size_t) part.firstInjection];
                    const double step = -res[idx++], lo = part.centre - part.swing, hi = part.centre + part.swing;
                    const double closest = 1e-14 * part.swing;
                    if (step > 0.0 && step > 0.5 * (hi - y))
                        y = hi - std::max ((hi - y) * std::exp (-step / (hi - y)), closest);
                    else if (step < 0.0 && -step > 0.5 * (y - lo))
                        y = lo + std::max ((y - lo) * std::exp (step / (y - lo)), closest);
                    else
                        y += step;
                    continue;
                }
                // A junction's step: limited up its exponential, and at most 0.5 V
                for (int c = 0; c < part.numControls(); ++c, ++idx)
                {
                    double& w = st.w[(size_t) (part.firstControl + c)];
                    w = part.limit (w, w - std::clamp (res[idx], -part.largestStep (c), part.largestStep (c)));
                }
            }
        }

        // The junctions' currents at the answer
        if (! fresh)
            evaluate();
        int io = 0;
        for (int a : g.parts)
        {
            const auto& part = parts[(size_t) a];
            if (part.kind != Part::opAmp)
                for (int k = 0; k < part.numInjections(); ++k)
                    st.injections[(size_t) (part.firstInjection + k)] = f[io + k];
            io += part.numInjections();
        }
    }

    //==========================================================================
    /** Sizes what findOperatingPoint() works in. Allocates. */
    void prepareOperatingPoint()
    {
        auto& o = operating;
        o.state.s.assign ((size_t) ns, 0.0);
        o.state.w.assign ((size_t) nv, 0.0);
        o.state.injections.assign ((size_t) ni, 0.0);
        o.state.u.assign ((size_t) nu, 0.0);
        o.state.scratch.assign ((size_t) std::max ({ nv, ns, ny, 1 }), 0.0);
        sizeSolver (o.state, nv);

        // One group of everything: the DC circuit couples parts the AC one isolates
        o.all = {};
        for (int a = 0; a < (int) parts.size(); ++a)
        {
            o.all.parts.push_back (a);
            for (int c = 0; c < parts[(size_t) a].numControls(); ++c)
                o.all.controls.push_back (parts[(size_t) a].firstControl + c);
        }
        sizeGroup (o.all);
        o.centres.clear();
        for (const auto& part : parts)
            o.centres.push_back (part.centre);
        o.target.assign ((size_t) nv, 0.0);
        o.nodes.assign ((size_t) unknowns, 0.0);
        operatingReady = true;
    }

    /** The DC operating point: capacitors open, inductors shorted (a large T), the supplies ramped
        from zero in steps, so the transistors' Newton finds the right solution; or, in one step,
        from the last one found. Allocates nothing. */
    void findOperatingPoint (int steps) noexcept
    {
        build (1e-9, dcMatrices);   // twoFs tiny: capacitors open, inductors short
        auto& st = operating.state;
        auto& all = operating.all;
        refreshGroup (all, dcMatrices);

        std::swap (matrices, dcMatrices);
        for (int step = 1; step <= steps && ! parts.empty(); ++step)
        {
            // The op-amps' output centres (their bias) ramp with the supplies
            for (size_t a = 0; a < parts.size(); ++a)
                parts[a].centre = operating.centres[a] * step / steps;
            for (int k = 0; k < nu; ++k)
                st.u[(size_t) k] = (hasInput && k == 0) ? 0.0 : sources[(size_t) k].volts * step / steps;
            auto& target = operating.target;
            for (int r = 0; r < nv; ++r)
            {
                double sum = 0.0;
                for (int c = 0; c < nu; ++c) sum += matrices.Q[(size_t) (r * nu + c)] * st.u[(size_t) c];
                target[(size_t) r] = sum;
            }
            if (all.controls.size() == 1)
                solveOne (st, all, target[0]);
            else
                solveMany (st, all, target.data());
        }
        std::swap (matrices, dcMatrices);

        std::copy (st.w.begin(), st.w.end(), operatingControls.begin());
        std::copy (st.injections.begin(), st.injections.end(), operatingInjections.begin());

        // Node voltages and reactance voltages at the operating point, from the DC solve, which
        // build() left decomposed
        const int n = unknowns;
        auto& z = operating.nodes;
        std::fill (z.begin(), z.end(), 0.0);
        for (int k = 0; k < nu; ++k)
            z[(size_t) sourceRow (k)] += st.u[(size_t) k];
        for (int k = 0; k < ni; ++k)
            for (const auto& [r, v] : injectionStamps[(size_t) k])
                z[(size_t) r] += v * st.injections[(size_t) k];
        Dense::solve (work.lu, work.pivot, n, z.data());
        for (int k = 0; k < nodeCount; ++k)
            operatingNodes[(size_t) k] = z[(size_t) k];
        for (int k = 0; k < ns; ++k)
        {
            const auto& x = reactances[(size_t) k];
            const double va = x.a > 0 ? z[(size_t) (x.a - 1)] : 0.0, vb = x.b > 0 ? z[(size_t) (x.b - 1)] : 0.0;
            // A capacitor holds its voltage; an inductor carries its current (g v with g tiny's inverse)
            operatingReactances[(size_t) k] = x.inductor ? companion (x, 1e-9) * (va - vb) : (va - vb);
        }
        rebuildOperatingHistory();
    }

    /** At the operating point no capacitor current flows: h = g v. An inductor's history is its
        current. Depends on the rate and the matrices, so redone after each rebuild. */
    void rebuildOperatingHistory() noexcept
    {
        if (operatingHistory.size() != (size_t) ns)
            return;
        const double twoFs = 2.0 * sampleRate;
        for (int k = 0; k < ns; ++k)
        {
            const auto& x = reactances[(size_t) k];
            operatingHistory[(size_t) k] = x.inductor ? operatingReactances[(size_t) k]
                                                      : companion (x, twoFs) * operatingReactances[(size_t) k];
        }
    }

    //==========================================================================
    std::vector<Resistor> resistors;
    std::vector<Reactance> reactances;
    std::vector<Source> sources;
    std::vector<IdealOpAmp> idealOpAmps;
    std::vector<Part> parts;
    std::vector<int> outputs;
    int nodeCount = 0;
    bool hasInput = false;

    double sampleRate = 48000.0;
    bool stale = true;
    int unknowns = 0, ns = 0, nu = 0, ni = 0, nv = 0, ny = 0, largestGroup = 0;
    std::vector<std::vector<std::pair<int, double>>> injectionStamps, controlStamps, acrossStamps;
    std::vector<Group> groups;
    Matrices matrices, dcMatrices;
    std::vector<double> operatingNodes, operatingControls, operatingInjections, operatingReactances, operatingHistory;

    struct Work
    {
        std::vector<double> lu, column, zs, zu, zi;
        std::vector<int> pivot;
    } work;

    /** What findOperatingPoint() works in, its state the last one found. */
    struct Operating
    {
        State state;
        Group all;
        std::vector<double> centres, target, nodes;
    } operating;
    static constexpr int operatingSteps = 20;   // of the supplies' ramp
    bool tracking = false, operatingReady = false;

public:
    //==========================================================================
    /** A circuit run by step()'s equations, solved the same way, with its sizes fixed at compile
        time: the number of states, controls, injections, inputs (the input and the supplies) and
        outputs. The loops unroll and nothing is reached through a vector, which makes it several
        times faster. bind() takes the parts, groups and sizes from a finished circuit; it is
        false if they don't fit, or a group's parts aren't consecutive. load() copies the
        circuit's matrices and operating point, again after each update(). Neither allocates. */
    template <int states, int controls, int injections, int inputs, int outputs>
    class Fixed
    {
    public:
        static constexpr int rows = controls + states + outputs;

        struct State
        {
            std::array<double, states> s {};
            std::array<double, controls> w {}, previous {};
            std::array<double, injections> f {};
        };

        bool bind (const Circuit& c) noexcept
        {
            bound = false;
            if (c.ns != states || c.nv != controls || c.ni != injections || c.nu != inputs || c.ny != outputs
                || ! c.hasInput || c.parts.empty() || c.parts.size() > (size_t) controls
                || c.groups.size() > (size_t) controls || injections > 64)
                return false;
            for (size_t i = 0; i < c.parts.size(); ++i)
                parts[i] = c.parts[i];
            for (int g = 0; g < (int) c.groups.size(); ++g)
            {
                const auto& group = c.groups[(size_t) g];
                auto& slot = slots[(size_t) g];
                slot.firstPart = group.parts.front();
                slot.partCount = (int) group.parts.size();
                slot.firstControl = parts[(size_t) slot.firstPart].firstControl;
                slot.controlCount = (int) group.controls.size();
                slot.firstInjection = parts[(size_t) slot.firstPart].firstInjection;
                slot.injectionCount = (int) group.injections.size();
                slot.outside = 0;
                for (int j : group.outside)
                    slot.outside |= std::uint64_t { 1 } << j;
                bool allTransistors = true, allTwoControls = true;
                for (int m = 0; m < slot.partCount; ++m)
                {
                    if (group.parts[(size_t) m] != slot.firstPart + m)
                        return false;
                    allTransistors = allTransistors && parts[(size_t) (slot.firstPart + m)].kind == Part::transistor;
                    allTwoControls = allTwoControls && parts[(size_t) (slot.firstPart + m)].twoControls();
                }
                for (int m = 0; m < slot.controlCount; ++m)
                    if (group.controls[(size_t) m] != slot.firstControl + m)
                        return false;
                for (int m = 0; m < slot.injectionCount; ++m)
                    if (group.injections[(size_t) m] != slot.firstInjection + m)
                        return false;
                slot.kind = slot.partCount == 1 && ! allTwoControls ? Slot::one
                          : allTransistors && slot.partCount <= 3 ? Slot::transistors
                          : allTwoControls && slot.partCount <= 3 ? Slot::devices
                          : Slot::mixed;
                for (int m = 0; m < slot.controlCount; ++m)
                    ownerOf[(size_t) (slot.firstControl + m)] = slot.firstPart + (allTwoControls ? m / 2 : m);
            }
            groupCount = (int) c.groups.size();
            // Mixed groups of anything but single-control parts aren't laid out as ownerOf assumes
            for (int g = 0; g < groupCount; ++g)
                if (slots[(size_t) g].kind == Slot::mixed)
                    for (int m = 0; m < slots[(size_t) g].partCount; ++m)
                        if (parts[(size_t) (slots[(size_t) g].firstPart + m)].numControls() != 1)
                            return false;
            bound = true;
            load (c);
            return true;
        }

        bool isBound() const noexcept { return bound; }

        void load (const Circuit& c) noexcept
        {
            if (! bound)
                return;
            const auto& m = c.matrices;
            const int stacked = padded (controls + states + outputs), later = padded (states + outputs);
            for (int col = 0; col < states; ++col)
                for (int r = 0; r < rows; ++r)
                    fromStates[(size_t) (r * states + col)] = m.fromStates[(size_t) (col * stacked + r)];
            for (int r = 0; r < rows; ++r)
            {
                fromInput[(size_t) r] = m.fromInputs[(size_t) r];   // column 0: the input
                double sum = 0.0;
                for (int col = 1; col < inputs && col < (int) c.sources.size(); ++col)
                    sum += m.fromInputs[(size_t) (col * stacked + r)] * c.sources[(size_t) col].volts;
                constant[(size_t) r] = sum;
            }
            for (int col = 0; col < injections; ++col)
                for (int r = 0; r < states + outputs; ++r)
                    fromInjections[(size_t) (r * injections + col)] = m.fromInjections[(size_t) (col * later + r)];
            for (int r = 0; r < controls; ++r)
                for (int col = 0; col < injections; ++col)
                    k[(size_t) (r * injections + col)] = m.K[(size_t) (r * c.ni + col)];

            // A group's controls see the earlier groups' injections it depends on, as step()
            across.fill (0.0);
            for (int g = 0; g < groupCount; ++g)
            {
                const auto& slot = slots[(size_t) g];
                for (int r = slot.firstControl; r < slot.firstControl + slot.controlCount; ++r)
                    for (int j = 0; j < injections; ++j)
                        if ((slot.outside >> j) & 1)
                            across[(size_t) (r * injections + j)] = k[(size_t) (r * injections + j)];
            }

            // Transistors: their constants, and each control row's Jacobian terms per transistor
            // (the junctions' conductances times what K makes of them)
            for (int g = 0; g < groupCount; ++g)
            {
                const auto& slot = slots[(size_t) g];
                if (slot.kind != Slot::transistors)
                    continue;
                for (int t = 0; t < slot.partCount; ++t)
                {
                    const int p = slot.firstPart + t;
                    const auto& b = parts[(size_t) p].bjt;
                    inverseVt[(size_t) p] = 1.0 / (b.emission * thermalVoltage);
                    inverseBetaF[(size_t) p] = 1.0 / b.forwardBeta;
                    inverseBetaR[(size_t) p] = 1.0 / b.reverseBeta;
                    for (int r = slot.firstControl; r < slot.firstControl + slot.controlCount; ++r)
                    {
                        const double* kr = k.data() + r * injections + slot.firstInjection + 3 * t;
                        jacobianF[(size_t) (r * maxTransistors + t)] = kr[0] * inverseBetaF[(size_t) p] + kr[2];
                        jacobianR[(size_t) (r * maxTransistors + t)] = kr[1] * inverseBetaR[(size_t) p] - kr[2];
                    }
                }
            }

            const double twoFs = 2.0 * c.sampleRate;
            for (int r = 0; r < states; ++r)
            {
                history[(size_t) r] = c.operatingHistory[(size_t) r];
                conductance[(size_t) r] = c.companion (c.reactances[(size_t) r], twoFs);
            }
            for (int r = 0; r < controls; ++r)
                operatingControls[(size_t) r] = c.operatingControls[(size_t) r];
            for (int r = 0; r < injections; ++r)
                operatingInjections[(size_t) r] = c.operatingInjections[(size_t) r];
            // A diode string's counts move with a switch
            for (int p = 0; p < controls; ++p)
                if (p < (int) c.parts.size() && parts[(size_t) p].kind == Part::diodes)
                    parts[(size_t) p].setCounts (c.parts[(size_t) p].forward, c.parts[(size_t) p].reverse);
        }

        void reset (State& st) const noexcept
        {
            st.s = history;
            st.w = operatingControls;
            st.previous = operatingControls;
            st.f = operatingInjections;
        }

        /** One sample, as Circuit::step(). */
        void step (State& st, double in, double* out) const noexcept
        {
            std::array<double, rows> z;
            for (int r = 0; r < rows; ++r)
            {
                double sum = constant[(size_t) r] + fromInput[(size_t) r] * in;
                const double* row = fromStates.data() + r * states;
                for (int col = 0; col < states; ++col)
                    sum += row[col] * st.s[(size_t) col];
                z[(size_t) r] = sum;
            }

            // Newton starts from the controls extrapolated from the last two samples, limited
            for (int c = 0; c < controls; ++c)
            {
                const double w = st.w[(size_t) c];
                st.w[(size_t) c] = parts[(size_t) ownerOf[(size_t) c]].limit (w, 2.0 * w - st.previous[(size_t) c]);
                st.previous[(size_t) c] = w;
            }

            for (int g = 0; g < groupCount; ++g)
            {
                const auto& slot = slots[(size_t) g];
                double target[controls];
                for (int r = 0; r < slot.controlCount; ++r)
                {
                    const int row = slot.firstControl + r;
                    double sum = z[(size_t) row];
                    const double* a = across.data() + row * injections;
                    for (int j = 0; j < injections; ++j)
                        sum += a[j] * st.f[(size_t) j];
                    target[r] = sum;
                }
                if (slot.kind == Slot::one)
                    solveOne (st, slot, target[0]);
                else if (slot.kind == Slot::transistors)
                {
                    if constexpr (controls >= 2)
                    {
                        if (slot.partCount == 1)
                            solveTransistors<1> (st, slot, target);
                        else if constexpr (controls >= 4)
                        {
                            if (slot.partCount == 2)
                                solveTransistors<2> (st, slot, target);
                            else if constexpr (controls >= 6)
                                solveTransistors<3> (st, slot, target);
                        }
                    }
                }
                else if (slot.kind == Slot::devices)
                {
                    if constexpr (controls >= 2)
                    {
                        if (slot.partCount == 1)
                            solveDevices<1> (st, slot, target);
                        else if constexpr (controls >= 4)
                        {
                            if (slot.partCount == 2)
                                solveDevices<2> (st, slot, target);
                            else if constexpr (controls >= 6)
                                solveDevices<3> (st, slot, target);
                        }
                    }
                }
                else
                    solveMixed (st, slot, target);
            }

            for (int r = 0; r < states + outputs; ++r)
            {
                double sum = z[(size_t) (controls + r)];
                const double* row = fromInjections.data() + r * injections;
                for (int col = 0; col < injections; ++col)
                    sum += row[col] * st.f[(size_t) col];
                if (r < states)
                    st.s[(size_t) r] = sum;
                else
                    out[r - states] = sum;
            }
        }

        /** How far a state has moved from another, in volts, as Circuit::distance(). */
        double distance (const State& a, const State& b) const noexcept
        {
            double worst = 0.0;
            for (int r = 0; r < states; ++r)
                worst = std::max (worst, std::abs (a.s[(size_t) r] - b.s[(size_t) r]) / conductance[(size_t) r]);
            for (int r = 0; r < controls; ++r)
                worst = std::max (worst, std::abs (a.w[(size_t) r] - b.w[(size_t) r]));
            return worst;
        }

    private:
        static constexpr int maxTransistors = std::max (1, controls / 2);

        struct Slot
        {
            enum Kind { one, transistors, devices, mixed } kind = one;
            int firstPart = 0, partCount = 0, firstControl = 0, controlCount = 0, firstInjection = 0, injectionCount = 0;
            std::uint64_t outside = 0;   // the earlier groups' injections its controls depend on
        };

        bool bound = false;
        int groupCount = 0;
        std::array<Slot, controls> slots {};
        std::array<Part, controls> parts {};
        std::array<int, controls> ownerOf {};   // each control's part
        std::array<double, rows * states> fromStates {};
        std::array<double, rows> fromInput {}, constant {};
        std::array<double, (states + outputs) * injections> fromInjections {};
        std::array<double, controls * injections> k {}, across {};
        std::array<double, controls * maxTransistors> jacobianF {}, jacobianR {};
        std::array<double, controls> inverseVt {}, inverseBetaF {}, inverseBetaR {};
        std::array<double, states> history {}, conductance {};
        std::array<double, controls> operatingControls {};
        std::array<double, injections> operatingInjections {};

        double inside (int control, int injection) const noexcept { return k[(size_t) (control * injections + injection)]; }

        /** One diode string or op-amp, as Circuit::solveOne() and solveOpAmp(). */
        void solveOne (State& st, const Slot& slot, double t) const noexcept
        {
            const auto& part = parts[(size_t) slot.firstPart];
            const int c = slot.firstControl, i = slot.firstInjection;
            const double kk = std::min (inside (c, i), 0.0);
            if (part.kind == Part::opAmp)
            {
                double lo = part.centre - part.swing, hi = part.centre + part.swing;
                const double a = part.gain / part.swing;
                double y = (part.centre + part.gain * t) / (1.0 - part.gain * kk);
                y = std::clamp (y, lo + 1e-12 * part.swing, hi - 1e-12 * part.swing);
                for (int iteration = 0; iteration < 40; ++iteration)
                {
                    const double th = std::tanh (a * (t + kk * y));
                    const double r = y - part.centre - part.swing * th;
                    const double slope = 1.0 - part.swing * a * kk * (1.0 - th * th);
                    const double step = -r / slope;
                    if (std::abs (step) < 1e-7 * part.swing)
                    {
                        y += step;
                        break;
                    }
                    if (r > 0.0) hi = y; else lo = y;
                    double next = y + step;
                    if (! (next > lo && next < hi))
                        next = 0.5 * (lo + hi);
                    y = next;
                }
                st.f[(size_t) i] = y;
                st.w[(size_t) c] = t + kk * y;
                return;
            }

            double lo = std::min (0.0, t), hi = std::max (0.0, t);
            double v = std::clamp (st.w[(size_t) c], lo, hi);
            double f = 0.0, df = 0.0;
            bool fresh = false;
            for (int iteration = 0; iteration < 60; ++iteration)
            {
                part.evaluate (&v, &f, &df);
                const double r = v - t - kk * f;
                const double step = -r / (1.0 - kk * df);
                if (std::abs (step) < junctionStep)
                {
                    v += step;
                    f += df * step;
                    fresh = true;
                    break;
                }
                if (r > 0.0) hi = v; else lo = v;
                double next = part.limit (v, v + step);
                if (! (next > lo && next < hi))
                    next = 0.5 * (lo + hi);
                v = next;
            }
            if (! fresh)
                part.evaluate (&v, &f, &df);
            st.w[(size_t) c] = v;
            st.f[(size_t) i] = f;
        }

        /** n x n, in place, by Gaussian elimination with partial pivoting: res becomes the
            solution. Unrolled, rows swapped by selection rather than branches. False if singular. */
        template <int n>
        static bool solveSmall (double* jac, double* res) noexcept
        {
            double inverses[n];
SATURATION_CIRCUIT_UNROLL
            for (int col = 0; col < n; ++col)
            {
                int pivot = col;
                double best = std::abs (jac[col * n + col]);
SATURATION_CIRCUIT_UNROLL
                for (int r = col + 1; r < n; ++r)
                {
                    const double a = std::abs (jac[r * n + col]);
                    pivot = a > best ? r : pivot;
                    best = a > best ? a : best;
                }
                if (! (best > 1e-300))
                    return false;
SATURATION_CIRCUIT_UNROLL
                for (int r = col + 1; r < n; ++r)
                {
                    const bool swap = pivot == r;
SATURATION_CIRCUIT_UNROLL
                    for (int c = col; c < n; ++c)
                    {
                        const double x = jac[col * n + c], y = jac[r * n + c];
                        jac[col * n + c] = swap ? y : x;
                        jac[r * n + c] = swap ? x : y;
                    }
                    const double x = res[col], y = res[r];
                    res[col] = swap ? y : x;
                    res[r] = swap ? x : y;
                }
                const double inverse = 1.0 / jac[col * n + col];
                inverses[col] = inverse;
SATURATION_CIRCUIT_UNROLL
                for (int r = col + 1; r < n; ++r)
                {
                    const double m = jac[r * n + col] * inverse;
SATURATION_CIRCUIT_UNROLL
                    for (int c = col + 1; c < n; ++c)
                        jac[r * n + c] -= m * jac[col * n + c];
                    res[r] -= m * res[col];
                }
            }
SATURATION_CIRCUIT_UNROLL
            for (int r = n - 1; r >= 0; --r)
            {
                double sum = res[r];
SATURATION_CIRCUIT_UNROLL
                for (int c = r + 1; c < n; ++c)
                    sum -= jac[r * n + c] * res[c];
                res[r] = sum * inverses[r];
            }
            return true;
        }

        /** As Circuit::solveMany() for count transistors alone: two junction controls each, three
            injections each (base to emitter, base to collector, collector to emitter). */
        template <int count>
        void solveTransistors (State& st, const Slot& slot, const double* target) const noexcept
        {
            constexpr int n = 2 * count;
            const int c0 = slot.firstControl, i0 = slot.firstInjection, p0 = slot.firstPart;
            double* w = st.w.data() + c0;
            double f[3 * count], gF[count], gR[count];
            const auto evaluate = [&]
            {
SATURATION_CIRCUIT_UNROLL
                for (int t = 0; t < count; ++t)
                {
                    const int p = p0 + t;
                    const double is = parts[(size_t) p].bjt.saturationCurrent, iv = inverseVt[(size_t) p];
                    const double ef = std::exp (std::min (w[2 * t] * iv, 80.0));
                    const double er = std::exp (std::min (w[2 * t + 1] * iv, 80.0));
                    const double iF = is * (ef - 1.0), iR = is * (er - 1.0);
                    gF[t] = is * iv * ef;
                    gR[t] = is * iv * er;
                    f[3 * t] = iF * inverseBetaF[(size_t) p];
                    f[3 * t + 1] = iR * inverseBetaR[(size_t) p];
                    f[3 * t + 2] = iF - iR;
                }
            };
            double previousWorst = 1e300;
            bool fresh = false;
            for (int iteration = 0; iteration < 100; ++iteration)
            {
                evaluate();
                double res[n], jac[n * n], worst = 0.0;
SATURATION_CIRCUIT_UNROLL
                for (int r = 0; r < n; ++r)
                {
                    const double* kr = k.data() + (c0 + r) * injections + i0;
                    double sum = target[r];
SATURATION_CIRCUIT_UNROLL
                    for (int j = 0; j < 3 * count; ++j)
                        sum += kr[j] * f[j];
                    res[r] = w[r] - sum;
                    worst = std::max (worst, std::abs (res[r]));
                    const double* jf = jacobianF.data() + (c0 + r) * maxTransistors;
                    const double* jr = jacobianR.data() + (c0 + r) * maxTransistors;
SATURATION_CIRCUIT_UNROLL
                    for (int t = 0; t < count; ++t)
                    {
                        // The tiny leaks evaluate() adds to the base currents' slopes, as Part::evaluate()
                        jac[r * n + 2 * t] = (r == 2 * t ? 1.0 : 0.0) - (gF[t] * jf[t] + kr[3 * t] * 1e-12);
                        jac[r * n + 2 * t + 1] = (r == 2 * t + 1 ? 1.0 : 0.0) - (gR[t] * jr[t] + kr[3 * t + 1] * 1e-12);
                    }
                }
                if (worst < 1e-11 || (worst < 1e-8 && worst > 0.5 * previousWorst))
                {
                    fresh = true;
                    break;
                }
                previousWorst = worst;

                if (! solveSmall<n> (jac, res))
                    break;

                bool small = true;
SATURATION_CIRCUIT_UNROLL
                for (int r = 0; r < n; ++r)
                    small = small && std::abs (res[r]) < junctionStep;
                if (small)
                {
SATURATION_CIRCUIT_UNROLL
                    for (int t = 0; t < count; ++t)
                    {
                        const int p = p0 + t;
                        const double dF = gF[t] * res[2 * t], dR = gR[t] * res[2 * t + 1];
                        f[3 * t] -= (gF[t] * inverseBetaF[(size_t) p] + 1e-12) * res[2 * t];
                        f[3 * t + 1] -= (gR[t] * inverseBetaR[(size_t) p] + 1e-12) * res[2 * t + 1];
                        f[3 * t + 2] -= dF - dR;
                    }
SATURATION_CIRCUIT_UNROLL
                    for (int r = 0; r < n; ++r)
                        w[r] -= res[r];
                    fresh = true;
                    break;
                }
SATURATION_CIRCUIT_UNROLL
                for (int r = 0; r < n; ++r)
                    w[r] = parts[(size_t) (p0 + r / 2)].limit (w[r], w[r] - std::clamp (res[r], -0.5, 0.5));
            }
            if (! fresh)
                evaluate();
SATURATION_CIRCUIT_UNROLL
            for (int j = 0; j < 3 * count; ++j)
                st.f[(size_t) (i0 + j)] = f[j];
        }

        /** As solveTransistors() for two-control parts of any kind (JFETs and triodes), each
            evaluated by Part::evaluate(): its three currents' slopes in both controls. */
        template <int count>
        void solveDevices (State& st, const Slot& slot, const double* target) const noexcept
        {
            constexpr int n = 2 * count;
            const int c0 = slot.firstControl, i0 = slot.firstInjection, p0 = slot.firstPart;
            double* w = st.w.data() + c0;
            double f[3 * count], df[6 * count];   // each part's currents, and their slopes (3 x 2)
            const auto evaluate = [&]
            {
SATURATION_CIRCUIT_UNROLL
                for (int t = 0; t < count; ++t)
                    parts[(size_t) (p0 + t)].evaluate (w + 2 * t, f + 3 * t, df + 6 * t);
            };
            double previousWorst = 1e300;
            bool fresh = false;
            for (int iteration = 0; iteration < 100; ++iteration)
            {
                evaluate();
                double res[n], jac[n * n], worst = 0.0;
SATURATION_CIRCUIT_UNROLL
                for (int r = 0; r < n; ++r)
                {
                    const double* kr = k.data() + (c0 + r) * injections + i0;
                    double sum = target[r];
SATURATION_CIRCUIT_UNROLL
                    for (int j = 0; j < 3 * count; ++j)
                        sum += kr[j] * f[j];
                    res[r] = w[r] - sum;
                    worst = std::max (worst, std::abs (res[r]));
SATURATION_CIRCUIT_UNROLL
                    for (int t = 0; t < count; ++t)
SATURATION_CIRCUIT_UNROLL
                        for (int c = 0; c < 2; ++c)
                        {
                            const double* d = df + 6 * t;
                            jac[r * n + 2 * t + c] = (r == 2 * t + c ? 1.0 : 0.0)
                                                   - (kr[3 * t] * d[c] + kr[3 * t + 1] * d[2 + c] + kr[3 * t + 2] * d[4 + c]);
                        }
                }
                if (worst < 1e-11 || (worst < 1e-8 && worst > 0.5 * previousWorst))
                {
                    fresh = true;
                    break;
                }
                previousWorst = worst;

                if (! solveSmall<n> (jac, res))
                    break;

                bool small = true;
SATURATION_CIRCUIT_UNROLL
                for (int r = 0; r < n; ++r)
                    small = small && std::abs (res[r]) < junctionStep;
                if (small)
                {
SATURATION_CIRCUIT_UNROLL
                    for (int t = 0; t < count; ++t)
SATURATION_CIRCUIT_UNROLL
                        for (int j = 0; j < 3; ++j)
                            f[3 * t + j] -= df[6 * t + 2 * j] * res[2 * t] + df[6 * t + 2 * j + 1] * res[2 * t + 1];
SATURATION_CIRCUIT_UNROLL
                    for (int r = 0; r < n; ++r)
                        w[r] -= res[r];
                    fresh = true;
                    break;
                }
SATURATION_CIRCUIT_UNROLL
                for (int r = 0; r < n; ++r)
                {
                    const auto& part = parts[(size_t) (p0 + r / 2)];
                    const double most = part.largestStep (r % 2);
                    w[r] = part.limit (w[r], w[r] - std::clamp (res[r], -most, most));
                }
            }
            if (! fresh)
                evaluate();
SATURATION_CIRCUIT_UNROLL
            for (int j = 0; j < 3 * count; ++j)
                st.f[(size_t) (i0 + j)] = f[j];
        }

        /** Single-control parts solved together (an op-amp with diodes in its feedback), as
            Circuit::solveMany(): a junction's unknown is its control voltage, an op-amp's its
            output. */
        void solveMixed (State& st, const Slot& slot, const double* target) const noexcept
        {
            const int size = slot.controlCount, c0 = slot.firstControl, i0 = slot.firstInjection, p0 = slot.firstPart;
            double f[controls], partial[controls];   // each part's injection, and its slope in its unknown
            bool withOpAmp = false;

            const auto evaluate = [&]
            {
                for (int a = 0; a < size; ++a)
                {
                    const auto& part = parts[(size_t) (p0 + a)];
                    if (part.kind == Part::opAmp)
                    {
                        f[a] = st.f[(size_t) (i0 + a)];
                        partial[a] = 1.0;
                    }
                    else
                        part.evaluate (&st.w[(size_t) (c0 + a)], f + a, partial + a);
                }
            };
            const auto linearPart = [&] (int row)
            {
                double sum = target[row];
                for (int j = 0; j < size; ++j)
                    sum += inside (c0 + row, i0 + j) * f[j];
                return sum;
            };

            evaluate();
            for (int a = 0; a < size; ++a)
            {
                const auto& owner = parts[(size_t) (p0 + a)];
                if (owner.kind != Part::opAmp)
                    continue;
                withOpAmp = true;
                const double self = inside (c0 + a, i0 + a), kk = std::min (self, 0.0);
                const double t = linearPart (a) - self * f[a];
                const double edge = (1.0 - 1e-6) * owner.swing;
                st.f[(size_t) (i0 + a)] = std::clamp ((owner.centre + owner.gain * t) / (1.0 - owner.gain * kk),
                                                      owner.centre - edge, owner.centre + edge);
            }

            double previousWorst = 1e300;
            bool fresh = false;
            const double stepTolerance = withOpAmp ? closeJunctionStep : junctionStep;
            for (int iteration = 0; iteration < 100; ++iteration)
            {
                evaluate();
                double res[controls], jac[controls * controls], worst = 0.0;
                for (int row = 0; row < size; ++row)
                {
                    const auto& owner = parts[(size_t) (p0 + row)];
                    const double sum = linearPart (row);
                    double diagonal = 1.0, sign = -1.0;
                    if (owner.kind == Part::opAmp)
                    {
                        st.w[(size_t) (c0 + row)] = sum;
                        const double u = (st.f[(size_t) (i0 + row)] - owner.centre) / owner.swing;
                        const double slope = owner.gain * (1.0 - u * u);
                        res[row] = sum - std::atanh (u) * owner.swing / owner.gain;
                        diagonal = -1.0 / slope;
                        sign = 1.0;
                        worst = std::max (worst, 1e-3 * std::abs (res[row]) * slope);
                    }
                    else
                    {
                        res[row] = st.w[(size_t) (c0 + row)] - sum;
                        worst = std::max (worst, std::abs (res[row]));
                    }
                    for (int col = 0; col < size; ++col)
                        jac[row * size + col] = (row == col ? diagonal : 0.0) + sign * inside (c0 + row, i0 + col) * partial[col];
                }

                if (worst < 1e-11 || (worst < 1e-8 && worst > 0.5 * previousWorst))
                {
                    fresh = true;
                    break;
                }
                previousWorst = worst;

                if (! solveAny (jac, res, size))
                    break;

                bool small = true;
                for (int a = 0; a < size; ++a)
                {
                    const auto& part = parts[(size_t) (p0 + a)];
                    small = small && std::abs (res[a]) < (part.kind == Part::opAmp ? 1e-7 * part.swing : stepTolerance);
                }
                if (small)
                {
                    for (int a = 0; a < size; ++a)
                    {
                        const auto& part = parts[(size_t) (p0 + a)];
                        if (part.kind == Part::opAmp)
                        {
                            double& y = st.f[(size_t) (i0 + a)];
                            const double closest = 1e-14 * part.swing;
                            y = std::clamp (y - res[a], part.centre - part.swing + closest, part.centre + part.swing - closest);
                        }
                        else
                        {
                            f[a] -= partial[a] * res[a];
                            st.w[(size_t) (c0 + a)] -= res[a];
                        }
                    }
                    fresh = true;
                    break;
                }

                for (int a = 0; a < size; ++a)
                {
                    const auto& part = parts[(size_t) (p0 + a)];
                    if (part.kind == Part::opAmp)
                    {
                        double& y = st.f[(size_t) (i0 + a)];
                        const double step = -res[a], lo = part.centre - part.swing, hi = part.centre + part.swing;
                        const double closest = 1e-14 * part.swing;
                        if (step > 0.0 && step > 0.5 * (hi - y))
                            y = hi - std::max ((hi - y) * std::exp (-step / (hi - y)), closest);
                        else if (step < 0.0 && -step > 0.5 * (y - lo))
                            y = lo + std::max ((y - lo) * std::exp (step / (y - lo)), closest);
                        else
                            y += step;
                        continue;
                    }
                    double& w = st.w[(size_t) (c0 + a)];
                    w = part.limit (w, w - std::clamp (res[a], -0.5, 0.5));
                }
            }

            if (! fresh)
                evaluate();
            for (int a = 0; a < size; ++a)
                if (parts[(size_t) (p0 + a)].kind != Part::opAmp)
                    st.f[(size_t) (i0 + a)] = f[a];
        }

        /** As solveSmall() for a size known only at run time (at most controls). */
        static bool solveAny (double* jac, double* res, int n) noexcept
        {
            for (int col = 0; col < n; ++col)
            {
                int pivot = col;
                double best = std::abs (jac[col * n + col]);
                for (int r = col + 1; r < n; ++r)
                    if (std::abs (jac[r * n + col]) > best)
                    {
                        best = std::abs (jac[r * n + col]);
                        pivot = r;
                    }
                if (! (best > 1e-300))
                    return false;
                if (pivot != col)
                {
                    for (int c = 0; c < n; ++c)
                        std::swap (jac[col * n + c], jac[pivot * n + c]);
                    std::swap (res[col], res[pivot]);
                }
                const double inverse = 1.0 / jac[col * n + col];
                for (int r = col + 1; r < n; ++r)
                {
                    const double m = jac[r * n + col] * inverse;
                    for (int c = col + 1; c < n; ++c)
                        jac[r * n + c] -= m * jac[col * n + c];
                    res[r] -= m * res[col];
                }
            }
            for (int r = n - 1; r >= 0; --r)
            {
                double sum = res[r];
                for (int c = r + 1; c < n; ++c)
                    sum -= jac[r * n + c] * res[c];
                res[r] = sum / jac[r * n + r];
            }
            return true;
        }
    };
};
} // namespace SaturationCircuit
