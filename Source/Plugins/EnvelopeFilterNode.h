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
#include "EnvelopeFilterDsp.h"
#include "LevelTrim.h"
#include "ModelSwitch.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with envelope filters (auto-wahs) and a wah:

    - Optical: modeled on the circuit of a classic envelope filter pedal, an LED-lit
      light-dependent resistor tuning a resonant peak. Level and Range.
    - Synth: styled on a classic 1990s studio envelope filter: a follower or gate sweeping a
      self-oscillating 24 dB/oct low-pass, a VCA and an LFO. Its follower can hear the sidechain.
    - Trigger: styled on a classic 1990s triggered filter pedal: an attack/decay sweep fired by each
      note, through an optical high-pass, band-pass or low-pass.
    - Wah: modeled on the circuit of a classic inductor wah pedal.

    Source sets what moves the filter: the playing (Envelope), Position (Pedal, for an expression
    pedal through MIDI) or the LFO. Each channel has its own filter. No latency.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and switching back on, or to another model, starts
    the model afresh.
*/
class EnvelopeFilterNode : public juce::AudioPluginInstance,
                           public Curve::HasLiveView,
                           public Curve::HasEffectPresets
{
public:
    EnvelopeFilterNode();
    ~EnvelopeFilterNode() override;

    enum class Model { optical = 0, synth = 1, trigger = 2, wah = 3 };

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Envelope Filter"; }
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
    Model getModel() const noexcept { return (Model) juce::jlimit (0, 3, modelParam->getIndex()); }
    EnvelopeFilterDsp::Source getSource() const noexcept { return (EnvelopeFilterDsp::Source) juce::jlimit (0, 2, sourceParam->getIndex()); }

    /** A parameter by its ID, for the editor; every one exists. */
    InternalParameter& parameter (const juce::String& id) const;

    /** The filter's frequency now, in Hz, and whether the trigger or gate is open. */
    double getFilterHz() const noexcept { return shownHz.load(); }
    bool isTriggered() const noexcept   { return shownTrigger.load(); }

    /** For the editor's picture: the filter's frequency over the first seconds, the model as set
        playing two picked notes (see EnvelopeFilterDsp::previewFilterHz). Off the audio thread. */
    std::vector<double> previewFilterHz (double seconds, int points) const;

private:
    void updateControls();
    EnvelopeFilterDsp::SourceControls sourceControls() const;
    EnvelopeFilterDsp::OpticalControls opticalControls() const;
    EnvelopeFilterDsp::SynthControls synthControls() const;
    EnvelopeFilterDsp::TriggerControls triggerControls() const;
    EnvelopeFilterDsp::WahControls wahControls() const;
    void resetModel (Model model);
    float trimFor (Model model) const noexcept;
    /** A block, or part of one, on the model running. */
    void processRunning (juce::AudioBuffer<float>&, int numChannels);
    void processModel (Model model, float* const* data, int numChannels, int numSamples, const float* const* key, int keyChannels);
    InternalParameter* add (std::unique_ptr<InternalParameter> p);

    std::vector<InternalParameter*> parameters;
    InternalParameter* modelParam = nullptr;
    InternalParameter* sourceParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    /** Every other parameter, held for the audio thread. */
    struct Parameters
    {
        InternalParameter *position = nullptr, *opticalInput = nullptr, *opticalLevel = nullptr, *opticalRange = nullptr;
        InternalParameter *synthSensitivity = nullptr, *synthAttack = nullptr, *synthRelease = nullptr, *synthSweep = nullptr,
                          *synthCutoff = nullptr, *synthResonance = nullptr, *synthGate = nullptr, *synthVca = nullptr,
                          *synthKey = nullptr, *synthLinked = nullptr;
        InternalParameter *lfoRate = nullptr, *lfoWave = nullptr, *lfoDepth = nullptr, *synthLfoDepth = nullptr,
                          *lfoTarget = nullptr, *lfoInverted = nullptr;
        InternalParameter *triggerSensitivity = nullptr, *triggerAttack = nullptr, *triggerDecay = nullptr,
                          *triggerIntensity = nullptr, *triggerColor = nullptr, *triggerBlend = nullptr,
                          *triggerRange = nullptr, *triggerFilter = nullptr, *triggerMode = nullptr,
                          *triggerDirection = nullptr, *triggerSupply = nullptr;
        InternalParameter *wahSensitivity = nullptr, *wahAttack = nullptr, *wahRelease = nullptr;
    } params;

    EnvelopeFilterDsp::Optical optical;
    EnvelopeFilterDsp::Synth synth;
    EnvelopeFilterDsp::Trigger trigger;
    EnvelopeFilterDsp::Wah wah;
    Curve::LevelTrim trim;
    ModelSwitch modelSwitch;
    Model runningModel = Model::optical;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float*> partPointers;        // a piece of the buffer while fading, prepared ahead
    EnvelopeFilterDsp::RelaxedValue shownHz;
    std::atomic<bool> shownTrigger { false };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, position, synthKey as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Envelope Filter", makeFactoryPresets(), { "bypass", "position", "synthKey" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EnvelopeFilterNode)
};
