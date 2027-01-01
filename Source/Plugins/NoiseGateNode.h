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
#include "SteadyLatency.h"
#include "EffectPresets.h"
#include "NoiseGateDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor: a noise gate, which is a downward expander at its extreme.

    - Guitar: Threshold and Decay; the rest is set inside, and the release follows a decaying note,
      so its tail fades with it instead of being cut.
    - Studio: Threshold, Hysteresis, Ratio, Range, Knee, Attack, Hold, Release, sidechain filters
      and Sidechain Listen.

    Both models drive the same engine, so switching doesn't reset it or click.

    It goes first in the chain, detecting and gating the same signal. With Sidechain on, it listens
    to its sidechain input instead, so it can go later in the chain (after a drive or amp sim), keyed by
    the clean instrument. If the sidechain stays silent (all zeros, as when nothing is connected)
    while the main input isn't, it listens to the main input instead, and says so
    (isKeyFallback()).

    Lookahead (off by default) delays the output by NoiseGateDsp::maxLookaheadMs, whatever its
    amount, so only switching it, or bypass, changes the latency.

    Calibrate (in the window) records the detector's frames (getRecorder()) during a silence and
    the softest playing, and applyCalibration() sets the thresholds.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Bypassed there's no latency. Without Lookahead, switching it fades over 15 ms; with it,
    the output dips to silence as the latency changes, as it does when Lookahead is switched. As a Curve FX
    plug-in it keeps its latency while bypassed (see SteadyLatency.h), so it only fades.
*/
class NoiseGateNode : public juce::AudioPluginInstance,
                      public Curve::HasLiveView,
                      public Curve::HasEffectPresets,
                      public Curve::HasSteadyLatency,
                      private juce::AudioProcessorParameter::Listener,
                      private juce::AsyncUpdater
{
public:
    enum class Model { guitar = 0, studio = 1 };

    NoiseGateNode();
    ~NoiseGateNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Noise Gate"; }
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
    InternalParameter& parameter (const juce::String& id) const;
    Model getModel() const noexcept { return (Model) juce::jlimit (0, 1, modelParam->getIndex()); }

    //==============================================================================
    // The Guitar model's inside settings, which Calibrate may narrow; saved with the state

    static constexpr double guitarHysteresisDb = 4.0;
    static constexpr double guitarFadeDb = 6.7;
    double getGuitarHysteresisDb() const noexcept { return guitarHysteresis.load (std::memory_order_relaxed); }
    double getGuitarFadeDb() const noexcept       { return guitarFade.load (std::memory_order_relaxed); }

    /** The current model's hysteresis and fade, which Calibrate places the thresholds around. */
    double currentHysteresisDb() const;
    double currentFadeDb() const;

    //==============================================================================
    // Calibrate

    NoiseGateDsp::FrameRecorder& getRecorder() noexcept { return recorder; }

    /** Sets the thresholds from a result, on the current model, as one undoable change per
        parameter, and remembers the floor and softest note for the meter. */
    void applyCalibration (const NoiseGateDsp::CalibrationResult&);

    /** The last calibration's floor and softest note (dBFS), or NaN. Saved with the state. */
    double getCalibratedFloorDb() const noexcept   { return calibratedFloor.load (std::memory_order_relaxed); }
    double getCalibratedSoftestDb() const noexcept { return calibratedSoftest.load (std::memory_order_relaxed); }

    /** The lowest detector level over the last complete 5 s, for the recalibrate hint, or NaN. */
    double getRecentFloorDb() const noexcept { return recentFloor.load (std::memory_order_relaxed); }

    //==============================================================================
    // For the meter

    struct Reading
    {
        float levelDb = -120.0f;    // the detector's level (the close path), the highest since the last read
        float peakDb = -120.0f;     // the key's largest peak since the last read
        float gainDb = 0.0f;        // the lowest gain since the last read
        NoiseGateDsp::State state = NoiseGateDsp::State::closed;
        bool hasAudio = false;
    };

    /** The readings since the last call. Message thread. */
    Reading consumeReading() noexcept;

    bool isKeyFallback() const noexcept { return keyFallback.load (std::memory_order_relaxed); }

private:
    InternalParameter* add (std::unique_ptr<InternalParameter>);
    void updateControls();
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    int latencyFor (bool bypassed) const noexcept;
    static void lowerTo (std::atomic<float>&, float) noexcept;
    static void raiseTo (std::atomic<float>&, float) noexcept;

    InternalParameter* modelParam = nullptr;
    InternalParameter* thresholdParam = nullptr;
    InternalParameter* decayParam = nullptr;
    InternalParameter* hysteresisParam = nullptr;
    InternalParameter* ratioParam = nullptr;
    InternalParameter* rangeParam = nullptr;
    InternalParameter* kneeParam = nullptr;
    InternalParameter* attackParam = nullptr;
    InternalParameter* holdParam = nullptr;
    InternalParameter* releaseParam = nullptr;
    InternalParameter* keyHighPassParam = nullptr;
    InternalParameter* keyLowPassParam = nullptr;
    InternalParameter* keyListenParam = nullptr;
    InternalParameter* keyInputParam = nullptr;
    InternalParameter* lookaheadParam = nullptr;
    InternalParameter* lookaheadAmountParam = nullptr;
    InternalParameter* linkParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    std::map<juce::String, InternalParameter*> byId;

    std::atomic<double> guitarHysteresis { guitarHysteresisDb }, guitarFade { guitarFadeDb };
    std::atomic<double> calibratedFloor { std::numeric_limits<double>::quiet_NaN() };
    std::atomic<double> calibratedSoftest { std::numeric_limits<double>::quiet_NaN() };
    std::atomic<double> recentFloor { std::numeric_limits<double>::quiet_NaN() };

    NoiseGateDsp::Gate gate;
    NoiseGateDsp::FrameRecorder recorder;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                     // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    DryDelay dryDelay;                          // fed only if it keeps its latency while bypassed
    // The latency running, and the bypass it's for. A change of latency dips to silence (dipGain), switches,
    // and stays silent until the gate's delay has filled (dipHold samples)
    int runningLatency = 0, dipHold = 0;
    bool runningBypassed = false, dipping = false;
    float dipGain = 1.0f;
    std::array<float*, NoiseGateDsp::Gate::maxChannels> partPointers {};

    double windowMinimum = 0.0;                 // the recalibrate hint's running minimum
    std::int64_t windowSamples = 0;

    std::atomic<float> meterLevel { -120.0f }, meterPeak { -120.0f }, meterGain { 0.0f };
    std::atomic<int> meterState { 0 };
    std::atomic<bool> meterHasAudio { false }, keyFallback { false };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, keyListen, keyInput, lookahead as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Noise Gate", makeFactoryPresets(), { "bypass", "keyListen", "keyInput", "lookahead" },
                                 false };   // its own defaults, one per model

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoiseGateNode)
};
