/*  The Audio Input node while the input's closed (see Source/UI/AudioInputChannels.h): it keeps its
    channels, so there's something to connect, and what's connected to them hears silence.
*/
#include "../../Source/UI/AudioInputChannels.h"
#include <cstdio>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

// Adds to what comes in, so anything but silence at its input grows block by block
struct AddsToInput final : public juce::AudioProcessor
{
    AddsToInput() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                     .withOutput ("Out", juce::AudioChannelSet::stereo())) {}
    float loudestInput = 0.0f;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            loudestInput = std::max (loudestInput, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));

            for (int i = 0; i < buffer.getNumSamples(); ++i)
                buffer.setSample (ch, i, buffer.getSample (ch, i) + 0.25f);
        }
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Adds to input"; }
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

int main()
{
    juce::ScopedJuceInitialiser_GUI juceEvents;
    using Graph = juce::AudioProcessorGraph;
    using IO = Graph::AudioGraphIOProcessor;

    Graph graph;
    const auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode));
    const auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode));
    const auto adder = graph.addNode (std::make_unique<AddsToInput>());
    auto& effect = static_cast<AddsToInput&> (*adder->getProcessor());

    // As AudioProcessorPlayer does as an interface starts
    const auto start = [&graph] (int ins, int outs)
    {
        graph.releaseResources();
        graph.setPlayConfigDetails (ins, outs, 48000.0, 64);
        graph.prepareToPlay (48000.0, 64);
    };

    // As AudioProcessorPlayer plays a graph it started with these ins and outs
    const auto play = [&graph] (int ins, int outs, float level)
    {
        juce::AudioBuffer<float> buffer (juce::jmax (ins, outs), 64);
        juce::MidiBuffer midi;

        for (int block = 0; block < 20; ++block)
        {
            buffer.clear();

            for (int ch = 0; ch < ins; ++ch)
                for (int i = 0; i < 64; ++i)
                    buffer.setSample (ch, i, level);

            graph.processBlock (buffer, midi);
        }

        return buffer.getMagnitude (0, 64);
    };

    start (0, 2);

    for (int ch : { 0, 1 })
        graph.addConnection ({ { adder->nodeID, ch }, { output->nodeID, ch } });

    check ("without inputs, the Audio Input node has no channels", input->getProcessor()->getTotalNumOutputChannels() == 0);

    keepAudioInputChannels (graph, 14);
    check ("it's given its channels back", input->getProcessor()->getTotalNumOutputChannels() == 14);
    check ("it still plays", juce::approximatelyEqual (play (0, 2, 0.0f), 0.25f));

    for (int ch : { 0, 1 })
        check ("one of them can be connected", graph.addConnection ({ { input->nodeID, 12 + ch }, { adder->nodeID, ch } }));

    check ("it keeps them as the graph changes", input->getProcessor()->getTotalNumOutputChannels() == 14);
    effect.loudestInput = 0.0f;
    play (0, 2, 0.0f);
    check ("what's connected to them hears silence", juce::approximatelyEqual (effect.loudestInput, 0.0f));

    start (14, 2);
    effect.loudestInput = 0.0f;
    play (14, 2, 0.5f);
    check ("with the input open, it hears the input", juce::approximatelyEqual (effect.loudestInput, 0.5f));
    check ("and the connections are still there", graph.getConnections().size() == 4);

    start (0, 2);
    keepAudioInputChannels (graph, 14);
    effect.loudestInput = 0.0f;
    play (0, 2, 0.0f);
    check ("closed again while connected: silence", juce::approximatelyEqual (effect.loudestInput, 0.0f));

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
