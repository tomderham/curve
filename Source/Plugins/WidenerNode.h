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
#include "WidenerDsp.h"

//==============================================================================
/**
    An internal AudioProcessor that makes or widens stereo, with three models (see WidenerDsp):

    - Double: another take of the part, as if it had been played or sung again: Source (Guitar or
      Vocal), Layout (Side or Center), Tightness, Level, Mono Fold and Bass Mono.
    - Spread: stereo from a mono sound, which sums back to exactly the dry sound in mono: Amount
      and Bass Mono.
    - Width: stereo width for a stereo input, 0 to 200%, with a correlation guard and Bass Mono.

    Stereo out, from a mono or stereo input. No latency. Switching model crossfades over 20 ms. It
    has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms.
*/
class WidenerNode : public juce::AudioPluginInstance
{
public:
    WidenerNode();
    ~WidenerNode() override;

    enum Model { doubleModel = 0, spreadModel = 1, widthModel = 2 };
    static const juce::StringArray modelNames, sourceNames, layoutNames;

    /** Bass Mono at the bottom of its knob is Off. */
    static constexpr float bassMonoOffHz = 20.0f;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Widener"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.06; }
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
    InternalParameter& getModelParameter() noexcept          { return *modelParam; }
    InternalParameter& getSourceParameter() noexcept         { return *sourceParam; }
    InternalParameter& getLayoutParameter() noexcept         { return *layoutParam; }
    InternalParameter& getTightnessParameter() noexcept      { return *tightnessParam; }
    InternalParameter& getLevelParameter() noexcept          { return *levelParam; }
    InternalParameter& getMonoFoldParameter() noexcept       { return *monoFoldParam; }
    InternalParameter& getDoubleBassMonoParameter() noexcept { return *doubleBassMonoParam; }
    InternalParameter& getAmountParameter() noexcept         { return *amountParam; }
    InternalParameter& getSpreadBassMonoParameter() noexcept { return *spreadBassMonoParam; }
    InternalParameter& getWidthParameter() noexcept          { return *widthParam; }
    InternalParameter& getGuardParameter() noexcept          { return *guardParam; }
    InternalParameter& getWidthBassMonoParameter() noexcept  { return *widthBassMonoParam; }
    InternalParameter& getBypassParam() noexcept             { return *bypassParam; }

    /** Whether the input is mono (set with Configure Audio I/O): Width has nothing to widen then. */
    bool hasMonoInput() const    { return getTotalNumInputChannels() == 1; }

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float maxPercent, float defaultPercent);
    InternalParameter* addBassMono (const juce::String& id, float defaultHz);
    void updateControls();
    void processModel (int model, float* left, float* right, bool monoInput, int length) noexcept;
    void processEffect (juce::AudioBuffer<float>& buffer, int start, int length, bool monoInput);
    static double bassMonoHz (const InternalParameter& p) noexcept;

    InternalParameter* modelParam = nullptr;
    InternalParameter* sourceParam = nullptr;
    InternalParameter* layoutParam = nullptr;
    InternalParameter* tightnessParam = nullptr;
    InternalParameter* levelParam = nullptr;
    InternalParameter* monoFoldParam = nullptr;
    InternalParameter* doubleBassMonoParam = nullptr;
    InternalParameter* amountParam = nullptr;
    InternalParameter* spreadBassMonoParam = nullptr;
    InternalParameter* widthParam = nullptr;
    InternalParameter* guardParam = nullptr;
    InternalParameter* widthBassMonoParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    WidenerDsp::Double doubler;
    WidenerDsp::Spread spread;
    WidenerDsp::Width width;
    double currentSampleRate = 48000.0;
    int activeModel = doubleModel, fadingModel = -1;
    float modelFade = 1.0f;                  // 0 to 1, from fadingModel to activeModel
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer, modelBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WidenerNode)
};
