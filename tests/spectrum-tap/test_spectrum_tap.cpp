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
/*  SpectrumTap, which shows what goes into and comes out of any node in a preset's graph: a node
    has its tap while a view owns it, and the tap holds the node; a side's samples are copied only
    while they're wanted; through a node that doubles its input, the output
    reads 6 dB above the input; and when the graph is prepared at another rate, the analysis
    follows it.
*/
#include <JuceHeader.h>
#include "../../Source/Plugins/SpectrumTap.h"

#include <cstdio>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkNear (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-62s %9.3f (expected %.3f to %.3f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

// Doubles what comes in: +6 dB
struct Doubles final : public juce::AudioProcessor
{
    Doubles() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                 .withOutput ("Out", juce::AudioChannelSet::stereo())) { ++alive; }
    ~Doubles() override     { --alive; }

    static inline int alive = 0;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override  { buffer.applyGain (2.0f); }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Doubles"; }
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

using Graph = juce::AudioProcessorGraph;
using IO = Graph::AudioGraphIOProcessor;
using Update = Graph::UpdateKind;
using SpectrumDsp::Analyser;

// In single or double precision: Curve plays its graphs in double
template <typename Sample>
struct TestGraph
{
    static constexpr int blockSize = 256;

    Graph graph;
    Graph::Node::Ptr node;
    double rate = 48000.0;
    int phase = 0;

    TestGraph()
    {
        graph.setProcessingPrecision (std::is_same_v<Sample, double> ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision);
        graph.setPlayConfigDetails (2, 2, rate, blockSize);
        auto input = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
        auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
        node = graph.addNode (std::make_unique<Doubles>(), {}, Update::none);

        for (int ch = 0; ch < 2; ++ch)
        {
            graph.addConnection ({ { input->nodeID, ch }, { node->nodeID, ch } }, Update::none);
            graph.addConnection ({ { node->nodeID, ch }, { output->nodeID, ch } }, Update::none);
        }

        graph.prepareToPlay (rate, blockSize);
        graph.rebuild();
    }

    ~TestGraph()
    {
        graph.releaseResources();
        graph.clear();
    }

    void prepare (double newRate)
    {
        rate = newRate;
        graph.releaseResources();
        graph.setPlayConfigDetails (2, 2, rate, blockSize);
        graph.prepareToPlay (rate, blockSize);
        phase = 0;
    }

    // A sine of the given amplitude in, for so many samples
    void play (double hz, float amplitude, int numSamples)
    {
        juce::AudioBuffer<Sample> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int done = 0; done < numSamples; done += blockSize)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto s = (Sample) amplitude * (Sample) std::sin (2.0 * juce::MathConstants<double>::pi * hz * (phase + i) / rate);
                buffer.setSample (0, i, s);
                buffer.setSample (1, i, s);
            }

            phase += blockSize;
            graph.processBlock (buffer, midi);
        }
    }
};

// What an analyser reads at a frequency, eased all the way to it
static float levelAt (Analyser& a, double hz)
{
    a.analyse();

    for (int i = 0; i < 400; ++i)
        a.update (false, true);

    return a.levelBetween (hz / 1.01, hz * 1.01, Analyser::combined);
}

template <typename Sample>
static void testOwnership()
{
    TestGraph<Sample> t;

    {
        SpectrumTap tap (t.node);
        check ("made, a tap is on the node", t.node->getTap() != nullptr);
    }

    check ("deleted, it's off the node", t.node->getTap() == nullptr);

    // The node taken out of the graph while a view still has its tap
    auto tap = std::make_unique<SpectrumTap> (t.node);
    t.graph.removeNode (t.node->nodeID);
    t.graph.rebuild();
    t.node = nullptr;
    check ("a tap holds its node, once that's left the graph", Doubles::alive == 1);
    tap.reset();
    check ("and lets it go as it's deleted", Doubles::alive == 0);
}

template <typename Sample>
static void testWanted()
{
    TestGraph<Sample> t;
    SpectrumTap tap (t.node);
    float l[512], r[512];

    t.play (1000.0, 0.5f, 1024);
    check ("not wanted, nothing's copied", tap.getFifo (SpectrumTap::input).pop (l, r, 512) == 0
                                             && tap.getFifo (SpectrumTap::output).pop (l, r, 512) == 0);

    tap.setWanted (SpectrumTap::input, true);
    t.play (1000.0, 0.5f, 256);
    check ("the input wanted, it's copied", tap.getFifo (SpectrumTap::input).pop (l, r, 512) == 256);
    check ("and the output isn't", tap.getFifo (SpectrumTap::output).pop (l, r, 512) == 0);

    tap.setWanted (SpectrumTap::input, false);
    t.play (1000.0, 0.5f, 256);
    check ("no longer wanted, not copied", tap.getFifo (SpectrumTap::input).pop (l, r, 512) == 0);
}

template <typename Sample>
static void testLevelsAndRates()
{
    TestGraph<Sample> t;
    SpectrumTap tap (t.node);
    tap.setWanted (SpectrumTap::input, true);
    tap.setWanted (SpectrumTap::output, true);

    Analyser in, out;

    // The first block starts the run, which the first read drops
    t.play (1000.0, 0.25f, 256);
    in.read (tap.getFifo (SpectrumTap::input));
    out.read (tap.getFifo (SpectrumTap::output));

    t.play (1000.0, 0.25f, 8192);
    in.read (tap.getFifo (SpectrumTap::input));
    out.read (tap.getFifo (SpectrumTap::output));

    const auto inDb = levelAt (in, 1000.0), outDb = levelAt (out, 1000.0);
    checkNear ("a sine at -12 dBFS into the node reads -12 dB on the input side", inDb, -13.0, -11.7);
    checkNear ("and through the node that doubles it, 6 dB more on the output side", outDb - inDb, 5.9, 6.1);
    check ("both analysed at the graph's rate", in.getSampleRate() == 48000.0 && out.getSampleRate() == 48000.0);

    // The device switched to 96 kHz: the graph's prepared again, and the analysis follows
    t.prepare (96000.0);
    t.play (5000.0, 0.25f, 16384);
    in.read (tap.getFifo (SpectrumTap::input));
    t.play (5000.0, 0.25f, 16384);
    in.read (tap.getFifo (SpectrumTap::input));

    check ("at 96 kHz, the analysis is at 96 kHz, with 8192 points", in.getSampleRate() == 96000.0 && in.getFftSize() == 8192);
    checkNear ("and a 5 kHz sine reads where it is", levelAt (in, 5000.0), -13.0, -11.7);
    checkNear ("with nothing left of the 1 kHz from before", levelAt (in, 1000.0), -200.0, -70.0);

    // And at 44.1 kHz
    t.prepare (44100.0);
    t.play (200.0, 0.25f, 256);
    in.read (tap.getFifo (SpectrumTap::input));
    t.play (200.0, 0.25f, 8192);
    in.read (tap.getFifo (SpectrumTap::input));
    check ("at 44.1 kHz, with 4096 points", in.getSampleRate() == 44100.0 && in.getFftSize() == 4096);
    checkNear ("and a 200 Hz sine reads where it is", levelAt (in, 200.0), -13.0, -11.7);
}

template <typename Sample>
static void testAll (const char* precision)
{
    std::printf ("In %s precision:\n", precision);
    testOwnership<Sample>();
    testWanted<Sample>();
    testLevelsAndRates<Sample>();
}

int main()
{
    juce::MessageManager::getInstance();

    testAll<double> ("double");
    testAll<float> ("single");

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d spectrum tap checks failed\n", failures);
        return 1;
    }

    std::printf ("All spectrum tap tests passed\n");
    return 0;
}
