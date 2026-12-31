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

#include <cmath>

//==============================================================================
/** ln cosh x: tanh's integral, with no overflow. */
inline double logCosh (double x) noexcept
{
    const double a = std::abs (x);
    return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994530942;
}

/**
    A tanh with first-order antiderivative antialiasing: each output is the curve's average over
    the straight line from the last input to this one (its integral's slope), not its value at
    this one, so that the harmonics that would fold back past Nyquist are kept down. It works best
    at a raised sample rate. It delays by half a sample, and takes a little off the top: at twice
    a 44.1 kHz host's rate, 0.6 dB at 10 kHz.
*/
class AveragedTanh
{
public:
    /** As if the input had been resting at x. */
    void reset (double x = 0.0) noexcept    { last = x; }

    double process (double x) noexcept
    {
        const double from = last, step = x - from;
        last = x;
        if (std::abs (step) < 1e-5 * (1.0 + std::abs (x)))
            return std::tanh (0.5 * (x + from));     // too close together for the slope to be exact
        return (logCosh (x) - logCosh (from)) / step;
    }

private:
    double last = 0.0;
};

/** The same for SaturationDsp::softLimit(): straight up to knee x limit, then a tanh into the limit. */
class AveragedSoftLimit
{
public:
    AveragedSoftLimit (double limit, double knee) noexcept   : start (knee * limit), span (limit - start) {}

    void reset (double x = 0.0) noexcept    { last = x; }

    double process (double x) noexcept
    {
        const double from = last, step = x - from;
        last = x;
        if (std::abs (x) <= start && std::abs (from) <= start)
            return 0.5 * (x + from);
        if (std::abs (step) < 1e-5 * (1.0 + std::abs (x)))
            return value (0.5 * (x + from));
        return (integral (x) - integral (from)) / step;
    }

private:
    double value (double x) const noexcept
    {
        const double a = std::abs (x);
        return a <= start ? x : std::copysign (start + span * std::tanh ((a - start) / span), x);
    }

    double integral (double x) const noexcept
    {
        const double a = std::abs (x);
        return a <= start ? 0.5 * a * a
                          : 0.5 * start * start + start * (a - start) + span * span * logCosh ((a - start) / span);
    }

    double start, span, last = 0.0;
};
