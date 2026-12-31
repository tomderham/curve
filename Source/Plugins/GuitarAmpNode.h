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
#include "HighGainDsp.h"
#include "British80Dsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with five guitar amps, their whole circuits solved: British 100, a lead
    head (see AmpDsp), two combos (see ComboDsp), British 30 and American 85, American 100, a high
    gain amp with four modes (see HighGainDsp.h), and British 80, a 1970s head (see British80Dsp.h).

    Each has its own channels: which jacks the guitar is in, on British 100 and 30 also either one with
    a cable on to the other. The knobs that the amps share are one parameter: Bright and Normal, and the
    tone controls. Circuit, Attenuator and Sensitivity are British 100's. Input Level, Output and Oversampling are
    Curve's own. It's mono, like the amps: a stereo input is averaged, and a stereo output has the same on
    both sides. There's no cabinet. AmpDsp::latencySamples of latency, which it reports; Bypass keeps the
    same delay, and fades over 15 ms.

    A model, a channel or a switch changes in a short dip (see ModelSwitch); only the amp chosen runs.
*/
class GuitarAmpNode : public juce::AudioPluginInstance,
                      public Curve::HasWindowViews,
                      public Curve::HasEffectPresets
{
public:
    GuitarAmpNode();
    ~GuitarAmpNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Guitar Amp"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return getModel() == american85 || getModel() == american100 ? 3.5 : 0.2; }   // the reverb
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

    enum Model { british100, british30, american85, american100, british80 };
    int getModel() const noexcept { return modelParam->getIndex(); }

    /** British 100's and 30's channels, as chosen: only 30 has vibTrem. bridged is both, with a cable from the
        one that Plug Into names on to the other. */
    enum Channel { bright, normal, bridged, vibTrem };

    AmpDsp::Controls getControls() const noexcept;
    ComboDsp::British30Controls getBritish30Controls() const noexcept;
    ComboDsp::American85Controls getAmerican85Controls() const noexcept;
    ComboDsp::American100Controls getAmerican100Controls() const noexcept;
    ComboDsp::British80Controls getBritish80Controls() const noexcept;

private:
    /** What changes in a dip: the model, and its channel and switches. */
    struct Switches
    {
        int model = british100, channel = 0, sensitivity = 0, attenuator = 0, effect = 0, lowCut = 0;
        bool sixties = false, bypassCap = true, tubeRectifier = false, fine = true;
        bool operator== (const Switches& o) const noexcept
        {
            return model == o.model && sixties == o.sixties && channel == o.channel && sensitivity == o.sensitivity && attenuator == o.attenuator && effect == o.effect && lowCut == o.lowCut && bypassCap == o.bypassCap && tubeRectifier == o.tubeRectifier && fine == o.fine;
        }
    };
    Switches getSwitches() const noexcept;
    int getJacks() const noexcept;                   // an AmpDsp::Jacks
    int getChannel30() const noexcept;               // a British30Controls channel
    void setAmpControls() noexcept;                  // with the switches as they're played
    void switchTo (const Switches&) noexcept;
    void runAmp (float* data, int numSamples) noexcept;

    InternalParameter* add (std::unique_ptr<InternalParameter>);

    std::vector<InternalParameter*> all;
    InternalParameter* jacksParam = nullptr;
    InternalParameter* sensitivityParam = nullptr;
    InternalParameter* volume1Param = nullptr;
    InternalParameter* volume2Param = nullptr;
    InternalParameter* bassParam = nullptr;
    InternalParameter* middleParam = nullptr;
    InternalParameter* trebleParam = nullptr;
    InternalParameter* presenceParam = nullptr;
    InternalParameter* inputParam = nullptr;
    InternalParameter* attenuatorParam = nullptr;
    InternalParameter* outputParam = nullptr;
    InternalParameter* oversamplingParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* modelParam = nullptr;
    // British 30's
    InternalParameter* channel30Param = nullptr;
    InternalParameter* vibTremVolumeParam = nullptr;
    InternalParameter* vibTremParam = nullptr;
    InternalParameter* vibTremSpeedParam = nullptr;
    InternalParameter* cutParam = nullptr;
    // American 85's
    InternalParameter* channel85Param = nullptr;
    InternalParameter* volumeParam = nullptr;
    InternalParameter* brightParam = nullptr;
    InternalParameter* reverbParam = nullptr;
    InternalParameter* tremoloParam = nullptr;
    InternalParameter* speedParam = nullptr;
    InternalParameter* intensityParam = nullptr;
    InternalParameter* vibTremDepthParam = nullptr;
    InternalParameter* bypassCapParam = nullptr;
    InternalParameter* plugIntoParam = nullptr;      // British 100's and 30's, when bridged
    // American 100's
    InternalParameter* mode100Param = nullptr;
    InternalParameter* gainParam = nullptr;
    InternalParameter* masterParam = nullptr;
    InternalParameter* rectifierParam = nullptr;
    InternalParameter* circuitParam = nullptr;       // British 100's
    // British 80's
    InternalParameter* circuit80Param = nullptr;
    InternalParameter* lowCutParam = nullptr;
    InternalParameter* boostParam = nullptr;
    InternalParameter* master80Param = nullptr;

    AmpDsp::Amp amp;
    ComboDsp::Combo<ComboDsp::British30> british;
    ComboDsp::Combo<ComboDsp::American85> american;
    ComboDsp::Combo<ComboDsp::American100> highGain;
    ComboDsp::Combo<ComboDsp::British80> seventies;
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
    // guitar's level and the oversampling as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Guitar Amp", makeFactoryPresets(), { "bypass", "input", "oversampling" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarAmpNode)
};
