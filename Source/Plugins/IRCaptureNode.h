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
#include "IRCaptureDsp.h"
#include "InternalParameter.h"

//==============================================================================
/** What an IR Capture measures, as the graph gives it: copies are made of its plug-ins. */
struct IRCaptureSource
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
    NodeID tool;                        // the IR Capture's, at both ends of them

    /** Makes one of the plug-ins. Calls back on the message thread, before it returns or later. */
    using Created = std::function<void (std::unique_ptr<juce::AudioPluginInstance>, const juce::String& error)>;
    std::function<void (const juce::PluginDescription&, double rate, int blockSize, Created)> create;

    /** An empty graph for the copies to play in, with the preset's tempo. */
    std::function<std::unique_ptr<juce::AudioProcessorGraph>()> makeGraph;

    /** Any thread but the audio thread: whether a copy has finished loading its files, waiting up to this long for it. */
    std::function<bool (juce::AudioProcessor&, int milliseconds)> waitUntilReady;
};

//==============================================================================
/**
    A tool that makes an impulse response of the plug-ins connected from its output back to its
    input, to play in the IR Loader instead of them.

    It doesn't play anything itself, nor use its input: its connections only say what to measure
    (the graph leaves its input out as it renders, see AudioProcessorGraph::Node::setInputsLeftOut()).
    Capturing makes copies of the plug-ins with their settings, in a graph of its own, and plays a
    sweep through them on a thread as fast as they go (see IRCaptureDsp), so what's playing isn't
    disturbed, nothing's heard, and the chain can be one that's in use.
*/
class IRCaptureNode final : public juce::AudioPluginInstance,
                            public juce::ChangeBroadcaster,
                            private juce::AudioProcessorParameter::Listener,
                            private juce::AsyncUpdater
{
public:
    IRCaptureNode();
    ~IRCaptureNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int) override   { preparedRate = sampleRate; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override   { buffer.clear(); }

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "IR Capture"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void fillInPluginDescription (juce::PluginDescription&) const override;

    //==============================================================================
    // Set by the graph it's in. Message thread
    std::function<IRCaptureSource()> getSource;
    std::function<void (const juce::File&)> openInLoader;

    /** Message thread. Starts measuring; says so to change listeners, and again when it's done. */
    void capture();
    void cancel();

    enum class Stage { idle, capturing, done, failed };
    Stage getStage() const noexcept             { return stage; }
    const juce::String& getError() const        { return error; }
    double getProgress() const;                 // 0 to 1

    /** What was captured last, once it's done. */
    const IRCaptureDsp::Result& getResult() const   { return result; }
    double getResultRate() const noexcept           { return resultRate; }
    const juce::String& getChainName() const        { return chainName; }   // e.g. "Drive + IR Loader"
    int getResultVersion() const noexcept           { return resultVersion; }

    /** Writes it as a 32-bit float WAV, at its own level. What went wrong, or empty. */
    juce::String save (const juce::File&);
    juce::File getSavedFile() const                 { return savedFile; }   // none until this one has been

    InternalParameter& getModeParameter() noexcept  { return *modeParam; }

    /** For tests: runs until the capture's over, on the message thread. */
    bool waitUntilDone (int milliseconds);

private:
    class Job;

    void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    void fail (const juce::String&);

    InternalParameter* modeParam = nullptr;
    std::atomic<double> preparedRate { 0.0 };
    std::shared_ptr<Job> job;

    Stage stage = Stage::idle;
    juce::String error, chainName;
    IRCaptureDsp::Result result;
    double resultRate = 0.0;
    int resultVersion = 0;
    juce::File savedFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IRCaptureNode)
};
