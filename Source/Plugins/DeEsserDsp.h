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
#include "SaturationDsp.h"

#include <algorithm>
#include <cmath>
#include <vector>

//==============================================================================
/**
    The De-Esser node's processing: turns down the sharp "s" and "sh" of a voice.

    It listens above Frequency, and compares what's there with how loud the voice has been: the level
    below Frequency, which rises quickly and falls slowly, so that an "s" doesn't raise it and a pause
    doesn't lose it. So there's no threshold to set again when the singer or the preamp gets louder.
    The highs also have to stand out from what's under them at that moment, as they do in an "s" and
    don't in a vowel, however bright. What's over both limits, which Sensitivity sets, is turned down,
    by Reduction at the most.

    Split turns down only the highs, with a shelf; Wide turns the whole sound down. The channels are
    turned down together. No latency, and with nothing to turn down the sound passes unchanged. No
    allocation after prepare().
*/
namespace DeEsserDsp
{
using SaturationDsp::Biquad;
using SaturationDsp::Smoothed;
using SaturationDsp::finiteOrZero;
using SaturationDsp::gainFor;
using SaturationDsp::pi;
using SaturationDsp::smoothingFor;

enum Mode { split = 0, wide = 1 };

constexpr double minFrequencyHz = 2000.0, maxFrequencyHz = 12000.0, maxReductionDb = 20.0;

struct Controls
{
    bool active = true;
    int mode = split;
    double frequencyHz = 5500.0;
    double sensitivity = 0.5;       // 0 to 1
    double reductionDb = 8.0;       // the most it turns down
    bool listen = false;            // plays what it takes away
};

inline double dbOf (double gain) noexcept { return 20.0 * std::log10 (std::max (gain, 1.0e-9)); }

/** Where the limit on the highs is, from the voice's level: -8 dB at 0, -30 dB at 100%. */
inline double limitDb (double sensitivity) noexcept { return -8.0 - 22.0 * std::clamp (sensitivity, 0.0, 1.0); }

/** Where the limit on the highs is, from the level under them at that moment: -2 dB at 0, -14 dB at 100%. */
inline double standOutDb (double sensitivity) noexcept { return -2.0 - 12.0 * std::clamp (sensitivity, 0.0, 1.0); }

/** The shelf's corner: under Frequency, so that it's nearly all the way down there. */
inline double shelfHz (double frequencyHz) noexcept { return 0.75 * frequencyHz; }

//==============================================================================
/** A high shelf whose gain can move every sample: a state-variable filter (after Simper). */
struct Shelf
{
    double s1 = 0.0, s2 = 0.0;

    void reset() noexcept { s1 = s2 = 0.0; }

    /** g0 is tan (pi hz / rate); root is the gain's square root, gain itself above the corner. */
    double process (double x, double g0, double root) noexcept
    {
        constexpr double k = 1.41421356;
        const double rootOfRoot = std::sqrt (root), g = g0 * rootOfRoot;
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        const double gain = root * root;
        return gain * x + k * (1.0 - root) * root * v1 + (1.0 - gain) * v2;
    }
};

/** The shelf's gain at hz, in dB, for a picture. */
inline double shelfDb (double hz, double frequencyHz, double gainDb) noexcept
{
    // H (s) = A (A s^2 + sqrt(A) k s + 1) / (s^2 + sqrt(A) k s + A), A the gain's square root
    const double a = gainFor (0.5 * gainDb), w = hz / shelfHz (frequencyHz), k = 1.41421356 * std::sqrt (a);
    const double top = std::hypot (1.0 - a * w * w, k * w), bottom = std::hypot (a - w * w, k * w);
    return dbOf (a * top / bottom);
}

//==============================================================================
class DeEsser
{
public:
    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        smoothing = smoothingFor (0.02, sampleRate);
        highK = smoothingFor (0.0015, sampleRate);
        voiceK = smoothingFor (0.015, sampleRate);
        nowK = smoothingFor (0.005, sampleRate);
        attackK = smoothingFor (0.001, sampleRate);
        releaseK = smoothingFor (0.045, sampleRate);
        voiceFall = 4.0 / sampleRate;       // dB a sample: 4 dB a second
        reset();
    }

    void setControls (const Controls& c) noexcept { target = c; }

    void reset() noexcept
    {
        applyTargets();
        for (auto* s : { &frequency, &limit, &standOut, &range, &wideMix, &listenMix })
            s->snap();
        for (auto& ch : channels)
            ch = Channel {};
        highPower = voicePower = nowPower = 0.0;
        voiceDb = floorDb;
        gainDb = 0.0;
        reduction = 0.0;
        tuneTo (frequency.current);
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        const int count = std::min (numChannels, (int) channels.size());
        double most = 0.0;

        for (int n = 0; n < numSamples; ++n)
        {
            for (auto* s : { &limit, &standOut, &range, &wideMix, &listenMix })
                s->step (smoothing);
            if (std::abs (frequency.target - frequency.current) > 0.5)
            {
                frequency.step (smoothing);
                if ((++tuning & 15) == 0)
                    tuneTo (frequency.current);
            }
            else if (std::abs (tunedTo - frequency.target) > 0.0)
            {
                frequency.snap();
                tuneTo (frequency.current);
            }

            // The loudest channel's highs, and the voice under them
            double high = 0.0, voice = 0.0;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                ch.in = finiteOrZero (data[c][n]);
                const double heard = run (ch.high2, highPass, run (ch.high1, highPass, ch.in));
                const double low = run (ch.low2, lowPass, run (ch.low1, voicePass, ch.in));
                high = std::max (high, heard * heard);
                voice = std::max (voice, low * low);
            }
            highPower += highK * (high - highPower);
            voicePower += voiceK * (voice - voicePower);
            nowPower += nowK * (voice - nowPower);

            // The voice's level holds through a pause or an "s", and never counts as under the floor
            voiceDb = std::max ({ 10.0 * std::log10 (std::max (voicePower, 1.0e-12)), voiceDb - voiceFall, floorDb });
            const double highDb = 10.0 * std::log10 (std::max (highPower, 1.0e-12)), nowDb = 10.0 * std::log10 (std::max (nowPower, 1.0e-12));
            const double over = highDb - std::max (voiceDb + limit.current, nowDb + standOut.current);
            const double wanted = -softRange (slope * std::max (0.0, over), range.current);
            gainDb += (wanted < gainDb ? attackK : releaseK) * (wanted - gainDb);
            if (gainDb > -1.0e-4 && wanted >= 0.0)
                gainDb = 0.0;
            most = std::max (most, -gainDb);

            const double gain = gainDb < 0.0 ? std::exp (gainDb * 0.11512925464970229) : 1.0, root = std::sqrt (gain);
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                // The shelf at no reduction gives back the input exactly
                const double shelved = ch.shelf.process (ch.in, shelfTan, root);
                double out = root < 1.0 ? shelved : ch.in;
                if (wideMix.current > 1.0e-6)
                    out += wideMix.current * (gain * ch.in - out);
                if (listenMix.current > 1.0e-6)
                    out += listenMix.current * (ch.in - 2.0 * out);     // in - out, in place of out
                data[c][n] = (float) out;
            }
        }
        reduction = most;
    }

    /** The most it turned down over the last block, in dB (positive). */
    double gainReductionDb() const noexcept { return reduction; }

private:
    // Under -50 dBFS of voice it's noise and breath, left alone; 3 dB of every 4 over the limit goes
    static constexpr double floorDb = -50.0, slope = 0.75;

    struct State { double s1 = 0.0, s2 = 0.0; };

    static double run (State& s, const Biquad& f, double x) noexcept
    {
        const double y = f.b0 * x + s.s1;
        s.s1 = f.b1 * x - f.a1 * y + s.s2;
        s.s2 = f.b2 * x - f.a2 * y;
        return y;
    }

    struct Channel
    {
        State high1, high2, low1, low2;
        Shelf shelf;
        double in = 0.0;
    };

    /** Up to the range, easing into it over its last part. */
    static double softRange (double db, double most) noexcept
    {
        return most <= 0.01 ? 0.0 : SaturationDsp::softLimit (db, most, 0.6);
    }

    void applyTargets() noexcept
    {
        frequency.target = std::clamp (target.frequencyHz, minFrequencyHz, std::min (maxFrequencyHz, 0.4 * sampleRate));
        limit.target = limitDb (target.sensitivity);
        standOut.target = standOutDb (target.sensitivity);
        range.target = target.active ? std::clamp (target.reductionDb, 0.0, maxReductionDb) : 0.0;
        wideMix.target = target.mode == wide ? 1.0 : 0.0;
        listenMix.target = target.listen && target.active ? 1.0 : 0.0;
    }

    void tuneTo (double hz) noexcept
    {
        tunedTo = hz;
        highPass.setHighPass (hz, 0.707, sampleRate);
        lowPass.setLowPass (0.6 * hz, 0.707, sampleRate);
        voicePass.setHighPass (120.0, 0.707, sampleRate);
        shelfTan = std::tan (pi * shelfHz (hz) / sampleRate);
    }

    Controls target;
    double sampleRate = 48000.0;
    std::vector<Channel> channels;
    Biquad highPass, lowPass, voicePass;
    Smoothed frequency, limit, standOut, range, wideMix, listenMix;
    double shelfTan = 0.0, tunedTo = 0.0, smoothing = 0.0, highK = 0.0, voiceK = 0.0, nowK = 0.0, attackK = 0.0, releaseK = 0.0, voiceFall = 0.0;
    double highPower = 0.0, voicePower = 0.0, nowPower = 0.0, voiceDb = floorDb, gainDb = 0.0, reduction = 0.0;
    unsigned tuning = 0;
};

} // namespace DeEsserDsp
