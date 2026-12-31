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
#include <vector>

/**
    The parts of the amps' tube laws that both circuit solvers use, AmpCircuit's and ComboCircuit's: the
    shapes the laws are made of, a table to read them from, and the EL34. Currents in amperes.
*/
namespace AmpCircuit
{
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

//==============================================================================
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

    /** Its functions as tables, made once, off the audio thread. */
    struct Tables
    {
        Table space { -80.0, 80.0, 8192, El34::space }, grid { -4.0, 28.0, 4096, El34::grid }, knee { 0.0, 1600.0, 12800, El34::knee };

        static const Tables& get() { static const Tables tables; return tables; }
    };

    /** The currents of two in parallel, their cathodes at ground, and their slopes by the voltages that move them. */
    struct Pair
    {
        double grid, plate, screen;
        double gridByGrid, plateByGrid, plateByPlate, plateByScreen, screenByGrid, screenByPlate, screenByScreen;

        Pair (const Tables& tables, double gridVolts, double plateVolts, double screenVolts) noexcept
        {
            double ss = 0.0, sk = 0.0, sg = 0.0;
            const double above = std::max (plateVolts, 0.0), a = 1.0 / mu;
            const double cathode = 2.0 * tables.space (gridVolts + screenVolts * a, ss), gm = 2.0 * ss;
            const double open = tables.knee (above, sk), rise = 1.0 + above * early;
            const double share = screenShare + screenRise * (1.0 - open);
            grid = 2.0 * tables.grid (gridVolts, sg) + 1e-10 * gridVolts;
            plate = cathode * open * rise + 1e-8 * plateVolts;
            screen = cathode * share;
            gridByGrid = 2.0 * sg + 1e-10;
            plateByGrid = gm * open * rise;
            plateByScreen = gm * a * open * rise;
            plateByPlate = (plateVolts > 0.0 ? cathode * (sk * rise + open * early) : 0.0) + 1e-8;
            screenByGrid = gm * share;
            screenByScreen = gm * a * share;
            screenByPlate = plateVolts > 0.0 ? -cathode * screenRise * sk : 0.0;
        }
    };
}
}
