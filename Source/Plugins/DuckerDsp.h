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
#include <cmath>

//==============================================================================
/**
    Turns an effect's repeats or tail down while you play, and lets them back up as you stop: the
    gain for the wet sound, from the dry input.

    There's no threshold to set, as the playing is compared with its own recent loudness. The
    reference is the loudest recent peak level: it rises at once and falls slowly. Within
    fullBelowDb of it the wet is turned down by the whole amount, from noneBelowDb down not at all,
    and evenly in dB between. So quiet and loud playing duck alike, and the wet comes back as a
    ringing note dies away.

    The gain is worked out about once a millisecond and drawn as a line between. With the amount at
    0 and the gain back up, next() returns exactly 1.
*/
namespace DuckerDsp
{

constexpr double maxAmountDb = 24.0;
constexpr double fullBelowDb = 6.0, noneBelowDb = 24.0;       // under the reference
constexpr double floorDb = -60.0;                             // quieter than this isn't playing
constexpr double referenceFallDbPerSecond = 2.0;
constexpr double levelSeconds = 0.05, downSeconds = 0.01, upSeconds = 0.3;

class Ducker
{
public:
    void prepare (double sampleRate) noexcept
    {
        const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        interval = std::max (1, (int) std::lround (rate * 0.001));
        const double seconds = interval / rate;
        levelFall = (float) std::exp (-seconds / levelSeconds);
        referenceFall = referenceFallDbPerSecond * seconds;
        down = 1.0 - std::exp (-seconds / downSeconds);
        up = 1.0 - std::exp (-seconds / upSeconds);
        reset();
    }

    /** Up, with nothing played yet. */
    void reset() noexcept
    {
        peak = level = 0.0f;
        reference = floorDb;
        gainDb = 0.0;
        gain = 1.0f;
        step = 0.0f;
        count = 0;
        active = false;
    }

    /** How far the wet is turned down while you play, in dB; 0 is off. */
    void setAmount (double db) noexcept
    {
        amountDb = std::clamp (db, 0.0, maxAmountDb);
        if (amountDb > 0.0)
            active = true;
    }

    /** The wet's gain for this sample, from the input's (the louder of its sides, without sign). */
    float next (float input) noexcept
    {
        if (! active)
            return 1.0f;

        peak = std::max (peak, input);
        gain += step;
        if (++count >= interval)
            update();
        return gain;
    }

private:
    void update() noexcept
    {
        count = 0;
        level = std::max (peak, level * levelFall);
        peak = 0.0f;

        const double db = 20.0 * std::log10 (std::max ((double) level, 1.0e-6));
        reference = std::max ({ floorDb, db, reference - referenceFall });
        const double playing = db <= floorDb ? 0.0
                             : std::clamp ((db - reference + noneBelowDb) / (noneBelowDb - fullBelowDb), 0.0, 1.0);

        const double target = -amountDb * playing;
        gainDb += (target < gainDb ? down : up) * (target - gainDb);

        // Turned off, and back up: exactly 1 from here, with nothing to work out
        if (amountDb <= 0.0 && gainDb > -0.001)
        {
            reset();
            return;
        }
        step = ((float) std::pow (10.0, gainDb / 20.0) - gain) / (float) interval;
    }

    double amountDb = 0.0, reference = floorDb, referenceFall = 0.0, gainDb = 0.0, down = 1.0, up = 1.0;
    float peak = 0.0f, level = 0.0f, levelFall = 0.0f, gain = 1.0f, step = 0.0f;
    int interval = 48, count = 0;
    bool active = false;
};

} // namespace DuckerDsp
