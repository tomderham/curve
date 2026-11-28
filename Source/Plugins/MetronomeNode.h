/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "InternalParameter.h"

//==============================================================================
/**
    Clicks on each beat while the preset's transport plays, at its tempo and in its time signature,
    the first beat of each bar higher. It's a source, with an output and no input, so the click goes
    wherever it's connected: e.g. only to in-ear monitors, kept out of the main mix.

    - Volume, Accent (the first beat higher) and which beats click: all of them while the transport
      plays, or only the first bar after it starts, as a count-in. Each is MIDI-learnable.
    - The transport starts from the start of bar 1 (see HostTransport), so the first click is the
      first beat of a bar.
*/
class MetronomeNode final : public juce::AudioPluginInstance
{
public:
    enum class Clicks { whilePlaying, firstBar };

    MetronomeNode();

    //==============================================================================
    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                 { return true; }

    const juce::String getName() const override     { return "Metronome"; }
    bool acceptsMidi() const override               { return false; }
    bool producesMidi() const override              { return false; }
    double getTailLengthSeconds() const override    { return 0.0; }

    int getNumPrograms() override                   { return 1; }
    int getCurrentProgram() override                { return 0; }
    void setCurrentProgram (int) override           {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void fillInPluginDescription (juce::PluginDescription& d) const override   { describe (d); }
    static void describe (juce::PluginDescription&);

    static constexpr juce::uint32 uniqueId = 0x4D54524F; // "MTRO"

    //==============================================================================
    InternalParameter& getLevelParameter() noexcept     { return *levelParam; }
    InternalParameter& getAccentParameter() noexcept    { return *accentParam; }
    InternalParameter& getClicksParameter() noexcept    { return *clicksParam; }

    /** The beat it's on, from 1 to the bar's beats, or 0 while the transport's stopped. */
    int getBeat() const noexcept            { return beat.load (std::memory_order_relaxed); }
    int getBeatsPerBar() const noexcept     { return beatsPerBar.load (std::memory_order_relaxed); }

    /** Past the first bar, with only the first bar clicking: playing, but silent. */
    bool isPastCountIn() const noexcept     { return pastCountIn.load (std::memory_order_relaxed); }

private:
    InternalParameter* levelParam = nullptr;
    InternalParameter* accentParam = nullptr;
    InternalParameter* clicksParam = nullptr;

    std::atomic<int> beat { 0 }, beatsPerBar { 4 };
    std::atomic<bool> pastCountIn { false };

    // Audio thread only
    double sampleRate = 48000.0;
    juce::int64 lastBeat = -1;      // The beat last started, counted from the transport's start
    double clickPosition = -1.0;    // Samples into the click sounding, or -1 for none
    float lastGain = -1.0f;         // The level at the end of the last block, or -1 before the first
    bool clickIsFirstBeat = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MetronomeNode)
};
