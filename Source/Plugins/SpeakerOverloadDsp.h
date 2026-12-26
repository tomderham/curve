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

// What a guitar speaker does when it's pushed, which an impulse response can't hold. No JUCE, so the
// tests build it on its own.
//
// It's nearly all in the lows. There the cone moves furthest, far enough that its suspension
// stiffens and its coil leaves the strongest part of the magnet's field. Measured on a 30 W, 12-inch
// speaker (Yeh, Bank and Karjalainen, "Nonlinear modeling of a guitar loudspeaker cabinet", DAFx-08),
// all the harmonics together were 35% of a 70 Hz tone at its rated power, 6% of 100 Hz, and about 1%
// from 200 Hz up.
//
// As there: the cone's movement is the input through a resonant low-pass, at 71 Hz with a Q of 0.64;
// a curve bends it; and the low-pass undone turns it back into an input, for the IR to follow. Only
// what the curve changes goes that way, so what's quiet passes through as it is. The curve is fitted
// to the harmonics measured, through that cabinet's response: gentle, with a limit to how far the
// cone goes, more on one side than on the other, and past which the lows get no louder.

#include <algorithm>
#include <cmath>

namespace SpeakerOverloadDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr double resonanceHz = 71.2, resonanceQ = 0.64;

// With Overload at 100%, a full-scale 71 Hz tone moves the cone this many times as far as the
// speaker's rated power does. So at 25%, full scale is its rated power
constexpr double maxDrive = 4.0;

/** Where the cone goes, for where it would: 1 is as far as its rated power moves it. */
inline double bend (double x) noexcept
{
    constexpr double square = 0.0212, cube = -0.0164;
    const auto curve = [] (double v) { return v + square * v * v + cube * v * v * v; };
    const auto slope = [] (double v) { return 1.0 + 2.0 * square * v + 3.0 * cube * v * v; };
    constexpr double out = 0.9, outRoom = 1.25, in = -0.62, inRoom = 1.0;

    if (x > out)
        return curve (out) + slope (out) * outRoom * std::tanh ((x - out) / outRoom);
    if (x < in)
        return curve (in) + slope (in) * inRoom * std::tanh ((x - in) / inRoom);
    return curve (x);
}

/** One channel. */
class Speaker
{
public:
    void prepare (double sampleRate) noexcept
    {
        const double w = 2.0 * pi * resonanceHz / sampleRate;
        const double radius = std::exp (-0.5 * w / resonanceQ);
        a1 = 2.0 * radius * std::cos (w * std::sqrt (1.0 - 0.25 / (resonanceQ * resonanceQ)));
        a2 = -radius * radius;
        b = 1.0 - a1 - a2;
        smooth = 1.0 - std::exp (-1.0 / (0.015 * sampleRate));
        block = std::exp (-2.0 * pi * 8.0 / sampleRate);
        reset();
    }

    void reset() noexcept
    {
        x1 = x2 = d1 = d2 = blockIn = blockOut = 0.0;
        drive[0] = drive[1] = drive[2] = target;
    }

    /** 0 (off) to 1. It's glided to. */
    void setAmount (double amount) noexcept   { target = maxDrive * std::clamp (amount, 0.0, 1.0); }

    /** Off, with nothing left fading out: process() gives back its input. */
    bool isOff() const noexcept   { return target <= 0.0 && drive[2] <= 0.0; }

    float process (float input) noexcept
    {
        if (isOff())
            return input;

        // Three in a row, as undoing the low-pass would make a click of anything more sudden
        drive[0] += (target - drive[0]) * smooth;
        drive[1] += (drive[0] - drive[1]) * smooth;
        drive[2] += (drive[1] - drive[2]) * smooth;

        const double x = b * input + a1 * x1 + a2 * x2;
        x2 = x1;
        x1 = x;

        const double g = drive[2] / resonanceQ;
        const double d = g > 1.0e-9 ? bend (g * x) / g - x : 0.0;
        const double added = (d - a1 * d1 - a2 * d2) / b;
        d2 = d1;
        d1 = d;

        // Without the steady part, which moves the cone but isn't sound
        blockOut = added - blockIn + block * blockOut;
        blockIn = added;

        if (target <= 0.0 && drive[0] < 1.0e-5 && drive[2] < 1.0e-5)
        {
            x1 = x2 = d1 = d2 = blockIn = blockOut = 0.0;
            drive[0] = drive[1] = drive[2] = 0.0;
        }
        return (float) (input + blockOut);
    }

private:
    double a1 = 0.0, a2 = 0.0, b = 1.0, smooth = 1.0, block = 0.0, target = 0.0;
    double drive[3] {};
    double x1 = 0.0, x2 = 0.0, d1 = 0.0, d2 = 0.0, blockIn = 0.0, blockOut = 0.0;
};
}
