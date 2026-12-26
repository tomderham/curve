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

#include "IRCaptureNode.h"
#include "SingleInput.h"

//==============================================================================
/** One capture. Made, given its plug-ins and deleted on the message thread, and measures on its own. */
class IRCaptureNode::Job final : public juce::Thread,
                                 public std::enable_shared_from_this<Job>,
                                 private IRCaptureDsp::Chain
{
public:
    Job (IRCaptureNode& o, IRCaptureSource s, IRCaptureDsp::Mode m, double sampleRate)
        : juce::Thread ("IR Capture"), owner (o), source (std::move (s)), mode (m), rate (sampleRate)
    {
    }

    ~Job() override
    {
        // It looks between blocks, and while it waits for anything
        stopThread (20000);
        if (graph != nullptr)
            graph->releaseResources();
    }

    /** Makes the copies, one at a time, then starts the thread. */
    void begin()
    {
        using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
        graph = source.makeGraph();
        graph->setPlayConfigDetails (2, 2, rate, blockSize);
        input = graph->addNode (std::make_unique<IO> (IO::audioInputNode), {}, noUpdate)->nodeID;
        output = graph->addNode (std::make_unique<IO> (IO::audioOutputNode), {}, noUpdate)->nodeID;
        createNext();
    }

    double getProgress() const noexcept   { return progress.load(); }
    bool isFinished() const noexcept      { return finished.load(); }

    // Once it's finished
    IRCaptureDsp::Result result;
    juce::String error;
    const double& getRate() const noexcept   { return rate; }

private:
    static constexpr int blockSize = 512;
    static constexpr auto noUpdate = juce::AudioProcessorGraph::UpdateKind::none;

    void createNext()
    {
        if (made == source.items.size())
        {
            connectAndStart();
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
            finish ("Couldn't make a copy of " + item.name + (why.isEmpty() ? juce::String() : ": " + why));
            return;
        }

        if (instance->getBusesLayout() != item.layout && ! instance->setBusesLayout (item.layout))
        {
            finish ("A copy of " + item.name + " wouldn't take its inputs and outputs");
            return;
        }

        auto node = graph->addNode (std::move (instance), {}, noUpdate);
        node->getProcessor()->setStateInformation (item.state.getData(), (int) item.state.getSize());
        node->setUsesHostBypass (item.usesHostBypass);
        node->setBypassed (item.bypassed);
        copies[item.id] = node->nodeID;
        ++made;
        createNext();
    }

    void connectAndStart()
    {
        std::map<NodeID, int> wired;    // which of a node's first two inputs are connected, as bits
        int sends = 0, returns = 0;     // and of the tool's outputs and inputs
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
                finish ("The copies couldn't be connected as the plug-ins are");
                return;
            }

        // A single wire plays both sides, here as in the preset's graph
        for (auto* node : graph->getNodes())
            if (auto* effect = dynamic_cast<Curve::HasSingleInput*> (node->getProcessor()))
                effect->setSingleInput (wired[node->nodeID] == 1 ? 0 : wired[node->nodeID] == 2 ? 1 : -1);
        singleReturn = returns == 1 ? 0 : returns == 2 ? 1 : -1;
        if (mode == IRCaptureDsp::Mode::stereo && sends != 3)
            mode = IRCaptureDsp::Mode::monoToStereo;

        graph->setNonRealtime (true);
        graph->prepareToPlay (rate, blockSize);
        graph->rebuild();
        startThread (juce::Thread::Priority::normal);
    }

    void run() override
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
                if (threadShouldExit())
                    return;

        const bool hasOthers = std::any_of (source.items.begin(), source.items.end(),
                                            [] (const auto& i) { return i.description.pluginFormatName != "Internal"; });
        for (int step = 0; step < (hasOthers ? 20 : 4) || (step < 200 && hasOthers && ! haveOriginalsLatency()); ++step)
        {
            playSilence (0.05);
            if (wait (50) || threadShouldExit())
                return;
        }
        if (! rebuildOnMessageThread())
            return;
        playSilence (0.1);

        try
        {
            result = IRCaptureDsp::Measurement (*this, rate, graph->getLatencySamples(), blockSize).run (mode);
        }
        catch (const std::bad_alloc&)
        {
            finish ("There isn't enough memory for the capture");
            return;
        }

        using Status = IRCaptureDsp::Result::Status;
        if (threadShouldExit() || result.status == Status::stopped)
            return;
        finish (result.status == Status::silent ? "Nothing came back. Check that sound passes through every plug-in in the loop"
              : result.status == Status::broken ? "A plug-in in the loop put out invalid audio"
                                                : "");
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
    bool rebuildOnMessageThread()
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
            if (threadShouldExit())
                return false;
        return true;
    }

    void finish (const juce::String& why)
    {
        error = why;
        finished = true;
        owner.triggerAsyncUpdate();
    }

    //==============================================================================
    void restart (double silenceSeconds) override
    {
        graph->reset();
        playSilence (silenceSeconds);
    }

    void playSilence (double seconds)
    {
        juce::AudioBuffer<float> silence (2, blockSize);
        for (int left = juce::roundToInt (seconds * rate); left > 0 && ! threadShouldExit(); left -= blockSize)
        {
            silence.clear();
            process (silence.getArrayOfWritePointers(), juce::jmin (left, blockSize));
        }
    }

    void process (float* const* twoChannels, int numSamples) override
    {
        juce::ScopedNoDenormals noDenormals;
        juce::AudioBuffer<float> buffer (twoChannels, 2, numSamples);
        midi.clear();
        graph->processBlock (buffer, midi);
        if (singleReturn >= 0)
            buffer.copyFrom (1 - singleReturn, 0, buffer, singleReturn, 0, numSamples);
    }

    bool shouldStop() const override           { return threadShouldExit(); }
    void setProgress (double p) override       { progress = juce::jmax (progress.load(), p); }   // it can find it has more to do

    using NodeID = juce::AudioProcessorGraph::NodeID;
    using Connection = juce::AudioProcessorGraph::Connection;

    IRCaptureNode& owner;
    IRCaptureSource source;
    IRCaptureDsp::Mode mode;
    const double rate;
    std::unique_ptr<juce::AudioProcessorGraph> graph;
    NodeID input, output;
    std::map<NodeID, NodeID> copies;    // by the original's
    size_t made = 0;
    int singleReturn = -1;
    juce::MidiBuffer midi;
    juce::WaitableEvent rebuilt;
    std::atomic<double> progress { 0.0 };
    std::atomic<bool> finished { false };
};

//==============================================================================
IRCaptureNode::IRCaptureNode()
    : AudioPluginInstance (BusesProperties().withInput ("Return", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Send", juce::AudioChannelSet::stereo(), true))
{
    auto mode = InternalParameter::makeChoice ("mode", "Channels", { "Mono", "Mono to Stereo", "Stereo" }, 2);
    modeParam = mode.get();
    addHostedParameter (std::move (mode));
    modeParam->addListener (this);
}

IRCaptureNode::~IRCaptureNode()
{
    modeParam->removeListener (this);
    job.reset();
    cancelPendingUpdate();
}

void IRCaptureNode::capture()
{
    if (stage == Stage::capturing || getSource == nullptr)
        return;

    auto source = getSource();
    if (source.error.isNotEmpty())
    {
        fail (source.error);
        return;
    }

    juce::StringArray names;
    for (const auto& item : source.items)
        if (! item.bypassed)
            names.add (item.name);
    if (names.size() > 3)
        names.removeRange (3, names.size());
    chainName = names.isEmpty() ? juce::String ("IR") : names.joinIntoString (" + ");

    stage = Stage::capturing;
    error.clear();
    result = {};
    savedFile = juce::File();
    const double rate = preparedRate > 0.0 ? preparedRate.load() : 48000.0;
    job = std::make_shared<Job> (*this, std::move (source), static_cast<IRCaptureDsp::Mode> (modeParam->getIndex()), rate);
    job->begin();
    sendChangeMessage();
}

void IRCaptureNode::cancel()
{
    if (stage != Stage::capturing)
        return;
    job.reset();
    stage = Stage::idle;
    sendChangeMessage();
}

double IRCaptureNode::getProgress() const   { return job != nullptr ? job->getProgress() : 0.0; }

void IRCaptureNode::fail (const juce::String& why)
{
    stage = Stage::failed;
    error = why;
    result = {};
    savedFile = juce::File();
    sendChangeMessage();
}

void IRCaptureNode::handleAsyncUpdate()
{
    if (job != nullptr && job->isFinished())
    {
        // Its thread may still be on its way out
        job->waitForThreadToExit (-1);
        const auto why = job->error;
        if (why.isEmpty())
        {
            result = std::move (job->result);
            resultRate = job->getRate();
            ++resultVersion;
            stage = Stage::done;
        }
        job.reset();
        if (why.isNotEmpty())
            fail (why);
    }
    sendChangeMessage();
}

juce::String IRCaptureNode::save (const juce::File& file)
{
    if (stage != Stage::done || result.ir.empty())
        return "There's nothing to save";

    // Beside it first, then moved, so a write that fails doesn't take a file it was replacing with it
    juce::TemporaryFile temporary (file);
    const auto couldNot = "Couldn't save " + file.getFileName() + ". Check that the folder can be written to, and the disk isn't full";
    {
        std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
        if (stream == nullptr)
            return couldNot;
        const auto options = juce::AudioFormatWriterOptions().withSampleRate (resultRate)
                                                             .withNumChannels ((int) result.ir.size())
                                                             .withBitsPerSample (32)
                                                             .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
        std::vector<const float*> channels;
        for (const auto& c : result.ir)
            channels.push_back (c.data());
        if (writer == nullptr || ! writer->writeFromFloatArrays (channels.data(), (int) channels.size(), (int) result.ir[0].size())
            || ! writer->flush())
            return couldNot;
    }
    if (! temporary.overwriteTargetFileWithTemporary())
        return couldNot;

    savedFile = file;
    sendChangeMessage();
    return {};
}

bool IRCaptureNode::waitUntilDone (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (stage == Stage::capturing && juce::Time::getMillisecondCounter() < end)
       #if JUCE_MODAL_LOOPS_PERMITTED
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
       #else
        juce::Thread::sleep (10);
       #endif
    return stage != Stage::capturing;
}

//==============================================================================
bool IRCaptureNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void IRCaptureNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "IR Capture";
    description.uniqueId = 0x49524350; // "IRCP"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void IRCaptureNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("IR_CAPTURE_SETTINGS");
    xml.setAttribute ("channels", modeParam->getIndex());
    copyXmlToBinary (xml, destData);
}

void IRCaptureNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("IR_CAPTURE_SETTINGS"))
        modeParam->set ((float) xml->getIntAttribute ("channels", 2));
}
