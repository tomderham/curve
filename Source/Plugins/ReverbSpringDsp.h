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
    A guitar amp's long tank of two springs, modeled from their vibration modes. The Reverb's Spring
    and the reverbs in Guitar Amp play the same springs; the circuits around them are each one's own.

    Each spring is a steel wire wound into a coil, twisted at one end by the driver and heard at the
    other. In a coil, the waves slow down as they near the transition frequency, about 4 kHz here,
    and there are none above it. So every trip along the spring turns a click into a chirp whose
    highs come last, the spring's drip, and each echo is smeared more than the one before. The modes
    follow from the equations of a thin curved bar and the coil's radius, turns and wire, about one
    mode for each turn: nearly a thousand in all, in ReverbModalBank's bands.

    The springs are long, so their echoes come apart from each other and a muted note bubbles. Modes
    moved at random, as uneven turns would, blur the echoes into a wash like a plate's.

    Only the waves you hear most are modeled: a real tank also has a far weaker set over the whole
    band, at least 30 dB down.
*/
namespace ReverbDsp
{
namespace SpringModel
{
    /** A spring: the coil's radius, its turns and its place in the stereo image (each side's gain). */
    struct Coil { double radiusMetres; int turns; double left, right; };

    /** The long tank of the large American amps: 33 and 41 ms one way, with transitions at 4.3 and
        4.0 kHz. The wire is a smaller tank's, as measured, and the radius and turns follow. Each side hears
        plenty of both springs: with one alone, the echoes bubble too evenly. */
    constexpr std::array<Coil, 2> coils { { { 0.002381, 421, 1.0, 0.7 }, { 0.002469, 487, 0.7, 1.0 } } };
    constexpr double wireRadiusMetres = 0.000175, youngsModulus = 2.11e11, density = 7800.0;

    /** The driver and pickup lose the lows below this. */
    constexpr double lowestHz = 80.0;
    /** The Reverb's Spring cuts them again after the springs, as an amp does, gently: 3 nF into the 100k
        Reverb control. Low notes would otherwise ring on the few modes they meet. Guitar Amp's circuits
        do it themselves. */
    constexpr double recoveryLowHz = 384.0;
    /** The Reverb's level, set so the tail matches Modern's at the defaults, as the Plate's is. */
    constexpr double outputLevel = 0.0094;

    /** A wave's frequency along the coil (Hz), from its wavenumber: the audible branch of the thin
        curved bar's two. */
    inline double waveHz (double radius, double wavenumber) noexcept
    {
        const double curve = 1.0 / radius, b2 = wavenumber * wavenumber, k2 = curve * curve;
        const double stretch = youngsModulus / density, bend = stretch * wireRadiusMetres * wireRadiusMetres / 4.0;
        const double half = 0.5 * (stretch * b2 + bend * (b2 - k2) * (b2 - k2) + stretch * k2);
        const double product = bend * b2 * stretch * (b2 - k2) * (b2 - k2);
        return std::sqrt (product / (half + std::sqrt (std::max (0.0, half * half - product)))) / 6.283185307179586;
    }

    /** The wavenumber where the waves are slowest: the transition frequency's. */
    inline double slowestWavenumber (double radius) noexcept
    {
        double low = 0.0, high = 1.0 / radius;
        for (int i = 0; i < 80; ++i)
        {
            const double a = low + (high - low) / 3.0, b = high - (high - low) / 3.0;
            (waveHz (radius, a) < waveHz (radius, b) ? low : high) = waveHz (radius, a) < waveHz (radius, b) ? a : b;
        }
        return 0.5 * (low + high);
    }
}

/** The tank's modes, sorted, with the lows cut below lowCutHz after the springs (0: they aren't). */
inline ModeList springModes (double sampleRate, double lowCutHz = SpringModel::recoveryLowHz, double level = SpringModel::outputLevel)
{
    using namespace SpringModel;
    ModeList list;
    list.level = level;

    for (const auto& coil : coils)
    {
        const double length = 6.283185307179586 * coil.radiusMetres * coil.turns;
        const double step = 3.14159265358979323846 / length;
        const int count = (int) (slowestWavenumber (coil.radiusMetres) / step);
        for (int n = 1; n <= count; ++n)
        {
            const double hz = waveHz (coil.radiusMetres, n * step);
            const double spacing = n < count ? waveHz (coil.radiusMetres, (n + 1) * step) - hz
                                             : hz - waveHz (coil.radiusMetres, (n - 1) * step);
            if (hz > 0.45 * sampleRate)
                continue;
            // From one end to the other, so every second mode is upside down; as strong at every
            // frequency, however close together the modes are
            const double x = hz / lowestHz, recovered = hz / std::sqrt (hz * hz + lowCutHz * lowCutHz);
            const double gain = (n % 2 == 0 ? 1.0 : -1.0) * std::sqrt (std::max (0.0, spacing)) * x / std::sqrt (1.0 + x * x) * recovered;
            list.modes.push_back ({ hz, 1.0, gain * coil.left, gain * coil.right });
        }
    }
    std::sort (list.modes.begin(), list.modes.end(), [] (const Mode& a, const Mode& b) { return a.hz < b.hz; });
    return list;
}

//==============================================================================
/** The tank as it is in an amp: both springs into one pickup, with a fixed decay, for the amp's own
    circuits to drive and to amplify. */
class SpringTank
{
public:
    /** Off the audio thread. */
    void prepare (double sampleRate)
    {
        auto list = springModes (sampleRate, 0.0, level);
        for (auto& mode : list.modes)
        {
            mode.left += mode.right;
            mode.right = 0.0;
        }
        bank.prepare (sampleRate, list);
        bank.setDecay (decaySeconds, lowDecay, highDecay, false);
        bank.reset();
    }

    void reset() noexcept    { bank.reset(); }

    double process (double x) noexcept
    {
        float out, unused;
        bank.process ((float) x, out, unused);
        return out;
    }

private:
    // A long-decay tank: 2.5 to 3 s up to 3.5 kHz
    static constexpr double decaySeconds = 3.06, lowDecay = 0.73, highDecay = 0.64;
    static constexpr double level = 0.005;
    ModalBank bank;
};
} // namespace ReverbDsp
