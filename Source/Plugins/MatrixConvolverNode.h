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
#include "InternalParameter.h"
#include "MatrixConvolverDsp.h"

//==============================================================================
/**
    An internal AudioProcessor that plays a whole set of impulse responses, each from one input to
    one output, for correcting a room with several speakers. A text file lists them (see
    MatrixConfig). 1 to 16 inputs and outputs, set separately.

    Each IR plays as it is in its file, at its own level and with nothing left off; one at another
    sample rate is converted. No latency. A set loads whole or not at all, and changing it
    crossfades from all of one to all of the other. With no set, or one that can't be played, it's
    silent, not passed through: uncorrected sound could harm a tweeter or a subwoofer. Bypass does
    pass each input to the output with its number, as it's switched on purpose.

    The list's path is saved, not the IRs. Loading a preset reads it again if it, or an IR, has
    changed.
*/
class MatrixConvolverNode final : public juce::AudioPluginInstance,
                                  public juce::ChangeBroadcaster,
                                  private juce::AsyncUpdater
{
public:
    MatrixConvolverNode();
    ~MatrixConvolverNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Matrix Convolver"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return player.irSeconds(); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    static constexpr const char* fileWildcard = "*.conf";
    static bool canOpen (const juce::File&);

    /** Message thread. Loads a set, and says so to change listeners. The first one a node opens
        gives it the channels it needs, if it has fewer. */
    void setFile (const juce::File&);
    juce::File getFile() const { return file; }

    /** Reads the file and its IRs again. */
    void reload();

    /** What's loaded, for the window. */
    struct Info
    {
        enum class Status { none, loading, loaded, failed };
        Status status = Status::none;
        juce::String error;             // failed: why

        struct Row { int in = 0, out = 0; juce::String text; };   // from 0
        std::vector<Row> rows;
        int numInputs = 0, numOutputs = 0;
        double seconds = 0.0;           // the longest IR, with its delay
        double convertedFrom = 0.0;     // a sample rate an IR was converted from, or 0
    };
    Info getInfo() const;

    /** Whether the set needs more channels than the node has, so it's silent. */
    bool needsMoreChannels() const;

    /** Adds the inputs and outputs the set needs, keeping its connections. Message thread. */
    void addChannels();

    InternalParameter& getBypassParam() noexcept { return *bypassParam; }

    static constexpr double maxSeconds = 30.0;

    /** For tests: waits until the loader has nothing left to do (up to the time given). */
    bool waitUntilLoaded (int milliseconds);

private:
    class Loader;

    void handleAsyncUpdate() override;

    InternalParameter* bypassParam = nullptr;
    juce::File file;
    MatrixConvolverDsp::Player player;
    std::unique_ptr<Loader> loader;      // after the player: goes first

    double preparedRate = 0.0;
    int preparedInputs = 0, preparedOutputs = 0;
    bool addsChannels = false;           // once the set that's loading is in
    float bypassMix = 0.0f;              // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatrixConvolverNode)
};
