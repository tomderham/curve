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
#include "GranularDsp.h"
#include "AudioThreadNotifier.h"
#include "SingleInput.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor: pieces of what was just played, replayed in other orders, speeds and
    densities (see GranularDsp).

    Mode: Loops, Texture, Slicer, Trails, Drone or Stutter. Time, or with Sync a note value at the host's tempo, on its beats while it
    plays; Density and Repeats, whose values say what they come to in each mode; Envelope; the Speeds, each
    on or off; Slide (Loops); Order and Per Note (Slicer); Mute Dry (Stutter); Reverse; Hold. On the pieces alone: Filter and Resonance, Rate and Depth of
    the vibrato, Reverb and its Type, a reverb, and Level. Mix.

    Stereo out, from a mono or stereo input. No latency. It has its own bypass, so its window can have a
    Bypass button; Curve's bypass drives the same parameter. Switching it fades over 15 ms, and switching
    back on starts with nothing recorded, and with Hold off.
*/
class GranularNode : public juce::AudioPluginInstance,
                     public Curve::HasLiveView,
                     public Curve::HasEffectPresets,
                     public Curve::HasSingleInput,
                     private juce::AudioProcessorParameter::Listener
{
public:
    GranularNode();
    ~GranularNode() override;

    static const juce::StringArray modeNames, reverbNames;
    static constexpr int defaultDivision = 3;   // 1/4

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Granular"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 40.0; }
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
    /** By its ID: "mode", "time", "sync", "division", "density", "repeats", "envelope", "slide", "half",
        "normal", "double", "quad", "perNote", "muteDry", "order", "crush", "reverse", "hold", "filter", "resonance", "rate", "depth", "reverb",
        "reverbType", "level", "mix" or "bypass". */
    InternalParameter& getControl (const juce::String& id) const;

    /** Time, or what Sync gives at the tempo last heard, in seconds (limited to 4 s), and whether the
        note was longer than that. */
    double getSyncedSeconds() const;
    bool isSyncTooLong() const;

    /** What the engine has been given, at the tempo last heard. */
    GranularDsp::Controls getControls() const    { return makeControls (lastBpm.load()); }

    /** Whether Hold has something to hold, rather than waiting for a note. */
    bool isHolding() const noexcept     { return holding.load (std::memory_order_relaxed); }

private:
    void parameterValueChanged (int, float) override        { bypassChanged.notify(); }
    void parameterGestureChanged (int, bool) override       {}

    InternalParameter* add (std::unique_ptr<InternalParameter>);
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, double defaultShare,
                                   std::function<juce::String (float)> valueToText = nullptr,
                                   std::function<float (const juce::String&)> textToValue = nullptr);
    GranularDsp::Controls makeControls (double bpm, bool* tooLong = nullptr) const;
    juce::String densityText (float percent) const;
    juce::String repeatsText (float percent) const;
    bool repeatsAreCounted() const;

    std::vector<InternalParameter*> parameters;
    InternalParameter* modeParam = nullptr;
    InternalParameter* timeParam = nullptr;
    InternalParameter* syncParam = nullptr;
    InternalParameter* divisionParam = nullptr;
    InternalParameter* densityParam = nullptr;
    InternalParameter* repeatsParam = nullptr;
    InternalParameter* envelopeParam = nullptr;
    InternalParameter* slideParam = nullptr;
    std::array<InternalParameter*, 4> speedParams {};
    InternalParameter* perNoteParam = nullptr;
    InternalParameter* muteDryParam = nullptr;
    InternalParameter* orderParam = nullptr;
    InternalParameter* crushParam = nullptr;
    InternalParameter* reverseParam = nullptr;
    InternalParameter* holdParam = nullptr;
    InternalParameter* filterParam = nullptr;
    InternalParameter* resonanceParam = nullptr;
    InternalParameter* rateParam = nullptr;
    InternalParameter* depthParam = nullptr;
    InternalParameter* reverbParam = nullptr;
    InternalParameter* reverbTypeParam = nullptr;
    InternalParameter* levelParam = nullptr;
    InternalParameter* mixParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    GranularDsp::Granular granular;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::atomic<double> lastBpm { 120.0 };
    std::atomic<bool> holding { false };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, hold as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Granular", makeFactoryPresets(), { "bypass", "hold" } };

    // Switched off, Hold goes off with it, so it isn't still waiting for a note when it's back on
    Curve::AudioThreadNotifier bypassChanged { [this]
    {
        if (bypassParam->isOn() && holdParam->isOn())
            holdParam->set (0.0f);
    } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GranularNode)
};
