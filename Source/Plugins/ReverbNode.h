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
#include "ReverbDsp.h"

//==============================================================================
/**
    An internal AudioProcessor for an everyday algorithmic reverb, tuned for synths:
    Mix, Pre-delay, Size, Decay and Modulation, then Low Cut, High Cut, Low Decay,
    High Decay and Width, with Freeze, and Character: Modern, or a 1980s digital reverb
    (Vintage, Lo-Fi). See ReverbDsp.

    Stereo out, from a mono or stereo input. No latency. It has its own bypass, so its
    window can have a Bypass button; Curve's bypass drives the same parameter.
    Switching it fades over 15 ms, and switching back on starts with an empty tail, the
    input fading into it (see ReverbDsp).
*/
class ReverbNode : public juce::AudioPluginInstance
{
public:
    ReverbNode();
    ~ReverbNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Reverb"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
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
    InternalParameter& getMixParameter() noexcept         { return *mixParam; }
    InternalParameter& getPreDelayParameter() noexcept    { return *preDelayParam; }
    InternalParameter& getSizeParameter() noexcept        { return *sizeParam; }
    InternalParameter& getDecayParameter() noexcept       { return *decayParam; }
    InternalParameter& getModulationParameter() noexcept  { return *modulationParam; }
    InternalParameter& getLowCutParameter() noexcept      { return *lowCutParam; }
    InternalParameter& getHighCutParameter() noexcept     { return *highCutParam; }
    InternalParameter& getLowDecayParameter() noexcept    { return *lowDecayParam; }
    InternalParameter& getHighDecayParameter() noexcept   { return *highDecayParam; }
    InternalParameter& getWidthParameter() noexcept       { return *widthParam; }
    InternalParameter& getFreezeParameter() noexcept      { return *freezeParam; }
    InternalParameter& getCharacterParameter() noexcept   { return *characterParam; }

    /** Character's choices, as shown and saved: ReverbDsp::Character's order. */
    static constexpr std::array<const char*, 4> characterNames { "Modern", "Vintage", "Lo-Fi", "Plate" };
    InternalParameter& getBypassParam() noexcept          { return *bypassParam; }

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float low, float high, float defaultPercent);
    InternalParameter* addHertz (const juce::String& id, const juce::String& name, float low, float high, float centre, float defaultHz);
    void updateControls();
    void processReverb (juce::AudioBuffer<float>&, int start, int length);

    InternalParameter* mixParam = nullptr;
    InternalParameter* preDelayParam = nullptr;
    InternalParameter* sizeParam = nullptr;
    InternalParameter* decayParam = nullptr;
    InternalParameter* modulationParam = nullptr;
    InternalParameter* lowCutParam = nullptr;
    InternalParameter* highCutParam = nullptr;
    InternalParameter* lowDecayParam = nullptr;
    InternalParameter* highDecayParam = nullptr;
    InternalParameter* widthParam = nullptr;
    InternalParameter* freezeParam = nullptr;
    InternalParameter* characterParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    ReverbDsp::Reverb reverb;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverbNode)
};
