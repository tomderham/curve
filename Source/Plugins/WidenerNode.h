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
#include "AudioThreadNotifier.h"
#include "InternalParameter.h"
#include "EffectPresets.h"
#include "WidenerDsp.h"
#include "SingleInput.h"
#include "SteadyLatency.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor that makes or widens stereo, with four models (see WidenerDsp):

    - Double: another take of the part, as if it had been played or sung again: Source (Guitar or
      Vocal), Layout (Side or Center), Quality (Live, or Studio with 30 ms of latency, where the
      double can come early as well as late), Tightness, Level, Mono Fold and Bass Mono.
    - Micro-Pitch: the classic studio doubler, two voices a few cents up and down: Detune, Delay L,
      Delay R, Mix and Bass Mono.
    - Spread: stereo from a mono sound, which sums back to exactly the dry sound in mono: Amount
      and Bass Mono.
    - Width: stereo width for a stereo input, 0 to 200%, with a correlation guard and Bass Mono.

    Stereo out, from a mono or stereo input. No latency, but for Double's Studio. Switching model
    crossfades over 20 ms; a switch that changes the latency (to or from Studio) dips to silence for
    5 ms instead, as the new latency is reported. It has its own bypass, so its window can have a
    Bypass button; Curve's bypass drives the same parameter. Switching it fades over 15 ms, or dips
    in Studio: bypassed, there's no latency.
*/
class WidenerNode : public juce::AudioPluginInstance,
                    public Curve::HasWindowViews,
                    public Curve::HasEffectPresets,
                    public Curve::HasSingleInput,
                    public Curve::HasSteadyLatency
{
public:
    WidenerNode();
    ~WidenerNode() override;

    enum Model { doubleModel = 0, microPitchModel = 1, spreadModel = 2, widthModel = 3 };
    static constexpr int models = 4;
    static const juce::StringArray modelNames, sourceNames, layoutNames, qualityNames;

    /** Bass Mono at the bottom of its knob is Off. */
    static constexpr float bassMonoOffHz = 20.0f;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Widener"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.06; }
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
    InternalParameter& getModelParameter() noexcept          { return *modelParam; }
    InternalParameter& getSourceParameter() noexcept         { return *sourceParam; }
    InternalParameter& getLayoutParameter() noexcept         { return *layoutParam; }
    InternalParameter& getQualityParameter() noexcept        { return *qualityParam; }
    InternalParameter& getTightnessParameter() noexcept      { return *tightnessParam; }
    InternalParameter& getLevelParameter() noexcept          { return *levelParam; }
    InternalParameter& getMonoFoldParameter() noexcept       { return *monoFoldParam; }
    InternalParameter& getDoubleBassMonoParameter() noexcept { return *doubleBassMonoParam; }
    InternalParameter& getDetuneParameter() noexcept         { return *detuneParam; }
    InternalParameter& getLeftDelayParameter() noexcept      { return *leftDelayParam; }
    InternalParameter& getRightDelayParameter() noexcept     { return *rightDelayParam; }
    InternalParameter& getMicroMixParameter() noexcept       { return *microMixParam; }
    InternalParameter& getMicroBassMonoParameter() noexcept  { return *microBassMonoParam; }
    InternalParameter& getAmountParameter() noexcept         { return *amountParam; }
    InternalParameter& getSpreadBassMonoParameter() noexcept { return *spreadBassMonoParam; }
    InternalParameter& getWidthParameter() noexcept          { return *widthParam; }
    InternalParameter& getGuardParameter() noexcept          { return *guardParam; }
    InternalParameter& getWidthBassMonoParameter() noexcept  { return *widthBassMonoParam; }
    InternalParameter& getBypassParam() noexcept             { return *bypassParam; }

    /** Whether the input is mono (set with Configure Audio I/O): Width has nothing to widen then. */
    bool hasMonoInput() const    { return getTotalNumInputChannels() == 1; }

    /** Whether the sound last heard on a stereo input, with Width, is the same on both sides: nothing to
        widen either. Silence keeps the last answer. For the window. */
    bool isSoundMono() const noexcept    { return soundIsMono.load (std::memory_order_relaxed); }

    /** What the model as set does to a sound in the center (Width: a stereo one): the levels in the
        center and at the sides, in dB against the sound's, over PreviewSpectrum's bands. For the
        window's picture; any thread but the audio thread. */
    struct Picture { std::vector<float> center, sides; };
    Picture previewLevels (int points) const;

    /** Where Double's notes and Micro-Pitch's copies sit against the dry sound, as set: how late (negative:
        early), how sharp, and how loud (1 = the sound played). The dry sound comes first. For the window's
        picture; any thread but the audio thread. */
    struct Copy
    {
        enum class Kind { dry, left, right };
        Kind kind = Kind::dry;
        double ms = 0.0, cents = 0.0, gain = 1.0;
    };
    std::vector<Copy> previewCopies() const;

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float maxPercent, float defaultPercent);
    InternalParameter* addBassMono (const juce::String& id, float defaultHz);
    InternalParameter* addDelay (const juce::String& id, const juce::String& name, float defaultMs);
    void updateControls();
    WidenerDsp::DoubleControls doubleControls (WidenerDsp::Quality quality) const;
    WidenerDsp::MicroPitchControls microPitchControls() const;
    WidenerDsp::SpreadControls spreadControls() const;
    WidenerDsp::WidthControls widthControls() const;
    void resetModel (int model) noexcept;
    int latencyFor (int model, bool bypassed) const noexcept;
    void reportLatency();
    std::vector<InternalParameter*> continuousParameters() const;
    void processModel (int model, float* left, float* right, bool monoInput, int length) noexcept;
    void processEffect (juce::AudioBuffer<float>& buffer, int start, int length, bool monoInput);
    void watchForMono (const juce::AudioBuffer<float>& buffer, bool monoInput) noexcept;
    static double bassMonoHz (const InternalParameter& p) noexcept;

    InternalParameter* modelParam = nullptr;
    InternalParameter* sourceParam = nullptr;
    InternalParameter* layoutParam = nullptr;
    InternalParameter* qualityParam = nullptr;
    InternalParameter* tightnessParam = nullptr;
    InternalParameter* levelParam = nullptr;
    InternalParameter* monoFoldParam = nullptr;
    InternalParameter* doubleBassMonoParam = nullptr;
    InternalParameter* detuneParam = nullptr;
    InternalParameter* leftDelayParam = nullptr;
    InternalParameter* rightDelayParam = nullptr;
    InternalParameter* microMixParam = nullptr;
    InternalParameter* microBassMonoParam = nullptr;
    InternalParameter* amountParam = nullptr;
    InternalParameter* spreadBassMonoParam = nullptr;
    InternalParameter* widthParam = nullptr;
    InternalParameter* guardParam = nullptr;
    InternalParameter* widthBassMonoParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    WidenerDsp::Double doubler;
    WidenerDsp::MicroPitch microPitch;
    WidenerDsp::Spread spread;
    WidenerDsp::Width width;
    double currentSampleRate = 48000.0;
    int activeModel = doubleModel, fadingModel = -1;
    float modelFade = 1.0f;                  // 0 to 1, from fadingModel to activeModel
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    bool runningBypassed = false;            // the bypass the running latency is for
    int runningLatency = 0;
    bool dipping = false;                    // fading to silence, to switch to another latency
    float dipGain = 1.0f;
    std::atomic<int> wantedLatency { 0 };
    double heardMid = 0.0, heardSide = 0.0;  // the input's energy in the center and at the sides so far (see watchForMono())
    int heardSamples = 0;
    std::atomic<bool> soundIsMono { false };
    juce::AudioBuffer<float> dryBuffer, modelBuffer;
    DryDelay dryDelay;                       // fed only if it keeps its latency while bypassed

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, quality as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Widener", makeFactoryPresets(), { "bypass", "quality" } };

    // Last, so it goes first. Told from the audio thread
    Curve::AudioThreadNotifier latencyChanged { [this] { reportLatency(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WidenerNode)
};
