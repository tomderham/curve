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
#include "DigitalDelayDsp.h"
#include "SingleInput.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor: a rack digital delay of the 1980s, or a clean one (see
    DigitalDelayDsp).

    Model: 12-bit (early 1980s), 16-bit (late 1980s) or Clean. Mode: Mono, Stereo, Ping-Pong or
    Multi-Tap. Time, up to 4 s, or with Sync a note value at the host's tempo; Right (Stereo) and
    Taps (Multi-Tap); Feedback and Hold; Low Cut and High Cut on the repeats; Drive, the analog
    input stage; Rate and Depth of the modulation, which sweeps the delay or, with Filter Sweep, a
    band-pass on the repeats; Reverse; Mix; and Duck, which turns the repeats down while you play.

    Stereo out, from a mono or stereo input. No latency. It has its own bypass, so its window can
    have a Bypass button; Curve's bypass drives the same parameter. Switching it fades over 15 ms,
    and switching back on starts with no repeats.
*/
class DigitalDelayNode : public juce::AudioPluginInstance,
                         public Curve::HasLiveView,
                         public Curve::HasEffectPresets,
                         public Curve::HasSingleInput
{
public:
    DigitalDelayNode();
    ~DigitalDelayNode() override;

    static const juce::StringArray modelNames, modeNames;
    static constexpr int defaultDivision = 5;   // 1/8.

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Digital Delay"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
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
    InternalParameter& getModelParameter() noexcept     { return *modelParam; }
    InternalParameter& getModeParameter() noexcept      { return *modeParam; }
    InternalParameter& getTimeParameter() noexcept      { return *timeParam; }
    InternalParameter& getSyncParameter() noexcept      { return *syncParam; }
    InternalParameter& getDivisionParameter() noexcept  { return *divisionParam; }
    InternalParameter& getRightParameter() noexcept     { return *rightParam; }
    InternalParameter& getTapsParameter() noexcept      { return *tapsParam; }
    InternalParameter& getFeedbackParameter() noexcept  { return *feedbackParam; }
    InternalParameter& getHoldParameter() noexcept      { return *holdParam; }
    InternalParameter& getLowCutParameter() noexcept    { return *lowCutParam; }
    InternalParameter& getHighCutParameter() noexcept   { return *highCutParam; }
    InternalParameter& getDriveParameter() noexcept     { return *driveParam; }
    InternalParameter& getRateParameter() noexcept      { return *rateParam; }
    InternalParameter& getDepthParameter() noexcept     { return *depthParam; }
    InternalParameter& getMixParameter() noexcept       { return *mixParam; }
    InternalParameter& getBypassParam() noexcept        { return *bypassParam; }
    InternalParameter& getReverseParameter() noexcept   { return *reverseParam; }
    InternalParameter& getFilterSweepParameter() noexcept { return *filterSweepParam; }
    InternalParameter& getDuckParameter() noexcept      { return *duckParam; }

    /** The delay: Time, or what Sync gives at the tempo last heard, in seconds (limited to 4 s), and whether
        the note was longer than that. */
    double getSyncedSeconds() const;
    bool isSyncTooLong() const;

    /** Stereo's right delay, from Time (or Sync's) and Right, in seconds. */
    double getRightSeconds() const;

    /** The repeats of a burst, as set, for the window's picture (see DigitalDelayDsp::previewEchoes). */
    DigitalDelayDsp::Echoes previewEchoes() const;

    /** Time's text: "375 ms", "1.20 s". */
    static juce::String timeText (double seconds);

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float defaultPercent);
    void updateControls (double bpm);
    DigitalDelayDsp::Controls makeControls (double bpm, bool* tooLong = nullptr) const;

    InternalParameter* modelParam = nullptr;
    InternalParameter* modeParam = nullptr;
    InternalParameter* timeParam = nullptr;
    InternalParameter* syncParam = nullptr;
    InternalParameter* divisionParam = nullptr;
    InternalParameter* rightParam = nullptr;
    InternalParameter* tapsParam = nullptr;
    InternalParameter* feedbackParam = nullptr;
    InternalParameter* holdParam = nullptr;
    InternalParameter* lowCutParam = nullptr;
    InternalParameter* highCutParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* rateParam = nullptr;
    InternalParameter* depthParam = nullptr;
    InternalParameter* mixParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* reverseParam = nullptr;
    InternalParameter* filterSweepParam = nullptr;
    InternalParameter* duckParam = nullptr;

    DigitalDelayDsp::Delay delay;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::atomic<double> lastBpm { 120.0 };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, hold as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Digital Delay", makeFactoryPresets(), { "bypass", "hold" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DigitalDelayNode)
};
