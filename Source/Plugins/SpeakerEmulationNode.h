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
#include "ConvolutionDsp.h"
#include "InternalParameter.h"
#include "SpeakerEmulationDsp.h"

#include <atomic>
#include <memory>
#include <mutex>

//==============================================================================
/**
    Two speakers in a room, on headphones: each speaker reaches each ear through the crossfeed's
    paths, with a few reflections and the room's ambience (see SpeakerEmulationDsp.h). The four
    impulse responses are made for the session's rate when it's prepared, and again, on a thread of
    their own, when Ambience, Size or Damping change; the new ones crossfade in over 50 ms. Played by
    a zero-latency convolution.

    It has its own bypass, so its window can have a bypass switch; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms.
*/
class SpeakerEmulationNode : public juce::AudioPluginInstance
{
public:
    SpeakerEmulationNode();
    ~SpeakerEmulationNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;   // clears what it's still playing, e.g. when unmuted or unbypassed
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Headphone Speaker Emulation"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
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

    /** The room (reflections and ambience) against the speakers' direct sound, -30 (off) to +10 dB. */
    InternalParameter& getAmbienceParameter() noexcept { return *ambienceParam; }
    /** The room's times, 50 to 200%. */
    InternalParameter& getSizeParameter() noexcept     { return *sizeParam; }
    /** How much shorter the treble decays, 0 to 100%. */
    InternalParameter& getDampingParameter() noexcept  { return *dampingParam; }
    InternalParameter& getBypassParam() noexcept       { return *bypassParam; }

    /** For tests: waits until the responses for the current settings are playing, or about to be. */
    bool waitUntilBuilt (int milliseconds);

private:
    class Builder;

    SpeakerEmulationDsp::Settings currentSettings() const;

    /** Makes and hands over the responses for this rate and these settings, unless they're the last
        ones handed over. Any thread but the audio thread. */
    void build (double rate, const SpeakerEmulationDsp::Settings& settings);

    InternalParameter* ambienceParam = nullptr;
    InternalParameter* sizeParam = nullptr;
    InternalParameter* dampingParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    ConvolutionDsp::Player player;
    std::mutex buildLock;
    double builtRate = 0.0;                       // under buildLock
    SpeakerEmulationDsp::Settings builtSettings;  // under buildLock
    std::atomic<double> preparedRate { 0.0 };

    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 playing the room, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    std::unique_ptr<Builder> builder;   // after the player: goes first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpeakerEmulationNode)
};
