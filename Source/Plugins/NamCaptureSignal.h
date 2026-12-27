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

// The sound a NAM Capture plays through the plug-ins, and what's told from the answer before a model is
// trained on it. With no JUCE, so the trainer and the tests build it on its own.
//
// 190 s at 48 kHz. The first 10 aren't learned from: two clicks, to find delay the plug-ins don't report,
// and one clip twice, with silence after each, to tell if they change over time or ring on for longer than a
// model hears back. Then 171 s to learn from: sweeps, noise and picked strings made here, and recorded
// playing. The last 9 are other recordings, only to check the model with.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace NamCaptureSignal
{
    constexpr int sampleRate = 48000;
    constexpr int trainStart = 10 * sampleRate, trainLength = 171 * sampleRate, checkLength = 9 * sampleRate;
    constexpr int totalLength = trainStart + trainLength + checkLength;

    constexpr int clicksAt[] = { sampleRate, 2 * sampleRate };
    // Apart by no whole number of cycles of any usual tremolo or chorus
    constexpr int repeatsAt[] = { 153600, 153600 + 150576 }, repeatLength = 72000;

    /** How far back a model hears, in samples: 132 ms. */
    constexpr int modelMemory = 6347;

    /** The recorded clips' lengths in seconds and peaks in dBFS, in the order they are in the file. The last three are to check with. */
    struct Clip { int seconds; double peakDb; };
    constexpr Clip clips[] = { { 5, -0.5 }, { 5, -0.5 }, { 5, -2 }, { 5, -1 }, { 5, -1 }, { 5, -4 }, { 5, -2 }, { 5, -6 }, { 5, -9 }, { 5, -4 },
                               { 5, -10 }, { 5, -7 }, { 5, -3 }, { 5, -36 }, { 5, -1 }, { 5, -12 }, { 5, -8 }, { 5, -5 }, { 5, -12 }, { 5, -14 },
                               { 5, -18 }, { 5, -10 }, { 5, -42 }, { 5, -3 }, { 5, -6 }, { 5, -26 }, { 5, -3 }, { 5, -22 }, { 5, -15 }, { 5, -11 },
                               { 3, -5 }, { 3, -9 }, { 3, -11 } };
    constexpr int numCheckClips = 3, playingLength = 159 * sampleRate;

    inline double gain (double db)   { return std::pow (10.0, db / 20.0); }

    /** The same numbers everywhere, which the standard library's distributions don't promise. */
    struct Random
    {
        std::mt19937 engine { 1 };
        double next()                                { return engine() / 4294967296.0; }
        double between (double low, double high)     { return low + (high - low) * next(); }
        int below (int n)                            { return (int) (next() * n); }
        double normal()                              { return std::sqrt (-2.0 * std::log (1.0 - next())) * std::cos (2.0 * M_PI * next()); }
    };

    inline void fade (float* x, int length, int over = 480)
    {
        for (int i = 0; i < over; ++i)
        {
            const float g = (float) i / (float) (over - 1);
            x[i] *= g;
            x[length - 1 - i] *= g;
        }
    }

    /** 20 Hz to 20 kHz. */
    inline void addSweep (float* out, int length, double db)
    {
        const double k = std::log (1000.0) / length;
        for (int i = 0; i < length; ++i)
            out[i] = (float) (gain (db) * std::sin (2.0 * M_PI * 20.0 * (std::exp (k * i) - 1.0) / (k * sampleRate)));
        fade (out, length);
    }

    /** A plucked string: a burst of noise repeated at its pitch, whose high harmonics die away sooner. */
    inline std::vector<float> pluck (double hz, int length, int softness, double where, Random& random)
    {
        const int period = std::max (2, (int) std::lround (sampleRate / hz));
        std::vector<double> burst ((size_t) period), shaped ((size_t) period);
        for (auto& b : burst)
            b = random.between (-1.0, 1.0);
        const auto smooth = [&] (int i)
        {
            double sum = 0.0;
            for (int j = 0; j < softness; ++j)
                sum += burst[(size_t) (((i - j) % period + period) % period)];
            return sum / softness;
        };
        const int from = std::max (1, (int) (period * where));      // where along the string it's plucked
        for (int i = 0; i < period; ++i)
            shaped[(size_t) i] = smooth (i) - smooth (i - from);

        std::vector<double> out ((size_t) length);
        for (int h = 1; h <= period / 2; ++h)
        {
            const double turn = 2.0 * M_PI * h / period, stepRe = std::cos (turn), stepIm = std::sin (turn);
            double re = 0.0, im = 0.0, c = 1.0, s = 0.0;
            for (int i = 0; i < period; ++i)
            {
                re += shaped[(size_t) i] * c;
                im += shaped[(size_t) i] * s;
                const double next = c * stepRe - s * stepIm;
                s = c * stepIm + s * stepRe;
                c = next;
            }
            const double scale = (2 * h == period ? 1.0 : 2.0) / period, decay = std::exp (-(1.2 + 0.0009 * h * hz) / sampleRate);
            re *= scale;
            im *= scale;
            const double size = std::hypot (re, im);
            const int until = size < 1.0e-5 ? 0 : (int) std::min ((double) length, std::log (1.0e-5 / size) / std::log (decay));
            c = 1.0;
            s = 0.0;
            for (int i = 0; i < until; ++i)
            {
                out[(size_t) i] += re * c + im * s;
                const double next = (c * stepRe - s * stepIm) * decay;
                s = (c * stepIm + s * stepRe) * decay;
                c = next;
            }
        }
        double peak = 1.0e-9;
        for (double v : out)
            peak = std::max (peak, std::abs (v));
        std::vector<float> result ((size_t) length);
        for (size_t i = 0; i < result.size(); ++i)
            result[i] = (float) (out[i] / peak);
        return result;
    }

    /** Notes and chords from low B up, picked at random and often over each other. */
    inline void addPicking (float* out, int length, double rmsDb, Random& random)
    {
        static const std::vector<int> shapes[] = { { 0 }, { 0, 7 }, { 0, 7, 12 }, { 0, 4, 7, 12 }, { 0, 1 } };
        static constexpr double gaps[] = { 0.06, 0.09, 0.12, 0.18, 0.3 };
        std::vector<double> y ((size_t) length);
        for (double t = 0.0; t < (double) length / sampleRate - 0.1; t += gaps[random.below (5)])
        {
            const double root = 30.9 * std::pow (2.0, random.below (random.next() > 0.35 ? 45 : 17) / 12.0);
            for (int step : shapes[random.below (5)])
            {
                const int samples = (int) (random.between (0.1, 0.9) * sampleRate), at = (int) (t * sampleRate);
                const int softness = 1 + random.below (8);
                const double where = random.between (0.08, 0.4), level = random.between (0.3, 1.0);
                auto note = pluck (root * std::pow (2.0, step / 12.0), samples, softness, where, random);
                fade (note.data(), samples, 48);
                for (int i = 0; i < std::min (samples, length - at); ++i)
                    y[(size_t) (at + i)] += level * note[(size_t) i];
            }
        }
        double power = 0.0;
        for (double v : y)
            power += v * v;
        const double scale = gain (rmsDb) / std::sqrt (power / length);
        for (int i = 0; i < length; ++i)
            out[i] = (float) std::tanh (scale * y[(size_t) i]);
        fade (out, length);
    }

    /** The whole sound. playing: the recorded clips, playingLength samples; empty if it's any other length. */
    inline std::vector<float> make (const std::vector<float>& playing)
    {
        if ((int) playing.size() != playingLength)
            return {};

        std::vector<float> x ((size_t) totalLength);
        for (int at : clicksAt)
            x[(size_t) at] = 0.9f;

        const auto addClip = [&] (int to, int from, int length, double peakDb)
        {
            float peak = 1.0e-9f;
            for (int i = 0; i < length; ++i)
                peak = std::max (peak, std::abs (playing[(size_t) (from + i)]));
            const float g = (float) gain (peakDb) / peak;
            for (int i = 0; i < length; ++i)
                x[(size_t) (to + i)] = g * playing[(size_t) (from + i)];
            fade (x.data() + to, length);
        };
        for (int at : repeatsAt)
            addClip (at, 0, repeatLength, -6.0);

        Random random;
        int at = trainStart + sampleRate / 2;
        for (double db : { -1.0, -12.0, -30.0 })
        {
            addSweep (x.data() + at, sampleRate, db);
            at += sampleRate;
        }
        for (int i = 0; i < sampleRate; ++i)
            x[(size_t) (at + i)] = (float) std::clamp (random.normal() * gain (-17.0), -1.0, 1.0);
        fade (x.data() + at, sampleRate);
        at += sampleRate;
        for (int i = 0; i < sampleRate; ++i)
            x[(size_t) (at + i)] = (float) (random.normal() * gain (-20.0 - 35.0 * i / (sampleRate - 1)));
        fade (x.data() + at, sampleRate);
        at += sampleRate;
        for (double db : { -11.0, -16.0 })
        {
            addPicking (x.data() + at, 6 * sampleRate, db, random);
            at += 6 * sampleRate;
        }

        constexpr int numClips = (int) (sizeof (clips) / sizeof (clips[0]));
        int from = 0;
        for (int i = 0; i < numClips; ++i)
        {
            if (i == numClips - numCheckClips)
                at = trainStart + trainLength;
            const int length = clips[i].seconds * sampleRate;
            addClip (at, from, length, clips[i].peakDb);
            at += length;
            from += length;
        }
        return x;
    }

    //==============================================================================
    /** What the plug-ins' answer to it, as long as it is, says about them. */
    struct Findings
    {
        bool silent = false, broken = false;    // nothing came back, or something that isn't a number
        int delay = 0;                          // samples they're late by; a little early if their filters are
        double changeDb = -200.0;               // how much the same clip differs from one time to another
        double tailDb = -200.0;                 // how much is left once it's longer ago than a model hears back

        bool changesOverTime() const noexcept   { return changeDb > -16.0; }   // an amp recovering from what was played before: -22
        bool ringsOn() const noexcept           { return tailDb > -40.0; }
    };

    inline double toDb (double power, double ofPower)   { return 10.0 * std::log10 (std::max (power, 1.0e-20) / std::max (ofPower, 1.0e-20)); }

    inline Findings examine (const std::vector<float>& answer)
    {
        Findings f;
        if ((int) answer.size() != totalLength)
        {
            f.broken = true;
            return f;
        }

        double power = 0.0;
        for (int i = 0; i < totalLength; ++i)
        {
            const float v = answer[(size_t) i];
            f.broken = f.broken || ! std::isfinite (v);
            if (i >= trainStart)
                power += (double) v * v;
        }
        f.silent = ! f.broken && std::sqrt (power / (totalLength - trainStart)) < 1.0e-6;
        if (f.broken || f.silent)
            return f;

        // From the first sample that stands out after a click, less one to be safe, as the earliest of the two has it
        constexpr int before = 256, after = 40000;
        bool found = false;
        for (int click : clicksAt)
        {
            float floor = 0.0f, peak = 0.0f;
            for (int i = click - 9600; i < click - before; ++i)
                floor = std::max (floor, std::abs (answer[(size_t) i]));
            for (int i = click - before; i < click + after; ++i)
                peak = std::max (peak, std::abs (answer[(size_t) i]));
            const float threshold = std::max (1.5f * floor, 0.001f * peak);
            if (peak <= 4.0f * floor)
                continue;   // lost in its noise, or held back by a gate
            for (int i = click - before; i < click + after; ++i)
                if (std::abs (answer[(size_t) i]) > threshold)
                {
                    const int late = i - click - 1;
                    f.delay = found ? std::min (f.delay, late) : late;
                    found = true;
                    break;
                }
        }

        const auto energy = [&] (int from, int length)
        {
            double sum = 0.0;
            for (int i = from; i < from + length; ++i)
                sum += (double) answer[(size_t) i] * answer[(size_t) i];
            return sum;
        };
        const int first = repeatsAt[0] + f.delay, second = repeatsAt[1] + f.delay;
        const double played = energy (first, repeatLength);
        double difference = 0.0;
        for (int i = 0; i < repeatLength; ++i)
        {
            const double d = answer[(size_t) (first + i)] - answer[(size_t) (second + i)];
            difference += d * d;
        }
        f.changeDb = toDb (difference, played);

        // Less the noise there was before anything played
        const int rest = sampleRate;
        const double left = energy (first + repeatLength + modelMemory, rest);
        const double hiss = energy (sampleRate / 2 - 4800, 4800) * rest / 4800.0;
        f.tailDb = toDb (std::max (0.0, left - hiss), played);
        return f;
    }
}
