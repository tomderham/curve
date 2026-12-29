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
#include "EffectPresets.h"
#include "VolumeDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor: a volume pedal, and an automatic volume swell (see VolumeDsp).

    Mode: Pedal or Swell. Curve: Linear, Audio or Steep, for both. Position (map an expression pedal to it) and Min Volume, the level at
    the heel; Rise, Sensitivity and Restart, for Swell. Position sets the level in both.

    Any number of channels, in as out, all at the same gain. No latency, except 10 ms in Swell with Every Note. It has its own bypass, so
    its window can have a footswitch; Curve's bypass drives the same parameter. Switching it glides
    the gain to unity over 15 ms. Bypassed there's no latency, so with Every Note it dips to silence
    for a moment as the delay comes or goes.
*/
class VolumeNode : public juce::AudioPluginInstance,
                   public Curve::HasLiveView,
                   public Curve::HasEffectPresets,
                   private juce::AudioProcessorParameter::Listener,
                   private juce::AsyncUpdater
{
public:
    VolumeNode();
    ~VolumeNode() override;

    static const juce::StringArray modeNames, curveNames, restartNames;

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
    InternalParameter& getModeParameter() noexcept         { return *modeParam; }
    InternalParameter& getCurveParameter() noexcept        { return *curveParam; }
    InternalParameter& getRestartParameter() noexcept      { return *restartParam; }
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

    // Mode, Restart and Bypass change the latency, which is set on the message thread
    void parameterValueChanged (int, float) override    { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override   {}
    void handleAsyncUpdate() override;
    std::atomic<double> currentSampleRate { 48000.0 };

    InternalParameter* modeParam = nullptr;
    InternalParameter* curveParam = nullptr;
    InternalParameter* restartParam = nullptr;
    InternalParameter* positionParam = nullptr;
    InternalParameter* minVolumeParam = nullptr;
    InternalParameter* riseParam = nullptr;
    InternalParameter* sensitivityParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    VolumeDsp::Volume volume;
    std::atomic<float> currentGain { 1.0f };
    bool prepared = false;

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, position as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Volume", makeFactoryPresets(), { "bypass", "position" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VolumeNode)
};
