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
#include "EffectPresets.h"
#include "SingleInput.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor for an everyday algorithmic reverb, tuned for synths:
    Mix, Pre-delay, Size, Decay and Modulation, then Low Cut, High Cut, Low Decay,
    High Decay and Width, with Freeze, and Character: Modern, a 1980s digital reverb
    (Vintage, Lo-Fi), a studio plate (Plate), an ambient wash (Cloud) or a guitar amp's springs
    (Spring, with Dwell). Shimmer (Off, Input, Regen, Both, with Amount,
    Interval and Interval 2) and Bloom (its time, and Bloom Feedback) work with every Character, as
    does Duck, which turns the reverb down while you play.
    See ReverbDsp.

    Stereo out, from a mono or stereo input. No latency. It has its own bypass, so its
    window can have a Bypass button; Curve's bypass drives the same parameter.
    Switching it fades over 15 ms, and switching back on starts with an empty tail, the
    input fading into it (see ReverbDsp).
*/
class ReverbNode : public juce::AudioPluginInstance,
                   public Curve::HasLiveView,
                   public Curve::HasEffectPresets,
                   public Curve::HasSingleInput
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
    // The factory presets
    int getNumPrograms() override { return presets.getNumFactory(); }
    int getCurrentProgram() override { return presets.getCurrentFactory(); }
    void setCurrentProgram (int index) override { presets.loadFactory (index); }
    const juce::String getProgramName (int index) override { return presets.getFactoryName (index); }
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
    InternalParameter& getShimmerParameter() noexcept     { return *shimmerParam; }
    InternalParameter& getShimmerAmountParameter() noexcept { return *shimmerAmountParam; }
    InternalParameter& getIntervalParameter() noexcept    { return *intervalParam; }
    InternalParameter& getInterval2Parameter() noexcept   { return *interval2Param; }
    InternalParameter& getBloomParameter() noexcept       { return *bloomParam; }
    InternalParameter& getBloomFeedbackParameter() noexcept { return *bloomFeedbackParam; }
    InternalParameter& getDuckParameter() noexcept        { return *duckParam; }
    InternalParameter& getDwellParameter() noexcept       { return *dwellParam; }

    /** Character's choices, as shown and saved: ReverbDsp::Character's order. */
    static constexpr std::array<const char*, 6> characterNames { "Modern", "Vintage", "Lo-Fi", "Plate", "Cloud", "Spring" };

    /** Shimmer's modes, as shown and saved: ReverbDsp::ShimmerMode's order. */
    static constexpr std::array<const char*, 4> shimmerNames { "Off", "Input", "Regen", "Both" };

    /** The intervals' names, in ReverbDsp::shimmerIntervals' order. */
    static constexpr std::array<const char*, 7> intervalNames { "Octave Down", "Fourth Down", "Fourth Up", "Fifth Up",
                                                                "Octave Up", "Octave and Fifth", "Two Octaves" };

    /** Bloom's lowest setting, shown as Off; above it, the time to the tail's peak. */
    static constexpr float bloomOff = 0.15f;
    InternalParameter& getBypassParam() noexcept          { return *bypassParam; }

    Curve::EffectPresets& getEffectPresets() override     { return presets; }

    /** For the editor's picture: the reverb alone after a short burst, as set (see
        ReverbDsp::previewTail). Off the audio thread. */
    ReverbDsp::Tail previewTail (int points) const;

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float low, float high, float defaultPercent);
    InternalParameter* addHertz (const juce::String& id, const juce::String& name, float low, float high, float centre, float defaultHz);
    void updateControls();
    ReverbDsp::Controls makeControls() const;
    double bloomSeconds() const;     // 0 when off
    static int intervalSemitones (int index)    { return ReverbDsp::shimmerIntervals[(size_t) juce::jlimit (0, 6, index)]; }
    static int intervalIndex (int semitones, int fallback);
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
    InternalParameter* shimmerParam = nullptr;
    InternalParameter* shimmerAmountParam = nullptr;
    InternalParameter* intervalParam = nullptr;
    InternalParameter* interval2Param = nullptr;
    InternalParameter* bloomParam = nullptr;
    InternalParameter* bloomFeedbackParam = nullptr;
    InternalParameter* duckParam = nullptr;
    InternalParameter* dwellParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    // Loading one leaves Bypass and Freeze as they are
    Curve::EffectPresets presets;

    ReverbDsp::Reverb reverb;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverbNode)
};
