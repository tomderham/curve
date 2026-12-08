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
    An internal AudioProcessor that implements headphone crossfeed
    using zero-latency partitioned convolution.

    It has its own bypass, so its window can have a bypass switch; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and switching back on starts the convolution afresh.
*/
class CrossfeedNode : public juce::AudioPluginInstance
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
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 512.0 / 96000.0; }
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

    /** Level of the crossfeed path, 0..100%. At 100% the output matches earlier versions. */
    InternalParameter& getAmountParameter() noexcept { return *amountParam; }
    InternalParameter& getBypassParam() noexcept     { return *bypassParam; }

private:
    void process (juce::AudioBuffer<float>&, int startSample, int numSamples);

    InternalParameter* amountParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 crossfeeding, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    juce::LinearSmoothedValue<float> smoothedAmount;

    juce::dsp::Convolution directConvolution { juce::dsp::Convolution::Latency { 0 } };
    juce::dsp::Convolution crossConvolution  { juce::dsp::Convolution::Latency { 0 } };

    juce::AudioBuffer<float> crossBuffer;
    double lastSampleRate = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CrossfeedNode)
};
