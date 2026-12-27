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
#include "ChordDsp.h"
#include "InternalParameter.h"

#include <mutex>

//==============================================================================
/**
    An internal AudioProcessor that names the chords in what's played through it, full mixes included,
    to play along to. It holds the audio back a few seconds, so each chord is worked out, and shown,
    before it's heard.

    The delay is reported as latency, so what else plays with the song, e.g. a click, stays in time with
    it. The graph doesn't hold back the instrument you're playing along on to match it, unless it's asked
    to or both come in through Audio Input (see AudioProcessorGraph::setLivePathsFirst()). Bypassed, it
    has none.

    It works out chords only while its window's open: the audio thread keeps the last few seconds of the
    input either way, and a thread of its own runs the detection on them (ChordDsp, ChordModel). When the
    window's opened it starts from a little before what's heard then, so the chords are there at once.
    The audio is delayed either way.
*/
class ChordsNode : public juce::AudioPluginInstance,
                   private juce::Thread,
                   private juce::AsyncUpdater,
                   private juce::Timer
{
public:
    ChordsNode();
    ~ChordsNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;      // forgets what it's held back, unless it's only been bypassed
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    /** Passes the audio through at once, but goes on keeping it and listening: turned back on, it
        carries on from what was heard its delay ago, with the chords ready, rather than from what was
        left when it was bypassed. */
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Chords"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return delayParam->get(); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    static constexpr float minDelay = 1.5f, maxDelay = 6.0f, defaultDelay = 3.0f;
    InternalParameter& getDelayParameter() noexcept    { return *delayParam; }    // seconds
    InternalParameter& getCapoParameter() noexcept     { return *capoParam; }     // an index into getCapoNames()
    InternalParameter& getSpellingParameter() noexcept { return *spellingParam; } // a ChordDsp::Accidentals

    /** No capo, one at each fret to 9, then a guitar tuned down 1 to 3 semitones. */
    static const juce::StringArray& getCapoNames();

    /** How far below what's heard the shapes played for it are, in semitones. */
    int getSemitonesDown() const noexcept;

    /** Listens while anything shows it. Message thread. */
    void addViewer();
    void removeViewer();

    enum class State { idle, loading, listening, failed };

    struct Snapshot
    {
        State state = State::idle;
        std::vector<ChordDsp::Detector::Change> changes;    // those since a little before what's heard now
        double heard = 0.0;                                 // where what's heard now is, on the changes' clock
        double settled = 0.0;                               // the chords are known up to here
        double tuning = 0.0;                                // cents from A4 = 440 Hz
        bool neuralEngine = false;
        bool bypassed = false;                              // so what's heard is ahead of the chords
        juce::String error;
    };

    /** What it's found, for its window. Message thread. */
    Snapshot getSnapshot() const;

    static constexpr double historySeconds = 40.0;          // how far back the snapshot's changes go

private:
    struct Loader;
    void run() override;
    void process (juce::AudioBuffer<float>&, bool bypassed) noexcept;
    double lookaheadFor (double delay) const noexcept;

    // The latency follows the delay and bypass, once they've settled: each change rebuilds the graph,
    // so not at every step as the delay's dragged
    int delaySamples (double sampleRate) const noexcept;
    void handleAsyncUpdate() override   { startTimer (250); }
    void timerCallback() override;
    std::atomic<int> wantedLatency { 0 };

    InternalParameter* delayParam = nullptr;
    InternalParameter* capoParam = nullptr;
    InternalParameter* spellingParam = nullptr;

    // The delay, on the audio thread. A new time is faded to, not jumped to. Only the newest `kept`
    // samples in the line count, so it's emptied without clearing it, which takes too long there
    juce::AudioBuffer<float> line;
    int writePosition = 0, currentDelay = 0, nextDelay = 0, fadeLength = 1, fadeLeft = 0, kept = 0;
    std::atomic<bool> emptyLine { false }, isBypassed { false };

    // The last of the input, summed to mono: a ring the audio thread always writes to, and the thread
    // reads from while it's listening, at a place of its own. Samples are counted as they're written, so
    // the detector's clock can be told from what's heard. The ring's replaced only in prepareToPlay(),
    // under its lock, which the audio thread never takes
    static constexpr double ringSeconds = 12.0, catchUpSeconds = 4.0;    // it starts that long before what's heard
    std::mutex ringLock;
    std::vector<std::atomic<float>> ring;
    std::atomic<int64_t> written { 0 }, validFrom { 0 };
    std::atomic<bool> listening { false }, restart { true };
    std::atomic<double> preparedRate { 0.0 };
    int viewers = 0;
    juce::WaitableEvent wake;

    mutable std::mutex lock;
    Snapshot published;
    int64_t publishedOrigin = 0;            // the sample the detector's clock starts at
    double publishedRate = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordsNode)
};
