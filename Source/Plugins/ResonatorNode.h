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
#include "ResonatorDsp.h"

//==============================================================================
/**
    An internal AudioProcessor with five tuned resonators, as late-1980s rack effects had: each
    rings at a note of a chord when something is played into it (see ResonatorDsp).

    Five Notes (C1 to C6), set one by one or all at once from the window's Chord menu; Transpose,
    which moves them all, for a key change; Decay, Tone, Spread and Mix.

    Stereo out, from a mono or stereo input. No latency. It has its own bypass, so its window can
    have a Bypass button; Curve's bypass drives the same parameter. Switching it fades over 15 ms,
    and switching back on starts with nothing ringing.
*/
class ResonatorNode : public juce::AudioPluginInstance
{
public:
    ResonatorNode();
    ~ResonatorNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Resonator"; }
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

    //==============================================================================
    InternalParameter& getNoteParameter (int index) noexcept  { return *noteParams[(size_t) juce::jlimit (0, ResonatorDsp::voices - 1, index)]; }
    InternalParameter& getTransposeParameter() noexcept       { return *transposeParam; }
    InternalParameter& getDecayParameter() noexcept           { return *decayParam; }
    InternalParameter& getToneParameter() noexcept            { return *toneParam; }
    InternalParameter& getSpreadParameter() noexcept          { return *spreadParam; }
    InternalParameter& getMixParameter() noexcept             { return *mixParam; }
    InternalParameter& getBypassParam() noexcept              { return *bypassParam; }

    /** Sets the five Notes to a chord (ResonatorDsp::chords()) on a root (MIDI note), each as a
        gesture of its own, as if turned by hand. */
    void setChord (int root, size_t chord);

    /** A note's name, such as "F#3" (60 is C4), and back: "F#3", "Gb3" and "54" all work. */
    static juce::String noteName (int note);
    static int noteFromText (const juce::String& text, int fallback);

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float defaultPercent);
    void updateControls();
    void processResonator (juce::AudioBuffer<float>& buffer, int start, int length);

    std::array<InternalParameter*, ResonatorDsp::voices> noteParams {};
    InternalParameter* transposeParam = nullptr;
    InternalParameter* decayParam = nullptr;
    InternalParameter* toneParam = nullptr;
    InternalParameter* spreadParam = nullptr;
    InternalParameter* mixParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    ResonatorDsp::Resonator resonator;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorNode)
};
