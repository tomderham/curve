/*  JUCE's AudioProcessorGraph, as Curve plays presets through it (with Curve's fork): a node whose
    input is connected to a channel that no longer exists, e.g. the Audio Input node's once the
    interface's inputs are turned off, hears silence, not its own output fed back to it.
*/

#include <JuceHeader.h>
#include "../../Source/UI/LatencyText.h"
#include <atomic>
#include <cstdio>
#include <functional>
#include <chrono>
#include <pthread.h>
#include <sanitizer/allocator_interface.h>
#include <thread>
#include <utility>
#include <vector>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

// Like an amp model: what it puts out is what comes in, plus something of its own. Fed back its
// own output, that grows block by block, as feedback does. Says the loudest input it's had
struct AddsToInput final : public juce::AudioProcessor
{
    AddsToInput() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                     .withOutput ("Out", juce::AudioChannelSet::stereo())) {}

    float loudestInput = 0.0f;
    bool sawStaleMidi = false;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            loudestInput = std::max (loudestInput, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));

            for (int i = 0; i < buffer.getNumSamples(); ++i)
                buffer.setSample (ch, i, buffer.getSample (ch, i) + 0.25f);
        }

        sawStaleMidi = sawStaleMidi || ! midi.isEmpty();
        midi.clear();
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0); // what it sends on, every block
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Adds to input"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

// A plug-in that reports a bypass parameter of its own, but goes on processing when it's set, as
// some do: it doubles what comes in
struct IgnoresItsBypass final : public juce::AudioProcessor
{
    juce::AudioParameterBool* bypass = nullptr;

    IgnoresItsBypass() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                          .withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        auto p = std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false);
        bypass = p.get();
        addParameter (p.release());
    }

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override  { buffer.applyGain (2.0f); }

    // As JUCE's AU host does for an AU with a bypass property: sets it, and renders the plug-in,
    // which here ignores it
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        bypass->setValueNotifyingHost (1.0f);
        processBlock (buffer, midi);
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Ignores its bypass"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

// Bypassing it with its own bypass leaves it processing; with the graph's, what comes in goes out
static void testHostBypass()
{
    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    using Update = juce::AudioProcessorGraph::UpdateKind;
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;

    juce::AudioProcessorGraph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);

    auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    auto node = graph.addNode (std::make_unique<IgnoresItsBypass>(), {}, Update::none);
    auto* plugin = dynamic_cast<IgnoresItsBypass*> (node->getProcessor());

    for (int ch = 0; ch < 2; ++ch)
    {
        graph.addConnection ({ { input->nodeID, ch }, { node->nodeID, ch } }, Update::none);
        graph.addConnection ({ { node->nodeID, ch }, { output->nodeID, ch } }, Update::none);
    }

    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    // Long enough for the bypass crossfade to finish
    const auto play = [&]
    {
        for (int b = 0; b < 20; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                juce::FloatVectorOperations::fill (buffer.getWritePointer (ch), 0.25f, blockSize);

            graph.processBlock (buffer, midi);
        }

        return buffer.getSample (0, blockSize - 1);
    };

    node->setBypassed (true);
    check ("bypassed with its own bypass, the plug-in's parameter is set", plugin->bypass->get());
    check ("and this plug-in goes on processing", std::abs (play() - 0.5f) < 1.0e-6f);

    node->setBypassed (false);
    node->setUsesHostBypass (true);
    node->setBypassed (true);
    const auto bypassedOut = play();
    check ("bypassed by the graph, what comes in goes straight out, without the plug-in's own bypassed processing",
           std::abs (bypassedOut - 0.25f) < 1.0e-6f);
    check ("and its own bypass is left off", ! plugin->bypass->get() && node->isBypassed());

    node->setBypassed (false);
    check ("not bypassed, it processes again", ! node->isBypassed() && std::abs (play() - 0.5f) < 1.0e-6f);

    graph.releaseResources();
    graph.clear();
}

// Like the Audio Recorder or a Meter: inputs and no outputs. Says the loudest input it's had
struct OnlyListens final : public juce::AudioProcessor
{
    OnlyListens() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())) {}

    float loudestInput = 0.0f;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        for (int ch = 0; ch < getTotalNumInputChannels(); ++ch)
            loudestInput = std::max (loudestInput, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Only listens"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

// A node connected in a loop around part of a chain that's playing, as the IR Capture is: with its
// inputs left out, the chain plays on as if it weren't there
static void testLoopAroundChain()
{
    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    using Update = juce::AudioProcessorGraph::UpdateKind;
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;

    struct Silent final : public juce::AudioProcessor
    {
        Silent() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                    .withOutput ("Out", juce::AudioChannelSet::stereo())) {}
        void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { loudest = std::max (loudest, b.getMagnitude (0, b.getNumSamples())); b.clear(); }
        float loudest = 0.0f;
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        const juce::String getName() const override { return "Silent"; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}
    };

    juce::AudioProcessorGraph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);
    auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    auto a = graph.addNode (std::make_unique<AddsToInput>(), {}, Update::none);
    auto b = graph.addNode (std::make_unique<AddsToInput>(), {}, Update::none);
    auto loop = graph.addNode (std::make_unique<Silent>(), {}, Update::none);

    for (int ch = 0; ch < 2; ++ch)
    {
        graph.addConnection ({ { input->nodeID, ch }, { a->nodeID, ch } }, Update::none);
        graph.addConnection ({ { a->nodeID, ch }, { b->nodeID, ch } }, Update::none);
        graph.addConnection ({ { b->nodeID, ch }, { output->nodeID, ch } }, Update::none);
        graph.addConnection ({ { loop->nodeID, ch }, { a->nodeID, ch } }, Update::none);
        graph.addConnection ({ { b->nodeID, ch }, { loop->nodeID, ch } }, Update::none);
    }

    const auto play = [&]
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        for (int i = 0; i < 4; ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
                juce::FloatVectorOperations::fill (buffer.getWritePointer (ch), 0.1f, blockSize);
            graph.processBlock (buffer, midi);
        }
        return buffer.getSample (1, blockSize - 1);
    };

    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();
    check ("a loop around a chain breaks it somewhere, by itself", std::abs (play() - 0.6f) > 0.01f);

    loop->setInputsLeftOut (true);
    graph.rebuild();
    check ("with the looping node's inputs left out, the chain plays as without it", std::abs (play() - 0.6f) < 1.0e-6f);
    check ("and its inputs stay connected", graph.isConnected ({ { b->nodeID, 0 }, { loop->nodeID, 0 } }));

    auto* silent = dynamic_cast<Silent*> (loop->getProcessor());
    silent->loudest = 0.0f;
    play();
    check ("and hear silence", juce::exactlyEqual (silent->loudest, 0.0f));

    loop->setInputsLeftOut (false);
    graph.rebuild();
    check ("changing it back takes effect too", std::abs (play() - 0.6f) > 0.01f);

    graph.releaseResources();
    graph.clear();
}

// A node with no outputs, connected from one that's also going to the output, hears what it puts out
static void testListenerHearsItsSource()
{
    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    using Update = juce::AudioProcessorGraph::UpdateKind;
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;

    juce::AudioProcessorGraph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);

    auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    auto source = graph.addNode (std::make_unique<AddsToInput>(), {}, Update::none);
    auto listener = graph.addNode (std::make_unique<OnlyListens>(), {}, Update::none);
    auto* listening = dynamic_cast<OnlyListens*> (listener->getProcessor());

    for (int ch = 0; ch < 2; ++ch)
    {
        graph.addConnection ({ { input->nodeID, ch }, { source->nodeID, ch } }, Update::none);
        graph.addConnection ({ { source->nodeID, ch }, { output->nodeID, ch } }, Update::none);
        graph.addConnection ({ { source->nodeID, ch }, { listener->nodeID, ch } }, Update::none);
    }

    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int b = 0; b < 10; ++b)
    {
        buffer.clear();
        graph.processBlock (buffer, midi);
    }

    std::printf ("        (the listener's loudest input: %.3f)\n", listening->loudestInput);
    check ("a node with no outputs hears the node it's connected from", std::abs (listening->loudestInput - 0.25f) < 1.0e-6f);

    graph.releaseResources();
    graph.clear();
}

// Like a Meter turned off beside an Audio Recorder: two nodes with no outputs connected from the same
// one. Muting, then suspending, the first leaves what the second hears alone
static void testTurnedOffListenerLeavesOthersAlone()
{
    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    using Update = juce::AudioProcessorGraph::UpdateKind;
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;

    juce::AudioProcessorGraph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);

    auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    auto source = graph.addNode (std::make_unique<AddsToInput>(), {}, Update::none);
    auto meter = graph.addNode (std::make_unique<OnlyListens>(), {}, Update::none);
    auto recorder = graph.addNode (std::make_unique<OnlyListens>(), {}, Update::none);
    auto* recording = dynamic_cast<OnlyListens*> (recorder->getProcessor());
    auto* metering = dynamic_cast<OnlyListens*> (meter->getProcessor());

    for (int ch = 0; ch < 2; ++ch)
    {
        graph.addConnection ({ { input->nodeID, ch }, { source->nodeID, ch } }, Update::none);
        graph.addConnection ({ { source->nodeID, ch }, { output->nodeID, ch } }, Update::none);
        graph.addConnection ({ { source->nodeID, ch }, { meter->nodeID, ch } }, Update::none);
        graph.addConnection ({ { source->nodeID, ch }, { recorder->nodeID, ch } }, Update::none);
    }

    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    const auto play = [&]
    {
        recording->loudestInput = 0.0f;
        metering->loudestInput = 0.0f;

        for (int b = 0; b < 10; ++b)
        {
            buffer.clear();
            graph.processBlock (buffer, midi);
        }
    };

    // Muted: still processed, ringing out, on silence
    meter->setOutputMuted (true);
    play();
    check ("muted, a node with no outputs gets silence", metering->loudestInput == 0.0f);
    check ("and the node beside it still hears its source", std::abs (recording->loudestInput - 0.25f) < 1.0e-6f);
    check ("and so does the output", std::abs (buffer.getSample (0, 10) - 0.25f) < 1.0e-6f);

    // Then suspended, once it's rung out, as Curve does
    meter->getProcessor()->suspendProcessing (true);
    play();
    check ("suspended, the node beside it still hears its source", std::abs (recording->loudestInput - 0.25f) < 1.0e-6f);

    graph.releaseResources();
    graph.clear();
}

// Records what a node tap is given (see AudioProcessorGraph::NodeTap)
struct RecordingTap final : public juce::AudioProcessorGraph::NodeTap
{
    std::atomic<int> inputs { 0 }, outputs { 0 }, inputChannels { -1 }, outputChannels { -1 };
    std::atomic<float> lastInput { 0.0f }, lastOutput { 0.0f };
    std::atomic<double> inputRate { 0.0 }, outputRate { 0.0 };
    std::atomic<bool> removed { false }, calledAfterRemoval { false };

    void nodeInput (const juce::AudioBuffer<float>& audio, int numChannels, double sampleRate) noexcept override     { sawInput (audio, numChannels, sampleRate); }
    void nodeInput (const juce::AudioBuffer<double>& audio, int numChannels, double sampleRate) noexcept override    { sawInput (audio, numChannels, sampleRate); }
    void nodeOutput (const juce::AudioBuffer<float>& audio, int numChannels, double sampleRate) noexcept override    { sawOutput (audio, numChannels, sampleRate); }
    void nodeOutput (const juce::AudioBuffer<double>& audio, int numChannels, double sampleRate) noexcept override   { sawOutput (audio, numChannels, sampleRate); }

    template <typename Sample>
    void sawInput (const juce::AudioBuffer<Sample>& audio, int numChannels, double sampleRate) noexcept
    {
        calledAfterRemoval = calledAfterRemoval || removed;
        inputChannels = numChannels;
        inputRate = sampleRate;
        lastInput = (float) audio.getSample (0, audio.getNumSamples() - 1);
        ++inputs;
    }

    template <typename Sample>
    void sawOutput (const juce::AudioBuffer<Sample>& audio, int numChannels, double sampleRate) noexcept
    {
        calledAfterRemoval = calledAfterRemoval || removed;
        outputChannels = numChannels;
        outputRate = sampleRate;
        lastOutput = (float) audio.getSample (0, audio.getNumSamples() - 1);
        ++outputs;
    }
};

// A tap on a node sees what goes in and what comes out, at the rate it's playing, and nothing
// while the node's muted or suspended
template <typename Sample>
static void testNodeTap()
{
    constexpr auto isDouble = std::is_same_v<Sample, double>;
    std::printf ("        (a tap in a graph in %s precision, as %s)\n", isDouble ? "double" : "single", isDouble ? "Curve plays them" : "JUCE does by default");

    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    using Update = juce::AudioProcessorGraph::UpdateKind;
    constexpr int blockSize = 256;

    juce::AudioProcessorGraph graph;
    graph.setProcessingPrecision (isDouble ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision);
    graph.setPlayConfigDetails (2, 2, 48000.0, blockSize);

    auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    auto node = graph.addNode (std::make_unique<AddsToInput>(), {}, Update::none);

    for (int ch = 0; ch < 2; ++ch)
    {
        graph.addConnection ({ { input->nodeID, ch }, { node->nodeID, ch } }, Update::none);
        graph.addConnection ({ { node->nodeID, ch }, { output->nodeID, ch } }, Update::none);
    }

    graph.prepareToPlay (48000.0, blockSize);
    graph.rebuild();

    juce::AudioBuffer<Sample> buffer (2, blockSize);
    juce::MidiBuffer midi;

    const auto play = [&] (int numBlocks)
    {
        for (int b = 0; b < numBlocks; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                juce::FloatVectorOperations::fill (buffer.getWritePointer (ch), (Sample) 0.5, blockSize);

            midi.clear();
            graph.processBlock (buffer, midi);
        }
    };

    RecordingTap tap;
    node->setTap (&tap);
    check ("a node gives back the tap it was given", node->getTap() == &tap);

    play (3);
    check ("a tap is called once a block for the input and once for the output", tap.inputs == 3 && tap.outputs == 3);
    check ("it's given the node's input", std::abs (tap.lastInput - 0.5f) < 1.0e-6f);
    check ("and its output", std::abs (tap.lastOutput - 0.75f) < 1.0e-6f);
    check ("with its numbers of input and output channels", tap.inputChannels == 2 && tap.outputChannels == 2);
    check ("and the rate it's playing at", juce::exactlyEqual (tap.inputRate.load(), 48000.0)
                                               && juce::exactlyEqual (tap.outputRate.load(), 48000.0));

    // Bypassed by the graph, crossfading to what comes in: the tap sees what goes on, every block
    node->setBypassed (true);
    auto followed = true;

    for (int b = 0; b < 10; ++b)
    {
        play (1);
        followed = followed && juce::exactlyEqual (tap.lastOutput.load(), (float) buffer.getSample (0, blockSize - 1));
    }

    check ("bypassed, the tap sees the output as it crossfades, as what goes on", followed);
    check ("and once it's faded, the input passed through", std::abs (tap.lastOutput - 0.5f) < 1.0e-6f);
    node->setBypassed (false);

    node->setOutputMuted (true);
    const auto beforeMuted = tap.inputs.load();
    play (3);
    check ("muted, the tap isn't called", tap.inputs == beforeMuted && tap.outputs == beforeMuted);
    node->setOutputMuted (false);

    node->getProcessor()->suspendProcessing (true);
    play (3);
    check ("nor suspended", tap.inputs == beforeMuted && tap.outputs == beforeMuted);
    node->getProcessor()->suspendProcessing (false);

    // Prepared at another rate: told of it from the first block played at it
    graph.releaseResources();
    graph.prepareToPlay (96000.0, blockSize);
    play (1);
    check ("prepared at another rate, the tap is given it from the first block",
           juce::exactlyEqual (tap.inputRate.load(), 96000.0) && juce::exactlyEqual (tap.outputRate.load(), 96000.0));

    // Kept when the graph is rebuilt
    graph.addConnection ({ { input->nodeID, 0 }, { output->nodeID, 0 } }, Update::sync);
    const auto beforeRebuilt = tap.inputs.load();
    play (1);
    check ("a tap is kept when the graph is rebuilt", tap.inputs == beforeRebuilt + 1);

    node->setTap (nullptr);
    const auto beforeRemoved = tap.inputs.load();
    play (2);
    check ("taken away, it isn't called", tap.inputs == beforeRemoved && node->getTap() == nullptr);

    graph.releaseResources();
    graph.clear();
}

// Taps given and taken away while another thread renders: once setTap() returns, the previous
// one is never called again, so it can be deleted (which the address sanitizer would catch)
static void testNodeTapWhileRendering()
{
    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    using Update = juce::AudioProcessorGraph::UpdateKind;
    constexpr int blockSize = 64;

    juce::AudioProcessorGraph graph;
    graph.setPlayConfigDetails (2, 2, 48000.0, blockSize);

    auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    auto node = graph.addNode (std::make_unique<AddsToInput>(), {}, Update::none);

    for (int ch = 0; ch < 2; ++ch)
    {
        graph.addConnection ({ { input->nodeID, ch }, { node->nodeID, ch } }, Update::none);
        graph.addConnection ({ { node->nodeID, ch }, { output->nodeID, ch } }, Update::none);
    }

    graph.prepareToPlay (48000.0, blockSize);
    graph.rebuild();

    std::atomic<bool> stop { false };
    std::atomic<int> blocks { 0 };

    std::thread renderer ([&]
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        while (! stop)
        {
            buffer.clear();
            midi.clear();
            graph.processBlock (buffer, midi);
            ++blocks;
        }
    });

    auto calledAfterRemoval = false, everCalled = false;

    for (int i = 0; i < 2000; ++i)
    {
        auto tap = std::make_unique<RecordingTap>();
        node->setTap (tap.get());

        // Long enough, now and then, for a block or two to reach it
        if (i % 50 == 0)
            for (const auto start = blocks.load(); blocks < start + 2;)
                std::this_thread::yield();

        node->setTap (nullptr);
        tap->removed = true;
        std::this_thread::yield();

        everCalled = everCalled || tap->inputs > 0;
        calledAfterRemoval = calledAfterRemoval || tap->calledAfterRemoval;
    }

    stop = true;
    renderer.join();

    check ("taps given while rendering are called", everCalled);
    check ("and once taken away, are never called again, even while deleted", ! calledAfterRemoval);

    graph.releaseResources();
    graph.clear();
}

// What a path is late by: passes its first two inputs on, later by the latency it reports. With a
// sidechain, which it ignores
struct Late final : public juce::AudioProcessor
{
    explicit Late (int samples, bool instrument = false)
        : AudioProcessor (instrument ? BusesProperties().withOutput ("Out", juce::AudioChannelSet::mono())
                                     : BusesProperties().withInput ("In", juce::AudioChannelSet::mono())
                                                        .withOutput ("Out", juce::AudioChannelSet::mono())
                                                        .withInput ("Sidechain", juce::AudioChannelSet::mono())),
          line ((size_t) samples, 0.0f) { setLatencySamples (samples); }

    std::vector<float> line;
    size_t position = 0;
    int sidechainAt = -1, played = 0;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        for (int i = 0; i < buffer.getNumSamples(); ++i, ++played)
        {
            if (buffer.getNumChannels() > 1 && sidechainAt < 0 && buffer.getSample (1, i) > 0.0f)
                sidechainAt = played;

            if (! line.empty())
            {
                auto sample = buffer.getSample (0, i);
                std::swap (sample, line[position]);
                buffer.setSample (0, i, sample);
                position = (position + 1) % line.size();
            }
        }
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Late"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

// A backing track: a click of its own at the start, at its own level
struct Track final : public juce::AudioProcessor
{
    Track() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::mono())) {}
    bool started = false;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        buffer.clear();
        if (! std::exchange (started, true))
            buffer.setSample (0, 0, 100.0f);
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Track"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

// What's played live isn't held back by other sounds' latency (see setLivePathsFirst())
struct LiveRig
{
    using Graph = juce::AudioProcessorGraph;
    using IO = Graph::AudioGraphIOProcessor;
    static constexpr auto none = Graph::UpdateKind::none;

    Graph graph;
    Graph::Node::Ptr input, midi, output;

    explicit LiveRig (bool livePathsFirst = true)
    {
        graph.setPlayConfigDetails (1, 1, 48000.0, 64);
        graph.setLivePathsFirst (livePathsFirst);
        input  = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, none);
        midi   = graph.addNode (std::make_unique<IO> (IO::midiInputNode), {}, none);
        output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, none);
    }

    Graph::Node::Ptr late (int samples, bool instrument = false)  { return graph.addNode (std::make_unique<Late> (samples, instrument), {}, none); }
    Graph::Node::Ptr track()                                      { return graph.addNode (std::make_unique<Track>(), {}, none); }

    void connect (Graph::Node::Ptr from, Graph::Node::Ptr to, int channel = 0)
    {
        const int source = channel == Graph::midiChannelIndex ? channel : 0;
        const bool connected = graph.addConnection ({ { from->nodeID, source }, { to->nodeID, channel } }, none);
        if (! connected) check ("connected", false);
    }

    // Clicks in the input (1) and any track (100) at the start: what comes out, as "sample:level"
    juce::String play()
    {
        graph.prepareToPlay (48000.0, 64);
        juce::StringArray heard;
        juce::MidiBuffer noMidi;

        for (int block = 0; block < 16; ++block)
        {
            juce::AudioBuffer<float> buffer (1, 64);
            buffer.clear();
            if (block == 0)
                buffer.setSample (0, 0, 1.0f);

            graph.processBlock (buffer, noMidi);

            for (int i = 0; i < 64; ++i)
                if (const int level = juce::roundToInt (buffer.getSample (0, i)); level != 0)
                    heard.add (juce::String (block * 64 + i) + ":" + juce::String (level));
        }
        return heard.joinIntoString (" ");
    }
};

static void checkHeard (const char* what, const juce::String& heard, const char* expected)
{
    if (heard != expected)
        std::printf ("        (heard %s, expected %s)\n", heard.toRawUTF8(), expected);
    check (what, heard == expected);
}

static void testLivePathsFirst()
{
    std::printf ("\nLive paths first\n");

    // The guitar through an amp, 10 late, and a song through something 300 late
    const auto songAndGuitar = [] (LiveRig& rig, bool wait)
    {
        auto amp = rig.late (10), song = rig.track(), pitch = rig.late (300);
        pitch->setLivePathsWait (wait);
        rig.connect (rig.input, amp);
        rig.connect (amp, rig.output);
        rig.connect (song, pitch);
        rig.connect (pitch, rig.output);
        return pitch;
    };

    {
        LiveRig rig (false);
        songAndGuitar (rig, true);
        checkHeard ("off, everything's lined up, as in JUCE", rig.play(), "300:101");
        check ("and there's one latency", rig.graph.getLatencySamples() == 300 && rig.graph.getLivePathLatencySamples() == 300);
    }
    {
        LiveRig rig;
        auto pitch = songAndGuitar (rig, false);
        checkHeard ("a guitar doesn't wait for the song's latency", rig.play(), "10:1 300:100");
        check ("each latency is given", rig.graph.getLatencySamples() == 300 && rig.graph.getLivePathLatencySamples() == 10);
        check ("the song isn't on a live path", ! pitch->isOnLivePath());

        pitch->setLivePathsWait (true);
        rig.graph.rebuild();
        check ("asked to wait, it does from the next rebuild", rig.graph.getLivePathLatencySamples() == 300);
    }
    {
        LiveRig rig;
        songAndGuitar (rig, true);
        checkHeard ("asked to wait for it, the guitar does", rig.play(), "300:101");
    }
    {
        LiveRig rig;
        auto wet = rig.late (50);
        rig.connect (rig.input, wet);
        rig.connect (wet, rig.output);
        rig.connect (rig.input, rig.output);
        checkHeard ("the guitar's dry and wet paths are lined up", rig.play(), "50:2");
    }
    {
        LiveRig rig;
        auto song = rig.track(), wet = rig.late (50);
        rig.connect (song, wet);
        rig.connect (wet, rig.output);
        rig.connect (song, rig.output);
        checkHeard ("and the song's", rig.play(), "50:200");
    }
    {
        LiveRig rig;
        auto amp = rig.late (40), song = rig.track();
        rig.connect (rig.input, amp);
        rig.connect (amp, rig.output);
        rig.connect (song, rig.output);
        checkHeard ("a song still waits for a later guitar", rig.play(), "40:101");
    }
    {
        // Mixed, both through something 20 late, then with the dry guitar and another late song
        LiveRig rig;
        auto song = rig.track(), pitch = rig.late (300), both = rig.late (20), other = rig.track();
        rig.connect (song, pitch);
        rig.connect (pitch, both);
        rig.connect (rig.input, both);
        rig.connect (both, rig.output);
        rig.connect (rig.input, rig.output);
        rig.connect (other, rig.output);
        checkHeard ("after a mix, the guitar in it lines up with the guitar, and the songs with each other",
                    rig.play(), "20:2 320:200");
    }
    {
        // The song ducked by the guitar, then 300 late: the guitar's only in the sidechain
        LiveRig rig;
        auto song = rig.track(), duck = rig.late (0), pitch = rig.late (300);
        rig.connect (song, duck);
        rig.connect (rig.input, duck, 1);
        rig.connect (duck, pitch);
        rig.connect (pitch, rig.output);
        rig.connect (rig.input, rig.output);
        checkHeard ("a song with the guitar on its sidechain isn't live", rig.play(), "0:1 300:100");
    }
    {
        // The guitar with the late song on its sidechain
        LiveRig rig;
        auto song = rig.track(), pitch = rig.late (300), gate = rig.late (0);
        rig.connect (song, pitch);
        rig.connect (pitch, gate, 1);
        rig.connect (rig.input, gate);
        rig.connect (gate, rig.output);
        checkHeard ("a guitar doesn't wait for its sidechain", rig.play(), "0:1");
        check ("which gets the song when it comes", dynamic_cast<Late*> (gate->getProcessor())->sidechainAt == 300);
    }
    {
        LiveRig rig;
        auto synth = rig.late (5, true), song = rig.track(), pitch = rig.late (300);
        rig.connect (rig.midi, synth, juce::AudioProcessorGraph::midiChannelIndex);
        rig.connect (rig.midi, pitch, juce::AudioProcessorGraph::midiChannelIndex);
        rig.connect (synth, rig.output);
        rig.connect (song, pitch);
        rig.connect (pitch, rig.output);
        rig.play();
        check ("an instrument played by MIDI is live", synth->isOnLivePath() && rig.graph.getLivePathLatencySamples() == 5);
        check ("but not a song's effect that MIDI controls", ! pitch->isOnLivePath());
    }
    {
        // As a master preset: what comes from the preset, and a song of its own held back, mixed and
        // then through something 20 late
        struct Listener final : juce::AudioProcessorListener
        {
            int told = 0;
            void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
            void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override  { told += d.latencyChanged ? 1 : 0; }
        } listener;

        LiveRig rig;
        auto fromPreset = rig.track(), song = rig.track(), chords = rig.late (300), mix = rig.late (20);
        fromPreset->setLiveSource (true);
        rig.connect (fromPreset, mix);
        rig.connect (song, chords);
        rig.connect (chords, mix);
        rig.connect (mix, rig.output);
        checkHeard ("in a master, the preset doesn't wait for the master's own song", rig.play(), "20:100 320:100");
        check ("and that's the latency it adds", rig.graph.getLivePathLatencySamples() == 20 && rig.graph.getLatencySamples() == 320);

        rig.graph.addListener (&listener);
        chords->setLivePathsWait (true);
        rig.graph.rebuild();
        check ("listeners are told when only the live latency changes",
               listener.told == 1 && rig.graph.getLivePathLatencySamples() == 320 && rig.graph.getLatencySamples() == 320);
        rig.graph.removeListener (&listener);
    }
}

// Bypassed by the graph, a node passes its input straight through, so nothing waits for its latency;
// and what's held back elsewhere carries on through a rebuild
static void testBypassedLatency()
{
    std::printf ("\nLatency while bypassed\n");

    {
        LiveRig rig;
        auto song = rig.track(), wet = rig.late (50);
        rig.connect (song, wet);
        rig.connect (wet, rig.output);
        rig.connect (song, rig.output);
        wet->setBypassed (true);
        checkHeard ("nothing waits for a node the graph bypasses", rig.play(), "0:200");
        check ("and it has no latency", rig.graph.getLatencySamples() == 0 && wet->getLatencyInGraph() == 0
                                        && wet->getProcessor()->getLatencySamples() == 50);

        wet->setBypassed (false);
        rig.graph.rebuild();
        check ("switched back on, it has it again from the next rebuild", rig.graph.getLatencySamples() == 50);
        check ("which is how late the output's sound is", rig.output->getInputLatency().longest == 50
                                                           && ! rig.output->getInputLatency().live.has_value());
    }
    {
        LiveRig rig;
        auto amp = rig.late (10), song = rig.track(), pitch = rig.late (300);
        rig.connect (rig.input, amp);
        rig.connect (amp, rig.output);
        rig.connect (song, pitch);
        rig.connect (pitch, rig.output);
        rig.play();
        check ("an output tells live sound from the rest", rig.output->getInputLatency().longest == 300
                                                            && rig.output->getInputLatency().live == 10);
    }

    // The guitar, dry beside something 200 late, as a song's effect is bypassed on another path. A ramp,
    // so a gap or a jump in it shows
    for (const bool stopped : { false, true })
    {
        LiveRig rig;
        auto wet = rig.late (200), song = rig.track(), pitch = rig.late (300);
        auto other = rig.graph.addNode (std::make_unique<LiveRig::IO> (LiveRig::IO::audioOutputNode), {}, LiveRig::none);
        rig.connect (rig.input, wet);
        rig.connect (rig.input, rig.output);
        rig.connect (wet, rig.output);
        rig.connect (song, pitch);
        rig.connect (pitch, other);
        rig.graph.prepareToPlay (48000.0, 64);

        juce::MidiBuffer noMidi;
        std::vector<float> out;

        for (int block = 0; block < 24; ++block)
        {
            if (block == 12)
            {
                if (stopped)
                {
                    rig.graph.releaseResources();
                    rig.graph.rebuild();
                    rig.graph.prepareToPlay (48000.0, 64);
                }

                pitch->setBypassed (true);
                rig.graph.rebuild();
            }

            juce::AudioBuffer<float> buffer (1, 64);
            for (int i = 0; i < 64; ++i)
                buffer.setSample (0, i, (float) (block * 64 + i + 1));

            rig.graph.processBlock (buffer, noMidi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 64);
        }

        // Dry and wet, both 200 late
        if (stopped)
            check ("but nothing from before the graph stopped", out[12 * 64] < (float) (12 * 64));
        else
        {
            bool isContinuous = true;
            for (int i = 11 * 64; i < 14 * 64; ++i)
                isContinuous = isContinuous && juce::approximatelyEqual (out[(size_t) i], 2.0f * (float) (i - 199));
            check ("a path that's still held back plays on through a rebuild", isContinuous);
        }
    }
}

static void testLatencyText()
{
    std::printf ("\nLatency described\n");
    using namespace Curve::LatencyText;

    check ("one figure when there's nothing live", describe ({ 480, {} }, 48000.0) == "10.0 ms");
    check ("or it's all as late", describe ({ 480, 480 }, 48000.0) == "10.0 ms");
    check ("two when they differ", describe ({ 12754, 0 }, 44100.0) == "live 0 ms, other 289.2 ms");
    check ("a few samples aren't none", describe ({ 4, {} }, 96000.0) == "<0.1 ms");
    check ("a node's own and the total, the same when nothing's late before it", describeNode (480, { 480, 480 }, 48000.0) == "Latency: adds 10.0 ms, total 10.0 ms");
    check ("and with what came before", describeNode (480, { 960, 960 }, 48000.0) == "Latency: adds 10.0 ms, total 20.0 ms");
    check ("or only that", describeNode (0, { 960, 0 }, 48000.0) == "Latency: adds 0 ms, total live 0 ms, other 20.0 ms");
    check ("where sound ends, only the total", describeEnd ({ 960, 960 }, 48000.0) == "Latency: total 20.0 ms" && describeEnd ({ 0, 0 }, 48000.0) == "No latency");
    check ("or neither", describeNode (0, { 0, 0 }, 48000.0) == "No latency");
    check ("none", Latency { 0, 0 }.isNone() && ! Latency { 5, 0 }.isNone());
    check ("the master holds back all the preset plays", Latency { 300, 10 }.through ({ 20, 20 }) == Latency { 320, 30 });
    check ("and may play later sounds of its own", Latency { 0, 0 }.through ({ 500, 20 }) == Latency { 500, 20 });
    check ("a preset with nothing live has one figure", Latency { 300, {} }.through ({ 20, 20 }) == Latency { 320, {} });
}

// Allocations and frees on one thread while it's watched, as told by the sanitizer
static pthread_t watchedThread;
static std::atomic<bool> watching { false };
static std::atomic<int> memoryCalls { 0 };

static void noteMemoryCall()
{
    if (watching.load() && pthread_equal (pthread_self(), watchedThread))
        ++memoryCalls;
}

static int memoryCallsDuring (const std::function<void()>& run)
{
    watchedThread = pthread_self();
    memoryCalls = 0;
    watching = true;
    run();
    watching = false;
    return memoryCalls;
}

// Doubles what it's given, and says how often it was asked to
struct Doubles final : public juce::AudioProcessor
{
    std::atomic<int> blocks { 0 };

    Doubles() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                 .withOutput ("Out", juce::AudioChannelSet::stereo())) {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override  { ++blocks; buffer.applyGain (2.0f); }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Doubles"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

struct DoublingGraph
{
    using Graph = juce::AudioProcessorGraph;
    using IO = Graph::AudioGraphIOProcessor;

    Graph graph;
    Graph::Node::Ptr node;
    Doubles* doubles = nullptr;

    DoublingGraph (int numChannels, int blockSize, bool inDoublePrecision)
    {
        graph.setPlayConfigDetails (numChannels, numChannels, 48000.0, blockSize);
        graph.setProcessingPrecision (inDoublePrecision ? Graph::doublePrecision : Graph::singlePrecision);
        graph.prepareToPlay (48000.0, blockSize);

        const auto none = Graph::UpdateKind::none;
        auto in = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, none);
        auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, none);
        auto midiIn = graph.addNode (std::make_unique<IO> (IO::midiInputNode), {}, none);
        auto midiOut = graph.addNode (std::make_unique<IO> (IO::midiOutputNode), {}, none);
        auto processor = std::make_unique<Doubles>();
        doubles = processor.get();
        node = graph.addNode (std::move (processor), {}, none);

        for (int ch = 0; ch < 2; ++ch)
        {
            graph.addConnection ({ { in->nodeID, ch }, { node->nodeID, ch } }, none);
            graph.addConnection ({ { node->nodeID, ch }, { out->nodeID, ch } }, none);
        }

        graph.addConnection ({ { midiIn->nodeID, Graph::midiChannelIndex }, { node->nodeID, Graph::midiChannelIndex } }, none);
        graph.addConnection ({ { node->nodeID, Graph::midiChannelIndex }, { midiOut->nodeID, Graph::midiChannelIndex } }, none);
        graph.rebuild();
    }
};

// Nothing's allocated or freed as the graph plays: not on the first block after it's rebuilt, nor
// as the block's length changes, nor by the first MIDI
template <typename Value>
static void testNoAllocations (int numChannels)
{
    constexpr int blockSize = 256;
    DoublingGraph g (numChannels, blockSize, std::is_same_v<Value, double>);

    juce::AudioBuffer<Value> whole (numChannels, blockSize * 3);
    whole.clear();
    juce::MidiBuffer midi;
    midi.ensureSize (4096);

    const auto play = [&] (int numSamples, bool withMidi)
    {
        juce::AudioBuffer<Value> block (whole.getArrayOfWritePointers(), numChannels, numSamples);
        midi.clear();

        if (withMidi)
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);

        return memoryCallsDuring ([&] { g.graph.processBlock (block, midi); });
    };

    const auto kind = juce::String (numChannels) + (std::is_same_v<Value, double> ? " channels, double" : " channels, single");
    const auto checkNone = [&] (const char* what, int calls)
    {
        check ((juce::String (what) + " (" + kind + "): " + juce::String (calls)).toRawUTF8(), calls == 0);
    };

    checkNone ("no memory calls in the first block", play (blockSize, false));
    checkNone ("no memory calls with the first MIDI", play (blockSize, true));
    checkNone ("no memory calls in a shorter block", play (100, false));
    checkNone ("no memory calls in a longer one again", play (blockSize, false));
    checkNone ("no memory calls in a block longer than prepared for", play (blockSize * 2 + 70, true));

    g.graph.addNode (std::make_unique<Doubles>());
    checkNone ("no memory calls in the first block after a rebuild", play (blockSize, true));
}

// While the message thread holds a bypassed node's lock, e.g. to reset it before it's switched back
// on, the graph plays on, with the input passed through
static void testBypassedNodeIsNotWaitedFor()
{
    DoublingGraph g (2, 128, false);
    g.node->setBypassed (true);

    juce::AudioBuffer<float> block (2, 128);
    juce::MidiBuffer midi;
    const auto play = [&]
    {
        for (int ch = 0; ch < 2; ++ch)
            juce::FloatVectorOperations::fill (block.getWritePointer (ch), 0.5f, 128);
        g.graph.processBlock (block, midi);
    };

    for (int i = 0; i < 20; ++i)    // past its fade
        play();

    std::atomic<bool> held { false }, done { false };
    std::thread message ([&]
    {
        const juce::ScopedLock lock (g.doubles->getCallbackLock());
        held = true;

        for (int i = 0; i < 2000 && ! done; ++i)
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
    });

    while (! held)
        std::this_thread::yield();

    const auto start = juce::Time::getMillisecondCounterHiRes();
    play();
    const auto took = juce::Time::getMillisecondCounterHiRes() - start;
    done = true;
    message.join();

    check ("a bypassed node whose lock is held isn't waited for", took < 1000.0);
    check ("and its input passes through", block.getSample (0, 0) == 0.5f && block.getSample (1, 127) == 0.5f);

    g.node->setBypassed (false);

    for (int i = 0; i < 20; ++i)
        play();

    check ("switched back on, it plays", block.getSample (0, 0) == 1.0f);
}

// Suspended as the graph was already on its way to it: it isn't processed, as whoever suspended it
// may have released it
static void testSuspendedWhileWaitedFor()
{
    DoublingGraph g (2, 128, false);
    juce::AudioBuffer<float> block (2, 128);
    juce::MidiBuffer midi;
    g.graph.processBlock (block, midi);

    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill (block.getWritePointer (ch), 0.5f, 128);

    const auto before = g.doubles->blocks.load();
    std::thread audio;

    {
        const juce::ScopedLock lock (g.doubles->getCallbackLock());
        audio = std::thread ([&] { g.graph.processBlock (block, midi); });
        std::this_thread::sleep_for (std::chrono::milliseconds (100));   // it waits for the lock by now
        g.doubles->suspendProcessing (true);
    }

    audio.join();
    check ("a node suspended while it's waited for isn't processed", g.doubles->blocks.load() == before);
    check ("and is silent", block.getMagnitude (0, 128) == 0.0f);
}

int main()
{
    __sanitizer_install_malloc_and_free_hooks ([] (const volatile void*, size_t) { noteMemoryCall(); },
                                               [] (const volatile void*) { noteMemoryCall(); });

    juce::MessageManager::getInstance();

    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    using Update = juce::AudioProcessorGraph::UpdateKind;
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;

    juce::AudioProcessorGraph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);

    auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    auto midiIn = graph.addNode (std::make_unique<IO> (IO::midiInputNode), {}, Update::none);
    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    auto amp = graph.addNode (std::make_unique<AddsToInput>(), {}, Update::none);
    auto* ampProcessor = dynamic_cast<AddsToInput*> (amp->getProcessor());

    // As in a preset: the interface's second input to the amp's left, which goes to both outputs
    graph.addConnection ({ { input->nodeID, 1 }, { amp->nodeID, 0 } }, Update::none);
    graph.addConnection ({ { midiIn->nodeID, juce::AudioProcessorGraph::midiChannelIndex },
                           { amp->nodeID, juce::AudioProcessorGraph::midiChannelIndex } }, Update::none);

    for (int ch = 0; ch < 2; ++ch)
        graph.addConnection ({ { amp->nodeID, ch }, { output->nodeID, ch } }, Update::none);

    // The interface's inputs turned off: the graph is played with none, and its connection from
    // the second input is kept, so turning them on again puts it back
    graph.setPlayConfigDetails (0, 2, rate, blockSize);
    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    check ("the connection from the input that's gone is kept",
           graph.isConnected ({ { input->nodeID, 1 }, { amp->nodeID, 0 } }));

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int b = 0; b < 50; ++b)
    {
        buffer.clear();
        midi.clear();
        graph.processBlock (buffer, midi);
    }

    std::printf ("        (the loudest input the node had: %.3f)\n", ampProcessor->loudestInput);
    check ("a node fed from an input that's gone hears silence, not its own output", ampProcessor->loudestInput == 0.0f);
    check ("and what comes out is only what it adds", std::abs (buffer.getSample (0, 10) - 0.25f) < 1.0e-6f);
    check ("nor does it get back the MIDI it sent on, from a MIDI input with nothing coming in", ! ampProcessor->sawStaleMidi);

    graph.releaseResources();
    graph.clear();

    testHostBypass();
    testLoopAroundChain();
    testListenerHearsItsSource();
    testTurnedOffListenerLeavesOthersAlone();
    testNodeTap<float>();
    testNodeTap<double>();
    testNodeTapWhileRendering();
    testLivePathsFirst();
    testBypassedLatency();
    testLatencyText();
    testNoAllocations<float> (2);
    testNoAllocations<double> (2);
    testNoAllocations<double> (24);   // from 32, JUCE's AudioBuffer allocates its list of channels
    testBypassedNodeIsNotWaitedFor();
    testSuspendedWhileWaitedFor();

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d graph rendering checks failed\n", failures);
        return 1;
    }

    std::printf ("All graph rendering tests passed\n");
    return 0;
}
