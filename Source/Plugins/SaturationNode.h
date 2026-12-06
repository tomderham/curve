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
#include "SaturationDsp.h"

//==============================================================================
/**
    An internal AudioProcessor with three saturation models, each following an established
    open-source design (see docs/saturation-design.md):

    - Tape: magnetic hysteresis, after Jatin Chowdhury's tape model. Saturation, Bias, Speed.
    - Transformer: a core that saturates on the lows first. Core Size.
    - Tube: after Airwindows Tube2. Character.

    All have Drive, which sets how hard the model is driven; the level is matched, so a signal at
    -12 dBFS stays at the same level. Each channel has its own state. The models run
    oversampled, so the node reports SaturationDsp::latencySamples of latency, whatever the model.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and the dry signal is delayed by the latency, so
    bypassing doesn't shift the timing. Switching back on starts the model afresh.
*/
class SaturationNode : public juce::AudioPluginInstance
{
public:
    enum class Model { tape = 0, transformer = 1, tube = 2 };

    SaturationNode();
    ~SaturationNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Saturation"; }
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
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    InternalParameter& getModelParameter() noexcept      { return *modelParam; }
    InternalParameter& getSaturationParameter() noexcept { return *saturationParam; }
    InternalParameter& getBiasParameter() noexcept       { return *biasParam; }
    InternalParameter& getSpeedParameter() noexcept      { return *speedParam; }
    InternalParameter& getCoreSizeParameter() noexcept   { return *coreSizeParam; }
    InternalParameter& getCharacterParameter() noexcept  { return *characterParam; }
    InternalParameter& getDriveParameter() noexcept      { return *driveParam; }
    InternalParameter& getBypassParam() noexcept         { return *bypassParam; }

    Model getModel() const noexcept { return (Model) juce::jlimit (0, 2, modelParam->getIndex()); }

private:
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float defaultPercent);
    void updateControls();
    void resetModel (Model);
    void processModel (Model, float* const* data, int numChannels, int numSamples);
    void delayDry (int channels, int numSamples);

    InternalParameter* modelParam = nullptr;
    InternalParameter* saturationParam = nullptr;
    InternalParameter* biasParam = nullptr;
    InternalParameter* speedParam = nullptr;
    InternalParameter* coreSizeParam = nullptr;
    InternalParameter* characterParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    SaturationDsp::Tape tape;
    SaturationDsp::Transformer transformer;
    SaturationDsp::Tube tube;
    Model runningModel = Model::tape;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the (delayed) input through
    juce::AudioBuffer<float> dryBuffer;
    std::vector<std::array<float, SaturationDsp::latencySamples>> dryDelay;   // per channel, a ring
    int dryDelayPosition = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SaturationNode)
};
