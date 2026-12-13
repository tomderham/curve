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
#include "MasterChain.h"

//==============================================================================
/**
    The two ends of the bus between a preset and the master (see MasterChain.h).

    Master, in a preset: takes the bus's channels, and sends them to the master. It has no outputs.
    From Preset, in a master preset: gives out what the preset's Master node sent.

    Both have as many channels as the bus, a setting the same for every preset, so switching
    presets never changes them. Neither has settings of its own, or a window: double-clicking the
    Master node shows the master in the editor instead.
*/
class MasterBusNode final : public juce::AudioPluginInstance
{
public:
    enum class End { master, fromPreset };

    explicit MasterBusNode (End);

    static constexpr const char* masterName = "Master";
    static constexpr const char* fromPresetName = "From Preset";
    static constexpr const char* category = "Master";
    static constexpr int masterUniqueId = 0x4D535452;     // "MSTR"
    static constexpr int fromPresetUniqueId = 0x46525053; // "FRPS"

    static juce::PluginDescription makeDescription (End);

    End getEnd() const noexcept     { return end; }

    /** The layout the bus's channel count gives: stereo for two, else that many discrete channels. */
    static juce::AudioChannelSet getBusChannelSet();

    /** Sets the node to the bus's channel count, after it changes. Call with the graph suspended. */
    void applyBusWidth();

    //==============================================================================
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override                     { return false; }
    const juce::String getName() const override        { return end == End::master ? masterName : fromPresetName; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override   {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    void fillInPluginDescription (juce::PluginDescription&) const override;

private:
    const End end;

    static BusesProperties makeBuses (End);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterBusNode)
};
