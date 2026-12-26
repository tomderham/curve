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
#include <atomic>
#include "InternalParameter.h"
#include "EffectPresets.h"
#include "DeEsserDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor that turns down the sharp "s" and "sh" of a voice (see DeEsserDsp),
    judged against how loud the voice has been, so there's no threshold to follow the singer with.

    Mode (Split turns down only the highs, Wide everything), Frequency, Sensitivity and Reduction, and
    Listen, which plays what it takes away. Any number of channels, in as out, turned down together. No
    latency.

    It has its own bypass, so its window can have a footswitch; Curve's bypass drives the same
    parameter.
*/
class DeEsserNode : public juce::AudioPluginInstance,
                    public Curve::HasWindowViews,
                    public Curve::HasEffectPresets
{
public:
    DeEsserNode();
    ~DeEsserNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "De-Esser"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    // The factory presets
    int getNumPrograms() override { return presets.getNumFactory(); }
    int getCurrentProgram() override { return presets.getCurrentFactory(); }
    void setCurrentProgram (int index) override { presets.loadFactory (index); }
    const juce::String getProgramName (int index) override { return presets.getFactoryName (index); }
    Curve::EffectPresets& getEffectPresets() override { return presets; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    InternalParameter& getModeParameter() noexcept          { return *modeParam; }
    InternalParameter& getFrequencyParameter() noexcept     { return *frequencyParam; }
    InternalParameter& getSensitivityParameter() noexcept   { return *sensitivityParam; }
    InternalParameter& getReductionParameter() noexcept     { return *reductionParam; }
    InternalParameter& getListenParameter() noexcept        { return *listenParam; }
    InternalParameter& getBypassParam() noexcept            { return *bypassParam; }

    /** For the editor's meter: the most gain reduction since the last call, in dB (positive), so brief
        ones between calls aren't missed; or noReduction if no audio has been processed since then. */
    static constexpr float noReduction = -1.0f;
    float consumeGainReductionDb() noexcept { return gainReduction.exchange (noReduction, std::memory_order_relaxed); }

    DeEsserDsp::Controls getControls() const noexcept;

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);

    InternalParameter* modeParam = nullptr;
    InternalParameter* frequencyParam = nullptr;
    InternalParameter* sensitivityParam = nullptr;
    InternalParameter* reductionParam = nullptr;
    InternalParameter* listenParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    DeEsserDsp::DeEsser deEsser;
    bool prepared = false;
    std::atomic<float> gainReduction { noReduction };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass and Listen as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "De-Esser", makeFactoryPresets(), { "bypass", "listen" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeEsserNode)
};
