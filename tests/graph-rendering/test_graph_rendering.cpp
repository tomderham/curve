/*  JUCE's AudioProcessorGraph, as Curve plays presets through it (with Curve's fork): a node whose
    input is connected to a channel that no longer exists, e.g. the Audio Input node's once the
    interface's inputs are turned off, hears silence, not its own output fed back to it.
*/

#include <JuceHeader.h>
#include <cstdio>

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

int main()
{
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
    testListenerHearsItsSource();
    testTurnedOffListenerLeavesOthersAlone();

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
