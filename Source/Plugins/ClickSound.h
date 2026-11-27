/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <cmath>

//==============================================================================
/** A metronome's click, the first beat of a bar higher: the Looper's count-in and the Metronome's. */
namespace Curve::Click
{
    inline constexpr double lengthSeconds = 0.05;

    /** The click's sample this far into it, at full level. Nothing after lengthSeconds. */
    inline float sample (double samplesIn, double sampleRate, bool isFirstBeat)
    {
        if (samplesIn < 0.0 || samplesIn >= lengthSeconds * sampleRate)
            return 0.0f;

        const auto frequency = isFirstBeat ? 1760.0 : 1320.0;
        return (float) (0.35 * std::exp (-samplesIn / (0.01 * sampleRate))
                         * std::sin (juce::MathConstants<double>::twoPi * frequency * samplesIn / sampleRate));
    }
}
