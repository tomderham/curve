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

#include "PitchDsp.h"

#include <algorithm>
#include <cmath>

namespace PitchDsp
{
/**
    The analog octave divider: one and two octaves down, in the way of the classic octave pedals, with no
    latency. Monophonic: a single note tracks; chords and double stops break up, as they do on the pedals.

    - The input, summed to mono, goes through a 4th-order Butterworth low-pass (Range: 300 Hz for guitar,
      150 Hz for bass), then a second that follows the note, at 1.4 times its frequency (Classic's YIN
      tracker, down to 60 Hz, or 28 Hz for bass): that leaves the fundamental, nearly a sine. A fixed filter
      alone can't: a low B's 2nd and 3rd harmonics pass a 150 Hz one, and by their phases can cross zero
      again within the period, and the divider counts twice. With no note it opens to the Range again.
    - A comparator with hysteresis (15% of that signal's envelope) arms on each negative half-cycle and fires
      at the next upward zero crossing. Each firing toggles a flip-flop (Oct 1, half the frequency), and each
      upward toggle of that toggles a second (Oct 2, a quarter).
    - Each flip-flop switches the polarity of the filtered signal: one period up, the next inverted, which
      repeats at half the frequency (a quarter for Oct 2). Switching at the zero crossing doesn't step.
    - A 2nd-order low-pass at twice the Range smooths each voice; they're brought to about the input's level
      (0.8 of the ratio of the input's envelope to the filtered signal's, at most 8 times), and gated below about -60 dBFS,
      where the comparator would only follow noise.
    - Direct, Oct 1 and Oct 2 are levels (1 = the input's own), followed over 10 ms. Direct alone at 1 is the
      input, bit-exact. The voices are mono, added to every channel.
*/
class OctaveDivider
{
public:
    enum class Range { guitar, bass };

    void prepare (double newRate, int newChannels)
    {
        rate = newRate > 0.0 ? newRate : 48000.0;
        channels = std::max (1, newChannels);
        attack = 1.0 - std::exp (-1.0 / (0.001 * rate));
        release = 1.0 - std::exp (-1.0 / (0.06 * rate));
        gateStep = 1.0 / (0.005 * rate);
        levelSmoothing = 1.0 - std::exp (-1.0 / (0.01 * rate));
        dcCoefficient = std::exp (-2.0 * pi * 15.0 / rate);
        guitarTracker.prepare (rate, PeriodTracker::guitarHz);
        bassTracker.prepare (rate, PeriodTracker::bassHz);
        setFilters();
        reset();
    }

    void reset()
    {
        for (auto* f : { &detectA, &detectB, &trackA, &trackB, &smooth1, &smooth2 }) f->reset();
        guitarTracker.reset();
        bassTracker.reset();
        setTracking (0.0);
        dcIn = dcOut = 0.0;
        envInput = envFiltered = 0.0;
        armed = false;
        q1 = q2 = 1.0;
        gate = 0.0;
        direct = directTarget;
        oct1 = oct1Target;
        oct2 = oct2Target;
    }

    void setRange (Range r)
    {
        if (r != range)
        {
            range = r;
            setFilters();
        }
    }

    /** Levels: 1 is the input's own. */
    void setLevels (double directLevel, double oct1Level, double oct2Level) noexcept
    {
        directTarget = std::max (0.0, directLevel);
        oct1Target = std::max (0.0, oct1Level);
        oct2Target = std::max (0.0, oct2Level);
    }

    /** In place or out of place. */
    void process (const float* const* in, float* const* out, int numChannels, int numSamples) noexcept
    {
        numChannels = std::min (numChannels, channels);
        const double gateOn = 1.0e-3, gateOff = 0.5e-3;   // about -60 and -66 dBFS: hysteresis, so it doesn't chatter

        for (int n = 0; n < numSamples; ++n)
        {
            double sum = 0.0;
            for (int c = 0; c < numChannels; ++c) sum += in[c][n];
            const double x = sum / numChannels;

            // DC out first: an offset would move the zero crossings
            const double hp = x - dcIn + dcCoefficient * dcOut;
            dcIn = x;
            dcOut = hp;

            // The tracking filter follows the note, and opens to the Range when there's none
            auto& tracker = range == Range::bass ? bassTracker : guitarTracker;
            const auto mono = (float) hp;
            tracker.push (&mono, 1);
            const double period = tracker.getPeriod();
            setTracking (period > 0.0 ? rate / period : 0.0);

            const double f = trackB.process (trackA.process (detectB.process (detectA.process (hp))));
            follow (envInput, std::abs (hp));
            follow (envFiltered, std::abs (f));

            // The comparator and the flip-flops
            const double hysteresis = 0.15 * envFiltered;
            if (f < -hysteresis)
                armed = true;
            else if (armed && f >= 0.0)
            {
                armed = false;
                q1 = -q1;
                if (q1 > 0.0)
                    q2 = -q2;
            }

            const bool open = gate > 0.0 ? envInput > gateOff : envInput > gateOn;
            gate = open ? std::min (1.0, gate + gateStep) : std::max (0.0, gate - gateStep);

            approach (direct, directTarget);
            approach (oct1, oct1Target);
            approach (oct2, oct2Target);

            const double makeup = std::min (8.0, 0.8 * envInput / std::max (envFiltered, 1.0e-9));   // 0.8: about the input's level
            // Oct 1 switches the note's polarity every period: up, then inverted, which repeats at half its
            // frequency. Oct 2 switches the rectified note every two, a rounded square at a quarter (the
            // note itself switched so has almost nothing there)
            const double s1 = smooth1.process (q1 * f), s2 = smooth2.process (q2 * std::abs (f));
            const auto sub = (float) (gate * makeup * (oct1 * s1 + oct2 * s2));
            const auto d = (float) direct;

            for (int c = 0; c < numChannels; ++c)
                out[c][n] = d * in[c][n] + sub;
        }
    }

private:
    double rate = 48000.0;
    int channels = 1;
    Range range = Range::guitar;
    Biquad detectA, detectB, trackA, trackB, smooth1, smooth2;
    PeriodTracker guitarTracker, bassTracker;
    double trackingHz = -1.0;
    double dcIn = 0.0, dcOut = 0.0, dcCoefficient = 0.998;
    double envInput = 0.0, envFiltered = 0.0, attack = 0.02, release = 0.0003;
    double gate = 0.0, gateStep = 0.004;
    bool armed = false;
    double q1 = 1.0, q2 = 1.0;
    double direct = 1.0, oct1 = 0.0, oct2 = 0.0;
    double directTarget = 1.0, oct1Target = 0.0, oct2Target = 0.0, levelSmoothing = 0.002;

    void setFilters()
    {
        const double hz = range == Range::bass ? 150.0 : 300.0;
        detectA.setLowPass (hz, 0.5412, rate);
        detectB.setLowPass (hz, 1.3066, rate);
        smooth1.setLowPass (2.0 * hz, 0.7071, rate);
        smooth2.setLowPass (2.0 * hz, 0.7071, rate);
        trackingHz = -1.0;
        setTracking (0.0);
    }

    /** The tracking filter at 1.4 times the note, or at the Range with none (hz 0); moved only on a real change. */
    void setTracking (double hz) noexcept
    {
        const double rangeHz = range == Range::bass ? 150.0 : 300.0;
        const double cutoff = hz > 0.0 ? std::min (1.4 * hz, 0.45 * rate) : rangeHz;
        if (trackingHz > 0.0 && std::abs (cutoff / trackingHz - 1.0) < 0.01)
            return;
        trackingHz = cutoff;
        trackA.setLowPass (cutoff, 0.5412, rate);
        trackB.setLowPass (cutoff, 1.3066, rate);
    }

    void follow (double& envelope, double v) const noexcept
    {
        envelope += (v - envelope) * (v > envelope ? attack : release);
    }

    void approach (double& level, double target) const noexcept
    {
        level += (target - level) * levelSmoothing;
        if (std::abs (target - level) < 1.0e-6)
            level = target;
    }
};

} // namespace PitchDsp
