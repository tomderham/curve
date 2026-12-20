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
#include "TapeEchoDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with a 1970s tape echo modeled on its circuit: a loop of tape past
    one record head and three playback heads, the record and playback amps, the Intensity
    feedback and the tone stage (see TapeEchoDsp.h).

    The hardware's controls (Input, Mode, Repeat Rate, Intensity, Echo, Bass, Treble), and Curve's:
    Tape Wear, Darkening (how much of the tape's losses is in the loop), Mix, Noise, Long (the
    motor at half speed, as later digital versions have), and Sync, which puts head 2 on a note
    division of the host's tempo, heads 1 and 3 at half and one and a half of it (the motor
    glides to it). Each channel has its own tape, driven by one transport. No latency.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms; switching back on starts with blank tape.
*/
class TapeEchoNode : public juce::AudioPluginInstance,
                     public Curve::HasLiveView,
                     public Curve::HasEffectPresets
{
public:
    /** Sync's note value to begin with: a quarter (head 1 on the eighth). */
    static constexpr int defaultDivision = 3;

    TapeEchoNode();
    ~TapeEchoNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Tape Echo"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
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
    InternalParameter& getInputParameter() noexcept      { return *inputParam; }
    InternalParameter& getModeParameter() noexcept       { return *modeParam; }
    InternalParameter& getRepeatRateParameter() noexcept { return *repeatRateParam; }
    InternalParameter& getIntensityParameter() noexcept  { return *intensityParam; }
    InternalParameter& getEchoParameter() noexcept       { return *echoParam; }
    InternalParameter& getBassParameter() noexcept       { return *bassParam; }
    InternalParameter& getTrebleParameter() noexcept     { return *trebleParam; }
    InternalParameter& getWearParameter() noexcept       { return *wearParam; }
    InternalParameter& getDarkeningParameter() noexcept  { return *darkeningParam; }
    InternalParameter& getMixParameter() noexcept        { return *mixParam; }
    InternalParameter& getNoiseParameter() noexcept      { return *noiseParam; }
    InternalParameter& getSyncParameter() noexcept       { return *syncParam; }
    InternalParameter& getLongParameter() noexcept       { return *longParam; }
    InternalParameter& getDivisionParameter() noexcept   { return *divisionParam; }
    InternalParameter& getBypassParam() noexcept         { return *bypassParam; }

    /** The shortest selected head's delay now (ms, 0 before it's prepared), whether Sync's
        division is out of its range, and the peak lamp. */
    double getDelayMs() const noexcept   { return engine.currentDelayMs(); }
    bool isSyncHeld() const noexcept     { return syncHeld.load(); }
    bool isPeakLit() const noexcept      { return engine.peakLamp(); }

private:
    void updateControls (double bpm);

    /** How much longer Long makes Repeat Rate's delays: 1, or 2 with it on. */
    double longFactor() const noexcept { return longParam != nullptr && longParam->isOn() ? TapeEchoDsp::longFactor : 1.0; }

    InternalParameter* inputParam = nullptr;
    InternalParameter* modeParam = nullptr;
    InternalParameter* repeatRateParam = nullptr;
    InternalParameter* intensityParam = nullptr;
    InternalParameter* echoParam = nullptr;
    InternalParameter* bassParam = nullptr;
    InternalParameter* trebleParam = nullptr;
    InternalParameter* wearParam = nullptr;
    InternalParameter* darkeningParam = nullptr;
    InternalParameter* mixParam = nullptr;
    InternalParameter* noiseParam = nullptr;
    InternalParameter* syncParam = nullptr;
    InternalParameter* longParam = nullptr;
    InternalParameter* divisionParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    TapeEchoDsp::TapeEcho engine;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float*> partPointers;        // a piece of the buffer while fading, prepared ahead
    std::atomic<bool> syncHeld { false };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass as it is
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Tape Echo", makeFactoryPresets(), { "bypass" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeEchoNode)
};
