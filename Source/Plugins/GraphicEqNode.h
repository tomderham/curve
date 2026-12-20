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
#include "GraphicEqDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with a seven-band graphic EQ pedal's circuit (see GraphicEqDsp),
    in two voicings:

    - Guitar: 100 Hz to 6.4 kHz, a classic guitar EQ pedal's circuit.
    - Bass: 62 Hz to 4 kHz, its bass version's.

    Each voicing has its own seven sliders, -15 to +15 dB as marked on the panel, and its own
    Level, -15 to +15 as marked (14.9 dB at the ends), so switching between them keeps both settings. Switching crossfades over
    20 ms. Each channel has its own circuit; any number of channels, in as out. No latency.

    It has its own bypass, so its window can have a footswitch; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms.
*/
class GraphicEqNode : public juce::AudioPluginInstance,
                      public Curve::HasLiveView,
                      public Curve::HasEffectPresets
{
public:
    GraphicEqNode();
    ~GraphicEqNode() override;

    using Voicing = GraphicEqDsp::Voicing;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Graphic EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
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
    Voicing getVoicing() const noexcept { return modelParam->getIndex() == 1 ? Voicing::bass : Voicing::guitar; }

    InternalParameter& getModelParameter() noexcept                   { return *modelParam; }
    InternalParameter& getBandParameter (Voicing v, int band) noexcept
    {
        return *bandParams[v == Voicing::bass ? 1 : 0][(size_t) juce::jlimit (0, GraphicEqDsp::numBands - 1, band)];
    }
    InternalParameter& getLevelParameter (Voicing v) noexcept          { return *levelParams[v == Voicing::bass ? 1 : 0]; }
    InternalParameter& getBypassParam() noexcept                       { return *bypassParam; }

    /** The controls as set now, for the voicing shown: what the window draws. */
    GraphicEqDsp::Controls getControls (Voicing voicing) const noexcept;

    /** The sample rate it was prepared at (48 kHz before), for drawing the response it plays. */
    double getPreparedSampleRate() const noexcept { return preparedRate.load(); }

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);

    InternalParameter* modelParam = nullptr;
    std::array<std::array<InternalParameter*, GraphicEqDsp::numBands>, 2> bandParams {};
    std::array<InternalParameter*, 2> levelParams {};
    InternalParameter* bypassParam = nullptr;

    GraphicEqDsp::Equalizer equalizer;
    std::atomic<double> preparedRate { 48000.0 };
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float*> partPointers;        // a piece of the buffer while fading, prepared ahead

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass as it is
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Graphic EQ", makeFactoryPresets(), { "bypass" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GraphicEqNode)
};
