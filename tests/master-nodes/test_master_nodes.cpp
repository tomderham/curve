/*  The ends of the master's bus in JUCE graphs, run in turn as the device's callback runs them: a
    preset's graph with a Master node, then a master graph whose From Preset node feeds its output.
    Also that both keep the bus's width, whatever layout they're asked for, and follow it when it
    changes.

    Built against Curve's own MasterNodes.cpp (see run.sh). The bus and chain themselves are tested
    in tests/master-chain.
*/

#include "../../Source/Plugins/MasterNodes.h"
#include "../../Source/Plugins/OutputSwitch.h"
#include <cstdio>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
constexpr double rate = 48000.0;
constexpr int block = 256;

// A gain of 0.5 on everything it passes, standing in for the preset's effects
struct Half final : juce::AudioProcessor
{
    Half() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                              .withOutput ("Out", juce::AudioChannelSet::stereo())) {}
    const juce::String getName() const override { return "Half"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { b.applyGain (0.5f); }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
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
    juce::ScopedJuceInitialiser_GUI juce;
    using Curve::Master::Bus;
    Bus::setNumChannels (2);

    std::printf ("Layouts\n");
    {
        MasterBusNode send (MasterBusNode::End::master), receive (MasterBusNode::End::fromPreset);
        check ("Master: stereo in, nothing out", send.getTotalNumInputChannels() == 2 && send.getTotalNumOutputChannels() == 0);
        check ("From Preset: nothing in, stereo out", receive.getTotalNumInputChannels() == 0 && receive.getTotalNumOutputChannels() == 2);
        check ("Master: can't be set to another width than the bus's",
               ! send.setBusesLayout ({ { juce::AudioChannelSet::discreteChannels (6) }, {} }));

        Bus::setNumChannels (6);
        send.applyBusWidth();
        receive.applyBusWidth();
        check ("Master: follows the bus to 6", send.getTotalNumInputChannels() == 6);
        check ("From Preset: follows the bus to 6", receive.getTotalNumOutputChannels() == 6);
        Bus::setNumChannels (2);
    }

    std::printf ("Two graphs in turn\n");
    {
        // The preset: input -> Half -> Master, and straight to its output too
        juce::AudioProcessorGraph preset, master;
        preset.setPlayConfigDetails (2, 2, rate, block);
        master.setPlayConfigDetails (2, 2, rate, block);

        auto in = preset.addNode (std::make_unique<IO> (IO::audioInputNode));
        auto out = preset.addNode (std::make_unique<IO> (IO::audioOutputNode));
        auto half = preset.addNode (std::make_unique<Half>());
        auto send = preset.addNode (std::make_unique<MasterBusNode> (MasterBusNode::End::master));

        for (int ch = 0; ch < 2; ++ch)
        {
            preset.addConnection ({ { in->nodeID, ch }, { half->nodeID, ch } });
            preset.addConnection ({ { half->nodeID, ch }, { send->nodeID, ch } });
        }

        // Only the left goes straight out
        preset.addConnection ({ { in->nodeID, 0 }, { out->nodeID, 0 } });

        // The master: From Preset -> Half -> output
        auto from = master.addNode (std::make_unique<MasterBusNode> (MasterBusNode::End::fromPreset));
        auto masterHalf = master.addNode (std::make_unique<Half>());
        auto masterOut = master.addNode (std::make_unique<IO> (IO::audioOutputNode));

        for (int ch = 0; ch < 2; ++ch)
        {
            master.addConnection ({ { from->nodeID, ch }, { masterHalf->nodeID, ch } });
            master.addConnection ({ { masterHalf->nodeID, ch }, { masterOut->nodeID, ch } });
        }

        preset.prepareToPlay (rate, block);
        master.prepareToPlay (rate, block);

        auto& bus = Bus::get();
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> io (2, block), masterIO (2, block);

        const auto runBlock = [&]
        {
            io.clear();
            for (int s = 0; s < block; ++s)
            {
                io.setSample (0, s, 1.0f);
                io.setSample (1, s, -1.0f);
            }

            bus.begin();
            preset.processBlock (io, midi);

            masterIO.clear();
            master.processBlock (masterIO, midi);
        };

        runBlock();
        check ("the preset sends what reaches its Master node", bus.wasWritten());
        check ("straight out: the left as it came in", std::abs (io.getSample (0, 10) - 1.0f) < 1.0e-6f);
        check ("straight out: nothing on the right", std::abs (io.getSample (1, 10)) < 1.0e-6f);
        check ("through the master, left: halved twice", std::abs (masterIO.getSample (0, 10) - 0.25f) < 1.0e-6f);
        check ("through the master, right: halved twice", std::abs (masterIO.getSample (1, 10) + 0.25f) < 1.0e-6f);

        // A preset without a Master node: the master gets silence, not what was sent before
        preset.removeNode (send->nodeID);
        preset.rebuild();
        runBlock();
        check ("no Master node: nothing sent", ! bus.wasWritten());
        check ("no Master node: the master gets silence", masterIO.getMagnitude (0, block) == 0.0f);
    }

    std::printf ("Audio Output changed for Master\n");
    {
        juce::AudioProcessorGraph graph;
        graph.setPlayConfigDetails (2, 4, rate, block);
        auto in = graph.addNode (std::make_unique<IO> (IO::audioInputNode));
        auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode));
        auto send = graph.addNode (std::make_unique<MasterBusNode> (MasterBusNode::End::master));

        const auto has = [&] (int from, const auto& to, int ch) { return graph.isConnected ({ { in->nodeID, from }, { to->nodeID, ch } }); };

        for (int ch = 0; ch < 4; ++ch)
            graph.addConnection ({ { in->nodeID, ch % 2 }, { out->nodeID, ch } });

        graph.addConnection ({ { in->nodeID, 0 }, { send->nodeID, 0 } });   // to both already

        check ("outputs 3 and 4 stay, past the stereo bus", Curve::OutputSwitch::moveInputs (graph, out->nodeID, send->nodeID) == 2);
        check ("1 and 2 go to the master", has (0, send, 0) && has (1, send, 1) && ! has (0, out, 0) && ! has (1, out, 1));
        check ("3 and 4 still go to the output", has (0, out, 2) && has (1, out, 3));
        check ("and back again, all of them", Curve::OutputSwitch::moveInputs (graph, send->nodeID, out->nodeID) == 0);
        check ("as they were", has (0, out, 0) && has (1, out, 1) && graph.getConnections().size() == 4);
    }

    std::printf ("\n%s\n", failures == 0 ? "All master node tests passed" : "Some master node tests FAILED");
    return failures == 0 ? 0 : 1;
}
