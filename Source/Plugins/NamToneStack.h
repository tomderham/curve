/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham
   Portions Copyright (c) 2022-2023 Steven Atkinson (NeuralAmpModelerPlugin's
   BasicNamToneStack and AudioDSPTools' filters, whose formulas this follows)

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

// The NAM Loader's tone stack and DC blocker, as Gateway's, so a model sounds the same in both
// at the same settings.
//
// Bass, Middle and Treble go from 0 to 10, flat at 5:
//   Bass    a low shelf at 150 Hz, Q 0.707, 4 dB a step (+/-20 dB)
//   Middle  a peak at 425 Hz, 3 dB a step (+/-15 dB), Q 0.7 boosting and 1.5 (narrower) cutting
//   Treble  a high shelf at 1.8 kHz, Q 0.707, 2 dB a step (+/-10 dB)
// Each is the Audio EQ Cookbook's biquad, as AudioDSPTools computes it. All three at 5 do nothing
// and are skipped. The DC blocker is a first-order high-pass at 5 Hz, as Gateway has after the
// model (its issue 271).

#include <cmath>

namespace NamDsp
{
    /** One biquad, direct form I, as AudioDSPTools runs it. */
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;   // a0 divided out; a1, a2 as subtracted
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;

        void set (double a0, double na1, double na2, double nb0, double nb1, double nb2) noexcept
        {
            b0 = nb0 / a0;  b1 = nb1 / a0;  b2 = nb2 / a0;
            a1 = na1 / a0;  a2 = na2 / a0;
        }

        void reset() noexcept   { x1 = x2 = y1 = y2 = 0.0; }

        double process (double x) noexcept
        {
            const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;  x1 = x;
            y2 = y1;  y1 = y;
            return y;
        }
    };

    struct Cookbook
    {
        double a, cosw, alpha;

        Cookbook (double sampleRate, double frequency, double quality, double gainDb)
        {
            constexpr double pi = 3.14159265358979323846;
            a = std::pow (10.0, gainDb / 40.0);
            const double w0 = 2.0 * pi * frequency / sampleRate;
            cosw = std::cos (w0);
            alpha = std::sin (w0) / (2.0 * quality);
        }
    };

    inline void setLowShelf (Biquad& f, double sampleRate, double frequency, double quality, double gainDb) noexcept
    {
        const Cookbook c (sampleRate, frequency, quality, gainDb);
        const double ap = c.a + 1.0, am = c.a - 1.0, r = 2.0 * std::sqrt (c.a) * c.alpha;
        f.set (ap + am * c.cosw + r, -2.0 * (am + ap * c.cosw), ap + am * c.cosw - r,
               c.a * (ap - am * c.cosw + r), 2.0 * c.a * (am - ap * c.cosw), c.a * (ap - am * c.cosw - r));
    }

    inline void setPeaking (Biquad& f, double sampleRate, double frequency, double quality, double gainDb) noexcept
    {
        const Cookbook c (sampleRate, frequency, quality, gainDb);
        f.set (1.0 + c.alpha / c.a, -2.0 * c.cosw, 1.0 - c.alpha / c.a,
               1.0 + c.alpha * c.a, -2.0 * c.cosw, 1.0 - c.alpha * c.a);
    }

    inline void setHighShelf (Biquad& f, double sampleRate, double frequency, double quality, double gainDb) noexcept
    {
        const Cookbook c (sampleRate, frequency, quality, gainDb);
        const double ap = c.a + 1.0, am = c.a - 1.0, r = 2.0 * std::sqrt (c.a) * c.alpha;
        f.set (ap - am * c.cosw + r, 2.0 * (am - ap * c.cosw), ap - am * c.cosw - r,
               c.a * (ap + am * c.cosw + r), -2.0 * c.a * (am + ap * c.cosw), c.a * (ap + am * c.cosw - r));
    }

    /** Bass, Middle and Treble for one channel. */
    class ToneStack
    {
    public:
        static constexpr double flat = 5.0;

        void prepare (double newRate) noexcept
        {
            rate = newRate;
            bass = middle = treble = -1.0;   // set again, at the new rate
            reset();
        }

        void reset() noexcept
        {
            low.reset();
            mid.reset();
            high.reset();
        }

        static bool differs (double a, double b) noexcept   { return std::abs (a - b) > 1.0e-9; }

        /** Each from 0 to 10. Recomputes only what's changed. */
        void set (double newBass, double newMiddle, double newTreble) noexcept
        {
            if (differs (newBass, bass))
            {
                bass = newBass;
                setLowShelf (low, rate, 150.0, 0.707, 4.0 * (bass - flat));
            }
            if (differs (newMiddle, middle))
            {
                middle = newMiddle;
                const double gainDb = 3.0 * (middle - flat);
                setPeaking (mid, rate, 425.0, gainDb < 0.0 ? 1.5 : 0.7, gainDb);   // wider boosting, so it's less honky
            }
            if (differs (newTreble, treble))
            {
                treble = newTreble;
                setHighShelf (high, rate, 1800.0, 0.707, 2.0 * (treble - flat));
            }
        }

        bool isFlat() const noexcept    { return ! differs (bass, flat) && ! differs (middle, flat) && ! differs (treble, flat); }

        void process (double* data, int frames) noexcept
        {
            for (int i = 0; i < frames; ++i)
                data[i] = high.process (mid.process (low.process (data[i])));
        }

    private:
        double rate = 48000.0, bass = -1.0, middle = -1.0, treble = -1.0;
        Biquad low, mid, high;
    };

    /** A first-order high-pass at 5 Hz: y[n] = alpha * (y[n-1] + x[n] - x[n-1]). */
    class DcBlocker
    {
    public:
        void prepare (double sampleRate) noexcept
        {
            constexpr double pi = 3.14159265358979323846;
            const double c = 2.0 * pi * 5.0 / sampleRate;
            alpha = 1.0 / (c + 1.0);
            reset();
        }

        void reset() noexcept   { x1 = y1 = 0.0; }

        void process (double* data, int frames) noexcept
        {
            for (int i = 0; i < frames; ++i)
            {
                const double x = data[i];
                y1 = alpha * (y1 + x - x1);
                x1 = x;
                data[i] = y1;
            }
        }

    private:
        double alpha = 1.0, x1 = 0.0, y1 = 0.0;
    };
}
