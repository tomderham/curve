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
#include "VolumeDsp.h"

//==============================================================================
/**
    An internal AudioProcessor: a volume pedal, and an automatic volume swell (see VolumeDsp).

    Mode: Pedal or Swell. Position (map an expression pedal to it) and Min Volume, the level at
    the heel; Rise and Sensitivity, for Swell. Position sets the level in both.

    Any number of channels, in as out, all at the same gain. No latency. It has its own bypass, so
    its window can have a footswitch; Curve's bypass drives the same parameter. Switching it glides
    the gain to unity over 15 ms.
*/
class VolumeNode : public juce::AudioPluginInstance
{
public:
    VolumeNode();
    ~VolumeNode() override;

    static const juce::StringArray modeNames;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Volume"; }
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
    InternalParameter& getModeParameter() noexcept         { return *modeParam; }
    InternalParameter& getPositionParameter() noexcept     { return *positionParam; }
    InternalParameter& getMinVolumeParameter() noexcept    { return *minVolumeParam; }
    InternalParameter& getRiseParameter() noexcept         { return *riseParam; }
    InternalParameter& getSensitivityParameter() noexcept  { return *sensitivityParam; }
    InternalParameter& getBypassParam() noexcept           { return *bypassParam; }

    /** The gain now, for the window's meter. */
    float getCurrentGain() const noexcept    { return currentGain.load (std::memory_order_relaxed); }

    VolumeDsp::Controls getControls() const noexcept;

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);

    InternalParameter* modeParam = nullptr;
    InternalParameter* positionParam = nullptr;
    InternalParameter* minVolumeParam = nullptr;
    InternalParameter* riseParam = nullptr;
    InternalParameter* sensitivityParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    VolumeDsp::Volume volume;
    std::atomic<float> currentGain { 1.0f };
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VolumeNode)
};
