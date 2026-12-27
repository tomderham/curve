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
#include "NamModel.h"
#include "NamToneStack.h"
#include "SingleInput.h"
#include "WindowViews.h"

//==============================================================================
/**
    The NAM Loader's input calibration: one setting for every NAM Loader, in every preset, as it
    describes the interface rather than the sound. Kept with Curve's settings.

    On, a model that knows the input level it was made at gets Input plus the difference between
    that and the interface's level (the level here: dBu at 0 dBFS). Calibrated output uses the level
    either way.
*/
namespace NamCalibration
{
    constexpr double defaultLevel = 12.0, minLevel = -60.0, maxLevel = 60.0;

    /** Message thread: reads the settings, once. The nodes do it as they're made. */
    void load();

    /** Any thread. */
    bool isOn() noexcept;
    double levelDbu() noexcept;

    /** Message thread: saves it, and tells listeners to changes(). */
    void set (bool on, double level);

    /** For windows showing it. Message thread. */
    juce::ChangeBroadcaster& changes();
}

//==============================================================================
/**
    An internal AudioProcessor that plays a Neural Amp Modeler model (.nam): an amp, a pedal, or an
    amp with its cab, captured by the community (see NamModel).

    Input, a model, a tone stack (Bass, Middle, Treble, flat at 5) and Output, as Gateway has them,
    without its gate (Curve's Noise Gate, with Sidechain on, does that) or its cab (Curve's IR Loader
    after it does that). Output Mode: Raw, Normalized (to -18 dB from the model's loudness), or
    Calibrated (from the model's output level and the interface's, see NamCalibration). Slim, for
    slimmable models. ◀ ▶ step through the models in the file's folder, as parameters, so MIDI can
    do it too. The file's path is saved, not the file.

    Models are made at one sample rate, nearly always 48 kHz: at another, the model runs at its own
    rate between two resamplers, which adds a little latency (27 samples at 44.1 kHz), reported to
    the graph. A stereo input is averaged, as Gateway does; the output is stereo, a mono model's on
    both sides, or mono. In Curve's graph it starts with a mono input, and a single wire to a stereo
    one isn't averaged with the silent side.

    Models load on a thread of their own. Changing model dips the sound: 10 ms out, then 10 ms in.
    With no model, or one that can't be read, the input passes through, as the IR Loader's does;
    with one that's still loading, it's silent until it has. It has its own bypass, so its window can have a
    Bypass button; Curve's bypass drives the same parameter, fading over 15 ms.
*/
class NamLoaderNode final : public juce::AudioPluginInstance,
                            public Curve::HasLiveView,
                            public Curve::HasEffectPresets,
                            public Curve::HasSingleInput,
                            public juce::ChangeBroadcaster,
                            private juce::AudioProcessorParameter::Listener,
                            private juce::AsyncUpdater
{
public:
    NamLoaderNode();
    ~NamLoaderNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "NAM Loader"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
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
    /** The files it opens. */
    static constexpr const char* fileWildcard = "*.nam";
    static bool canOpen (const juce::File&);

    /** The models in a folder, in the order the Finder lists them. */
    static juce::Array<juce::File> listModels (const juce::File& folder);

    /** Message thread. Loads it (none: no model). Says so to change listeners. */
    void setFile (const juce::File&);
    juce::File getFile() const { return file; }

    /** The next (1) or previous (-1) model in the file's folder, round to the start or end; with
        no file, the first or last in the NAM folder chosen in Preferences. Message thread. */
    void step (int direction);

    /** What's loaded, for the window. */
    struct Info
    {
        enum class Status { none, loading, loaded, missing, unreadable };
        Status status = Status::none;
        NamDsp::Info model;
        juce::String error;        // why it couldn't be read
        double hostRate = 0.0;     // the session's rate it was loaded for
        int latency = 0;           // samples
    };
    Info getInfo() const;

    //==============================================================================
    enum class OutputMode { raw, normalized, calibrated };

    InternalParameter& getInputParameter() noexcept       { return *inputParam; }
    InternalParameter& getBassParameter() noexcept        { return *bassParam; }
    InternalParameter& getMiddleParameter() noexcept      { return *middleParam; }
    InternalParameter& getTrebleParameter() noexcept      { return *trebleParam; }
    InternalParameter& getOutputParameter() noexcept      { return *outputParam; }
    InternalParameter& getOutputModeParameter() noexcept  { return *outputModeParam; }
    InternalParameter& getSlimParameter() noexcept        { return *slimParam; }
    InternalParameter& getBypassParam() noexcept          { return *bypassParam; }
    InternalParameter& getNextParameter() noexcept        { return *nextParam; }
    InternalParameter& getPreviousParameter() noexcept    { return *previousParam; }

    /** For tests: waits until the loader has nothing left to do (up to the time given). */
    bool waitUntilLoaded (int milliseconds);

private:
    class Loader;

    void processStereo (juce::AudioBuffer<float>&);

    InternalParameter* add (std::unique_ptr<InternalParameter>);
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    void requestLoad (bool force);

    /** From the loader: the model to play next, or none (the input passes through). Replaces one
        offered before that hasn't been taken yet, which is deleted here. */
    void offer (std::unique_ptr<NamDsp::Model>);

    /** On the audio thread, at silence: takes what's offered, if there's room to hand back what it
        replaces. False if it couldn't yet. */
    bool takeOffer (bool onlyIfNone = false);

    /** For the loader: deletes what the audio thread has handed back. */
    void deleteRetired();

    void processChunk (float* left, float* right, int numInputs, int frames);

    InternalParameter* inputParam = nullptr;
    InternalParameter* bassParam = nullptr;
    InternalParameter* middleParam = nullptr;
    InternalParameter* trebleParam = nullptr;
    InternalParameter* outputParam = nullptr;
    InternalParameter* outputModeParam = nullptr;
    InternalParameter* slimParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* nextParam = nullptr;
    InternalParameter* previousParam = nullptr;

    juce::File file;

    // Loader to audio thread, and back
    juce::SpinLock handoff;
    std::unique_ptr<NamDsp::Model> offered;
    std::atomic<bool> hasOffer { false };
    std::atomic<bool> expecting { false };   // a model's loading: silence, rather than the input, until it's here
    static constexpr int maxRetired = 4;
    std::array<std::unique_ptr<NamDsp::Model>, maxRetired> retired;

    // The audio thread's, and prepareToPlay's
    std::unique_ptr<NamDsp::Model> current;
    enum class Dip { none, out, in };
    Dip dip = Dip::none;
    float dipGain = 1.0f;
    bool wasSilent = false;   // no model, and the last chunk silent as one was expected
    double inGain = 1.0, outGain = 1.0;
    std::array<NamDsp::ToneStack, 2> toneStacks;
    std::array<NamDsp::DcBlocker, 2> dcBlockers;
    std::vector<double> modelInput;
    std::array<std::vector<double>, 2> modelOutput;
    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> monoBuffer;             // both sides, for a mono output

    // The input, for the bypass, which is delayed as the model's resampling is, so it stays lined up
    // with parallel paths. The longest delay is far more than any rates give
    static constexpr int maxDryDelay = 4096;
    juce::AudioBuffer<float> dryRing;
    int dryWritten = 0;
    void pushDry (const float* left, const float* right, int frames) noexcept;
    void readDry (float* left, float* right, int frames) const noexcept;

    float bypassMix = 0.0f;        // 0 processing, 1 passing the input through

    std::unique_ptr<Loader> loader;   // after what it hands models to: goes first

    double preparedRate = 0.0;
    int preparedBlock = 0;
    std::atomic<int> playingLatency { 0 };
    std::atomic<bool> latencyToReport { false };   // the loader's thread passes it on, as posting a message takes a lock
    std::atomic<int> pendingSteps { 0 };
    double postedSlim = 0.0;                    // what the last load was asked for with
    std::atomic<bool> slimChanged { false };

    // Default, then the user's presets (see Curve::EffectPresets), which have the file as well as the controls:
    // Default leaves the file as it is. Loading one leaves bypass as it is, and doesn't step to another model
    Curve::EffectPresets presets { "NAM Loader", {}, { "bypass", "nextModel", "previousModel" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamLoaderNode)
};
