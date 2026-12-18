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
    Chooses one of two to four inputs, A (the main input), B, C and D (more inputs of the same
    width), to compare plug-ins or settings fed the same sound. A switch crossfades over 5 ms, so
    it doesn't click. The graph delays the earlier inputs to line them all up, as for any node's,
    so a plug-in's latency doesn't shift one against another. 0 added latency.
*/
class ABSwitchNode : public juce::AudioPluginInstance,
                     private juce::AudioProcessorParameter::Listener
{
public:
    ABSwitchNode();
    ~ABSwitchNode() override;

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
    bool canAddBus (bool isInput) const override    { return isInput && getBusCount (true) < maxInputs; }
    bool canRemoveBus (bool isInput) const override { return isInput && getBusCount (true) > minInputs; }

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    static constexpr int minInputs = 2, maxInputs = 4;
    static constexpr double crossfadeSeconds = 0.005;

    /** The inputs, 2 to 4: A and B, and C and D if added. */
    int getNumInputs() const noexcept { return getBusCount (true); }

    /** Adds or removes inputs from the end, on the message thread; the host keeps the connections
        of the inputs that stay. A selection past the last input moves to it. */
    void setNumInputs (int count);

    /** 0 = A, 1 = B, 2 = C, 3 = D. */
    InternalParameter& getSelectParameter() noexcept { return *selectParam; }

    /** The input chosen, 0 for A; past the last input, the last. */
    int getSelected() const noexcept { return std::min (selectParam->getIndex(), getNumInputs() - 1); }
    void select (int input);

    /** The input chosen before the current one, for Space: back and forth between two. */
    int getPrevious() const noexcept { return previous.load(); }

    static juce::String inputName (int input) { return juce::String::charToString ((juce::juce_wchar) ('A' + input)); }

protected:
    bool canApplyBusCountChange (bool isInput, bool isAddingBuses, BusProperties& outNewBusProperties) override;

private:
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}

    InternalParameter* selectParam = nullptr;
    std::atomic<int> current { 0 }, previous { 1 };
    // The crossfade: from a mix of the inputs (one of them, or where a fade had got to) to one
    std::array<double, maxInputs> from {};
    int target = 0;
    double position = 1.0, step = 1.0;   // 0 to 1, per sample

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABSwitchNode)
};
