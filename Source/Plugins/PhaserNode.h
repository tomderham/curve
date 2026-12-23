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
#include "PhaserDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with three phasers, each modeled on the circuit of a classic 1970s
    phaser pedal:

    - JFET: four stages swept by JFETs. Speed, and Feedback (the later version's resistor).
    - Optical: ten stages, six swept by LED/LDR optocouplers. Speed, and Intensity 1-4.
    - OTA: four OTA stages. Rate, and Color (feedback around the whole chain).

    All have Drive, which sets how hard the circuit is driven (the output is compensated, so it
    doesn't change the level). Each channel has its own circuit, swept by one LFO. No latency.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and switching back on starts the model afresh.
*/
class PhaserNode : public juce::AudioPluginInstance,
                   public Curve::HasLiveView,
                   public Curve::HasEffectPresets
{
public:
    enum class Model { jfet = 0, optical = 1, ota = 2 };

    PhaserNode();
    ~PhaserNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Phaser"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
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
    InternalParameter& getModelParameter() noexcept        { return *modelParam; }
    InternalParameter& getJfetSpeedParameter() noexcept    { return *jfetSpeedParam; }
    InternalParameter& getFeedbackParameter() noexcept     { return *feedbackParam; }
    InternalParameter& getOpticalSpeedParameter() noexcept { return *opticalSpeedParam; }
    InternalParameter& getIntensityParameter() noexcept    { return *intensityParam; }
    InternalParameter& getOtaRateParameter() noexcept      { return *otaRateParam; }
    InternalParameter& getColorParameter() noexcept        { return *colorParam; }
    InternalParameter& getDriveParameter() noexcept        { return *driveParam; }
    InternalParameter& getBypassParam() noexcept           { return *bypassParam; }

    Model getModel() const noexcept { return (Model) juce::jlimit (0, 2, modelParam->getIndex()); }

    /** The swept stages' corner right now, in Hz, for the editor. */
    double getStageHz() const noexcept;

    /** For the editor's picture: the swept stages' corner (Hz) over the first `seconds` after the
        model starts at the controls as they are, at `points` times. The model's own sweep, run
        apart from the audio; call from the message thread. */
    std::vector<double> previewStageHz (double seconds, int points) const;

    /** The model's LFO as its controls set it, in Hz. */
    double sweepHz() const;

    /** The lowest and highest corners (Hz) a model's sweep reaches, for the picture's scale. */
    static juce::Range<double> stageRange (Model);

private:
    InternalParameter* addRate (const juce::String& id, const juce::String& name, float defaultPercent, std::function<double (double)> hz);
    void updateControls();
    PhaserDsp::JfetControls jfetControls() const;
    PhaserDsp::OpticalControls opticalControls() const;
    PhaserDsp::OtaControls otaControls() const;
    void resetModel (Model);
    /** A block, or part of one, on the model running. */
    void processRunning (juce::AudioBuffer<float>&, int numChannels);
    void processModel (Model, float* const* data, int numChannels, int numSamples);

    InternalParameter* modelParam = nullptr;
    InternalParameter* jfetSpeedParam = nullptr;
    InternalParameter* feedbackParam = nullptr;
    InternalParameter* opticalSpeedParam = nullptr;
    InternalParameter* intensityParam = nullptr;
    InternalParameter* otaRateParam = nullptr;
    InternalParameter* colorParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    PhaserDsp::Jfet jfet;
    PhaserDsp::Optical optical;
    PhaserDsp::Ota ota;
    Curve::LevelTrim trim;
    static constexpr float jfetTrim = 0.67f;     // -3.5 dB
    ModelSwitch modelSwitch;
    Model runningModel = Model::jfet;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass as it is
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Phaser", makeFactoryPresets(), { "bypass" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaserNode)
};
