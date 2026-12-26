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
#include <atomic>

//==============================================================================
namespace Curve
{
/** An effect with a stereo output that plays a single wire to its stereo input on both sides, as
    the L/Mono jack of a stereo pedal does. The graph says which input is the only one connected;
    in another host nobody does, and the input is taken as it comes. */
class HasSingleInput
{
public:
    virtual ~HasSingleInput() = default;

    /** The one channel of the stereo input that's connected, 0 or 1, or -1 for both or neither.
        Any thread. */
    void setSingleInput (int channel) noexcept   { singleInput.store (channel, std::memory_order_relaxed); }
    int getSingleInput() const noexcept          { return singleInput.load (std::memory_order_relaxed); }

protected:
    /** Audio thread, before anything reads the input: copies the side that's connected to the other. */
    void fillFromSingleInput (juce::AudioBuffer<float>& buffer, int numInputs) const noexcept
    {
        const int from = getSingleInput();
        if (numInputs == 2 && buffer.getNumChannels() >= 2 && (from == 0 || from == 1))
            buffer.copyFrom (1 - from, 0, buffer, from, 0, buffer.getNumSamples());
    }

private:
    std::atomic<int> singleInput { -1 };
};

/** For an effect that works in stereo, set to a mono output: runs process (a stereo buffer) on
    pieces no longer than the stereo scratch buffer, and leaves the average of its two sides in the
    first channel, so a sound that's the same on both keeps its level. */
template <typename Process>
void processToMono (juce::AudioBuffer<float>& buffer, juce::AudioBuffer<float>& scratch, int numInputs, Process&& process)
{
    const int chunk = scratch.getNumSamples();
    if (chunk <= 0 || scratch.getNumChannels() < 2 || buffer.getNumChannels() < 1)   // not yet prepared: the input passes through
        return;

    const bool monoInput = numInputs == 1 || buffer.getNumChannels() < 2;
    for (int start = 0; start < buffer.getNumSamples(); start += chunk)
    {
        const int length = juce::jmin (chunk, buffer.getNumSamples() - start);
        juce::AudioBuffer<float> piece (scratch.getArrayOfWritePointers(), 2, length);
        piece.copyFrom (0, 0, buffer, 0, start, length);
        piece.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);

        process (piece);

        buffer.copyFrom (0, start, piece.getReadPointer (0), length, 0.5f);
        buffer.addFrom (0, start, piece.getReadPointer (1), length, 0.5f);
    }
}
}
