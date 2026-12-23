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
#include "CrossfeedDsp.h"
#include "WindowViews.h"

#include <atomic>

//==============================================================================
/**
    An internal AudioProcessor that implements headphone crossfeed: each ear gets the other channel,
    low-passed and delayed, the way it hears the other speaker (see CrossfeedDsp.h). Two models:
    Classic, and Natural, with the speakers' angle. No latency.

    It has its own bypass, so its window can have a bypass switch; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and switching back on starts the crossfeed afresh.
*/
class CrossfeedNode : public juce::AudioPluginInstance,
                      public Curve::HasWindowViews
{
public:
    CrossfeedNode();
    ~CrossfeedNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;   // clears what it's still playing, e.g. when unmuted or unbypassed
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Headphone Crossfeed"; }
    bool hasFootswitch() const override { return false; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return CrossfeedDsp::tailSeconds; }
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

    /** How much crossfeed, 0..100%: 0% passes the input through, 100% is the full crossfeed, as in
        earlier versions. */
    InternalParameter& getAmountParameter() noexcept { return *amountParam; }
    InternalParameter& getModelParameter() noexcept  { return *modelParam; }    // Classic, Natural
    /** What each ear gets of one side's sound, as set, for the window's picture. */
    CrossfeedDsp::Response previewResponse (double lowHz, double highHz, int points) const;

    InternalParameter& getAngleParameter() noexcept  { return *angleParam; }    // Natural's, in degrees
    InternalParameter& getBypassParam() noexcept     { return *bypassParam; }

    /** The model and angle the parameters ask for. */
    CrossfeedDsp::Settings currentSettings() const noexcept;

private:
    InternalParameter* amountParam = nullptr;
    InternalParameter* modelParam = nullptr;
    InternalParameter* angleParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 crossfeeding, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    CrossfeedDsp::Crossfeed crossfeed;
    std::atomic<bool> legacyAmount { false };   // a preset from before Amount was fixed (see getStateInformation)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CrossfeedNode)
};
