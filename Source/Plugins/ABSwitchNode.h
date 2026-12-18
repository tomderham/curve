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
    Chooses between two inputs, A (the main input) and B (a second input of the same width), to
    compare two plug-ins or two settings fed the same sound. A switch crossfades over 5 ms, so it
    doesn't click. The graph delays the earlier of the two to line them up, as for any node's
    inputs, so a plug-in's latency doesn't shift one against the other. 0 added latency.
*/
class ABSwitchNode : public juce::AudioPluginInstance
{
public:
    ABSwitchNode();
    ~ABSwitchNode() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "A/B Switch"; }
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
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    /** 0 = A, 1 = B. */
    InternalParameter& getSelectParameter() noexcept { return *selectParam; }
    bool isB() const noexcept { return selectParam->get() >= 0.5f; }
    void select (bool b);

    static constexpr double crossfadeSeconds = 0.005;

private:
    InternalParameter* selectParam = nullptr;
    double position = 0.0;   // 0 = A, 1 = B; moves toward the selection
    double step = 1.0;       // per sample

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABSwitchNode)
};
