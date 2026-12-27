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
#include <cstring>
#include <memory>
#include <vector>

/**
    Whole tube circuits, solved sample by sample.

    - Netlist describes a circuit: resistors, capacitors, inductors, transformers, supplies and tubes.
      It finds the circuit's operating point and its matrices, before the audio starts.
    - System is a Netlist made ready to run: one state per capacitor or inductor (the trapezoidal
      rule), with every tube, diode and transformer core solved together by Newton's method. Resistors
      that a control moves are folded into the matrices (setResistors), without allocating.
    - System::State is what one channel keeps; channels share the System.
*/
namespace TubeCircuit
{
/** A triode as several sections in parallel with their own amplification factors, which gives remote
    cutoff; fitted to the published plate curves. */
struct Triode
{
    int count;
    double sharpness, exponent, offset;
    std::array<double, 9> G, mu;
};

/** A beam power tube: the plate and screen currents follow the grid and screen. */
struct Beam
{
    double K, mu, exponent, sharpness, knee, early;
};

inline constexpr Triode tube6386 { 9, 3.45008, 1.32043, -0.778458,
                                   { 0.00101681, 0.000845164, 0.0004938, 0.000231389, 9.92182e-05, 4.4419e-05, 2.36891e-05, 1.71713e-05, 1.93023e-05 },
                                   { 31.7058, 24.2051, 18.4789, 14.1073, 10.7699, 8.22206, 6.27696, 4.79201, 3.65836 } };
inline constexpr Triode tube12AT7 { 4, 3.12966, 1.52086, 0.676554,
                                    { 0.00139672, 0.00091098, 8.39252e-05, 0.000432452 }, { 105.135, 74.5925, 52.9227, 37.5482 } };
inline constexpr Triode tube12AX7 { 3, 1292.45, 1.47726, 0.593092,
                                    { 2.17616e-05, 0.000706633, 0.000385346 }, { 157.406, 115.504, 84.757 } };
inline constexpr Triode tube12AU7 { 4, 21160.4, 1.42199, 0.417187,
                                    { 0.000316559, 0.000202168, 0.000327025, 0.000292411 }, { 35.9837, 26.7124, 19.8298, 14.7206 } };
inline constexpr Beam tube6V6 { 0.00108413, 9.6552, 1.38019, 0.21201, 14.7279, 0.000526834 };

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

// The laws, each its current and slope: a section of a triode, the grids, a diode, and the beam
// tube's control, knee and screen
inline double sectionLaw (const Triode& t, double v, double& slope) noexcept
{
    double s = 0.0;
    const double u = soft (v + t.offset, t.sharpness, s), y = u > 0.0 ? std::pow (u, t.exponent) : 0.0;
    slope = u > 0.0 ? y * t.exponent / u * s : 0.0;
    return y;
}

inline double gridLaw (double k, double from, double v, double& slope) noexcept
{
    double s = 0.0;
    const double u = soft (v + from, 10.0, s), q = u > 0.0 ? k * std::pow (u, 0.4) : 0.0;
    slope = 1.4 * q * s + 1e-10;
    return q * u + 1e-10 * v;
}

inline double triodeGridLaw (double v, double& slope) noexcept { return gridLaw (6e-4, 0.2, v, slope); }
inline double beamGridLaw (double v, double& slope) noexcept   { return gridLaw (1.2e-3, 0.0, v, slope); }

inline double diodeLaw (double v, double& slope) noexcept
{
    double s = 0.0;
    const double u = soft (v, 15.0, s), q = 1.9e-3 * std::sqrt (u);
    slope = 1.5 * q * s + 1e-10;
    return q * u + 1e-10 * v;
}

inline double beamLaw (double v, double& slope) noexcept
{
    double s = 0.0;
    const double u = soft (v, tube6V6.sharpness, s), y = u > 0.0 ? tube6V6.K * std::pow (u, tube6V6.exponent) : 0.0;
    slope = u > 0.0 ? y * tube6V6.exponent / u * s : 0.0;
    return y;
}

inline double beamKnee (double v, double& slope) noexcept
{
    const double r = std::sqrt (std::max (v, 0.0) / tube6V6.knee), e = std::exp (-r * r * r);
    slope = 1.5 * r / tube6V6.knee * e;
    return 1.0 - e;
}

inline double beamScreen (double v, double& slope) noexcept
{
    const double e = std::exp (-v / 40.0);
    slope = -0.255 / 40.0 * e;
    return 0.085 * (1.0 + 3.0 * e);
}

//==============================================================================
/** A function of one voltage as cubic pieces; straight lines beyond the ends. */
class Table
{
public:
    template <typename Law>
    Table (double from, double to, int numPieces, Law&& law)
        : low (from), inverseStep (numPieces / (to - from)), pieces (numPieces), c ((size_t) numPieces * 4)
    {
        const double step = (to - from) / numPieces;
        for (int k = 0; k < pieces; ++k)
        {
            double s0 = 0.0, s1 = 0.0;
            const double y0 = law (from + k * step, s0), y1 = law (from + (k + 1) * step, s1);
            s0 *= step;
            s1 *= step;
            double* q = &c[(size_t) k * 4];
            q[0] = y0;
            q[1] = s0;
            q[2] = 3.0 * (y1 - y0) - 2.0 * s0 - s1;
            q[3] = 2.0 * (y0 - y1) + s0 + s1;
        }
    }

    double operator() (double x, double& slope) const noexcept
    {
        const double t = (x - low) * inverseStep;
        const int k = t > 0.0 ? (t >= pieces ? pieces - 1 : (int) t) : 0;
        const double f = t - k;
        const double* q = &c[(size_t) k * 4];
        if (t < 0.0)
        {
            slope = q[1] * inverseStep;
            return q[0] + q[1] * t;
        }
        if (t > pieces)
        {
            const double d = q[1] + 2.0 * q[2] + 3.0 * q[3];
            slope = d * inverseStep;
            return q[0] + q[1] + q[2] + q[3] + d * (f - 1.0);
        }
        slope = (q[1] + f * (2.0 * q[2] + f * 3.0 * q[3])) * inverseStep;
        return q[0] + f * (q[1] + f * (q[2] + f * q[3]));
    }

private:
    double low, inverseStep;
    int pieces;
    std::vector<double> c;
};

/** The tables, made once: the first time a System is prepared, off the audio thread. */
struct Laws
{
    Table triodeGrid { -5.0, 11.0, 1024, triodeGridLaw }, beamGrid { -5.0, 11.0, 1024, beamGridLaw },
          diode { -3.0, 13.0, 1024, diodeLaw }, beam { -60.0, 68.0, 4096, beamLaw },
          knee { 0.0, 800.0, 3200, beamKnee }, screen { 0.0, 800.0, 1600, beamScreen };

    static const Laws& get() { static const Laws laws; return laws; }

    static const Table& forTriode (const Triode& t)
    {
        static const Table a = section (tube6386), b = section (tube12AT7), c = section (tube12AX7), d = section (tube12AU7);
        return &t == &tube6386 ? a : &t == &tube12AT7 ? b : &t == &tube12AX7 ? c : d;
    }

private:
    static Table section (const Triode& t)
    {
        return { -14.0, 50.0, 4096, [&t] (double v, double& s) { return sectionLaw (t, v, s); } };
    }
};

//==============================================================================
/** A circuit: nodes (0 is ground) and what joins them. */
class Netlist
{
public:
    enum class Kind { triode, beam, diode, core, cell };

    struct Resistor { int a, b; double ohms; };
    struct Element  { int a, b; double value; bool inductor; double current = 0.0, voltage = 0.0; };
    struct Supply   { int node; double volts; };
    struct Transformer { int a, b, c, d; double ratio; };   // v (a, b) = ratio x v (c, d)
    struct Port     { int a, b; };
    struct Device   { Kind kind; int port; const Triode* triode = nullptr; double scale = 1.0, inductance = 0.0, saturation = 0.0; };

    int node() noexcept { return nodes++; }
    void resistor (int a, int b, double ohms)      { resistors.push_back ({ a, b, ohms }); }
    void capacitor (int a, int b, double farads)   { elements.push_back ({ a, b, farads, false }); }
    void inductor (int a, int b, double henries)   { elements.push_back ({ a, b, henries, true }); }
    void supply (int n, double held)               { supplies.push_back ({ n, held }); }
    void transformer (int a, int b, int c, int d, double ratio) { transformers.push_back ({ a, b, c, d, ratio }); }

    /** A resistor that a control moves: at ohms now, and changed in the System. */
    void variable (int a, int b, double ohms)      { resistor (a, b, ohms); variables.push_back ({ a, b }); variableOhms.push_back (ohms); }

    void triode (int plate, int grid, int cathode, const Triode& t)
    {
        devices.push_back ({ Kind::triode, port (grid, cathode), &t });
        port (plate, cathode);
    }

    void beam (int plate, int grid, int screen, int cathode, double scale)
    {
        Device d { Kind::beam, port (grid, cathode) };
        d.scale = scale;
        devices.push_back (d);
        port (plate, cathode);
        port (screen, cathode);
    }

    void diode (int anode, int cathode) { devices.push_back ({ Kind::diode, port (anode, cathode) }); }
    void cell (int a, int b, double siemens) { Device d { Kind::cell, port (a, b) }; d.scale = siemens; devices.push_back (d); }

    /** A transformer's magnetizing inductance: linear, then a steep knee at saturation volt-seconds. */
    void core (int a, int b, double henries, double saturation)
    {
        Device d { Kind::core, port (a, b) };
        d.inductance = henries;
        d.saturation = saturation;
        devices.push_back (d);
    }

    /** Settles the circuit with no signal: the supplies come up slowly, over huge steps. */
    void settle()
    {
        volts.assign (ports.size(), 0.0);
        currents.assign (ports.size(), 0.0);
        const auto inverse = invert (1e4, true);
        const int count = size(), numPorts = (int) ports.size();
        std::vector<double> x ((size_t) count, 0.0), b, open, K ((size_t) (numPorts * numPorts)), effect ((size_t) (count * numPorts));
        const auto at = [] (const std::vector<double>& v, int n) { return n > 0 ? v[(size_t) n] : 0.0; };

        for (int r = 1; r < count; ++r)
            for (int p = 0; p < numPorts; ++p)
                effect[(size_t) (r * numPorts + p)] = entry (inverse, r, ports[(size_t) p].b) - entry (inverse, r, ports[(size_t) p].a);
        for (int q = 0; q < numPorts; ++q)
            for (int p = 0; p < numPorts; ++p)
            {
                const auto [a, c] = ports[(size_t) q];
                K[(size_t) (q * numPorts + p)] = (a > 0 ? effect[(size_t) (a * numPorts + p)] : 0.0) - (c > 0 ? effect[(size_t) (c * numPorts + p)] : 0.0);
            }

        for (int step = 1; step <= 60; ++step)
        {
            b.assign ((size_t) count, 0.0);
            for (const auto& e : elements)
            {
                const double q = e.inductor ? -e.current : e.value / 1e4 * e.voltage;
                if (e.a > 0) b[(size_t) e.a] += q;
                if (e.b > 0) b[(size_t) e.b] -= q;
            }
            for (size_t k = 0; k < supplies.size(); ++k)
                b[(size_t) nodes + k] = supplies[k].volts * std::min (1.0, step / 40.0);

            std::vector<double> x0 ((size_t) count, 0.0);
            for (int r = 1; r < count; ++r)
                for (int j = 1; j < count; ++j)
                    x0[(size_t) r] += entry (inverse, r, j) * b[(size_t) j];
            open.resize ((size_t) numPorts);
            for (int q = 0; q < numPorts; ++q)
                open[(size_t) q] = at (x0, ports[(size_t) q].a) - at (x0, ports[(size_t) q].b);

            solveOperatingPoint (open, K);
            for (int r = 1; r < count; ++r)
            {
                x[(size_t) r] = x0[(size_t) r];
                for (int j = 0; j < numPorts; ++j)
                    x[(size_t) r] += effect[(size_t) (r * numPorts + j)] * currents[(size_t) j];
            }
            for (auto& e : elements)
            {
                const double u = at (x, e.a) - at (x, e.b);
                if (e.inductor)
                    e.current += 1e4 * u / e.value;
                e.voltage = u;
            }
        }
        for (auto& e : elements)
            if (! e.inductor)
                e.current = 0.0;
        settledNodes = x;
    }

    int size() const noexcept { return nodes + (int) supplies.size() + (int) transformers.size(); }

    static double entry (const std::vector<double>& m, int r, int c) noexcept { return c > 0 ? m[(size_t) r * stride (m) + (size_t) c] : 0.0; }

    /** The inverse of the circuit's matrix at a step of h seconds: trapezoidal, or for the
        operating point, backward Euler. */
    std::vector<double> invert (double h, bool operatingPoint) const
    {
        const int n = size();
        std::vector<double> m ((size_t) (n * n), 0.0), inverse ((size_t) (n * n), 0.0);
        const auto add = [&] (int r, int c, double g) { if (r > 0 && c > 0) m[(size_t) (r * n + c)] += g; };
        const auto conductance = [&] (int a, int b, double g) { add (a, a, g); add (b, b, g); add (a, b, -g); add (b, a, -g); };
        m[0] = 1.0;
        for (const auto& r : resistors)
            conductance (r.a, r.b, 1.0 / r.ohms);
        for (const auto& e : elements)
            conductance (e.a, e.b, e.inductor ? (operatingPoint ? 1.0 : 0.5) * h / e.value : (operatingPoint ? 1.0 : 2.0) * e.value / h);
        int row = nodes;
        for (const auto& s : supplies)
        {
            add (s.node, row, 1.0);
            add (row, s.node, 1.0);
            ++row;
        }
        for (const auto& t : transformers)
        {
            add (t.a, row, 1.0); add (t.b, row, -1.0); add (t.c, row, -t.ratio); add (t.d, row, t.ratio);
            add (row, t.a, 1.0); add (row, t.b, -1.0); add (row, t.c, -t.ratio); add (row, t.d, t.ratio);
            ++row;
        }

        for (int k = 0; k < n; ++k)
            inverse[(size_t) (k * n + k)] = 1.0;
        for (int k = 0; k < n; ++k)
        {
            int best = k;
            for (int r = k; r < n; ++r)
                if (std::abs (m[(size_t) (r * n + k)]) > std::abs (m[(size_t) (best * n + k)]))
                    best = r;
            if (best != k)
                for (int j = 0; j < n; ++j)
                {
                    std::swap (m[(size_t) (k * n + j)], m[(size_t) (best * n + j)]);
                    std::swap (inverse[(size_t) (k * n + j)], inverse[(size_t) (best * n + j)]);
                }
            const double q = 1.0 / m[(size_t) (k * n + k)];
            for (int j = 0; j < n; ++j)
            {
                m[(size_t) (k * n + j)] *= q;
                inverse[(size_t) (k * n + j)] *= q;
            }
            for (int r = 0; r < n; ++r)
            {
                const double f = m[(size_t) (r * n + k)];
                if (r == k || f == 0.0)
                    continue;
                for (int j = 0; j < n; ++j)
                {
                    m[(size_t) (r * n + j)] -= f * m[(size_t) (k * n + j)];
                    inverse[(size_t) (r * n + j)] -= f * inverse[(size_t) (k * n + j)];
                }
            }
        }
        return inverse;
    }

    int nodes = 1, input = 0, output = 0, tap = 0;   // the signal's supply, the output, and a second output
    std::vector<Resistor> resistors;
    std::vector<Element> elements;
    std::vector<Supply> supplies;
    std::vector<Transformer> transformers;
    std::vector<Port> ports, variables;
    std::vector<double> variableOhms;
    std::vector<Device> devices;
    std::vector<double> volts, currents, settledNodes;   // at rest, after settle()

private:
    static size_t stride (const std::vector<double>& m) noexcept { return (size_t) std::lround (std::sqrt ((double) m.size())); }
    int port (int a, int b) { ports.push_back ({ a, b }); return (int) ports.size() - 1; }

    void solveOperatingPoint (const std::vector<double>& open, const std::vector<double>& K)
    {
        const int n = (int) ports.size();
        std::vector<double> J ((size_t) (n * n)), M ((size_t) (n * (n + 1))), d ((size_t) n);
        for (int round = 0; round < 400; ++round)
        {
            evaluate (J);
            for (int r = 0; r < n; ++r)
            {
                double f = open[(size_t) r] - volts[(size_t) r];
                for (int j = 0; j < n; ++j)
                {
                    f += K[(size_t) (r * n + j)] * currents[(size_t) j];
                    double q = r == j ? 1.0 : 0.0;
                    for (int k = 0; k < n; ++k)
                        q -= K[(size_t) (r * n + k)] * J[(size_t) (k * n + j)];
                    M[(size_t) (r * (n + 1) + j)] = q;
                }
                M[(size_t) (r * (n + 1) + n)] = f;
            }
            for (int k = 0; k < n; ++k)
            {
                int best = k;
                for (int r = k + 1; r < n; ++r)
                    if (std::abs (M[(size_t) (r * (n + 1) + k)]) > std::abs (M[(size_t) (best * (n + 1) + k)]))
                        best = r;
                for (int j = k; j <= n && best != k; ++j)
                    std::swap (M[(size_t) (k * (n + 1) + j)], M[(size_t) (best * (n + 1) + j)]);
                for (int r = k + 1; r < n; ++r)
                {
                    const double f = M[(size_t) (r * (n + 1) + k)] / M[(size_t) (k * (n + 1) + k)];
                    for (int j = k + 1; j <= n; ++j)
                        M[(size_t) (r * (n + 1) + j)] -= f * M[(size_t) (k * (n + 1) + j)];
                }
            }
            double most = 0.0;
            for (int k = n; --k >= 0;)
            {
                double s = M[(size_t) (k * (n + 1) + n)];
                for (int j = k + 1; j < n; ++j)
                    s -= M[(size_t) (k * (n + 1) + j)] * d[(size_t) j];
                d[(size_t) k] = s / M[(size_t) (k * (n + 1) + k)];
                most = std::max (most, std::abs (d[(size_t) k]));
            }
            const double scale = most > 5.0 ? 5.0 / most : 1.0;
            for (int k = 0; k < n; ++k)
                volts[(size_t) k] += scale * d[(size_t) k];
            if (most < 1e-6)
                break;
        }
        evaluate (J);
    }

    /** Every device's currents and their slopes; a core is all but a short at rest. */
    void evaluate (std::vector<double>& J)
    {
        const int n = (int) ports.size();
        std::fill (J.begin(), J.end(), 0.0);
        const auto slope = [&] (int r, int c) -> double& { return J[(size_t) (r * n + c)]; };
        for (const auto& d : devices)
        {
            const int p = d.port;
            const double* v = volts.data() + p;
            double* i = currents.data() + p;
            double s = 0.0;
            switch (d.kind)
            {
                case Kind::triode:
                    i[1] = 1e-9 * v[1];
                    slope (p + 1, p + 1) = 1e-9;
                    for (int k = 0; k < d.triode->count; ++k)
                    {
                        const double G = d.triode->G[(size_t) k], m = 1.0 / d.triode->mu[(size_t) k];
                        i[1] += G * sectionLaw (*d.triode, std::max (v[1], 0.0) * m + v[0], s);
                        slope (p + 1, p) += G * s;
                        slope (p + 1, p + 1) += G * s * m;
                    }
                    i[0] = triodeGridLaw (v[0], slope (p, p));
                    break;

                case Kind::beam:
                {
                    double sk = 0.0, ss = 0.0;
                    const double vp = std::max (v[1], 0.0), base = d.scale * beamLaw (v[0] + v[2] / tube6V6.mu, s), ds = d.scale * s;
                    const double knee = beamKnee (vp, sk), early = 1.0 + vp * tube6V6.early, f = knee * early, share = beamScreen (vp, ss);
                    i[1] = base * f;
                    i[2] = base * share;
                    slope (p + 1, p) = ds * f;
                    slope (p + 1, p + 2) = ds / tube6V6.mu * f;
                    slope (p + 1, p + 1) = base * (sk * early + knee * tube6V6.early) + 1e-9;
                    slope (p + 2, p) = ds * share;
                    slope (p + 2, p + 2) = ds / tube6V6.mu * share;
                    slope (p + 2, p + 1) = base * ss;
                    i[0] = beamGridLaw (v[0], slope (p, p));
                    break;
                }

                case Kind::diode: i[0] = diodeLaw (v[0], slope (p, p)); break;
                case Kind::cell:  i[0] = d.scale * v[0]; slope (p, p) = d.scale; break;
                case Kind::core:  i[0] = 100.0 * v[0];   slope (p, p) = 100.0; break;
            }
        }
    }
};

/** A circuit at rest: what its capacitors, inductors, cores and tubes hold, at any sample rate. */
struct RestingPoint
{
    std::vector<double> elementVolts, elementCurrents, portVolts, flux;

    static RestingPoint of (const Netlist& n)
    {
        RestingPoint r;
        for (const auto& e : n.elements)
        {
            r.elementVolts.push_back (e.voltage);
            r.elementCurrents.push_back (e.current);
        }
        r.portVolts = n.volts;
        for (const auto& d : n.devices)
            if (d.kind == Netlist::Kind::core)
                r.flux.push_back (fluxFor (d, n.currents[(size_t) d.port]));
        return r;
    }

private:
    static double fluxFor (const Netlist::Device& d, double current)
    {
        double flux = 0.0;
        for (int k = 0; k < 80; ++k)
        {
            const double q = flux / d.saturation, q6 = std::pow (q, 6.0);
            const double error = flux * (1.0 + q6) / d.inductance - current, slope = (1.0 + 7.0 * q6) / d.inductance;
            flux -= std::clamp (error / slope, -0.3 * d.saturation, 0.3 * d.saturation);
        }
        return flux;
    }
};

//==============================================================================
/**
    A Netlist ready to run: numElements capacitors and inductors, numPorts device ports and
    numVariables variable resistors, as the Netlist has them.
*/
template <int numElements, int numPorts, int numVariables>
class System
{
public:
    static constexpr int numOutputs = 2;   // the output, and the tap
    static constexpr int padded = numPorts + numPorts % 2;

    /** One channel. The first members are the circuit's own state; the rest helps the solver along. */
    struct State
    {
        double z[numElements] {}, v[numPorts] {}, v1[numPorts] {}, v2[numPorts] {}, flux[2] {}, coreVolts[2] {};
        double i[numPorts] {}, out[numOutputs] {}, cell = 0.0;
        double J[numPorts][numPorts] {}, L[numPorts][padded] {}, kept[numPorts][numPorts] {}, diagonal[numPorts] {}, slope[numPorts][3] {}, diodeSlope[4] {};
        int from[numPorts] {}, row[numPorts] {}, first[numPorts] {}, width[numPorts] {}, active = 0, uses = 0;
        bool refresh = true;
        long unsettled = 0;   // samples the solver gave up on; for the tests
    };

    /** How close, in volts, a sample has to settle. */
    double tolerance = 1e-3;

    /** Off the audio thread. */
    void prepare (const Netlist& netlist, double sampleRate)
    {
        laws = &Laws::get();
        h = 1.0 / sampleRate;
        const auto inverse = netlist.invert (h, false);
        const int size = netlist.size();

        // What one source does to the ports, the next states, the outputs and the variable resistors
        const auto column = [&] (const std::vector<double>& b, double* result, int own)
        {
            std::vector<double> x ((size_t) size, 0.0);
            for (int j = 1; j < size; ++j)
                if (b[(size_t) j] != 0.0)
                    for (int r = 1; r < size; ++r)
                        x[(size_t) r] += Netlist::entry (inverse, r, j) * b[(size_t) j];
            const auto across = [&x] (int a, int c) { return (a > 0 ? x[(size_t) a] : 0.0) - (c > 0 ? x[(size_t) c] : 0.0); };
            for (int q = 0; q < numPorts; ++q)
                result[q] = across (netlist.ports[(size_t) q].a, netlist.ports[(size_t) q].b);
            for (int e = 0; e < numElements; ++e)
            {
                const auto& el = netlist.elements[(size_t) e];
                const double u = across (el.a, el.b), self = e == own ? 1.0 : 0.0;
                result[numPorts + e] = el.inductor ? self - h / el.value * u : 4.0 * el.value / h * u - self;
            }
            result[numPorts + numElements] = across (netlist.output, 0);
            result[numPorts + numElements + 1] = across (netlist.tap, 0);
            for (int k = 0; k < numVariables; ++k)
                result[rows + k] = across (netlist.variables[(size_t) k].a, netlist.variables[(size_t) k].b);
        };
        const auto between = [&] (int a, int b, double sign)
        {
            std::vector<double> x ((size_t) size, 0.0);
            if (a > 0) x[(size_t) a] += sign;
            if (b > 0) x[(size_t) b] -= sign;
            return x;
        };

        for (int e = 0; e < numElements; ++e)
        {
            const auto& el = netlist.elements[(size_t) e];
            column (between (el.a, el.b, 1.0), base[e], e);
            elements[(size_t) e] = el;
        }
        std::vector<double> signal ((size_t) size, 0.0), fixed ((size_t) size, 0.0);
        for (size_t k = 0; k < netlist.supplies.size(); ++k)
            (netlist.supplies[k].node == netlist.input ? signal[(size_t) netlist.nodes + k] = 1.0
                                                       : fixed[(size_t) netlist.nodes + k] = netlist.supplies[k].volts);
        column (signal, base[numElements], -1);
        column (fixed, base[numElements + 1], -1);
        for (int q = 0; q < numPorts; ++q)
            column (between (netlist.ports[(size_t) q].a, netlist.ports[(size_t) q].b, -1.0), base[numElements + 2 + q], -1);
        for (int k = 0; k < numVariables; ++k)
        {
            column (between (netlist.variables[(size_t) k].a, netlist.variables[(size_t) k].b, -1.0), base[columns + k], -1);
            nominal[k] = 1.0 / netlist.variableOhms[(size_t) k];
        }

        numParts = numDiodes = numCores = numBeams = 0;
        for (const auto& d : netlist.devices)
        {
            auto& part = parts[(size_t) numParts++];
            part = {};
            part.kind = d.kind;
            part.port = d.port;
            part.size = d.kind == Netlist::Kind::triode ? 2 : d.kind == Netlist::Kind::beam ? 3 : 1;
            if (d.kind == Netlist::Kind::triode)
            {
                part.law = &Laws::forTriode (*d.triode);
                part.count = d.triode->count;
                for (int k = 0; k < part.count; ++k)
                {
                    part.G[k] = d.triode->G[(size_t) k];
                    part.m[k] = 1.0 / d.triode->mu[(size_t) k];
                }
            }
            else if (d.kind == Netlist::Kind::beam)
            {
                part.index = numBeams;
                beamScale[numBeams++] = d.scale;
            }
            else if (d.kind == Netlist::Kind::core)
            {
                part.index = numCores;
                part.G[0] = 1.0 / d.inductance;
                part.m[0] = 1.0 / d.saturation;
                corePort[numCores++] = d.port;
            }
            else if (d.kind == Netlist::Kind::diode)
            {
                diodePort[numDiodes++] = d.port;
            }
        }
        double ohms[numVariables];
        std::copy (netlist.variableOhms.begin(), netlist.variableOhms.end(), ohms);
        setResistors (ohms);
    }

    /** The variable resistors' values, in the Netlist's order. The States then need refresh set. */
    void setResistors (const double (&ohms)[numVariables]) noexcept
    {
        // Each is its first value with the change beside it, a conductance D, whose current is D times
        // its voltage: with v = A u + K D v, v = (1 - K D)^-1 A u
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
    }

    /** A beam tube's strength against its nominal; index 0 is the Netlist's first. */
    void setBeamScale (int index, double scale) noexcept { beamScale[index] = scale; }

    /** Starts a channel at rest, part of the way (0 to 1) from one resting point to another. */
    void rest (State& s, const RestingPoint& a, const RestingPoint& b, double mix) const noexcept
    {
        s = State {};
        const auto blend = [mix] (const std::vector<double>& x, const std::vector<double>& y, int k) { return x[(size_t) k] + mix * (y[(size_t) k] - x[(size_t) k]); };
        for (int e = 0; e < numElements; ++e)
        {
            const auto& el = elements[(size_t) e];
            const double u = blend (a.elementVolts, b.elementVolts, e), i = blend (a.elementCurrents, b.elementCurrents, e);
            s.z[e] = el.inductor ? -(i + 0.5 * h / el.value * u) : 2.0 * el.value / h * u + i;
        }
        for (int q = 0; q < numPorts; ++q)
            s.v[q] = s.v1[q] = s.v2[q] = blend (a.portVolts, b.portVolts, q);
        for (int k = 0; k < numCores; ++k)
            s.flux[k] = blend (a.flux, b.flux, k);
    }

    /** One sample: the input's voltage in, the output's back; State::out has the tap too. */
    double step (State& s, double input) const noexcept
    {
        // The ports with no device current, the next states and the outputs; then the currents' part
        alignas (16) double sum[rows];
        for (int r = 0; r < rows; ++r)
            sum[r] = matrix[numElements][r] * input + matrix[numElements + 1][r];
        for (int e = 0; e < numElements; ++e)
        {
            const double c = s.z[e];
            for (int r = 0; r < rows; ++r)
                sum[r] += matrix[e][r] * c;
        }

        // Started where the last three samples lead
        for (int k = 0; k < numPorts; ++k)
        {
            const double guess = 3.0 * (s.v[k] - s.v1[k]) + s.v2[k];
            s.v2[k] = s.v1[k];
            s.v1[k] = s.v[k];
            s.v[k] = guess;
        }

        bool settled = solve (s, sum, 12, false);
        if (! settled)
        {
            // Again from the last sample, carefully
            std::copy (s.v1, s.v1 + numPorts, s.v);
            settled = solve (s, sum, 100, true);
        }
        if (! settled)
        {
            ++s.unsettled;
            for (int k = 0; k < numPorts; ++k)
                if (! std::isfinite (s.v[k]))
                    std::copy (s.v1, s.v1 + numPorts, s.v);
            s.refresh = true;
            evaluate (s);
        }

        for (int j = 0; j < numPorts; ++j)
        {
            const double c = s.i[j];
            const double* m = matrix[numElements + 2 + j];
            for (int r = numPorts; r < rows; ++r)
                sum[r] += m[r] * c;
        }
        std::copy (sum + numPorts, sum + numPorts + numElements, s.z);
        s.out[0] = sum[numPorts + numElements];
        s.out[1] = sum[numPorts + numElements + 1];
        for (int k = 0; k < numCores; ++k)
        {
            s.flux[k] += 0.5 * h * (s.v[corePort[k]] + s.coreVolts[k]);
            s.coreVolts[k] = s.v[corePort[k]];
        }
        return s.out[0];
    }

private:
    static constexpr int rows = numPorts + numElements + numOutputs, columns = numElements + 2 + numPorts;

    struct Part
    {
        Netlist::Kind kind = Netlist::Kind::cell;
        int port = 0, size = 1, index = 0, count = 0;
        const Table* law = nullptr;
        double G[9] {}, m[9] {};
    };

    const double* gain (int port) const noexcept { return matrix[numElements + 2 + port]; }   // the ports' volts for a port's current

    void evaluate (State& s) const noexcept
    {
        for (int n = 0; n < numParts; ++n)
        {
            const auto& d = parts[(size_t) n];
            const int p = d.port;
            const double* v = s.v + p;
            double* i = s.i + p;
            double slope = 0.0;
            switch (d.kind)
            {
                case Netlist::Kind::triode:
                {
                    const double plate = std::max (v[1], 0.0);
                    double sum = 0.0, gm = 0.0, gp = 0.0;
                    for (int k = 0; k < d.count; ++k)
                    {
                        sum += d.G[k] * (*d.law) (plate * d.m[k] + v[0], slope);
                        const double g = d.G[k] * slope;
                        gm += g;
                        gp += g * d.m[k];
                    }
                    i[1] = sum + 1e-9 * v[1];
                    i[0] = laws->triodeGrid (v[0], slope);
                    s.J[p + 1][p] = gm;
                    s.J[p + 1][p + 1] = gp + 1e-9;
                    s.J[p][p] = slope;
                    break;
                }

                case Netlist::Kind::beam:
                {
                    double kneeSlope = 0.0, shareSlope = 0.0, gridSlope = 0.0;
                    const double scale = beamScale[d.index], plate = std::max (v[1], 0.0), a = 1.0 / tube6V6.mu;
                    const double current = scale * laws->beam (v[0] + v[2] * a, slope), gm = scale * slope;
                    const double knee = laws->knee (plate, kneeSlope), early = 1.0 + plate * tube6V6.early, f = knee * early;
                    const double share = laws->screen (plate, shareSlope);
                    i[1] = current * f;
                    i[2] = current * share;
                    i[0] = laws->beamGrid (v[0], gridSlope);
                    s.J[p + 1][p] = gm * f;
                    s.J[p + 1][p + 2] = gm * a * f;
                    s.J[p + 1][p + 1] = current * (kneeSlope * early + knee * tube6V6.early) + 1e-9;
                    s.J[p + 2][p] = gm * share;
                    s.J[p + 2][p + 2] = gm * a * share;
                    s.J[p + 2][p + 1] = current * shareSlope;
                    s.J[p][p] = gridSlope;
                    break;
                }

                case Netlist::Kind::diode:
                    i[0] = laws->diode (v[0], slope);
                    s.J[p][p] = slope;
                    break;

                case Netlist::Kind::cell:
                    i[0] = s.cell * v[0];
                    s.J[p][p] = s.cell;
                    break;

                case Netlist::Kind::core:
                {
                    const double flux = s.flux[d.index] + 0.5 * h * (v[0] + s.coreVolts[d.index]);
                    const double q = flux * d.m[0], q2 = q * q, q6 = q2 * q2 * q2;
                    i[0] = flux * (1.0 + q6) * d.G[0];
                    s.J[p][p] = (1.0 + 7.0 * q6) * d.G[0] * 0.5 * h;
                    break;
                }
            }
        }
    }

    /** Newton's method from s.v, with factors kept from sample to sample for as long as they lead there
        quickly; false if it didn't settle. */
    bool solve (State& s, const double* open, int most, bool careful) const noexcept
    {
        double last = 1e9;
        for (int round = 0; round < most; ++round)
        {
            const bool exact = s.refresh || careful;
            evaluate (s);
            alignas (16) double f[numPorts], d[numPorts];
            for (int r = 0; r < numPorts; ++r)
                f[r] = open[r] - s.v[r];
            for (int j = 0; j < numPorts; ++j)
            {
                const double c = s.i[j];
                const double* k = gain (j);
                for (int r = 0; r < numPorts; ++r)
                    f[r] += k[r] * c;
            }
            const bool moved = settleDiodes (s, f);
            if (exact || moved)
            {
                factorise (s);
                s.refresh = false;
            }
            correction (s, f, d);

            double big = 0.0, sum = 0.0;
            for (int r = 0; r < numPorts; ++r)
            {
                big = std::max (big, std::abs (d[r]));
                sum += d[r];    // std::max passes over a NaN, as from a pivot of 0
            }
            if (! (big < 1e9) || ! std::isfinite (sum))
            {
                s.refresh = true;
                return false;
            }
            const double limit = careful ? 40.0 : 200.0;
            const double scale = (big > limit ? limit / big : 1.0) * (! careful || round < 15 ? 1.0 : round < 50 ? 0.5 : 0.2);
            for (int r = 0; r < numPorts; ++r)
                s.v[r] += scale * d[r];

            // With new factors, what's left is about this correction squared
            if (big < (exact || moved ? 30.0 : 1.0) * tolerance)
            {
                for (int n = 0; n < numParts; ++n)
                {
                    const auto& q = parts[(size_t) n];
                    for (int r = q.port; r < q.port + q.size; ++r)
                        for (int c = q.port; c < q.port + q.size; ++c)
                            s.i[r] += s.J[r][c] * d[c];
                }
                if (round > 3)
                    s.refresh = true;
                return true;
            }
            if (big > 0.05 * last)
                s.refresh = true;
            last = big;
        }
        s.refresh = true;
        return false;
    }

    /** Puts each diode exactly on its own curve, given the other currents: its knee is what Newton's
        method overshoots. True if a slope has changed enough to need new factors. */
    bool settleDiodes (State& s, double* f) const noexcept
    {
        bool moved = false;
        for (int n = 0; n < numDiodes; ++n)
        {
            const int q = diodePort[n];
            const double* column = gain (q);
            const double k = column[q], open = f[q] + s.v[q] - k * s.i[q];   // what the port would see without its own current
            if (open < -3.5 && s.i[q] < 1e-9 && s.diodeSlope[n] < 1e-9)
            {
                s.J[q][q] = 1e-10;   // off, and it was off
                continue;
            }
            double slope = 0.0, x = std::min (s.v[q], open), y = 0.0, low = -1e9, high = open;
            if (open > 0.0)
                x = std::max (x, 0.0);
            for (int it = 0; it < 30; ++it)
            {
                y = laws->diode (x, slope);
                const double g = open + k * y - x;
                (g > 0.0 ? low : high) = x;
                double next = x + g / (1.0 - k * slope);
                if ((next < low || next > high) && low > -1e8)
                    next = 0.5 * (low + high);
                if (std::abs (next - x) < 1e-7)
                {
                    y += slope * (next - x);
                    x = next;
                    break;
                }
                x = next;
            }
            const double change = y - s.i[q];
            for (int r = 0; r < numPorts; ++r)
                f[r] += column[r] * change;
            f[q] = 0.0;
            s.v[q] = x;
            s.i[q] = y;
            s.J[q][q] = slope;
            const double was = 1.0 - k * s.diodeSlope[n], now = 1.0 - k * slope;
            moved = moved || now > 1.3 * was || was > 1.3 * now;
        }
        return moved;
    }

    /** Newton's matrix (1 - K J)^-1 is 1 + K S J with S = (1 - J K)^-1 over the currents that can
        change: a grid that draws none and a diode that is off drop out, which leaves about half. */
    void factorise (State& s) const noexcept
    {
        s.active = s.uses = 0;
        for (int n = 0; n < numDiodes; ++n)
            s.diodeSlope[n] = s.J[diodePort[n]][diodePort[n]];
        for (int part = 0; part < numParts; ++part)
        {
            const auto& q = parts[(size_t) part];
            for (int r = q.port; r < q.port + q.size; ++r)
            {
                double most = 0.0;
                for (int c = 0; c < q.size; ++c)
                    most = std::max (most, std::abs (s.J[r][q.port + c]));
                if (most < 2e-9)
                    continue;
                s.row[s.active] = r;
                s.first[s.active] = q.port;
                s.width[s.active] = q.size;
                for (int c = 0; c < q.size; ++c)
                    s.slope[s.active][c] = s.J[r][q.port + c];
                ++s.active;
            }
        }

        // Loops over whole columns, though parts of them are zero, as the compiler makes the most of
        // a length it knows
        const int n = s.active;
        alignas (16) double terms[3][padded] {};
        int at[3][numPorts] {};
        for (int a = 0; a < n; ++a)
            for (int q = 0; q < 3; ++q)
            {
                terms[q][a] = q < s.width[a] ? s.slope[a][q] : 0.0;
                at[q][a] = s.first[a] + (q < s.width[a] ? q : 0);
            }
        for (int b = 0; b < n; ++b)
        {
            const double* k = gain (s.row[b]);
            double* column = s.L[b];
            for (int a = 0; a < n; ++a)
                column[a] = -(terms[0][a] * k[at[0][a]] + terms[1][a] * k[at[1][a]] + terms[2][a] * k[at[2][a]]);
            column[b] += 1.0;
            for (int a = n; a < padded; ++a)
                column[a] = 0.0;
        }
        for (int k = 0; k < n; ++k)   // LU by columns; rows are exchanged only where a pivot is small, as what an inexact correction leaves goes into the next
        {
            int best = k;
            if (std::abs (s.L[k][k]) < 0.1)
                for (int r = k + 1; r < n; ++r)
                    if (std::abs (s.L[k][r]) > std::abs (s.L[k][best]))
                        best = r;
            s.from[k] = best;
            if (best != k)
                for (int c = 0; c < n; ++c)
                    std::swap (s.L[c][k], s.L[c][best]);
            const double q = s.diagonal[k] = 1.0 / s.L[k][k];
            alignas (16) double factor[padded] {};
            for (int r = k + 1; r < n; ++r)
                s.L[k][r] = factor[r] = s.L[k][r] * q;
            for (int c = k + 1; c < n; ++c)
            {
                double* column = s.L[c];
                const double f = column[k];
                for (int r = 0; r < padded; ++r)
                    column[r] -= f * factor[r];
            }
        }
    }

    static void substitute (const State& s, double* y) noexcept
    {
        const int n = s.active;
        for (int k = 0; k < n; ++k)
            if (s.from[k] != k)
                std::swap (y[k], y[s.from[k]]);
        for (int k = 0; k < n; ++k)
            for (int r = k + 1; r < n; ++r)
                y[r] -= y[k] * s.L[k][r];
        for (int k = n; --k >= 0;)
        {
            const double c = y[k] *= s.diagonal[k];
            for (int r = 0; r < k; ++r)
                y[r] -= c * s.L[k][r];
        }
    }

    void correction (State& s, const double* f, double* d) const noexcept
    {
        const int n = s.active;
        double y[numPorts];
        for (int a = 0; a < n; ++a)
        {
            double c = 0.0;
            for (int k = 0; k < s.width[a]; ++k)
                c += s.slope[a][k] * f[s.first[a] + k];
            y[a] = c;
        }
        std::copy (f, f + numPorts, d);

        // Kept for a few rounds: K S is worth having whole, a column for each current
        if (++s.uses == 4)
            for (int b = 0; b < n; ++b)
            {
                double e[numPorts] {};
                e[b] = 1.0;
                substitute (s, e);
                double* o = s.kept[b];
                std::fill (o, o + numPorts, 0.0);
                for (int a = 0; a < n; ++a)
                {
                    const double* k = gain (s.row[a]);
                    for (int r = 0; r < numPorts; ++r)
                        o[r] += k[r] * e[a];
                }
            }
        const bool whole = s.uses >= 4;
        if (! whole)
            substitute (s, y);
        for (int a = 0; a < n; ++a)
        {
            const double c = y[a];
            const double* o = whole ? s.kept[a] : gain (s.row[a]);
            for (int r = 0; r < numPorts; ++r)
                d[r] += o[r] * c;
        }
    }

    // By column: the states, the input, the supplies and the ports' currents (then the variable
    // resistors'); by row: the ports, the next states and the outputs (then the variable resistors)
    alignas (16) double matrix[columns][rows] {}, base[columns + numVariables][rows + numVariables] {};
    double nominal[numVariables] {}, beamScale[2] { 1.0, 1.0 }, h = 1.0 / 48000.0;
    std::array<Part, 12> parts;
    std::array<Netlist::Element, numElements> elements;
    int numParts = 0, numDiodes = 0, numCores = 0, numBeams = 0, diodePort[4] {}, corePort[2] {};
    const Laws* laws = nullptr;
};
}
