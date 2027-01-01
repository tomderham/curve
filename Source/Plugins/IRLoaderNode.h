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
#include "ConvolutionDsp.h"
#include "SingleInput.h"
#include "WindowViews.h"

//==============================================================================
/**
    An internal AudioProcessor that plays an impulse response from a file: a guitar cabinet and
    its microphone, a room, a hall, a spring or plate, or anything else recorded or made as an IR
    (see ConvolutionDsp).

    WAV, AIFF, FLAC or CAF; mono, stereo, or true stereo (four channels: left to left, left to
    right, right to left, right to right). Brought to the session's sample rate when loaded. No
    latency, whatever the IR's length. The file's path is saved, not the file.

    Overload (what a speaker pushed hard adds, ahead of the IR), Length (a share of the IR, faded out), Pre-delay, Low Cut and High Cut, Width, Level, Auto
    Level (matches each IR's level), and Mix. ◀ ▶ step through the IRs in the file's folder, as
    parameters, so MIDI can do it too.

    Stereo or mono out, from a mono or stereo input. With no IR, or one that can't be read, the input
    passes through. It has its own bypass, so its window can have a Bypass button; Curve's bypass
    drives the same parameter. Switching it fades over 15 ms, and switching back on starts with
    nothing of what was playing before.
*/
class IRLoaderNode : public juce::AudioPluginInstance,
                           public Curve::HasWindowViews,
                           public Curve::HasEffectPresets,
                           public Curve::HasSingleInput,
                           public juce::ChangeBroadcaster,
                           private juce::AudioProcessorParameter::Listener,
                           private juce::AsyncUpdater
{
public:
    IRLoaderNode();
    ~IRLoaderNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "IR Loader"; }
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
    /** The files it opens. */
    static constexpr const char* fileWildcard = "*.wav;*.wave;*.aif;*.aiff;*.flac;*.caf";
    static bool canOpen (const juce::File&);

    /** The IRs in a folder, in the order the Finder lists them. */
    static juce::Array<juce::File> listIrs (const juce::File& folder);

    /** Message thread. Loads it (none: no IR). Says so to change listeners. */
    void setFile (const juce::File&);
    juce::File getFile() const { return file; }

    /** The next (1) or previous (-1) IR in the file's folder, round to the start or end; with no
        file, the first or last in the IR folder chosen in Preferences. Message thread. */
    void step (int direction);

    /** What's loaded, for the window. */
    struct Info
    {
        enum class Status { none, loading, loaded, missing, unreadable };
        Status status = Status::none;
        int numChannels = 0;
        double fileSampleRate = 0.0;
        double seconds = 0.0;
        bool cut = false;                 // longer than maxSeconds: the rest is left off
        std::vector<float> envelopeDb;    // its level over time, for a picture
        std::vector<float> responseDb;    // for one as short as a cabinet's, the picture instead: its frequency
                                          // response, with Length, before Low Cut and High Cut (see cutsDb())
    };
    Info getInfo() const;

    /** An IR that rings on for less than this is drawn as a frequency response: a cabinet and its microphone,
        which shape the tone, rather than a space, which has a tail. */
    static constexpr double cabinetSeconds = 0.15;
    static constexpr double responseLowHz = 50.0, responseHighHz = 20000.0;

    /** What Low Cut and High Cut, set to these, do at a frequency, in dB. */
    double cutsDb (double hz, double lowCutHz, double highCutHz) const;

    static constexpr double maxSeconds = 30.0;
    static constexpr double minFileRate = 1000.0, maxFileRate = 768000.0;   // the sample rates a file is read at

    //==============================================================================
    InternalParameter& getMixParameter() noexcept         { return *mixParam; }
    InternalParameter& getLengthParameter() noexcept      { return *lengthParam; }
    InternalParameter& getPreDelayParameter() noexcept    { return *preDelayParam; }
    InternalParameter& getLowCutParameter() noexcept      { return *lowCutParam; }
    InternalParameter& getHighCutParameter() noexcept     { return *highCutParam; }
    InternalParameter& getWidthParameter() noexcept       { return *widthParam; }
    InternalParameter& getLevelParameter() noexcept       { return *levelParam; }
    InternalParameter& getOverloadParameter() noexcept    { return *overloadParam; }
    InternalParameter& getAutoLevelParameter() noexcept   { return *autoLevelParam; }
    InternalParameter& getBypassParam() noexcept          { return *bypassParam; }
    InternalParameter& getNextParameter() noexcept        { return *nextParam; }
    InternalParameter& getPreviousParameter() noexcept    { return *previousParam; }

    /** Waits until the loader has nothing left to do (up to the time given). */
    bool waitUntilLoaded (int milliseconds);

    /** Rendering to a file, before the first block: waits for the IR, which is then heard from the
        first sample. */
    void settleForRender()    { waitUntilLoaded (10000); player.settle(); }

private:
    class Loader;

    void processStereo (juce::AudioBuffer<float>&);

    InternalParameter* add (std::unique_ptr<InternalParameter>);
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    void requestLoad();
    ConvolutionDsp::Settings currentSettings() const;

    InternalParameter* mixParam = nullptr;
    InternalParameter* lengthParam = nullptr;
    InternalParameter* preDelayParam = nullptr;
    InternalParameter* lowCutParam = nullptr;
    InternalParameter* highCutParam = nullptr;
    InternalParameter* widthParam = nullptr;
    InternalParameter* levelParam = nullptr;
    InternalParameter* autoLevelParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* nextParam = nullptr;
    InternalParameter* previousParam = nullptr;
    InternalParameter* overloadParam = nullptr;

    juce::File file;
    ConvolutionDsp::Player player;
    std::unique_ptr<Loader> loader;   // after the player: goes first

    double preparedRate = 0.0;
    int preparedInputs = 2;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> monoBuffer;                 // both sides, for a mono output
    std::atomic<int> pendingSteps { 0 };
    std::atomic<bool> lengthChanged { false };

    // Default, then the user's presets (see Curve::EffectPresets), which have the file as well as the controls:
    // Default leaves the file as it is. Loading one leaves bypass as it is, and doesn't step to another IR
    Curve::EffectPresets presets { "IR Loader", {}, { "bypass", "nextIr", "previousIr" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IRLoaderNode)
};
