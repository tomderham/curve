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

/** Switches an effect's model with a short dip: down on the old one, over to the new one, which starts
    afresh, and up again. Switched at once, the sound would jump from one to the other: a click. */
class ModelSwitch
{
public:
    void prepare (double sampleRate) noexcept
    {
        step = (float) (1.0 / (0.005 * sampleRate));
        gain = 1.0f;
    }

    /** Plays a block, in parts around a switch. isDue() is whether another model's been chosen than
        the one running; change() starts it; play (part, start) plays part of the block, from sample
        start, on the one running. atOnce: nothing of it is heard (bypassed), so without a dip. */
    template <typename IsDue, typename Change, typename Play>
    void process (juce::AudioBuffer<float>& buffer, int numChannels, bool atOnce, IsDue isDue, Change change, Play play)
    {
        const int numSamples = buffer.getNumSamples();

        if (atOnce)
        {
            gain = 1.0f;
            if (isDue())
                change();
        }

        if (gain >= 1.0f && ! isDue())
        {
            play (buffer, 0);
            return;
        }

        for (int start = 0; start < numSamples;)
        {
            if (gain <= 0.0f && isDue())
                change();

            const bool down = isDue();
            const int toEnd = juce::jmax (1, (int) std::ceil ((down ? gain : 1.0f - gain) / step));
            const int length = ! down && gain >= 1.0f ? numSamples - start : juce::jmin (numSamples - start, toEnd);
            juce::AudioBuffer<float> part (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, length);
            play (part, start);

            if (down || gain < 1.0f)
            {
                const float to = down ? juce::jmax (0.0f, gain - step * (float) length) : juce::jmin (1.0f, gain + step * (float) length);
                for (int ch = 0; ch < juce::jmin (numChannels, buffer.getNumChannels()); ++ch)
                    part.applyGainRamp (ch, 0, length, gain, to);
                gain = to;
            }

            start += length;
        }
    }

private:
    float gain = 1.0f, step = 1.0f;
};
