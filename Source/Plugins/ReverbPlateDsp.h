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

#include "ReverbModalBank.h"

//==============================================================================
/**
    The Reverb's Plate: a studio steel plate, modeled from its vibration modes.

    The plate is a steel sheet of 2 m^2 (about 2 m x 1 m), 0.5 mm thick, under tension, driven at one point and
    picked up at two, one on each side of the driver at different distances. Its bending
    modes (about 26,000 below 20 kHz, about 1.3 per Hz at every frequency) are computed from
    the plate's physics, so what makes a plate sound like one follows from them: highs
    travel faster than lows (each echo is a falling chirp, and there are no discrete
    echoes), the response is as dense in the low mids as in the highs, and the two pickups
    are uncorrelated. Each mode decays at its own rate, so the decay follows the controls
    exactly, plus the plate's own loss, which rises with frequency (about 5 s at 500 Hz to
    1.5 s at 10 kHz, undamped, as published for the classic plate).

    26,000 modes run in ReverbModalBank's bands.
*/
namespace ReverbDsp
{
namespace PlateModel
{
    // The plate: steel, 0.5 mm thick, 2 square metres, as on the classic studio plate. That one is
    // nominally 2 m x 1 m, but an exact 2:1 makes half the modes coincide in pairs, each pair ringing
    // as one mode 6 dB up, which a real plate's flaws split apart. Of the shapes with its area, this
    // one measured the most even across the guitar's range (80-330 Hz): its worst mode 8 dB over the
    // mids rather than 12 dB at 2:1.
    constexpr double lengthMetres = 2.07, widthMetres = 0.9662, thicknessMetres = 0.0005;
    constexpr double youngsModulus = 2.0e11, poissonRatio = 0.3, density = 7850.0;
    /** Not published. It only moves the modes below about 60 Hz. */
    constexpr double tensionNewtonsPerMetre = 700.0;

    constexpr double lowestHz = 20.0, highestHz = 20000.0;
    /** A real plate's flaws split modes that its ideal 2:1 shape makes coincide: each mode
        moves by up to this, a fifth of the mean spacing. */
    constexpr double jitterHz = 0.15;

    // The driver, off center (at the center every even mode is silent), and the two pickups
    // on either side of it at different distances (0.59 and 0.90 m), all off the low-order
    // nodal lines. As fractions of the length and the width.
    constexpr double driverX = 0.4153, driverY = 0.4467;
    constexpr double leftX = 0.1547, leftY = 0.6813;
    constexpr double rightX = 0.8462, rightY = 0.2879;

    /** A mode's gain at the driver and at each pickup is its shape there, raised to this power with
        its sign kept. At 1 (point contacts, strictly) a few modes come out far stronger than the
        rest, so the tail behaves like a fifth as many even modes: it rings on certain notes, beats
        and sounds phasey (most of all with drive in front). The square root evens them out to
        Modern's smoothness and keeps the signs, which carry the waves: the highs still arrive
        first. Lower still, the onset loses its sweep. */
    constexpr double shapePower = 0.5;

    /** The plate's own loss, as 1/RT60 added above 500 Hz, rising with frequency: undamped,
        5 s at 500 Hz falls to 1.5 s at 10 kHz. */
    constexpr double ownLossFromHz = 500.0;
    constexpr double ownLossPerHz = (1.0 / 1.5 - 1.0 / 5.0) / (10000.0 - 500.0);

    /** Level, set so the tail matches Modern's at the defaults for a mono source with music's
        spectrum (pink noise in both sides): the plate's highs are shorter, and its one driver takes
        the sides' average, so white noise or uncorrelated sides would set it about 4 dB too loud. */
    constexpr double outputLevel = 0.0153;
}

/** The plate's modes below 20 kHz (or 0.45 of the rate), sorted. Each mode's input gain is its
    shape at the driver, and its outputs its shape at the pickups. */
inline ModeList plateModes (double sampleRate)
{
    constexpr double pi = 3.14159265358979323846;
    using namespace PlateModel;
    const double rigidity = youngsModulus * std::pow (thicknessMetres, 3.0) / (12.0 * (1.0 - poissonRatio * poissonRatio));
    const double massPerArea = density * thicknessMetres;
    const double kappaSquared = rigidity / massPerArea;          // (m^2/s)^2
    const double cSquared = tensionNewtonsPerMetre / massPerArea;
    const double top = std::min (highestHz, 0.45 * sampleRate);

    ModeList list;
    auto& modes = list.modes;
    list.level = outputLevel;
    modes.reserve (30000);

    uint32_t seed = 0x1234567u;
    const auto random = [&seed]
    {
        seed = seed * 1664525u + 1013904223u;
        return (double) (seed >> 8) / 16777216.0;     // 0 .. 1
    };

    const auto hz = [&] (double betaSquared)
    {
        return std::sqrt (kappaSquared * betaSquared * betaSquared + cSquared * betaSquared) / (2.0 * pi);
    };

    for (int m = 1;; ++m)
    {
        const double kx = m * pi / lengthMetres;
        if (hz (kx * kx) > top + 1.0)
            break;
        for (int n = 1;; ++n)
        {
            const double ky = n * pi / widthMetres;
            const double f = hz (kx * kx + ky * ky) + jitterHz * (2.0 * random() - 1.0);
            if (f > top + 1.0)
                break;
            if (f < lowestHz || f > top)
                continue;
            const auto shape = [m, n] (double x, double y)
            {
                const double v = std::sin (m * pi * x) * std::sin (n * pi * y);
                return std::copysign (std::pow (std::abs (v), shapePower), v);
            };
            modes.push_back ({ f, shape (driverX, driverY), shape (leftX, leftY), shape (rightX, rightY),
                              ownLossPerHz * std::max (0.0, (double) (float) f - ownLossFromHz) });
        }
    }
    std::sort (modes.begin(), modes.end(), [] (const Mode& a, const Mode& b) { return a.hz < b.hz; });
    return list;
}
} // namespace ReverbDsp
