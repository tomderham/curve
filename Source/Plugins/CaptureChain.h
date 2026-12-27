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
#include "SingleInput.h"
#include <map>
#include <set>

//==============================================================================
/** What an IR Capture or a NAM Capture measures, as the graph gives it: copies are made of its plug-ins. */
struct CaptureSource
{
    using NodeID = juce::AudioProcessorGraph::NodeID;

    juce::String error;                 // why there's nothing to measure, or empty

    struct Item
    {
        NodeID id;
        juce::PluginDescription description;
        juce::String name;
        juce::MemoryBlock state;
        juce::AudioProcessor::BusesLayout layout;
        bool bypassed = false, usesHostBypass = false;
        int latency = 0;
    };
    std::vector<Item> items;            // in the order the audio reaches them
    std::vector<juce::AudioProcessorGraph::Connection> connections;
    NodeID tool;                        // the capture tool's, at both ends of them

    /** For a tool with one pin each way: its sound goes to both sides of a stereo input that has a wire to
        either, as an amp that mixes them would otherwise get half the level; and of a plug-in with more
        than one output wired to it only the first counts, as together they'd be louder than either. */
    void makeMono()
    {
        std::map<NodeID, int> firstOutput;
        std::map<NodeID, std::set<int>> wired;
        for (const auto& c : connections)
        {
            if (c.source.isMIDI())
                continue;
            wired[c.destination.nodeID].insert (c.destination.channelIndex);
            if (c.destination.nodeID == tool)
                if (const auto [it, isNew] = firstOutput.emplace (c.source.nodeID, c.source.channelIndex); ! isNew)
                    it->second = juce::jmin (it->second, c.source.channelIndex);
        }

        std::vector<juce::AudioProcessorGraph::Connection> result;
        for (const auto& c : connections)
        {
            if (c.destination.nodeID == tool && ! c.source.isMIDI() && c.source.channelIndex != firstOutput[c.source.nodeID])
                continue;
            result.push_back (c);

            if (c.source.nodeID != tool || c.destination.channelIndex > 1)
                continue;
            const int other = 1 - c.destination.channelIndex;
            for (const auto& item : items)
                if (item.id == c.destination.nodeID && item.layout.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
                    && wired[item.id].count (other) == 0)
                    result.push_back ({ c.source, { item.id, other } });
        }
        connections = std::move (result);
    }

    /** For a file's name, e.g. "Drive + IR Loader", or empty. */
    juce::String getChainName() const
    {
        juce::StringArray names;
        for (const auto& item : items)
            if (! item.bypassed && names.size() < 3)
                names.add (item.name);
        return names.joinIntoString (" + ");
    }

    /** Makes one of the plug-ins. Calls back on the message thread, before it returns or later. */
    using Created = std::function<void (std::unique_ptr<juce::AudioPluginInstance>, const juce::String& error)>;
    std::function<void (const juce::PluginDescription&, double rate, int blockSize, Created)> create;

    /** An empty graph for the copies to play in, with the preset's tempo. */
    std::function<std::unique_ptr<juce::AudioProcessorGraph>()> makeGraph;

    /** Any thread but the audio thread: whether a copy has finished loading its files, waiting up to this long for it. */
    std::function<bool (juce::AudioProcessor&, int milliseconds)> waitUntilReady;
};

/** A tool that captures the plug-ins connected from its outputs back to its inputs: the IR Capture and the NAM Capture. */
struct CaptureTool
{
    virtual ~CaptureTool() = default;

    // Set by the graph it's in. Message thread
    std::function<CaptureSource()> getSource;
    std::function<void (const juce::File&)> openInLoader;
};

//==============================================================================
/**
    Copies of the plug-ins to capture, connected as they are, in a graph of their own that's played
    as fast as it goes, so what's playing isn't disturbed and nothing's heard.

    Made, given its plug-ins and deleted on the message thread. Once begin() says it's ready, one
    other thread plays it: settle() first.
*/
class CaptureChain final : public std::enable_shared_from_this<CaptureChain>
{
public:
    static constexpr int blockSize = 512;

    /** bestQuality sets Curve's own plug-ins' Oversampling to High on the copies, whatever it is on theirs. */
    CaptureChain (CaptureSource s, double sampleRate, bool bestQuality)
        : source (std::move (s)), rate (sampleRate), best (bestQuality)
    {
    }

    ~CaptureChain()
    {
        if (graph != nullptr)
            graph->releaseResources();
    }

    /** Makes the copies, one at a time, and says when they're connected, or what went wrong. */
    void begin (std::function<void (const juce::String& error)> whenReady)
    {
        using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
        ready = std::move (whenReady);
        graph = source.makeGraph();
        graph->setPlayConfigDetails (2, 2, rate, blockSize);
        input = graph->addNode (std::make_unique<IO> (IO::audioInputNode), {}, noUpdate)->nodeID;
        output = graph->addNode (std::make_unique<IO> (IO::audioOutputNode), {}, noUpdate)->nodeID;
        createNext();
    }

    /** Whether both the tool's outputs are connected, rather than one. */
    bool sendsBothSides() const noexcept    { return sends == 3; }
    double getRate() const noexcept         { return rate; }
    int getLatency() const                  { return graph->getLatencySamples(); }

    /** On the thread that plays it: waits until the copies have loaded what they play. False if the thread was told to stop. */
    bool settle (juce::Thread& thread)
    {
        std::vector<juce::AudioProcessor*> processors;
        for (const auto& [from, to] : copies)
            processors.push_back (graph->getNodeForId (to)->getProcessor());

        // Files they load on threads of their own. Then they're run in silence, as many take what's
        // loaded, and say what latency they have, only once they're playing. Others' plug-ins don't
        // say when they've loaded, so they're given a second, and up to ten until they have the latency of
        // what they're copies of, as one passes its input through until it has
        for (auto* p : processors)
            for (int waited = 0; waited < 60000 && source.waitUntilReady != nullptr && ! source.waitUntilReady (*p, 100); waited += 100)
                if (thread.threadShouldExit())
                    return false;

        const bool hasOthers = std::any_of (source.items.begin(), source.items.end(),
                                            [] (const auto& i) { return i.description.pluginFormatName != "Internal"; });
        for (int step = 0; step < (hasOthers ? 20 : 4) || (step < 200 && hasOthers && ! haveOriginalsLatency()); ++step)
        {
            playSilence (thread, 0.05);
            if (thread.wait (50) || thread.threadShouldExit())
                return false;
        }
        if (! rebuildOnMessageThread (thread))
            return false;
        playSilence (thread, 0.1);
        return true;
    }

    void restart (juce::Thread& thread, double silenceSeconds)
    {
        graph->reset();
        playSilence (thread, silenceSeconds);
    }

    /** Up to blockSize samples. */
    void process (float* const* twoChannels, int numSamples)
    {
        juce::ScopedNoDenormals noDenormals;
        juce::AudioBuffer<float> buffer (twoChannels, 2, numSamples);
        midi.clear();
        graph->processBlock (buffer, midi);
        if (singleReturn >= 0)
            buffer.copyFrom (1 - singleReturn, 0, buffer, singleReturn, 0, numSamples);
    }

private:
    using NodeID = juce::AudioProcessorGraph::NodeID;
    using Connection = juce::AudioProcessorGraph::Connection;
    static constexpr auto noUpdate = juce::AudioProcessorGraph::UpdateKind::none;

    void createNext()
    {
        if (made == source.items.size())
        {
            connect();
            return;
        }

        const auto& item = source.items[made];
        source.create (item.description, rate, blockSize,
                       [weak = weak_from_this()] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& why)
                       {
                           if (auto self = weak.lock())
                               self->add (std::move (instance), why);
                       });
    }

    void add (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& why)
    {
        const auto& item = source.items[made];
        if (instance == nullptr)
        {
            ready ("Couldn't make a copy of " + item.name + (why.isEmpty() ? juce::String() : ": " + why));
            return;
        }

        if (instance->getBusesLayout() != item.layout && ! instance->setBusesLayout (item.layout))
        {
            ready ("A copy of " + item.name + " wouldn't take its inputs and outputs");
            return;
        }

        auto node = graph->addNode (std::move (instance), {}, noUpdate);
        auto* processor = node->getProcessor();
        processor->setStateInformation (item.state.getData(), (int) item.state.getSize());

        if (best && item.description.pluginFormatName == "Internal")
            for (auto* p : processor->getParameters())
                if (p->getName (32) == "Oversampling")
                    p->setValueNotifyingHost (p->getValueForText ("High"));

        node->setUsesHostBypass (item.usesHostBypass);
        node->setBypassed (item.bypassed);
        copies[item.id] = node->nodeID;
        ++made;
        createNext();
    }

    void connect()
    {
        std::map<NodeID, int> wired;    // which of a node's first two inputs are connected, as bits
        int returns = 0;                // and of the tool's inputs
        std::vector<Connection> toGraph;

        for (auto c : source.connections)
        {
            const bool fromTool = c.source.nodeID == source.tool, toTool = c.destination.nodeID == source.tool;
            if (fromTool)
                sends |= 1 << c.source.channelIndex;
            if (toTool)
                returns |= 1 << c.destination.channelIndex;
            c.source.nodeID = fromTool ? input : copies[c.source.nodeID];
            c.destination.nodeID = toTool ? output : copies[c.destination.nodeID];
            if (! toTool && c.destination.channelIndex < 2)
                wired[c.destination.nodeID] |= 1 << c.destination.channelIndex;
            toGraph.push_back (c);
        }
        for (const auto& c : toGraph)
            if (! graph->addConnection (c, noUpdate))
            {
                ready ("The copies couldn't be connected as the plug-ins are");
                return;
            }

        // A single wire plays both sides, here as in the preset's graph
        for (auto* node : graph->getNodes())
            if (auto* effect = dynamic_cast<Curve::HasSingleInput*> (node->getProcessor()))
                effect->setSingleInput (wired[node->nodeID] == 1 ? 0 : wired[node->nodeID] == 2 ? 1 : -1);
        singleReturn = returns == 1 ? 0 : returns == 2 ? 1 : -1;

        graph->setNonRealtime (true);
        graph->prepareToPlay (rate, blockSize);
        graph->rebuild();
        ready ({});
    }

    bool haveOriginalsLatency() const
    {
        return std::all_of (source.items.begin(), source.items.end(), [this] (const auto& i)
        {
            return i.bypassed || i.description.pluginFormatName == "Internal"
                || graph->getNodeForId (copies.at (i.id))->getProcessor()->getLatencySamples() == i.latency;
        });
    }

    /** With the latencies the plug-ins have now, which the graph only reads as it's rebuilt. */
    bool rebuildOnMessageThread (juce::Thread& thread)
    {
        juce::MessageManager::callAsync ([weak = weak_from_this()]
        {
            if (auto self = weak.lock())
            {
                self->graph->rebuild();
                self->rebuilt.signal();
            }
        });
        while (! rebuilt.wait (20))
            if (thread.threadShouldExit())
                return false;
        return true;
    }

    void playSilence (juce::Thread& thread, double seconds)
    {
        juce::AudioBuffer<float> silence (2, blockSize);
        for (int left = juce::roundToInt (seconds * rate); left > 0 && ! thread.threadShouldExit(); left -= blockSize)
        {
            silence.clear();
            process (silence.getArrayOfWritePointers(), juce::jmin (left, blockSize));
        }
    }

    CaptureSource source;
    const double rate;
    const bool best;
    std::function<void (const juce::String&)> ready;
    std::unique_ptr<juce::AudioProcessorGraph> graph;
    NodeID input, output;
    std::map<NodeID, NodeID> copies;    // by the original's
    size_t made = 0;
    int sends = 0, singleReturn = -1;   // which of the tool's outputs are connected, as bits; and its input, if only one is
    juce::MidiBuffer midi;
    juce::WaitableEvent rebuilt;

    JUCE_DECLARE_NON_COPYABLE (CaptureChain)
};
