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
#include "LevelTrim.h"
#include "ModelSwitch.h"
#include "ModulationDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor for modulation effects, each modeled on the circuit of a
    classic BBD pedal:

    - Flanger: Manual, Depth, Rate and Resonance.
    - Chorus: Rate, Depth and Mode. Left gives the pedal's output A and right output B:
      Mode I is chorus and inverted chorus, Mode II wet and dry. Width, Curve's addition, blends
      right from output B (100%, the pedal) to output A (0%, as the pedal into one amp).
    - Analog Delay: Repeat Rate, Echo and Intensity, with the pedal's compander.
    - Vibrato: Rate, Depth and Rise Time (how long the depth takes to come up when switched on).
    - Bass Chorus: Rate, Depth and E.Level, with Low Filter, Curve's addition from a later pedal,
      which keeps the lows out of the chorus.

    All have Drive, which sets how hard the circuit is driven (the output is compensated, so
    it doesn't change the level), and Noise, the BBD's hiss from off to the pedal's level. Each channel has
    its own circuit, swept by one LFO. No latency.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and switching back on starts the model afresh, so the
    vibrato's Rise Time runs again.
*/
class ModulationNode : public juce::AudioPluginInstance,
                       public Curve::HasLiveView,
                       public Curve::HasEffectPresets
{
public:
    enum class Model { flanger = 0, chorus = 1, delay = 2, vibrato = 3, bassChorus = 4 };

    ModulationNode();
    ~ModulationNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "BBD Modulation"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return getModel() == Model::delay ? 30.0 : 2.0; }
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
    InternalParameter& getModelParameter() noexcept       { return *modelParam; }
    InternalParameter& getManualParameter() noexcept      { return *manualParam; }
    InternalParameter& getDepthParameter() noexcept       { return *depthParam; }
    InternalParameter& getRateParameter() noexcept        { return *rateParam; }
    InternalParameter& getResonanceParameter() noexcept   { return *resonanceParam; }
    InternalParameter& getChorusRateParameter() noexcept  { return *chorusRateParam; }
    InternalParameter& getChorusDepthParameter() noexcept { return *chorusDepthParam; }
    InternalParameter& getChorusModeParameter() noexcept  { return *chorusModeParam; }
    InternalParameter& getChorusWidthParameter() noexcept { return *chorusWidthParam; }
    InternalParameter& getRepeatRateParameter() noexcept  { return *repeatRateParam; }
    InternalParameter& getEchoParameter() noexcept        { return *echoParam; }
    InternalParameter& getIntensityParameter() noexcept   { return *intensityParam; }
    InternalParameter& getDriveParameter() noexcept       { return *driveParam; }
    InternalParameter& getNoiseParameter() noexcept       { return *noiseParam; }
    InternalParameter& getSmoothParameter() noexcept      { return *smoothParam; }
    InternalParameter& getVibratoRateParameter() noexcept { return *vibratoRateParam; }
    InternalParameter& getVibratoDepthParameter() noexcept { return *vibratoDepthParam; }
    InternalParameter& getRiseTimeParameter() noexcept    { return *riseTimeParam; }
    InternalParameter& getBassRateParameter() noexcept    { return *bassRateParam; }
    InternalParameter& getBassDepthParameter() noexcept   { return *bassDepthParam; }
    InternalParameter& getBassLevelParameter() noexcept   { return *bassLevelParam; }
    InternalParameter& getLowFilterParameter() noexcept   { return *lowFilterParam; }
    InternalParameter& getBypassParam() noexcept          { return *bypassParam; }

    Model getModel() const noexcept { return (Model) juce::jlimit (0, 4, modelParam->getIndex()); }

    /** For the editor's picture: the delay (s) over the first `seconds` after the model starts
        at the controls as they are, at `points` times. The model's own sweep, run apart from the
        audio; call from the message thread. */
    std::vector<double> previewDelays (double seconds, int points) const;

    /** The model's LFO as its Rate sets it, in Hz; 0 for Analog Delay, which has none. */
    double sweepHz() const;

    /** The shortest and longest delays (s) a model's controls reach, for the picture's scale. */
    static juce::Range<double> delayRange (Model);

    /** For the editor's picture of the Analog Delay: its echoes of a short burst, through the whole
        circuit at the controls as they are (see ModulationDsp::previewEchoes). */
    ModulationDsp::Echoes previewEchoes() const { return ModulationDsp::previewEchoes (delayControls()); }

    /** The BBD delay right now, in milliseconds, for the editor. */
    float getDelayMs() const noexcept { return delayMs.load (std::memory_order_relaxed); }

private:
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float defaultPercent);
    InternalParameter* addRate (const juce::String& id, const juce::String& name, float defaultPercent, double (*hz) (double));
    void updateControls();
    ModulationDsp::Controls flangerControls() const;
    ModulationDsp::ChorusControls chorusControls() const;
    ModulationDsp::DelayControls delayControls() const;
    ModulationDsp::VibratoControls vibratoControls() const;
    ModulationDsp::BassChorusControls bassChorusControls() const;
    void resetModel (Model);
    /** A block, or part of one, on the model running. */
    void processRunning (juce::AudioBuffer<float>&, int numChannels);
    void processModel (Model, float* const* data, int numChannels, int numSamples);
    double delaySeconds (Model) const noexcept;
    double noiseGain() const;

    InternalParameter* modelParam = nullptr;
    InternalParameter* manualParam = nullptr;
    InternalParameter* depthParam = nullptr;
    InternalParameter* rateParam = nullptr;
    InternalParameter* resonanceParam = nullptr;
    InternalParameter* chorusRateParam = nullptr;
    InternalParameter* chorusDepthParam = nullptr;
    InternalParameter* chorusModeParam = nullptr;
    InternalParameter* chorusWidthParam = nullptr;
    InternalParameter* repeatRateParam = nullptr;
    InternalParameter* echoParam = nullptr;
    InternalParameter* intensityParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* noiseParam = nullptr;
    InternalParameter* smoothParam = nullptr;
    InternalParameter* vibratoRateParam = nullptr;
    InternalParameter* vibratoDepthParam = nullptr;
    InternalParameter* riseTimeParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* bassRateParam = nullptr;
    InternalParameter* bassDepthParam = nullptr;
    InternalParameter* bassLevelParam = nullptr;
    InternalParameter* lowFilterParam = nullptr;

    ModulationDsp::Flanger flanger;
    ModulationDsp::Chorus chorus;
    ModulationDsp::AnalogDelay delay;
    ModulationDsp::Vibrato vibrato;
    ModulationDsp::BassChorus bassChorus;
    Curve::LevelTrim trim;
    ModelSwitch modelSwitch;
    Model runningModel = Model::flanger;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::atomic<float> delayMs { 0.0f };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass as it is
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "BBD Modulation", makeFactoryPresets(), { "bypass" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulationNode)
};
