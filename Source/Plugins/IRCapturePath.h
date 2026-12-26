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
#include <map>
#include <set>
#include <vector>

//==============================================================================
/** Finds what an IR Capture measures: the nodes on a path along the audio connections from its
    output back to its input. */
namespace IRCapturePath
{
using NodeID = juce::AudioProcessorGraph::NodeID;
using Connection = juce::AudioProcessorGraph::Connection;

struct Found
{
    std::vector<NodeID> nodes;              // in the order the audio reaches them
    std::vector<Connection> connections;    // between them and the tool, MIDI between them included
    bool blockedByMute = false;             // there'd be a path but for a muted node
};

/** Those reached from a node without passing through it again, forwards or backwards, nearest first. */
inline std::vector<NodeID> reach (const std::vector<Connection>& connections, NodeID from, bool forwards,
                                  const std::function<bool (NodeID)>& isLeftOut)
{
    std::multimap<NodeID, NodeID> next;
    for (const auto& c : connections)
        if (! c.source.isMIDI())
            next.emplace (forwards ? c.source.nodeID : c.destination.nodeID, forwards ? c.destination.nodeID : c.source.nodeID);

    std::vector<NodeID> result { from };
    std::set<NodeID> seen { from };
    for (size_t i = 0; i < result.size(); ++i)
    {
        const auto range = next.equal_range (result[i]);
        for (auto it = range.first; it != range.second; ++it)
            if (! isLeftOut (it->second) && seen.insert (it->second).second)
                result.push_back (it->second);
    }
    result.erase (result.begin());
    return result;
}

inline std::vector<NodeID> nodesBetween (const std::vector<Connection>& connections, NodeID tool,
                                         const std::function<bool (NodeID)>& isLeftOut)
{
    const auto back = reach (connections, tool, false, isLeftOut);
    const std::set<NodeID> leadingBack (back.begin(), back.end());
    std::vector<NodeID> result;
    for (auto id : reach (connections, tool, true, isLeftOut))
        if (leadingBack.count (id) != 0)
            result.push_back (id);
    return result;
}

inline Found find (const std::vector<Connection>& connections, NodeID tool, const std::function<bool (NodeID)>& isMuted)
{
    Found found;
    found.nodes = nodesBetween (connections, tool, isMuted);   // muted, it adds nothing
    found.blockedByMute = found.nodes.empty() && ! nodesBetween (connections, tool, [] (NodeID) { return false; }).empty();

    std::set<NodeID> kept (found.nodes.begin(), found.nodes.end());
    kept.insert (tool);
    for (const auto& c : connections)
        if (kept.count (c.source.nodeID) != 0 && kept.count (c.destination.nodeID) != 0)
            found.connections.push_back (c);
    return found;
}
}
