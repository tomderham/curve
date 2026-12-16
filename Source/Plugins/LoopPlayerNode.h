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

//==============================================================================
/**
    Plays loops from the user's loop folders, chosen in its window's browser (see LoopLibrary). It
    has outputs only, as an instrument does: connected beside a chain, the graph adds it in.

    For now it auditions: the chosen loop plays at its own tempo and pitch, round and round, read
    ahead on a thread of its own so the audio thread never waits on the disk.

    Its state in a preset is only what its window needs to open as it was: the loop chosen and the
    browser's filters. The library (its folders and their indexes) is Curve's own, not the preset's.
*/
class LoopPlayerNode final : public juce::AudioPluginInstance,
                             public juce::ChangeBroadcaster,
                             private juce::ChangeListener
{
public:
    LoopPlayerNode();
    ~LoopPlayerNode() override;

    /** Plays a loop, round and round, from its start. False if it can't be read. */
    bool audition (const juce::File&);
    void stopAudition();
    bool isAuditioning() const                      { return transport.isPlaying(); }
    juce::File getAuditionFile() const              { return auditionFile; }

    /** The Transport's tempo, as last seen by the audio thread, or the default before it plays. */
    double getTransportTempo() const                { return transportTempo.load(); }

    /** What the browser shows and has chosen, kept with the preset. Its properties are the
        editor's to set (search, filters, sort, the chosen loop's root and path). */
    juce::ValueTree& getBrowserState()              { return browserState; }

    InternalParameter& getLevelParameter() noexcept { return *levelParam; }

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                 { return true; }
    const juce::String getName() const override     { return "Loop Player"; }
    bool acceptsMidi() const override               { return false; }
    bool producesMidi() const override              { return false; }
    double getTailLengthSeconds() const override    { return 0.0; }
    int getNumPrograms() override                   { return 1; }
    int getCurrentProgram() override                { return 0; }
    void setCurrentProgram (int) override           {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    void fillInPluginDescription (juce::PluginDescription& d) const override   { describe (d); }

    /** Its description, without making one, which starts a thread to read files with. */
    static void describe (juce::PluginDescription&);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    juce::AudioFormatManager formatManager;
    juce::TimeSliceThread readAhead { "Curve Loop Player" };
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::AudioBuffer<float> playBuffer;
    juce::File auditionFile;

    juce::ValueTree browserState { "BROWSER" };
    InternalParameter* levelParam = nullptr;
    juce::LinearSmoothedValue<float> level { 1.0f };
    std::atomic<double> transportTempo { 120.0 };
    double currentSampleRate = 48000.0;
    int currentBlockSize = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopPlayerNode)
};
