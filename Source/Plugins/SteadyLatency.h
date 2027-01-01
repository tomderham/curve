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

//==============================================================================
namespace Curve
{
/** An effect whose latency is gone while it's bypassed, as suits playing live. In a recording host,
    where that would move the track or interrupt the sound, it's told to keep it: bypassed, what
    comes in is then as late as the effect makes it. */
class HasSteadyLatency
{
public:
    virtual ~HasSteadyLatency() = default;

    /** Before it's first prepared. */
    void setKeepsLatencyWhenBypassed (bool shouldKeep) noexcept   { keepsLatency = shouldKeep; }
    bool keepsLatencyWhenBypassed() const noexcept                { return keepsLatency; }

protected:
    /** The input, as late as the effect. Fed all the time, so the delayed sound is there as soon as
        it's wanted. */
    class DryDelay
    {
    public:
        void prepare (int numChannels, int longestDelay)
        {
            rings.assign ((size_t) numChannels, std::vector<float> ((size_t) juce::jmax (0, longestDelay) + 1, 0.0f));
            position = 0;
        }

        void reset() noexcept
        {
            for (auto& ring : rings)
                std::fill (ring.begin(), ring.end(), 0.0f);
        }

        /** The two may not overlap, except that several inputs may be the same. */
        void process (const float* const* in, float* const* out, int numChannels, int numSamples, int delay) noexcept
        {
            if (rings.empty())
                return;

            const int size = (int) rings[0].size();
            const int channels = juce::jmin (numChannels, (int) rings.size());
            delay = juce::jlimit (0, size - 1, delay);

            for (int ch = 0; ch < channels; ++ch)
            {
                auto& ring = rings[(size_t) ch];
                int write = position;
                for (int n = 0; n < numSamples; ++n)
                {
                    ring[(size_t) write] = in[ch][n];
                    out[ch][n] = ring[(size_t) (write >= delay ? write - delay : write - delay + size)];
                    if (++write >= size)
                        write = 0;
                }
            }
            position = (position + numSamples) % size;
        }

    private:
        std::vector<std::vector<float>> rings;
        int position = 0;
    };

private:
    bool keepsLatency = false;
};
}
