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

//==============================================================================
/**
    A tool, with no audio, whose window has the preset's tempo, Tap and Play/Stop, the beat, and
    Mono, Dim, Mute, the volume and the output level: the editor's top bar and the menu bar panel's Tempo and
    Output sections, in a window of its own that a stage layout can keep beside its plug-ins.

    It has no state of its own: the tempo is the preset's, and the output switches and volume are
    Curve's. Its window opens, and stays where it was put, with the preset, as other plug-ins'
    windows do.
*/
class TransportNode final : public juce::AudioPluginInstance
{
public:
    TransportNode() : AudioPluginInstance (BusesProperties()) {}

    void prepareToPlay (double, int) override   {}
    void releaseResources() override            {}
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override { buffer.clear(); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override             { return true; }
    const juce::String getName() const override { return "Transport"; }
    bool acceptsMidi() const override           { return false; }
    bool producesMidi() const override          { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override               { return 1; }
    int getCurrentProgram() override            { return 0; }
    void setCurrentProgram (int) override       {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }

    void fillInPluginDescription (juce::PluginDescription&) const override;

    static constexpr juce::uint32 uniqueId = 0x54524E53; // "TRNS"

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportNode)
};
