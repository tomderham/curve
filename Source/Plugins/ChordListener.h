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

#include <functional>
#include <mutex>

//==============================================================================
/**
    Works out the chords in audio as it's played, on a thread of its own (ChordDsp, ChordModel), for the
    plug-ins that show or use them.

    The audio thread keeps the last few seconds of the input all the time. The detection runs only while
    something shows it: when that starts, it goes from a little before what's heard then, so there are
    chords at once.
*/
class ChordListener : private juce::Thread
{
public:
    /** Both in seconds: how long ago what's heard now came in, if it's been held back; and how far past a
        moment it listens before settling its chord. */
    struct Timing { double heardAgo, lookahead; };

    /** It starts catchUp seconds before what's heard, and its snapshots go back `history` seconds. The
        timing is asked for on its thread and the message thread, and may change as it runs. */
    ChordListener (const juce::String& name, double catchUp, double history, std::function<Timing()> timing);
    ~ChordListener() override;

    //==============================================================================
    /** While there's no audio. */
    void prepare (double sampleRate);

    /** The input, as it comes. Audio thread. */
    void push (const juce::AudioBuffer<float>&, int numChannels) noexcept;

    /** What's been played so far doesn't count any more. Any thread. */
    void forget() noexcept;

    //==============================================================================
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
        bool bypassed = false;                              // for its owner to set
        juce::String error;
    };

    /** What it's found. Message thread. */
    Snapshot getSnapshot() const;

private:
    struct Loader;
    void run() override;

    const double catchUpSeconds, historySeconds;
    const std::function<Timing()> timing;

    // The last of the input, summed to mono: a ring the audio thread always writes to, and the thread
    // reads from while it's listening, at a place of its own. Samples are counted as they're written, so
    // the detector's clock can be told from what's heard. The ring's replaced only in prepare(), under
    // its lock, which the audio thread never takes
    static constexpr double ringSeconds = 12.0;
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordListener)
};
