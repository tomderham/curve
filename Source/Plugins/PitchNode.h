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
#include "PitchHighEngine.h"
#include "PitchOctave.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor that shifts pitch, with three models:

    - Shift: the whole signal moved by Semitones and Cents, to transpose or to tune to a backing track.
      Live quality (5, 10 or 20 ms) for an instrument played through it; Best quality (spectral, about
      200 ms) for a backing track, where the delay isn't heard. The window has these as one Quality (parameters "delay" and "quality"). Match measures a recording's tuning, on the
      sidechain pins or on the main input, and sets Cents to match it.
    - Bend: an expression-pedal pitch effect: bends of up to two octaves and a dive bomb, two-voice harmonies
      whose interval moves with the treadle, and detune. Classic engine (single notes, 10 ms) or Chords (18 ms).
      Momentary bends to the toe and back on a switch, with rise and fall times.
    - Octave: the analog octave divider, one and two octaves down with the direct sound, no latency.

    Shift and Bend's bend settings have Blend, the dry against the shifted; Bend has the same Quality, by
    its latency (5, 10 or 20 ms), but for Best.

    The node reports the latency of the engine in use; changing quality, engine or model changes it, and
    the graph rebuilds to follow (see PluginGraph's LatencyWatcher). A change dips the output over a few
    milliseconds, so it doesn't click. Bypassed, the input passes through delayed by the same latency, so
    parallel paths stay lined up.
*/
class PitchNode : public juce::AudioPluginInstance,
                  public Curve::HasLiveView,
                  public Curve::HasEffectPresets
{
public:
    PitchNode();
    ~PitchNode() override;

    enum class Model { shift = 0, bend = 1, octave = 2 };

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Pitch"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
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
    Model getModel() const noexcept { return (Model) juce::jlimit (0, 2, modelParam->getIndex()); }

    /** A parameter by its ID, for the editor; every one exists. */
    InternalParameter& parameter (const juce::String& id) const;

    /** Bend's interval now, in semitones, and the pedal's position (after smoothing or the momentary ramp). */
    double getBendSemitones() const noexcept { return shownSemitones.load (std::memory_order_relaxed); }
    double getBendPosition() const noexcept  { return shownPosition.load (std::memory_order_relaxed); }

    double getSampleRateInUse() const noexcept { return currentSampleRate; }

    //==============================================================================
    /** Match: listens to the sidechain pins (if anything plays there) or else the main input, for up to
        matchSeconds, and sets Cents so the main input matches it: + the offset when it heard the sidechain pins
        (the instrument is shifted to the track), - the offset when it heard the main input (the track is
        shifted to concert pitch). Stopping early uses what it heard, if it's at least minimumMatchSeconds. */
    void startMatch();
    void stopMatch();

    struct MatchStatus
    {
        enum class State { idle, listening, applied, refused };
        State state = State::idle;
        double seconds = 0.0;        // listened so far, or in all
        double cents = 0.0;          // what it measured, from A4 = 440 Hz
        double confidence = 0.0;
        bool fromKey = false;
    };

    /** For the editor, on the message thread. */
    MatchStatus getMatchStatus() const;

    static constexpr double matchSeconds = 20.0, minimumMatchSeconds = 5.0, minimumConfidence = 0.4;

private:
    void takeNews();   // from the audio thread: a new latency, or a match finished
    void updateControls();
    InternalParameter* add (std::unique_ptr<InternalParameter> p);

    /** The model with its quality or engine, as one number: what a switch changes. */
    int configuration() const noexcept;
    int latencyFor (int config) const noexcept;
    void resetEngine (int config);
    void processEngine (int config, float* const* data, int numChannels, int numSamples);
    float blendDry() const noexcept;
    float blendWet() const noexcept;
    void feedMatch (const juce::AudioBuffer<float>& buffer, int numChannels, int numSamples);
    void finishMatch();

    std::vector<InternalParameter*> parameters;
    InternalParameter *modelParam = nullptr, *bypassParam = nullptr;
    InternalParameter *semitonesParam = nullptr, *centsParam = nullptr, *qualityParam = nullptr, *delayParam = nullptr;
    InternalParameter *settingParam = nullptr, *treadleParam = nullptr, *engineParam = nullptr,
                      *momentaryParam = nullptr, *engageParam = nullptr, *riseParam = nullptr, *fallParam = nullptr;
    InternalParameter* blendParam = nullptr;
    InternalParameter *directParam = nullptr, *oct1Param = nullptr, *oct2Param = nullptr, *rangeParam = nullptr;

    PitchDsp::Shift shift;
    PitchDsp::Bend bend;
    PitchDsp::OctaveDivider octave;
    double currentSampleRate = 48000.0;
    int maxBlock = 512, channelsInUse = 2;
    bool prepared = false;

    // Switching quality, engine, model or bypass: the output dips to silence, the new configuration starts
    // afresh (bypassed: the input straight through, with no latency), and the output comes back
    int runningConfig = 0;
    float switchGain = 1.0f;
    bool switching = false;
    float shiftDry = 0.0f, shiftWet = 1.0f;   // Blend on Shift, as it moves
    float bypassMix = 0.0f;   // 0 the engine's output, 1 the input (delayed by the latency) instead
    int warmup = 0;           // samples until a reset engine's output is used
    bool silentWarmup = false;

    // The input, delayed by the latency (none when bypassed): for bypass, warming up and the fades
    std::vector<std::vector<float>> dryRing;
    int dryMask = 0;
    int64_t dryWrite = 0;
    juce::AudioBuffer<float> scratch;     // a piece of the block's processed output, for the fades
    std::vector<float*> partPointers;

    std::atomic<int> wantedLatency { 0 };
    std::atomic<double> shownSemitones { 0.0 }, shownPosition { 0.0 };

    // Match, between the message thread and the audio thread
    PitchDsp::TuningEstimator matchMain, matchKey;
    std::vector<float> matchMono;
    std::atomic<bool> matchStartRequested { false }, matchStopRequested { false }, matchRunning { false },
                      matchFinished { false };
    std::atomic<int64_t> matchSamples { 0 };
    bool keyHeard = false;                         // audio thread, while listening
    PitchDsp::TuningEstimator::Result mainResult, keyResult;   // written before matchFinished is set
    bool resultFromKey = false;
    MatchStatus lastMatch;                         // message thread

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, engage, treadle, quality, delay as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Pitch", makeFactoryPresets(), { "bypass", "engage", "treadle", "quality", "delay" } };

    // Last, so it goes first. Told from the audio thread
    Curve::AudioThreadNotifier news { [this] { takeNews(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchNode)
};
