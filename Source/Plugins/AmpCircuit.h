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
#include <memory>
#include <utility>
#include <vector>

/**
    A whole tube amplifier solved as one circuit, sample by sample.

    - Netlist lists the parts: resistors, capacitors, inductors, ideal transformers, supplies, triodes,
      pairs of power pentodes and a transformer core.
    - Solver is a Netlist made ready to run at a rate. Capacitors and inductors become a history each;
      every tube and the core are solved together by Newton's method; resistors that a knob moves are
      folded into the matrices without allocating. The supplies' voltages are inputs that may change
      at every sample, and the current drawn from each comes back, so a power supply can run beside it.
*/
namespace AmpCircuit
{
//==============================================================================
// The tubes. Currents in amperes.

/** max (u, 0), rounded at the corner. */
inline double soft (double u, double sharpness, double& slope) noexcept
{
    const double z = sharpness * u;
    if (z > 40.0)  { slope = 1.0; return u; }
    if (z < -40.0) { slope = 0.0; return 0.0; }
    const double e = std::exp (z);
    slope = e / (1.0 + e);
    return std::log1p (e) / sharpness;
}

inline double powerLaw (double k, double sharpness, double exponent, double v, double& slope) noexcept
{
    double s = 0.0;
    const double u = soft (v, sharpness, s), y = u > 0.0 ? k * std::pow (u, exponent) : 0.0;
    slope = u > 0.0 ? y * exponent / u * s : 0.0;
    return y;
}

/** 0 at no plate voltage, near 1 where the plate collects everything; no corner at 0. */
inline double kneeLaw (double volts, double width, double exponent, double& slope) noexcept
{
    if (volts <= 0.0) { slope = 0.0; return 0.0; }
    constexpr double rounding = 4.0;
    const double root = std::sqrt (volts * volts + rounding * rounding), v = root - rounding;
    if (v < 1e-9) { slope = 0.0; return 0.0; }
    const double x = std::pow (v / width, exponent), e = std::exp (-x);
    slope = e * x * exponent / v * volts / root;
    return 1.0 - e;
}

/** A 12AX7: two triodes in parallel with their own amplification factors, fitted to the published
    plate curves (within 0.03 mA from 0.02 to 4.5 mA); the grid's current as measured by Dempwolf,
    Holters and Zoelzer (DAFx 2011). */
namespace Ecc83
{
    constexpr double sharpness = 5.0, exponent = 1.35736396, offset = 0.46421969;
    constexpr double strength[2] { 0.92356472e-3, 0.39856583e-3 }, inverseMu[2] { 1.0 / 113.60367898, 1.0 / 83.69551918 };

    inline double space (double v, double& slope) noexcept { return powerLaw (1.0, sharpness, exponent, v + offset, slope); }
    inline double grid (double v, double& slope) noexcept  { return powerLaw (6.177e-4, 9.901, 1.314, v, slope); }
    inline double knee (double v, double& slope) noexcept  { return kneeLaw (v, 6.0, 1.0, slope); }
}

/** An EL34, fitted to the published plate and transfer curves. The same law, never fitted to them,
    gives the data sheet's push-pull tables (45 to 100 W) within about 7%. */
namespace El34
{
    constexpr double strength = 1.92154e-3, mu = 11.7368, exponent = 1.63729, sharpness = 0.125277, offset = 0.527449;
    constexpr double kneeVolts = 57.8618, kneeExponent = 0.497562, early = 1.7279e-4;
    constexpr double screenShare = 0.14, screenRise = 0.22;   // the screen takes more as the plate's voltage falls

    inline double space (double v, double& slope) noexcept { return powerLaw (strength, sharpness, exponent, v + offset, slope); }
    inline double grid (double v, double& slope) noexcept  { return powerLaw (1.2e-3, 8.0, 1.4, v + 0.2, slope); }
    inline double knee (double v, double& slope) noexcept  { return kneeLaw (v, kneeVolts, kneeExponent, slope); }
}

//==============================================================================
/** A function of one voltage as cubic pieces; straight lines beyond the ends. */
class Table
{
public:
    template <typename Law>
    Table (double from, double to, int numPieces, Law&& law)
        : low (from), inverseStep (numPieces / (to - from)), pieces (numPieces), end (numPieces * (1.0 - 1e-15)), c ((size_t) numPieces)
    {
        const double step = (to - from) / numPieces;
        for (int k = 0; k < pieces; ++k)
        {
            double s0 = 0.0, s1 = 0.0;
            const double y0 = law (from + k * step, s0), y1 = law (from + (k + 1) * step, s1);
            s0 *= step;
            s1 *= step;
            c[(size_t) k] = { y0, s0, 3.0 * (y1 - y0) - 2.0 * s0 - s1, 2.0 * (y0 - y1) + s0 + s1 };
        }
    }

    double operator() (double x, double& slope) const noexcept
    {
        const double wanted = (x - low) * inverseStep, t = std::min (std::max (0.0, wanted), end);   // 0 if it isn't a number
        const int k = (int) t;
        const double* q = c[(size_t) k].data();
        const double f = t - k, rise = q[1] + f * (2.0 * q[2] + f * 3.0 * q[3]);
        slope = rise * inverseStep;
        return q[0] + f * (q[1] + f * (q[2] + f * q[3])) + rise * (wanted - t);
    }

private:
    double low, inverseStep;
    int pieces;
    double end;
    std::vector<std::array<double, 4>> c;
};

/** The tables, made once, off the audio thread. */
struct Laws
{
    Table triodeSpace { -12.0, 20.0, 8192, Ecc83::space }, triodeGrid { -4.0, 12.0, 4096, Ecc83::grid }, triodeKnee { 0.0, 256.0, 2048, Ecc83::knee },
          powerSpace { -80.0, 80.0, 8192, El34::space }, powerGrid { -4.0, 28.0, 4096, El34::grid }, powerKnee { 0.0, 1600.0, 12800, El34::knee };

    static const Laws& get() { static const Laws laws; return laws; }
};

//==============================================================================
/** A circuit: nodes (0 is ground) and what joins them. */
class Netlist
{
public:
    enum class Kind { triode, powerPair, core };

    struct Resistor    { int a, b; double ohms; };
    struct Element     { int a, b; double value; bool inductor; double theta; };
    struct Source      { int node; double volts; };
    struct Transformer { int a, b, c, d; double ratio; };   // v (a, b) = ratio x v (c, d)
    struct Port        { int a, b; };
    struct Device      { Kind kind; int port; double henries = 0.0, saturation = 0.0; };

    int node() noexcept { return ++nodes; }

    void resistor (int a, int b, double ohms) { resistors.push_back ({ a, b, ohms }); }

    /** A resistor that a knob moves; returns its index. */
    int variable (int a, int b, double ohms)  { variables.push_back ({ a, b, ohms }); return (int) variables.size() - 1; }

    void capacitor (int a, int b, double farads) { elements.push_back ({ a, b, farads, false, 0.5 }); }
    void inductor (int a, int b, double henries) { elements.push_back ({ a, b, henries, true, 0.5 }); }

    /** A tube's or the wiring's few picofarads: damped, as the trapezoidal rule would ring where a
        grid's current shorts them. */
    void stray (int a, int b, double farads)  { elements.push_back ({ a, b, farads, false, 0.7 }); }

    /** The first source is the audio input. Returns its index. */
    int source (int n, double volts)          { sources.push_back ({ n, volts }); return (int) sources.size() - 1; }

    void transformer (int a, int b, int c, int d, double ratio) { transformers.push_back ({ a, b, c, d, ratio }); }
    void output (int n)                       { outputs.push_back (n); }

    void triode (int plate, int grid, int cathode)
    {
        devices.push_back ({ Kind::triode, port (grid, cathode) });
        port (plate, cathode);
    }

    /** Two EL34s in parallel, their cathodes and suppressors at ground. */
    void powerPair (int plate, int grid, int screen)
    {
        devices.push_back ({ Kind::powerPair, port (grid, 0) });
        port (plate, 0);
        port (screen, 0);
    }

    /** A transformer's magnetizing inductance: linear, then a steep knee at saturation volt-seconds. */
    void core (int a, int b, double henries, double saturation)
    {
        Device d { Kind::core, port (a, b) };
        d.henries = henries;
        d.saturation = saturation;
        devices.push_back (d);
    }

    int nodes = 0;
    std::vector<Resistor> resistors, variables;
    std::vector<Element> elements;
    std::vector<Source> sources;
    std::vector<Transformer> transformers;
    std::vector<Port> ports;
    std::vector<Device> devices;
    std::vector<int> outputs;

private:
    int port (int a, int b) { ports.push_back ({ a, b }); return (int) ports.size() - 1; }
};

//==============================================================================
/** A Netlist ready to run, its sizes known at compile time. */
template <int numElements, int numPorts, int numVariables, int numSources, int numOutputs>
class Solver
{
public:
    /** What the circuit remembers, and the last solution, which the next one starts from. */
    struct State
    {
        double z[numElements] {}, v[numPorts] {}, v1[numPorts] {}, v2[numPorts] {}, i[numPorts] {}, flux = 0.0, coreVolts = 0.0;
        double source[numSources] {}, drawn[numSources] {}, out[numOutputs] {};
        long unsettled = 0, rounds = 0, factorisings = 0;   // for the tests
    };

    /** How close each sample settles, in volts at the least sensitive grid. */
    double tolerance = 5.0;

    /** Off the audio thread. Returns false if the netlist isn't the size expected, or has no solution. */
    bool prepare (const Netlist& n, double sampleRate)
    {
        if ((int) n.elements.size() != numElements || (int) n.ports.size() != numPorts || (int) n.variables.size() != numVariables
             || (int) n.sources.size() != numSources || (int) n.outputs.size() != numOutputs)
            return false;

        laws = &Laws::get();
        h = 1.0 / sampleRate;
        devices = n.devices;
        for (int k = 0; k < numElements; ++k)
        {
            const auto& e = n.elements[(size_t) k];
            conductance[k] = e.inductor ? e.theta * h / e.value : e.value / (e.theta * h);
        }
        for (const auto& d : devices)
            if (d.kind == Netlist::Kind::core)
            {
                inverseHenries = 1.0 / d.henries;
                inverseSaturation = 1.0 / d.saturation;
            }

        // How close each port has to be: a triode's grid counts for most
        for (const auto& d : devices)
        {
            closeness[d.port] = d.kind == Netlist::Kind::triode ? 1.0 / 2e-5 : d.kind == Netlist::Kind::powerPair ? 1.0 / 1e-3 : 1.0 / 2e-2;
            for (int k = 1; k < (d.kind == Netlist::Kind::triode ? 2 : d.kind == Netlist::Kind::powerPair ? 3 : 1); ++k)
                closeness[d.port + k] = d.kind == Netlist::Kind::triode ? 1.0 / 1e-3 : 1.0 / 2e-2;
        }

        variants.clear();
        variants.push_back (std::make_unique<Base>());
        chosen = 0;
        fillBase (n, conductance, false);
        double ohms[numVariables];
        for (int k = 0; k < numVariables; ++k)
        {
            ohms[k] = n.variables[(size_t) k].ohms;
            nominal[k] = 1.0 / ohms[k];
        }
        setVariables (ohms);
        return true;
    }

    /** Another form of the circuit prepared, for a switch: only its plain resistors and transformers may
        differ. The second is variant 1, and so on. Off the audio thread. */
    void addVariant (const Netlist& n)
    {
        assert ((int) n.elements.size() == numElements && (int) n.ports.size() == numPorts && (int) n.variables.size() == numVariables);
        const int before = std::exchange (chosen, (int) variants.size());
        variants.push_back (std::make_unique<Base>());
        fillBase (n, conductance, false);
        chosen = before;
    }

    /** Takes effect with the next setVariables. Real-time. */
    void choose (int variant) noexcept { chosen = std::clamp (variant, 0, (int) variants.size() - 1); }

    /** The knobs' resistors, in the netlist's order. Real-time. */
    void setVariables (const double (&ohms)[numVariables]) noexcept
    {
        // Each is its first value with the change beside it, a conductance D whose current is D times
        // its voltage: with v = A u + K D v, v = (1 - K D)^-1 A u
        const auto& base = variants[(size_t) chosen]->column;
        double M[numVariables][numVariables + columns], D[numVariables];
        for (int k = 0; k < numVariables; ++k)
            D[k] = 1.0 / ohms[k] - nominal[k];
        for (int r = 0; r < numVariables; ++r)
        {
            for (int c = 0; c < numVariables; ++c)
                M[r][c] = (r == c ? 1.0 : 0.0) - base[columns + c][rows + r] * D[c];
            for (int c = 0; c < columns; ++c)
                M[r][numVariables + c] = base[c][rows + r];
        }
        for (int k = 0; k < numVariables; ++k)
        {
            int best = k;
            for (int r = k + 1; r < numVariables; ++r)
                if (std::abs (M[r][k]) > std::abs (M[best][k]))
                    best = r;
            if (best != k)
                for (int c = 0; c < numVariables + columns; ++c)
                    std::swap (M[k][c], M[best][c]);
            const double q = 1.0 / M[k][k];
            for (int c = k; c < numVariables + columns; ++c)
                M[k][c] *= q;
            for (int r = 0; r < numVariables; ++r)
                if (const double f = M[r][k]; r != k && f != 0.0)
                    for (int c = k; c < numVariables + columns; ++c)
                        M[r][c] -= f * M[k][c];
        }
        for (int c = 0; c < columns; ++c)
        {
            std::copy (base[c], base[c] + rows, matrix[c]);
            for (int k = 0; k < numVariables; ++k)
            {
                const double current = D[k] * M[k][numVariables + c];
                for (int r = 0; r < rows; ++r)
                    matrix[c][r] += base[columns + k][r] * current;
            }
        }
        refresh = true;
    }

    /** The circuit at rest with these source voltages: fills in the state, with the current drawn from
        each source. Off the audio thread. Returns false if it finds no solution. */
    bool rest (const Netlist& n, const double (&volts)[numSources], State& s)
    {
        // The same circuit with the capacitors open and the inductors all but shorts. The knobs carry
        // no direct current here except the ones whose total never changes, so any setting will do.
        double open[numElements];
        for (int k = 0; k < numElements; ++k)
            open[k] = n.elements[(size_t) k].inductor ? 1e4 : 1e-13;
        fillBase (n, open, true);
        const auto& base = variants[(size_t) chosen]->column;
        for (int c = 0; c < columns; ++c)
            std::copy (base[c], base[c] + rows, matrix[c]);

        s = State {};
        bool found = true;
        resting = true;
        for (int step = 1; step <= 20; ++step)
        {
            double sum[stride] {};
            for (int k = 0; k < numSources; ++k)
                for (int r = 0; r < rows; ++r)
                    sum[r] += matrix[numElements + k][r] * volts[k] * step / 20.0;
            found = newton (s, sum, 2000, true);
            finish (s, sum);
        }
        resting = false;

        // What the elements hold: rows give the element's voltage here
        for (int e = 0; e < numElements; ++e)
        {
            const double v = restingVolts[e];
            s.z[e] = n.elements[(size_t) e].inductor ? -1e4 * v : conductance[e] * v;
        }
        s.flux = 0.0;
        s.coreVolts = 0.0;
        std::copy (volts, volts + numSources, s.source);
        std::copy (s.v, s.v + numPorts, s.v1);
        std::copy (s.v, s.v + numPorts, s.v2);

        fillBase (n, conductance, false);
        double ohms[numVariables];
        for (int k = 0; k < numVariables; ++k)
            ohms[k] = 1.0 / nominal[k];
        setVariables (ohms);
        return found;
    }

    /** One sample, with s.source holding every source's voltage; s.out and s.drawn are the results. */
    void step (State& s) noexcept
    {
        alignas (16) double sum[stride] {}, from[numElements + numSources];
        std::copy (s.z, s.z + numElements, from);
        std::copy (s.source, s.source + numSources, from + numElements);
        addColumns<0, stride, numElements + numSources> (sum, matrix, from);

        // Started where the last three samples lead
        for (int k = 0; k < numPorts; ++k)
        {
            const double guess = 3.0 * (s.v[k] - s.v1[k]) + s.v2[k];
            s.v2[k] = s.v1[k];
            s.v1[k] = s.v[k];
            s.v[k] = guess;
        }
        if (! newton (s, sum, 14, false))
        {
            std::copy (s.v1, s.v1 + numPorts, s.v);
            refresh = true;
            if (! newton (s, sum, 150, true))
            {
                ++s.unsettled;
                std::copy (s.v1, s.v1 + numPorts, s.v);
                evaluate (s);
            }
            refresh = true;
        }
        finish (s, sum);
        std::copy (sum + numPorts, sum + numPorts + numElements, s.z);
        s.flux += 0.5 * h * (s.v[corePort()] + s.coreVolts);
        s.coreVolts = s.v[corePort()];
    }

private:
    static constexpr int rows = numPorts + numElements + numSources + numOutputs, columns = numElements + numSources + numPorts;
    static constexpr int stride = (rows + 3) / 4 * 4, side = (numPorts + 3) / 4 * 4;

    /** sum += the columns times c, over rows from..to: a few rows at a time down all the columns, which
        keeps their sums in registers. */
    template <int from, int to, int count, typename Number, int length>
    static void addColumns (Number* __restrict sum, const Number (*column)[length], const Number* __restrict c) noexcept
    {
        // Enough rows that the sums don't wait on each other, and no more than the registers hold
        constexpr int most = 192 / (int) sizeof (Number), rest = to - from;
        constexpr int size = rest <= most ? rest : rest < 2 * most ? (rest + 1) / 2 : most;
        addRows<size, count> (sum + from, column, from, c);
        if constexpr (size < rest)
            addColumns<from + size, to, count> (sum, column, c);
    }

    template <int size, int count, typename Number, int length>
    static void addRows (Number* __restrict sum, const Number (*column)[length], int from, const Number* __restrict c) noexcept
    {
        Number total[size];
        for (int r = 0; r < size; ++r)
            total[r] = sum[r];
        for (int k = 0; k < count; ++k)
        {
            const Number* __restrict a = column[k] + from;
            const Number by = c[k];
            for (int r = 0; r < size; ++r)
                total[r] += a[r] * by;
        }
        for (int r = 0; r < size; ++r)
            sum[r] = total[r];
    }

    int corePort() const noexcept { return numPorts - 1; }   // the core is the last device

    /** Adds the devices' currents to everything after the ports. */
    void finish (State& s, double* sum) noexcept
    {
        addColumns<numPorts, stride, numPorts> (sum, matrix + numElements + numSources, s.i);
        const double* x = sum + numPorts + numElements;
        for (int k = 0; k < numSources; ++k)
            s.drawn[k] = -x[k];
        std::copy (x + numSources, x + numSources + numOutputs, s.out);
        if (resting)
            std::copy (sum + numPorts, sum + numPorts + numElements, restingVolts);
    }

    /** What one source of each kind does to everything, by inverting the circuit's nodal matrix. */
    void fillBase (const Netlist& n, const double* g, bool atRest)
    {
        const int numTransformers = (int) n.transformers.size(), size = n.nodes + numSources + numTransformers;
        std::vector<double> m ((size_t) (size * size), 0.0), inverted ((size_t) (size * size), 0.0);
        const auto put = [&] (int r, int c, double v) { if (r > 0 && c > 0) m[(size_t) ((r - 1) * size + c - 1)] += v; };
        const auto join = [&] (int a, int b, double v) { put (a, a, v); put (b, b, v); put (a, b, -v); put (b, a, -v); };
        for (const auto& r : n.resistors) join (r.a, r.b, 1.0 / r.ohms);
        for (const auto& r : n.variables) join (r.a, r.b, 1.0 / r.ohms);
        for (int e = 0; e < numElements; ++e) join (n.elements[(size_t) e].a, n.elements[(size_t) e].b, g[e]);
        for (int k = 1; k <= n.nodes; ++k) put (k, k, 1e-13);
        int row = n.nodes + 1;
        const int firstSource = row;
        for (const auto& s : n.sources)
        {
            put (s.node, row, 1.0);
            put (row, s.node, 1.0);
            ++row;
        }
        for (const auto& t : n.transformers)
        {
            put (t.a, row, 1.0); put (t.b, row, -1.0); put (t.c, row, -t.ratio); put (t.d, row, t.ratio);
            put (row, t.a, 1.0); put (row, t.b, -1.0); put (row, t.c, -t.ratio); put (row, t.d, t.ratio);
            ++row;
        }

        // Gauss-Jordan with row exchanges
        for (int k = 0; k < size; ++k)
            inverted[(size_t) (k * size + k)] = 1.0;
        for (int k = 0; k < size; ++k)
        {
            int best = k;
            for (int r = k + 1; r < size; ++r)
                if (std::abs (m[(size_t) (r * size + k)]) > std::abs (m[(size_t) (best * size + k)]))
                    best = r;
            for (int c = 0; c < size && best != k; ++c)
            {
                std::swap (m[(size_t) (k * size + c)], m[(size_t) (best * size + c)]);
                std::swap (inverted[(size_t) (k * size + c)], inverted[(size_t) (best * size + c)]);
            }
            const double q = 1.0 / m[(size_t) (k * size + k)];
            for (int c = 0; c < size; ++c)
            {
                m[(size_t) (k * size + c)] *= q;
                inverted[(size_t) (k * size + c)] *= q;
            }
            for (int r = 0; r < size; ++r)
            {
                const double f = m[(size_t) (r * size + k)];
                if (r == k || f == 0.0)
                    continue;
                for (int c = 0; c < size; ++c)
                {
                    m[(size_t) (r * size + c)] -= f * m[(size_t) (k * size + c)];
                    inverted[(size_t) (r * size + c)] -= f * inverted[(size_t) (k * size + c)];
                }
            }
        }

        auto& base = variants[(size_t) chosen]->column;
        std::vector<double> x ((size_t) size + 1);
        const auto solve = [&] (int a, int b, double sign)   // the circuit's answer to a current into a and out of b
        {
            for (int r = 1; r <= size; ++r)
                x[(size_t) r] = sign * ((a > 0 ? inverted[(size_t) ((r - 1) * size + a - 1)] : 0.0) - (b > 0 ? inverted[(size_t) ((r - 1) * size + b - 1)] : 0.0));
        };
        const auto across = [&] (int a, int b) { return (a > 0 ? x[(size_t) a] : 0.0) - (b > 0 ? x[(size_t) b] : 0.0); };
        const auto store = [&] (double* column, int own)
        {
            for (int p = 0; p < numPorts; ++p)
                column[p] = across (n.ports[(size_t) p].a, n.ports[(size_t) p].b);
            for (int e = 0; e < numElements; ++e)
            {
                const auto& el = n.elements[(size_t) e];
                const double v = across (el.a, el.b), self = e == own ? 1.0 : 0.0, ratio = (1.0 - el.theta) / el.theta;
                column[numPorts + e] = atRest ? v : el.inductor ? self - h / el.value * v : (1.0 + ratio) * g[e] * v - ratio * self;
            }
            for (int k = 0; k < numSources; ++k)
                column[numPorts + numElements + k] = x[(size_t) (firstSource + k)];
            for (int k = 0; k < numOutputs; ++k)
                column[numPorts + numElements + numSources + k] = across (n.outputs[(size_t) k], 0);
            for (int k = 0; k < numVariables; ++k)
                column[rows + k] = across (n.variables[(size_t) k].a, n.variables[(size_t) k].b);
        };
        for (int e = 0; e < numElements; ++e)  { solve (n.elements[(size_t) e].a, n.elements[(size_t) e].b, 1.0); store (base[e], e); }
        for (int k = 0; k < numSources; ++k)   { solve (firstSource + k, 0, 1.0); store (base[numElements + k], -1); }
        for (int p = 0; p < numPorts; ++p)     { solve (n.ports[(size_t) p].a, n.ports[(size_t) p].b, -1.0); store (base[numElements + numSources + p], -1); }
        for (int k = 0; k < numVariables; ++k) { solve (n.variables[(size_t) k].a, n.variables[(size_t) k].b, -1.0); store (base[columns + k], -1); }
    }

    /** Every device's currents at s.v, and their slopes. */
    void evaluate (State& s) noexcept
    {
        for (const auto& d : devices)
        {
            const int p = d.port;
            const double* v = s.v + p;
            double* i = s.i + p;
            auto& g = slope;
            if (d.kind == Netlist::Kind::triode)
            {
                // The law is the cathode's current; what the grid takes doesn't reach the plate
                double s1 = 0.0, s2 = 0.0, sg = 0.0, sk = 0.0;
                const double plate = std::max (v[1], 0.0);
                const double space = Ecc83::strength[0] * laws->triodeSpace (v[0] + plate * Ecc83::inverseMu[0], s1)
                                   + Ecc83::strength[1] * laws->triodeSpace (v[0] + plate * Ecc83::inverseMu[1], s2);
                s1 *= Ecc83::strength[0];
                s2 *= Ecc83::strength[1];
                const double knee = plate < 200.0 ? laws->triodeKnee (plate, sk) : 1.0, grid = v[0] > -4.0 ? laws->triodeGrid (v[0], sg) : 0.0;
                i[0] = grid + 1e-10 * v[0];
                i[1] = space * knee + 1e-9 * v[1];
                g[p][0] = sg + 1e-10;
                g[p + 1][0] = (s1 + s2) * knee;
                g[p + 1][1] = v[1] > 0.0 ? (s1 * Ecc83::inverseMu[0] + s2 * Ecc83::inverseMu[1]) * knee + space * sk + 1e-9 : 1e-9;
            }
            else if (d.kind == Netlist::Kind::powerPair)
            {
                double ss = 0.0, sk = 0.0, sg = 0.0;
                const double plate = std::max (v[1], 0.0), a = 1.0 / El34::mu;
                const double space = 2.0 * laws->powerSpace (v[0] + v[2] * a, ss), gm = 2.0 * ss;
                const double knee = laws->powerKnee (plate, sk), early = 1.0 + plate * El34::early;
                const double share = El34::screenShare + El34::screenRise * (1.0 - knee);
                i[0] = 2.0 * laws->powerGrid (v[0], sg) + 1e-10 * v[0];
                i[1] = space * knee * early + 1e-8 * v[1];
                i[2] = space * share;
                g[p][0] = 2.0 * sg + 1e-10;
                g[p + 1][0] = gm * knee * early;
                g[p + 1][2] = gm * a * knee * early;
                g[p + 1][1] = (v[1] > 0.0 ? space * (sk * early + knee * El34::early) : 0.0) + 1e-8;
                g[p + 2][0] = gm * share;
                g[p + 2][2] = gm * a * share;
                g[p + 2][1] = v[1] > 0.0 ? -space * El34::screenRise * sk : 0.0;
            }
            else if (resting)
            {
                i[0] = 1e2 * v[0];
                g[p][0] = 1e2;
            }
            else
            {
                const double flux = s.flux + 0.5 * h * (v[0] + s.coreVolts), q = flux * inverseSaturation, q2 = q * q, q6 = q2 * q2 * q2;
                i[0] = flux * (1.0 + q6) * inverseHenries;
                g[p][0] = (1.0 + 7.0 * q6) * inverseHenries * 0.5 * h;
            }
        }
    }

    const double* gain (int port) const noexcept { return matrix[numElements + numSources + port]; }

    /** Newton's method from s.v, its factors kept from sample to sample for as long as they lead there
        quickly. False if it didn't settle. */
    bool newton (State& s, const double* open, int most, bool careful) noexcept
    {
        double last = 1e30, before = 1e30, share = 1.0, tried[numPorts] {}, start[numPorts] {};
        for (int round = 0; round < most; ++round)
        {
            ++s.rounds;
            evaluate (s);
            alignas (16) double f[side] {};
            for (int r = 0; r < numPorts; ++r)
                f[r] = open[r] - s.v[r];
            addColumns<0, side, numPorts> (f, matrix + numElements + numSources, s.i);

            // Carefully: half as far along the last step for as long as what the same slopes would have
            // next is no smaller than that step was. What's left over itself says little: at the
            // follower's grid it's thousands of volts for a millivolt out of place
            if (careful && round > 0)
            {
                alignas (16) double next[side] {};
                correct (next, f);
                double size = 0.0;
                for (int r = 0; r < numPorts; ++r)
                    size += next[r] * next[r] * closeness[r] * closeness[r];
                if (! (size < before) && share > 1e-4)
                {
                    share *= 0.5;
                    for (int r = 0; r < numPorts; ++r)
                        s.v[r] = start[r] + share * tried[r];
                    continue;
                }
                share = 1.0;
            }
            const bool fresh = refresh || careful;
            if (fresh)
            {
                ++s.factorisings;
                if (! factorise())
                    return false;
                refresh = false;
            }
            alignas (16) double d[side] {};
            correct (d, f);
            if (! fresh && round > 0)
                improve (d, tried);

            double error = 0.0, big = 0.0;
            before = 0.0;
            for (int r = 0; r < numPorts; ++r)
            {
                before += d[r] * d[r] * closeness[r] * closeness[r];
                error = std::max (error, std::abs (d[r]) * closeness[r]);
                big = std::max (big, std::abs (d[r]));
            }
            if (! (big < 1e9) || ! std::isfinite (before))     // big passes over what isn't a number
                return false;
            const double scale = careful ? std::min (1.0, 50.0 / std::max (big, 1e-12)) : 1.0;
            for (int r = 0; r < numPorts; ++r)
            {
                start[r] = s.v[r];
                tried[r] = scale * d[r];
                s.v[r] += tried[r];
            }

            // With new factors, what's left is about this correction squared
            if (scale >= 1.0 && error < (fresh ? 20.0 : 1.0) * tolerance)
            {
                for (const auto& part : devices)
                {
                    const int p = part.port, size = part.kind == Netlist::Kind::triode ? 2 : part.kind == Netlist::Kind::powerPair ? 3 : 1;
                    for (int r = 0; r < size; ++r)
                        for (int c = 0; c < size; ++c)
                            s.i[p + r] += slope[p + r][c] * d[p + c];
                }
                if (round > 10)
                    refresh = true;
                return true;
            }
            if (error > last)
                refresh = true;
            last = error;
        }
        refresh = true;
        return false;
    }

    /** Broyden's update: the kept inverse put right along the last step, from the correction still left
        after it, which is far cheaper than new factors. next is that correction, and becomes the
        better one the new inverse gives. */
    void improve (double* next, const double* step) noexcept
    {
        alignas (16) float weighed[side] {}, change[side] {};
        double all = 0.0, done = 0.0;
        for (int r = 0; r < numPorts; ++r)
        {
            const double w = step[r] * closeness[r] * closeness[r];
            all += w * step[r];
            done += w * (step[r] - next[r]);
        }
        if (! (done > 0.2 * all))
        {
            refresh = true;
            return;
        }
        for (int r = 0; r < numPorts; ++r)
        {
            weighed[r] = (float) (step[r] * closeness[r] * closeness[r] / done);
            change[r] = (float) next[r];
        }
        double left = 0.0;
        for (int r = 0; r < numPorts; ++r)
            left += next[r] * next[r] * closeness[r] * closeness[r];
        if (left > 0.03 * 0.03 * all)   // not worth it where the inverse is this good already
            for (auto& column : inverse)
            {
                float along[side], sum = 0.0f;
                for (int r = 0; r < side; ++r)
                    along[r] = weighed[r] * column[r];
                for (int r = side / 2; r < side; ++r)
                    along[r - side / 2] += along[r];
                for (int r = 0; r < side / 2; ++r)
                    sum += along[r];
                for (int r = 0; r < side; ++r)
                    column[r] += change[r] * sum;
            }
        for (int r = 0; r < numPorts; ++r)
            next[r] *= all / done;
    }

    /** d = the inverse times f. Single precision will do: it only steers the steps, and what's left over
        is worked out in full. */
    void correct (double* d, const double* f) const noexcept
    {
        alignas (16) float sum[side] {}, from[numPorts];
        for (int r = 0; r < numPorts; ++r)
            from[r] = (float) f[r];
        addColumns<0, side, numPorts> (sum, inverse, from);
        for (int r = 0; r < numPorts; ++r)
            d[r] = (double) sum[r];
    }

    /** The inverse of 1 - K J, by columns: Gauss-Jordan in place, with exchanges, whole columns at a
        time, so every inner loop has the same length. */
    bool factorise() noexcept
    {
        for (const auto& d : devices)
        {
            const int p = d.port, size = d.kind == Netlist::Kind::triode ? 2 : d.kind == Netlist::Kind::powerPair ? 3 : 1;
            for (int c = 0; c < size; ++c)
            {
                double m[side] {};
                for (int r = 0; r < size; ++r)
                    if (const double g = slope[p + r][c]; g != 0.0)
                    {
                        const double* k = gain (p + r);
                        for (int x = 0; x < numPorts; ++x)
                            m[x] -= k[x] * g;
                    }
                m[p + c] += 1.0;
                for (int x = 0; x < side; ++x)
                    inverse[p + c][x] = (float) m[x];
            }
        }

        // Four pivots at a time: with each, the ones before it in its four are kept as they'd be after it,
        // so every other column takes all four at once: m - m[k] p0 - m[k + 1] p1 - ...
        constexpr int group = 4;
        int from[numPorts];
        for (int first = 0; first < numPorts; first += group)
        {
            const int size = std::min (group, numPorts - first);
            alignas (16) float p[group][side] {};
            for (int j = 0; j < size; ++j)
            {
                const int k = first + j;
                int best = k;
                float most = -1.0f;
                for (int c = k; c < numPorts; ++c)
                {
                    float v = inverse[c][k];
                    for (int i = 0; i < j; ++i)
                        v -= inverse[c][first + i] * p[i][k];
                    if (std::abs (v) > most)
                    {
                        most = std::abs (v);
                        best = c;
                    }
                }
                if (! (most > 1e-30f))
                    return false;
                from[k] = best;
                if (best != k)
                    std::swap (inverse[k], inverse[best]);

                float* __restrict pivot = p[j];
                std::copy (inverse[k], inverse[k] + side, pivot);
                for (int i = 0; i < j; ++i)
                    pivot[first + i] = 0.0f;
                for (int i = 0; i < j; ++i)
                    for (int r = 0; r < side; ++r)
                        pivot[r] -= inverse[k][first + i] * p[i][r];
                const float q = 1.0f / pivot[k];
                pivot[k] = 1.0f;
                for (int r = 0; r < side; ++r)
                    pivot[r] *= q;
                for (int i = 0; i < j; ++i)
                {
                    const float f = p[i][k];
                    p[i][k] = 0.0f;
                    for (int r = 0; r < side; ++r)
                        p[i][r] -= f * pivot[r];
                }
            }
            for (int c = 0; c < numPorts; ++c)
            {
                float* __restrict m = inverse[c];
                if (c >= first && c < first + size)
                {
                    std::copy (p[c - first], p[c - first] + side, m);
                    continue;
                }
                float f[group] {};
                for (int i = 0; i < size; ++i)
                    f[i] = std::exchange (m[first + i], 0.0f);
                for (int r = 0; r < side; ++r)
                    m[r] = m[r] - f[0] * p[0][r] - f[1] * p[1][r] - f[2] * p[2][r] - f[3] * p[3][r];
            }
        }
        for (int k = numPorts; --k >= 0;)
            if (from[k] != k)
                for (auto& m : inverse)
                    std::swap (m[k], m[from[k]]);
        return true;
    }

    // By column: the elements' histories, the sources and the ports' currents (then the knobs'
    // resistors'); by row: the ports, the next histories, the sources' currents and the outputs
    alignas (16) double matrix[columns][stride] {};
    struct Base { alignas (16) double column[columns + numVariables][rows + numVariables] {}; };
    std::vector<std::unique_ptr<Base>> variants;   // before the knobs' resistors are folded in
    int chosen = 0;
    alignas (16) float inverse[numPorts][side] {};
    double conductance[numElements] {}, nominal[numVariables] {}, closeness[numPorts] {}, slope[numPorts][3] {}, restingVolts[numElements] {};
    double h = 1.0 / 48000.0, inverseHenries = 0.0, inverseSaturation = 1.0;
    bool refresh = true, resting = false;
    std::vector<Netlist::Device> devices;
    const Laws* laws = nullptr;
};
}
