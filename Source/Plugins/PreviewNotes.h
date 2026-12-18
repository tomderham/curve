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
    The playing the effect windows' pictures use: two notes picked on a guitar's G string
    (196 Hz and its first harmonics, a 5 ms attack, falling about 9 dB a second, muted after
    1.5 s), the first peaking at firstDb, the second 12 dB softer at secondDb.
*/
namespace PreviewNotes
{
constexpr std::array<double, 2> onsets { 0.25, 2.25 };   // seconds
constexpr double firstDb = -12.0, secondDb = -24.0, noteSeconds = 1.5;

inline std::vector<float> make (double sampleRate, int length)
{
    constexpr double pi = 3.14159265358979323846;
    const int noteLength = std::max (1, (int) std::lround (noteSeconds * sampleRate));
    std::vector<double> note ((size_t) noteLength);
    double peak = 1e-12;
    for (int n = 0; n < noteLength; ++n)
    {
        const double t = n / sampleRate;
        double x = 0.0;
        for (int h = 1; h <= 6; ++h)
            x += std::sin (2.0 * pi * 196.0 * h * t) / h;
        x *= std::min ({ 1.0, t / 0.005, (noteSeconds - t) / 0.03 }) * std::exp (-t / 1.0);
        note[(size_t) n] = x;
        peak = std::max (peak, std::abs (x));
    }

    std::vector<float> out ((size_t) std::max (0, length), 0.0f);
    for (size_t i = 0; i < onsets.size(); ++i)
    {
        const double gain = std::pow (10.0, (i == 0 ? firstDb : secondDb) / 20.0) / peak;
        const int start = (int) std::lround (onsets[i] * sampleRate);
        for (int n = 0; n < noteLength && start + n < length; ++n)
            out[(size_t) (start + n)] += (float) (gain * note[(size_t) n]);
    }
    return out;
}

/** The peak of each of points equal slices of v (1 = full scale). */
inline std::vector<float> slicePeaks (const std::vector<float>& v, int points)
{
    std::vector<float> peaks ((size_t) std::max (0, points), 0.0f);
    const auto length = (long long) v.size();
    for (int i = 0; i < points; ++i)
        for (auto n = length * i / points; n < length * (i + 1) / points; ++n)
            peaks[(size_t) i] = std::max (peaks[(size_t) i], std::abs (v[(size_t) n]));
    return peaks;
}
}
