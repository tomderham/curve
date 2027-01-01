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
#include "ModelSwitch.h"
#include "TapeEchoDsp.h"
#include "TapeEchoSlideDsp.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor with two 1970s tape echoes modeled on their circuits:
    - Three Heads: a loop of tape past one record head and three playback heads, the record and
      playback amps, the Intensity feedback and the tone stage (see TapeEchoDsp.h);
    - Sliding Head: one playback head, and a record head that slides along the tape to set the
      delay, with the preamp the dry sound goes through too (see TapeEchoSlideDsp.h).

    Three Heads has the hardware's controls (Input, Mode, Repeat Rate, Intensity, Echo, Bass, Treble), and Curve's:
    Tape Wear, Darkening (how much of the tape's losses is in the loop), Mix, Noise, Long (the
    motor at half speed, as later digital versions have), and Sync, which puts head 2 on a note
    division of the host's tempo, heads 1 and 3 at half and one and a half of it (the motor
    glides to it).

    Sliding Head has Echo Delay, Echo Sustain, Echo Volume (from dry to echo) and Record Level, and
    Curve's Bright (the earlier units' treble lift), Tape Wear, Noise and Sync, which slides the
    head to the note.

    Each channel has its own tape, driven by one transport. No latency. Switching models dips
    briefly, and starts with blank tape.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms; switching back on starts with blank tape.
*/
class TapeEchoNode : public juce::AudioPluginInstance,
                     public Curve::HasLiveView,
                     public Curve::HasEffectPresets
{
public:
    /** Sync's note value to begin with: a quarter (head 1 on the eighth). */
    static constexpr int defaultDivision = 3;

    enum Model { threeHeads, slidingHead };

    /** Sliding Head's controls to begin with; Record Level's is where the echo is as loud as the dry. */
    static constexpr float defaultSlideDelay = 350.0f, defaultSustain = 44.0f, defaultEchoVolume = 20.0f, defaultRecordLevel = 71.0f;

    TapeEchoNode();
    ~TapeEchoNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Tape Echo"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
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
    Model getModel() const noexcept                      { return modelParam->getIndex() == 1 ? slidingHead : threeHeads; }
    InternalParameter& getModelParameter() noexcept      { return *modelParam; }
    InternalParameter& getSlideDelayParameter() noexcept { return *slideDelayParam; }
    InternalParameter& getSustainParameter() noexcept    { return *sustainParam; }
    InternalParameter& getEchoVolumeParameter() noexcept { return *echoVolumeParam; }
    InternalParameter& getRecordLevelParameter() noexcept { return *recordLevelParam; }
    InternalParameter& getBrightParameter() noexcept     { return *brightParam; }
    InternalParameter& getInputParameter() noexcept      { return *inputParam; }
    InternalParameter& getModeParameter() noexcept       { return *modeParam; }
    InternalParameter& getRepeatRateParameter() noexcept { return *repeatRateParam; }
    InternalParameter& getIntensityParameter() noexcept  { return *intensityParam; }
    InternalParameter& getEchoParameter() noexcept       { return *echoParam; }
    InternalParameter& getBassParameter() noexcept       { return *bassParam; }
    InternalParameter& getTrebleParameter() noexcept     { return *trebleParam; }
    InternalParameter& getWearParameter() noexcept       { return *wearParam; }
    InternalParameter& getDarkeningParameter() noexcept  { return *darkeningParam; }
    InternalParameter& getMixParameter() noexcept        { return *mixParam; }
    InternalParameter& getNoiseParameter() noexcept      { return *noiseParam; }
    InternalParameter& getSyncParameter() noexcept       { return *syncParam; }
    InternalParameter& getLongParameter() noexcept       { return *longParam; }
    InternalParameter& getDivisionParameter() noexcept   { return *divisionParam; }
    InternalParameter& getBypassParam() noexcept         { return *bypassParam; }

    /** A head's delay (ms) where the settings and the tempo put it (the motor may still be on its
        way there), whether Sync's division is out of its range (-1 too short, 1 too long), and the peak lamp. */
    double getSetDelayMs (size_t head) const;
    int getSyncLimit() const;
    bool isSyncHeld() const     { return getSyncLimit() != 0; }

    /** Sliding Head's delay (ms) where the settings and the tempo put it. */
    double getSlideDelayMs() const;
    bool isPeakLit() const noexcept      { return engine.peakLamp(); }

private:
    void updateControls (double bpm);
    double syncSeconds (double bpm) const;       // Sync's note
    void processRunning (juce::AudioBuffer<float>&, int numChannels);
    void processModel (float* const* data, int numChannels, int numSamples);
    void resetModel();

    /** How much longer Long makes Repeat Rate's delays: 1, or 2 with it on. */
    double longFactor() const noexcept { return longParam != nullptr && longParam->isOn() ? TapeEchoDsp::longFactor : 1.0; }

    InternalParameter* modelParam = nullptr;
    InternalParameter* inputParam = nullptr;
    InternalParameter* modeParam = nullptr;
    InternalParameter* repeatRateParam = nullptr;
    InternalParameter* intensityParam = nullptr;
    InternalParameter* echoParam = nullptr;
    InternalParameter* bassParam = nullptr;
    InternalParameter* trebleParam = nullptr;
    InternalParameter* wearParam = nullptr;
    InternalParameter* darkeningParam = nullptr;
    InternalParameter* mixParam = nullptr;
    InternalParameter* noiseParam = nullptr;
    InternalParameter* syncParam = nullptr;
    InternalParameter* longParam = nullptr;
    InternalParameter* divisionParam = nullptr;
    InternalParameter* slideDelayParam = nullptr;
    InternalParameter* sustainParam = nullptr;
    InternalParameter* echoVolumeParam = nullptr;
    InternalParameter* recordLevelParam = nullptr;
    InternalParameter* brightParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    TapeEchoDsp::TapeEcho engine;
    TapeEchoDsp::Slide::SlideEcho slideEngine;
    ModelSwitch modelSwitch;
    Model runningModel = threeHeads;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float*> partPointers;        // a piece of the buffer while fading, prepared ahead
    std::atomic<double> currentBpm { 120.0 };   // as the last block had it

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass as it is
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Tape Echo", makeFactoryPresets(), { "bypass" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeEchoNode)
};
