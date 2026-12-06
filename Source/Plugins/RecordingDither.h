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

//==============================================================================
/**
    Dither for a recording saved as 16 or 24-bit, added just before JUCE's writer turns each sample
    into an integer: flat TPDF, +/-1 step, independent per channel. Rounding alone leaves an error that follows the
    signal, heard as grain on quiet tails; with dither it's a steady noise instead. No noise shaping,
    as recordings are worked on further, and EQ or gain would bring shaped noise back up.

    Silence stays silent (auto blanking): once every channel has been below a quarter of a step for
    50 ms, it stops, so a gap rounds to exactly zero, and it's back from the first sample above that.
    It decides on stretches, not on single samples, so it never comes and goes with the music.

    JUCE's writers round to 32 bits, then shift down to 16 or 24, which rounds down: every sample is
    moved up half a step first, dithered or not, so it's rounded to the nearest step instead, with no
    offset, and a tiny negative value in a silence is written as 0, not -1.
*/
class RecordingDither
{
public:
    /** For a format of this many bits; none for a float one. */
    void prepare (int bits, bool isFloat, double sampleRate)
    {
        // JUCE scales to 2^(bits - 1), so one step is this
        step = isFloat || bits <= 0 ? 0.0f : std::ldexp (1.0f, -(bits - 1));
        threshold = step * 0.25f;
        holdSamples = juce::jmax (1, (int) (sampleRate * 0.05));
        quietSamples = holdSamples; // Silence at the start isn't dithered
    }

    bool isActive() const noexcept { return step > 0.0f; }

    /** Adds it, and the half step, to these samples, in place, carrying on from the last call. */
    void process (juce::AudioBuffer<float>& buffer, int start, int numSamples)
    {
        if (! isActive())
            return;

        const auto numChannels = buffer.getNumChannels();
        auto* const* channels = buffer.getArrayOfWritePointers();

        for (int i = start; i < start + numSamples; ++i)
        {
            bool loud = false;

            for (int ch = 0; ch < numChannels && ! loud; ++ch)
                loud = std::abs (channels[ch][i]) >= threshold;

            quietSamples = loud ? 0 : juce::jmin (quietSamples + 1, holdSamples);
            const auto dithering = quietSamples < holdSamples;

            for (int ch = 0; ch < numChannels; ++ch)
                channels[ch][i] += (dithering ? (random.nextFloat() - random.nextFloat() + 0.5f) : 0.5f) * step;
        }
    }

    float getStep() const noexcept { return step; }

private:
    float step = 0.0f, threshold = 0.0f;
    int holdSamples = 1, quietSamples = 1;
    juce::Random random;
};
