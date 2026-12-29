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
#include "CompressorDsp.h"
#include "TubeCompressors.h"
#include "MeterDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with seven compressor models:

    - OTA: a 1970s feedback compressor pedal built around a CA3080. Sensitivity, Output, Drive.
    - VCA: a 1980s feedback compressor pedal built around a VCA chip. Sustain, Attack, Tone,
      Level, Drive.
    - Optical: a solid-state levelling amplifier built around an optical cell. Peak
      Reduction, Gain, Compress/Limit.
    - FET: a studio peak limiter with a field-effect transistor. Input, Output, Attack, Release and
      Ratio, with all its buttons pressed as the fifth.
    - Variable-Mu: a 1950s push-pull tube leveling amplifier, its whole circuit solved. Input,
      Recovery, Double, Balance and Output.
    - Tube Opto: a tube compressor with an optical cell, likewise. Threshold, Ratio, Timing, Attack,
      Release and Gain.
    - Limiter: a lookahead limiter whose ceiling holds on true peaks. Input, Ceiling, Release.

    Link (on by default) gives all channels one detector, so the stereo image holds. The Limiter
    looks ahead, so it has a latency (CompressorDsp::latencySamples) that the other models don't
    wait for: theirs is 4 samples, the same for each. Switching to or from the Limiter changes the
    latency reported, and moves the timing as the two crossfade; other switches don't.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and the dry signal is delayed by the latency.
    Switching back on starts the model afresh. Switching to another model starts it beside the
    running one, unheard for 40 ms (Variable-Mu: 150) while its detector settles on the signal, then
    crossfades over 30 ms.
*/
class CompressorNode : public juce::AudioPluginInstance,
                       public Curve::HasLiveView,
                       public Curve::HasEffectPresets
{
public:
    enum class Model { ota = 0, vca = 1, optical = 2, limiter = 3, fet = 4, variableMu = 5, tubeOpto = 6 };
    static constexpr int numModels = 7;

    /** The FET model's ratios, by the parameter's index. */
    static constexpr std::array<const char*, 5> ratioNames { "4:1", "8:1", "12:1", "20:1", "All" };

    /** Variable-Mu's recovery and Tube Opto's timing, likewise. */
    static constexpr std::array<const char*, 3> recoveryNames { "Fast", "Medium", "Slow" }, timingNames { "Fixed", "Manual", "Both" };

    CompressorNode();
    ~CompressorNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Compressor"; }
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
    InternalParameter& getModelParameter() noexcept         { return *modelParam; }
    InternalParameter& getSensitivityParameter() noexcept   { return *sensitivityParam; }
    InternalParameter& getOutputParameter() noexcept        { return *outputParam; }
    InternalParameter& getSustainParameter() noexcept       { return *sustainParam; }
    InternalParameter& getAttackParameter() noexcept        { return *attackParam; }
    InternalParameter& getToneParameter() noexcept          { return *toneParam; }
    InternalParameter& getLevelParameter() noexcept         { return *levelParam; }
    InternalParameter& getDriveParameter() noexcept         { return *driveParam; }
    InternalParameter& getPeakReductionParameter() noexcept { return *peakReductionParam; }
    InternalParameter& getGainParameter() noexcept          { return *gainParam; }
    InternalParameter& getLimitParameter() noexcept         { return *limitParam; }
    InternalParameter& getInputParameter() noexcept         { return *inputParam; }
    InternalParameter& getCeilingParameter() noexcept       { return *ceilingParam; }
    InternalParameter& getReleaseParameter() noexcept       { return *releaseParam; }
    InternalParameter& getFetInputParameter() noexcept      { return *fetInputParam; }
    InternalParameter& getFetOutputParameter() noexcept     { return *fetOutputParam; }
    InternalParameter& getFetAttackParameter() noexcept     { return *fetAttackParam; }
    InternalParameter& getFetReleaseParameter() noexcept    { return *fetReleaseParam; }
    InternalParameter& getRatioParameter() noexcept         { return *ratioParam; }
    InternalParameter& getMuInputParameter() noexcept       { return *muInputParam; }
    InternalParameter& getMuRecoveryParameter() noexcept    { return *muRecoveryParam; }
    InternalParameter& getMuDoubleParameter() noexcept      { return *muDoubleParam; }
    InternalParameter& getMuBalanceParameter() noexcept     { return *muBalanceParam; }
    InternalParameter& getMuOutputParameter() noexcept      { return *muOutputParam; }
    InternalParameter& getOptoThresholdParameter() noexcept { return *optoThresholdParam; }
    InternalParameter& getOptoRatioParameter() noexcept     { return *optoRatioParam; }
    InternalParameter& getOptoTimingParameter() noexcept    { return *optoTimingParam; }
    InternalParameter& getOptoAttackParameter() noexcept    { return *optoAttackParam; }
    InternalParameter& getOptoReleaseParameter() noexcept   { return *optoReleaseParam; }
    InternalParameter& getOptoGainParameter() noexcept      { return *optoGainParam; }
    InternalParameter& getLinkParameter() noexcept          { return *linkParam; }
    InternalParameter& getBypassParam() noexcept            { return *bypassParam; }

    Model getModel() const noexcept { return (Model) juce::jlimit (0, numModels - 1, modelParam->getIndex()); }

    /** For the editor's meter: the most gain reduction since the last call, in dB (positive),
        so brief peaks between calls aren't missed; or noReduction if no audio has been processed
        since then. */
    static constexpr float noReduction = -1.0f;
    float consumeGainReductionDb() noexcept { return gainReduction.exchange (noReduction, std::memory_order_relaxed); }

    /** Measures the output, for the editor's Output view; it measures only while told to. */
    MeterDsp& getOutputMeter() noexcept { return outputMeter; }

    /** Whether the editor's meter shows the output level rather than the gain reduction. Saved
        with the preset. */
    bool getMeterShowsOutput() const noexcept { return meterShowsOutput.load (std::memory_order_relaxed); }
    void setMeterShowsOutput (bool shouldShow) noexcept { meterShowsOutput.store (shouldShow, std::memory_order_relaxed); }

    /** For the editor's picture: the peak in and out of each of points slices of the first
        seconds, the model as set playing two picked notes (see CompressorDsp::previewLevels).
        Off the audio thread. */
    std::array<std::vector<float>, 2> previewLevels (double seconds, int points) const;

private:
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float defaultPercent);
    InternalParameter* addDecibels (const juce::String& id, const juce::String& name, float low, float high, float defaultDb, const juce::String& unit);
    void updateControls();
    CompressorDsp::OtaControls otaControls() const;
    CompressorDsp::VcaControls vcaControls() const;
    CompressorDsp::OpticalControls opticalControls() const;
    CompressorDsp::LimiterControls limiterControls() const;
    CompressorDsp::FetControls fetControls() const;
    CompressorDsp::VariableMuControls variableMuControls() const;
    CompressorDsp::TubeOptoControls tubeOptoControls() const;
    int warmupSamples (Model) const noexcept;
    void startModel (Model);
    float processModel (Model, float* const* data, int numChannels, int start, int numSamples);
    void noteGainReduction (float db) noexcept;
    void reportLatency();
    int modelLatency (Model) const noexcept;    // the model's own
    int latencyFor (Model) const noexcept;      // with its padding: what the node reports
    void delayDry (int channels, int numSamples, Model heard);
    void delayRing (std::vector<std::vector<float>>& rings, int& position, float* const* data, int channels,
                    int start, int numSamples, int delay);

    InternalParameter* modelParam = nullptr;
    InternalParameter* sensitivityParam = nullptr;
    InternalParameter* outputParam = nullptr;
    InternalParameter* sustainParam = nullptr;
    InternalParameter* attackParam = nullptr;
    InternalParameter* toneParam = nullptr;
    InternalParameter* levelParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* peakReductionParam = nullptr;
    InternalParameter* gainParam = nullptr;
    InternalParameter* limitParam = nullptr;
    InternalParameter* inputParam = nullptr;
    InternalParameter* ceilingParam = nullptr;
    InternalParameter* releaseParam = nullptr;
    InternalParameter* linkParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* fetInputParam = nullptr;
    InternalParameter* fetOutputParam = nullptr;
    InternalParameter* fetAttackParam = nullptr;
    InternalParameter* fetReleaseParam = nullptr;
    InternalParameter* ratioParam = nullptr;
    InternalParameter* muInputParam = nullptr;
    InternalParameter* muRecoveryParam = nullptr;
    InternalParameter* muDoubleParam = nullptr;
    InternalParameter* muBalanceParam = nullptr;
    InternalParameter* muOutputParam = nullptr;
    InternalParameter* optoThresholdParam = nullptr;
    InternalParameter* optoRatioParam = nullptr;
    InternalParameter* optoTimingParam = nullptr;
    InternalParameter* optoAttackParam = nullptr;
    InternalParameter* optoReleaseParam = nullptr;
    InternalParameter* optoGainParam = nullptr;

    CompressorDsp::Ota ota;
    CompressorDsp::Vca vca;
    CompressorDsp::Optical optical;
    CompressorDsp::Limiter limiter;
    CompressorDsp::Fet fet;
    CompressorDsp::VariableMuModel variableMu;
    CompressorDsp::TubeOptoModel tubeOpto;
    // Switching models: the incoming model runs silently beside the running one until it has
    // settled on the signal (warmupLeft samples), then the two crossfade (switchMix 0 to 1)
    Model runningModel = Model::ota, incomingModel = Model::ota;
    bool switching = false;
    int warmupLeft = 0;
    float switchMix = 0.0f;

    double currentSampleRate = 48000.0;
    int limiterLatency = 0;
    float dryLimiterMix = 0.0f;                // the dry delay: 0 the other models', 1 the Limiter's
    std::atomic<int> wantedLatency { 0 };
    float bypassMix = 0.0f;                    // 0 processing, 1 passing the (delayed) input through
    juce::AudioBuffer<float> dryBuffer, incomingBuffer;
    std::vector<std::vector<float>> dryRings;  // per channel: the dry delay
    std::array<std::vector<std::vector<float>>, numModels> padRings;   // per model, per channel: its padding to latencyFor
    std::array<int, numModels> padPositions {};
    int dryPosition = 0;
    std::vector<float*> piecePointers;         // processModel's channel pointers, sized in prepareToPlay
    std::atomic<float> gainReduction { noReduction };
    MeterDsp outputMeter;
    std::atomic<bool> meterShowsOutput { false };

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass as it is
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Compressor", makeFactoryPresets(), { "bypass" }, false };

    Curve::AudioThreadNotifier latencyChanged { [this] { reportLatency(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompressorNode)
};
