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
#include "SpectrumDsp.h"

#include <array>
#include <atomic>

/**
    What goes into and comes out of a node in a preset's graph, any plug-in, for showing its
    spectrum: e.g. the Parametric EQ's graph (see BandEqGraphView). Through the node's tap (see
    AudioProcessorGraph::NodeTap), so the plug-in itself is left alone.

    Owned by the view that shows it, one at a time for a node: it's on the node from when it's made
    until it's deleted, and holds the node meanwhile. Message thread.

    Each side is copied only while it's wanted, so a view that can't be seen can stop the copying
    and keep its tap. The samples carry the rate the node plays at, so the view's analysis
    (SpectrumDsp::Analyser) follows the device's rate as it changes. Of a node's channels, the first
    and the last are passed, as the Meter passes them: a stereo pair, or a mono channel twice.
*/
class SpectrumTap final : private juce::AudioProcessorGraph::NodeTap
{
public:
    enum Side { input = 0, output = 1 };

    explicit SpectrumTap (juce::AudioProcessorGraph::Node::Ptr nodeToTap) : node (std::move (nodeToTap))
    {
        jassert (node != nullptr && node->getTap() == nullptr);
        node->setTap (this);
    }

    /** Waits for any block that's using it. */
    ~SpectrumTap() override
    {
        // Unless another's taken its place
        if (node->getTap() == this)
            node->setTap (nullptr);
    }

    /** Whether a side's samples are copied. */
    void setWanted (Side side, bool shouldBeWanted) noexcept    { wanted[(size_t) side].store (shouldBeWanted, std::memory_order_relaxed); }

    /** A side's samples, for one reader. */
    SpectrumDsp::Fifo& getFifo (Side side) noexcept             { return fifos[(size_t) side]; }

private:
    // Curve's graphs play in double precision; a graph in single passes float
    void nodeInput (const juce::AudioBuffer<float>& audio, int numChannels, double sampleRate) noexcept override      { push (input, audio, numChannels, sampleRate); }
    void nodeInput (const juce::AudioBuffer<double>& audio, int numChannels, double sampleRate) noexcept override     { push (input, audio, numChannels, sampleRate); }
    void nodeOutput (const juce::AudioBuffer<float>& audio, int numChannels, double sampleRate) noexcept override     { push (output, audio, numChannels, sampleRate); }
    void nodeOutput (const juce::AudioBuffer<double>& audio, int numChannels, double sampleRate) noexcept override    { push (output, audio, numChannels, sampleRate); }

    template <typename Sample>
    void push (Side side, const juce::AudioBuffer<Sample>& audio, int numChannels, double sampleRate) noexcept
    {
        if (numChannels > 0 && wanted[(size_t) side].load (std::memory_order_relaxed))
            fifos[(size_t) side].push (audio.getReadPointer (0), audio.getReadPointer (numChannels - 1), audio.getNumSamples(), sampleRate);
    }

    const juce::AudioProcessorGraph::Node::Ptr node;
    std::array<SpectrumDsp::Fifo, 2> fifos;
    std::array<std::atomic<bool>, 2> wanted {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectrumTap)
};
