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
#include "RotaryDsp.h"
#include "SingleInput.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with a rotating-speaker cabinet and its amp (see RotaryDsp), in two
    models: Horn & Drum, an organ's, and Drum, a guitarist's.

    Drive, Slow and Fast (the two speeds, trimmed), Acceleration, Balance, and the microphones'
    Distance and Width. Drum's Speaker leaves out its amp and speaker when it's off, for use with a
    cabinet's impulse response. Speed, slow or fast, and Brake are played, so they have footswitches of their
    own; Speed is saved with presets, and Brake isn't. Mono or stereo in, stereo out; the cabinet has
    one amp, so it hears the average of the two sides. No latency.

    It has its own bypass, so its window can have a footswitch; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and the rotors keep turning.
*/
class RotaryNode : public juce::AudioPluginInstance,
                   public Curve::HasLiveView,
                   public Curve::HasEffectPresets,
                   public Curve::HasSingleInput
{
public:
    RotaryNode();
    ~RotaryNode() override;

    static constexpr std::array<const char*, 2> modelNames { "Horn & Drum", "Drum" };

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Rotary"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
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
    InternalParameter& getModelParameter() noexcept         { return *modelParam; }
    InternalParameter& getSpeedParameter() noexcept         { return *speedParam; }
    InternalParameter& getBrakeParameter() noexcept         { return *brakeParam; }
    InternalParameter& getDriveParameter() noexcept         { return *driveParam; }
    InternalParameter& getSlowParameter() noexcept          { return *slowParam; }
    InternalParameter& getFastParameter() noexcept          { return *fastParam; }
    InternalParameter& getAccelerationParameter() noexcept  { return *accelerationParam; }
    InternalParameter& getBalanceParameter() noexcept       { return *balanceParam; }
    InternalParameter& getDistanceParameter() noexcept      { return *distanceParam; }
    InternalParameter& getWidthParameter() noexcept         { return *widthParam; }
    InternalParameter& getSpeakerParameter() noexcept       { return *speakerParam; }
    InternalParameter& getBypassParam() noexcept            { return *bypassParam; }

    bool isDrumOnly() const noexcept    { return modelParam->getIndex() == RotaryDsp::drumOnly; }

    /** Whether the amp plays, so Drive does something: not with Drum's speaker off. */
    bool hasAmp() const noexcept        { return ! isDrumOnly() || speakerParam->isOn(); }

    /** The rotors' speeds now, in rpm, for the editor. Any thread. */
    float getHornRpm() const noexcept   { return hornRpm.load (std::memory_order_relaxed); }
    float getDrumRpm() const noexcept   { return drumRpm.load (std::memory_order_relaxed); }

    RotaryDsp::Controls getControls() const noexcept;

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);

    InternalParameter* modelParam = nullptr;
    InternalParameter* speedParam = nullptr;
    InternalParameter* brakeParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* slowParam = nullptr;
    InternalParameter* fastParam = nullptr;
    InternalParameter* accelerationParam = nullptr;
    InternalParameter* balanceParam = nullptr;
    InternalParameter* distanceParam = nullptr;
    InternalParameter* widthParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* speakerParam = nullptr;

    void showSpeeds() noexcept;

    RotaryDsp::Rotary rotary;
    bool prepared = false;
    std::atomic<float> hornRpm { 0.0f }, drumRpm { 0.0f };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass and the brake as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Rotary", makeFactoryPresets(), { "bypass", "brake" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RotaryNode)
};
