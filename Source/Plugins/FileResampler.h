/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <vector>

namespace FileResampler
{
    /** Resamples one channel of a whole file, e.g. a loop, to another rate, in place in time: the
        first sample out is the first in, and its end isn't cut off. JUCE's interpolator gives its
        output a fixed number of input samples late, so that many are put through first, unheard, and
        silence follows the input to bring out its end.

        The ratio is the input's rate over the output's. */
    inline void resample (const float* input, int inputLength, double ratio, float* output, int outputLength)
    {
        using Interpolator = juce::WindowedSincInterpolator;
        const auto latency = (int) Interpolator::getBaseLatency();

        const auto needed = juce::jmax (inputLength, (int) std::ceil (outputLength * ratio)) + latency + 8;
        std::vector<float> padded ((size_t) needed, 0.0f);
        std::copy (input, input + inputLength, padded.begin());

        Interpolator interpolator;
        std::vector<float> unheard ((size_t) latency);
        interpolator.process (1.0, padded.data(), unheard.data(), latency);
        interpolator.process (ratio, padded.data() + latency, output, outputLength);
    }
}
