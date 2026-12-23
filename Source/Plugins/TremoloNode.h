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
#include "LevelTrim.h"
#include "ModelSwitch.h"
#include "TremoloDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with tremolos modeled on the circuits of classic tremolos:

    - VCA: a 1990s tremolo pedal. Rate, Wave (triangle to square) and Depth.
    - Optical: a mid-1960s amp's tremolo, a neon lamp lighting a light-dependent resistor.
      Speed and Intensity.
    - Harmonic: an early-1960s amp's harmonic tremolo, a low and a high band moved in opposite
      phase by a tube's bias. Speed, Intensity and Drive.

    Sync sets the LFO's rate from a note division of the host's tempo, and while the transport
    plays, its phase from the song position (the amp models' oscillators through a phase lock).
    Each channel has its own audio path, driven by one LFO. No latency.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and switching back on, or to another model, starts
    the LFO afresh.
*/
class TremoloNode : public juce::AudioPluginInstance,
                    public Curve::HasLiveView,
                    public Curve::HasEffectPresets
{
public:
    TremoloNode();
    ~TremoloNode() override;

    enum class Model { vca = 0, optical = 1, harmonic = 2 };

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Tremolo"; }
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

    InternalParameter& getModelParameter() noexcept             { return *modelParam; }
    InternalParameter& getRateParameter() noexcept              { return *rateParam; }
    InternalParameter& getWaveParameter() noexcept              { return *waveParam; }
    InternalParameter& getDepthParameter() noexcept             { return *depthParam; }
    InternalParameter& getOpticalSpeedParameter() noexcept      { return *opticalSpeedParam; }
    InternalParameter& getOpticalIntensityParameter() noexcept  { return *opticalIntensityParam; }
    InternalParameter& getHarmonicSpeedParameter() noexcept     { return *harmonicSpeedParam; }
    InternalParameter& getHarmonicIntensityParameter() noexcept { return *harmonicIntensityParam; }
    InternalParameter& getHarmonicDriveParameter() noexcept     { return *harmonicDriveParam; }
    InternalParameter& getSyncParameter() noexcept              { return *syncParam; }
    InternalParameter& getDivisionParameter() noexcept          { return *divisionParam; }
    InternalParameter& getBypassParam() noexcept                { return *bypassParam; }

    /** The LFO's rate now, in Hz, and whether Sync's division is out of the circuit's range. */
    double getLfoHz() const noexcept            { return shownHz.load(); }
    double getLastBpm() const noexcept         { return lastBpm.load(); }
    bool isSyncHeld() const noexcept            { return syncHeld.load(); }

    /** The slowest and fastest rates a model's circuit goes. The amp models' come from their
        circuits, worked out once (about a third of a second) by the first prepareToPlay. */
    static double minHz (Model model) noexcept;

    /** For the editor's picture: the model's gain (1 = unity) for a steady tone over the first
        `seconds` after it starts at the controls as they are, at the last tempo, in `points`
        slices: one line, or the lows' and the highs' for the harmonic model. Runs the whole
        model on a copy, up to about 50 ms; call off the audio thread. */
    std::vector<std::vector<float>> previewLevels (double seconds, int points) const;
    static double maxHz (Model model) noexcept;

private:
    void updateControls (double bpm);
    TremoloDsp::VcaControls vcaControls (double bpm) const;
    TremoloDsp::AmpControls opticalControls (double bpm) const;
    TremoloDsp::AmpControls harmonicControls (double bpm) const;
    /** The gain that brings a model, at its controls as they are, to the others' level. */
    float trimFor (Model model) const;
    void resetModel (Model model);
    /** A block, or part of one, on the model running. */
    void processRunning (juce::AudioBuffer<float>&, int numChannels, double ppq, double bpm, bool playing);
    void processModel (Model model, float* const* data, int numChannels, int numSamples, const TremoloDsp::SongPosition& song);

    InternalParameter* modelParam = nullptr;
    InternalParameter* rateParam = nullptr;
    InternalParameter* waveParam = nullptr;
    InternalParameter* depthParam = nullptr;
    InternalParameter* opticalSpeedParam = nullptr;
    InternalParameter* opticalIntensityParam = nullptr;
    InternalParameter* harmonicSpeedParam = nullptr;
    InternalParameter* harmonicIntensityParam = nullptr;
    InternalParameter* harmonicDriveParam = nullptr;
    InternalParameter* syncParam = nullptr;
    InternalParameter* divisionParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    TremoloDsp::Vca vca;
    TremoloDsp::Optical optical;
    TremoloDsp::Harmonic harmonic;
    Curve::LevelTrim trim;
    ModelSwitch modelSwitch;
    Model runningModel = Model::vca;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float*> partPointers;        // a piece of the buffer while fading, prepared ahead
    TremoloDsp::RelaxedValue shownHz;
    std::atomic<bool> syncHeld { false };
    std::atomic<double> lastBpm { 120.0 };   // the host's tempo, for the editor's picture

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass as it is
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Tremolo", makeFactoryPresets(), { "bypass" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TremoloNode)
};
