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

/** Gives a graph whose interface opened without inputs its input channels back, silent, so its Audio
    Input node still has something to connect. Call as the interface starts, once the graph is
    prepared. The Audio Input node plays as many channels as the interface has, so more is safe. */
inline void keepAudioInputChannels (juce::AudioProcessorGraph& graph, int channels)
{
    graph.setPlayConfigDetails (channels, graph.getTotalNumOutputChannels(), graph.getSampleRate(), graph.getBlockSize());

    using IONode = juce::AudioProcessorGraph::AudioGraphIOProcessor;

    for (auto* node : graph.getNodes())
        if (auto* io = dynamic_cast<IONode*> (node->getProcessor()); io != nullptr && io->getType() == IONode::audioInputNode)
            io->setParentGraph (&graph);
}
