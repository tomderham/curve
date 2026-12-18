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
#include <functional>

//==============================================================================
/** A node changing its own buses, as the A/B Switch adds and removes inputs. The host knows the
    graph the node is in: it releases the graph around the change, as Configure Audio I/O does,
    and drops the connections left without pins. Without a host (in a test), the node is released
    and prepared again around it. */
namespace Curve::NodeBuses
{
using Change = std::function<void()>;

/** Set by the host: makes the change if the node is in one of its graphs, and says whether it was. */
inline std::function<bool (juce::AudioProcessor&, const Change&)>& handler()
{
    static std::function<bool (juce::AudioProcessor&, const Change&)> h;
    return h;
}

/** On the message thread. */
inline void change (juce::AudioProcessor& processor, const Change& c)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (auto& h = handler(); h != nullptr && h (processor, c))
        return;

    const double sampleRate = processor.getSampleRate();
    const int blockSize = processor.getBlockSize();
    processor.suspendProcessing (true);
    processor.releaseResources();
    c();
    if (sampleRate > 0.0 && blockSize > 0)
        processor.prepareToPlay (sampleRate, blockSize);
    processor.suspendProcessing (false);
}
}
