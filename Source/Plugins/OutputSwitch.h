#pragma once

#include <JuceHeader.h>

namespace Curve::OutputSwitch
{

/** Moves what's connected to one node's inputs to another's, channel for channel, e.g. from Audio
    Output to Master (see PluginGraph::switchOutput()). What's on channels the other doesn't have
    stays where it is: returns how many connections that is. The graph isn't rebuilt. */
inline int moveInputs (juce::AudioProcessorGraph& graph, juce::AudioProcessorGraph::NodeID from, juce::AudioProcessorGraph::NodeID to)
{
    using Graph = juce::AudioProcessorGraph;

    int numLeft = 0;
    auto* target = graph.getNodeForId (to);
    const int numChannels = target != nullptr ? target->getProcessor()->getTotalNumInputChannels() : 0;

    for (const auto& c : graph.getConnections())
    {
        if (c.destination.nodeID != from)
            continue;

        const Graph::Connection moved { c.source, { to, c.destination.channelIndex } };

        // Connected to both already: only taken off the first
        if (c.destination.channelIndex < numChannels
            && (graph.isConnected (moved) || graph.addConnection (moved, Graph::UpdateKind::none)))
            graph.removeConnection (c, Graph::UpdateKind::none);
        else
            ++numLeft;
    }

    return numLeft;
}

} // namespace Curve::OutputSwitch
