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
#include "ExciterDsp.h"

//==============================================================================
/**
    An internal AudioProcessor with a harmonic exciter (see ExciterDsp): the band above Tune, driven
    into a shaper for its harmonics, mixed back under the dry signal.

    Tune, Drive, Harmonics (odd to even) and Mix, and Solo, which plays only what's added. Each
    channel has its own state; any number of channels, in as out. ExciterDsp::latencySamples of
    latency, which it reports; Bypass keeps the same delay, so the timing doesn't shift.

    It has its own bypass, so its window can have a footswitch; Curve's bypass drives the same
    parameter. Switching it fades what's added over 15 ms.
*/
class ExciterNode : public juce::AudioPluginInstance
{
public:
    ExciterNode();
    ~ExciterNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Exciter"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.01; }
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
    InternalParameter& getTuneParameter() noexcept      { return *tuneParam; }
    InternalParameter& getDriveParameter() noexcept     { return *driveParam; }
    InternalParameter& getHarmonicsParameter() noexcept { return *harmonicsParam; }
    InternalParameter& getMixParameter() noexcept       { return *mixParam; }
    InternalParameter& getSoloParameter() noexcept      { return *soloParam; }
    InternalParameter& getBypassParam() noexcept        { return *bypassParam; }

    ExciterDsp::Controls getControls() const noexcept;

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);

    InternalParameter* tuneParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* harmonicsParam = nullptr;
    InternalParameter* mixParam = nullptr;
    InternalParameter* soloParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    ExciterDsp::Exciter exciter;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ExciterNode)
};
