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

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
#include <vector>

/*  Replacing a node with another plug-in: which of the old node's connections the new one takes.

    A connection is to a channel, counted across the node's buses, so each is moved bus by bus:
    the same channel of the same bus, where the new plug-in has it. A mono bus becoming stereo
    gives a single source to both channels, and pairs of wires one each. A stereo output becoming
    mono sends its one channel where both went; a stereo input becoming mono keeps its first
    channel, so the level doesn't change. MIDI stays where the new plug-in takes or makes it.

    Free of JUCE, so tests/node-replacement can check it.
*/
namespace Curve::NodeReplacement
{
// AudioProcessorGraph::midiChannelIndex
inline constexpr int midiChannel = 0x1000;

/** A node's pins: the channel count of each bus, in order (0 for one that's off), and MIDI. */
struct Pins
{
    std::vector<int> inputBuses, outputBuses;
    bool acceptsMidi = false, producesMidi = false;
};

struct Connection
{
    std::uint32_t sourceNode = 0;
    int sourceChannel = 0;
    std::uint32_t destNode = 0;
    int destChannel = 0;

    auto tie() const { return std::tie (sourceNode, sourceChannel, destNode, destChannel); }
    bool operator== (const Connection& other) const { return tie() == other.tie(); }
    bool operator<  (const Connection& other) const { return tie() <  other.tie(); }
};

struct Result
{
    std::vector<Connection> connections;   // the new node's, each once
    int numDropped = 0;                    // the old node's that had nowhere to go
};

namespace Detail
{
    inline bool findBus (const std::vector<int>& buses, int channel, int& bus, int& indexInBus)
    {
        int first = 0;

        for (int b = 0; b < (int) buses.size(); ++b)
        {
            if (channel >= first && channel < first + buses[(size_t) b])
            {
                bus = b;
                indexInBus = channel - first;
                return true;
            }

            first += buses[(size_t) b];
        }

        return false;
    }

    inline int firstChannelOf (const std::vector<int>& buses, int bus)
    {
        int first = 0;

        for (int b = 0; b < bus; ++b)
            first += buses[(size_t) b];

        return first;
    }

    // The channels of the new node that the old node's channel goes to, for the wire that's the
    // indexOfWire'th of numWires at that channel (ordered by the other end)
    inline std::vector<int> mapChannel (int channel, bool isInput, int indexOfWire, int numWires,
                                        const Pins& oldPins, const Pins& newPins)
    {
        if (channel == midiChannel)
        {
            if (isInput ? newPins.acceptsMidi : newPins.producesMidi)
                return { midiChannel };

            return {};
        }

        const auto& oldBuses = isInput ? oldPins.inputBuses : oldPins.outputBuses;
        const auto& newBuses = isInput ? newPins.inputBuses : newPins.outputBuses;
        int bus = 0, index = 0;

        if (! findBus (oldBuses, channel, bus, index) || bus >= (int) newBuses.size())
            return {};

        const int oldCount = oldBuses[(size_t) bus], newCount = newBuses[(size_t) bus];
        const int first = firstChannelOf (newBuses, bus);

        if (newCount <= 0)
            return {};

        // Mono to wider: one source feeds every channel; several wires share them out in order
        if (oldCount == 1 && newCount > 1)
        {
            if (isInput && numWires == 1)
            {
                std::vector<int> all;

                for (int c = 0; c < newCount; ++c)
                    all.push_back (first + c);

                return all;
            }

            return { first + std::min (indexOfWire, newCount - 1) };
        }

        if (index < newCount)
            return { first + index };

        // Wider to narrower: an output's last channel goes where the others went; an input's
        // extra channels are left, rather than summed into it
        if (! isInput)
            return { first + newCount - 1 };

        return {};
    }
}

/** The connections the new node takes in place of the old one's. The connections given can be
    the whole graph's; only those to or from the old node are looked at. */
inline Result mapConnections (const std::vector<Connection>& connections,
                              std::uint32_t oldNode, std::uint32_t newNode,
                              const Pins& oldPins, const Pins& newPins)
{
    Result result;
    std::set<Connection> mapped;

    for (const bool isInput : { true, false })
    {
        // The wires at each of the old node's channels, ordered by their other end
        std::map<int, std::vector<Connection>> wiresAt;

        for (const auto& c : connections)
        {
            if (c.sourceNode == oldNode && c.destNode == oldNode)
                continue;   // a graph has no loops

            if (isInput ? c.destNode == oldNode : c.sourceNode == oldNode)
                wiresAt[isInput ? c.destChannel : c.sourceChannel].push_back (c);
        }

        for (auto& [channel, wires] : wiresAt)
        {
            std::sort (wires.begin(), wires.end());

            for (int i = 0; i < (int) wires.size(); ++i)
            {
                const auto& wire = wires[(size_t) i];
                const auto targets = Detail::mapChannel (channel, isInput, i, (int) wires.size(), oldPins, newPins);

                if (targets.empty())
                    ++result.numDropped;

                for (const auto target : targets)
                {
                    auto c = wire;

                    if (isInput)
                    {
                        c.destNode = newNode;
                        c.destChannel = target;
                    }
                    else
                    {
                        c.sourceNode = newNode;
                        c.sourceChannel = target;
                    }

                    mapped.insert (c);
                }
            }
        }
    }

    result.connections.assign (mapped.begin(), mapped.end());
    return result;
}
}
