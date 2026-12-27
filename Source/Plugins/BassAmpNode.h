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
#include "ModelSwitch.h"
#include "AmpDsp.h"
#include "ComboDsp.h"
#include "BassAmpDsp.h"
#include "SolidStateBassDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with two bass amps, their whole circuits solved: Tube 300, an all-tube head
    (see BassAmpDsp.h), and Solid-State 400, a head with an electronic crossover and two power amps (see
    SolidStateBassDsp.h).

    Bass and Treble are one parameter for both. Input Level, Output and Oversampling are Curve's own.
    It's mono, like the amps: a stereo input is averaged, and a stereo output has the same on both sides.
    There's no cabinet. AmpDsp::latencySamples of latency, which it reports; Bypass keeps the same delay,
    and fades over 15 ms.

    The model or a switch changes in a short dip (see ModelSwitch); only the amp chosen runs.
*/
class BassAmpNode : public juce::AudioPluginInstance,
                    public Curve::HasWindowViews,
                    public Curve::HasEffectPresets
{
public:
    BassAmpNode();
    ~BassAmpNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Bass Amp"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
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
    /** A parameter by its ID, which has to be one of its own. */
    InternalParameter& getParameterFor (const juce::String& id) const;
    InternalParameter& getBypassParam() noexcept { return *bypassParam; }

    enum Model { tube300, solidState400 };
    int getModel() const noexcept { return modelParam->getIndex(); }

    ComboDsp::American300Controls getTubeControls() const noexcept;
    ComboDsp::SolidState400Controls getSolidStateControls() const noexcept;

private:
    /** What changes in a dip: the model, the oversampling and each switch. */
    struct Switches
    {
        int model = tube300, frequency = 2, jack = 0;
        bool fine = false, pad = false;
        bool ultraLow = false, ultraHigh = false, clamp = true;
        bool lowCut = false, contour = false, highBoost = false, biAmp = false;
        bool operator== (const Switches& o) const noexcept
        {
            return model == o.model && frequency == o.frequency && fine == o.fine && pad == o.pad && jack == o.jack && ultraLow == o.ultraLow && ultraHigh == o.ultraHigh
                && clamp == o.clamp && lowCut == o.lowCut && contour == o.contour && highBoost == o.highBoost && biAmp == o.biAmp;
        }
    };
    Switches getSwitches() const noexcept;           // only the model's own, the others at their defaults
    void setAmpControls() noexcept;                  // with the switches as they're played
    void switchTo (const Switches&) noexcept;
    void runAmp (float* data, int numSamples) noexcept;

    InternalParameter* add (std::unique_ptr<InternalParameter>);

    std::vector<InternalParameter*> all;
    InternalParameter* modelParam = nullptr;
    InternalParameter* bassParam = nullptr;
    InternalParameter* trebleParam = nullptr;
    InternalParameter* padParam = nullptr;
    InternalParameter* jackParam = nullptr;
    // Tube 300's
    InternalParameter* gainParam = nullptr;
    InternalParameter* middleParam = nullptr;
    InternalParameter* frequencyParam = nullptr;
    InternalParameter* masterParam = nullptr;
    InternalParameter* ultraLowParam = nullptr;
    InternalParameter* ultraHighParam = nullptr;
    InternalParameter* clampParam = nullptr;
    // Solid-State 400's
    InternalParameter* volumeParam = nullptr;
    InternalParameter* highMidParam = nullptr;
    InternalParameter* lowMidParam = nullptr;
    InternalParameter* boostParam = nullptr;
    InternalParameter* boostOnParam = nullptr;
    InternalParameter* lowCutParam = nullptr;
    InternalParameter* contourParam = nullptr;
    InternalParameter* highBoostParam = nullptr;
    InternalParameter* biAmpParam = nullptr;
    InternalParameter* crossoverParam = nullptr;
    InternalParameter* lowMasterParam = nullptr;
    InternalParameter* highMasterParam = nullptr;
    // Curve's own
    InternalParameter* inputParam = nullptr;
    InternalParameter* outputParam = nullptr;
    InternalParameter* oversamplingParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    ComboDsp::Combo<ComboDsp::American300> tube;
    ComboDsp::Combo<ComboDsp::SolidState400> solidState;
    ModelSwitch fade;                // around a change of the switches
    Switches running;                // as they're played
    juce::AudioBuffer<float> wet;
    // The dry signal, as late as the amp's
    static constexpr int numDry = 2;
    std::array<std::array<float, AmpDsp::latencySamples>, numDry> dry {};
    int dryPosition = 0;
    float dryMix = 0.0f, dryStep = 0.001f;   // 1 when bypassed
    bool prepared = false;

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves the bypass, the
    // bass's level and the oversampling as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Bass Amp", makeFactoryPresets(), { "bypass", "input", "oversampling" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassAmpNode)
};
