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
#include <cmath>

/** Replaces samples that aren't numbers, or are infinite, e.g. from a misbehaving plug-in, with
    silence: one would stay in an effect's filters and envelopes for good. */
inline void replaceNonFiniteSamples (juce::AudioBuffer<float>& buffer, int numChannels) noexcept
{
    for (int ch = 0; ch < juce::jmin (numChannels, buffer.getNumChannels()); ++ch)
    {
        auto* data = buffer.getWritePointer (ch);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (! std::isfinite (data[i]))
                data[i] = 0.0f;
    }
}
