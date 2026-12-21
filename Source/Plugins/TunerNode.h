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
#include "TunerDsp.h"

#include <array>
#include <mutex>

//==============================================================================
/**
    An internal AudioProcessor that tunes: it names the note it hears and how far off it is, for
    guitar, bass, and other instruments through a microphone. Mono in, mono out by default; the
    audio passes through unchanged, or muted, as a pedal tuner's footswitch does, and it can play
    a reference tone.

    It measures only while something shows it, its window or the menu bar panel (see
    addMeasurer()). Then the audio thread copies the input into a FIFO, and a thread of its own
    runs the pitch detection (TunerDsp) and publishes what it reads. Otherwise the audio thread
    copies nothing and that thread sleeps, so it costs nothing but its mute and tone. No latency.
    While everything that shows it can't be seen, as a window covered by others, the pitch
    detection pauses, but the tone, and the level it follows, go on (see hideMeasurer()).
*/
class TunerNode : public juce::AudioPluginInstance,
                  private juce::Thread,
                  private juce::AudioProcessorParameter::Listener,
                  private juce::AsyncUpdater
{
public:
    TunerNode();
    ~TunerNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Tuner"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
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
    InternalParameter& getMuteParameter() noexcept      { return *muteParam; }
    InternalParameter& getReferenceParameter() noexcept { return *referenceParam; }
    InternalParameter& getToneParameter() noexcept      { return *toneParam; }

    /** It measures while anything shows it: its window, or the menu bar panel. Message thread. */
    void addMeasurer();
    void removeMeasurer();

    /** A measurer that can't be seen for now, as a window covered by others or minimized: while
        none can be seen, it reads no pitch, but the tone goes on. Each hideMeasurer() is matched
        by a showMeasurer() before its removeMeasurer(). Message thread. */
    void hideMeasurer();
    void showMeasurer();

    /** What it reads, copied out for the window and the panel. Message thread. */
    struct Snapshot
    {
        TunerDsp::Reading reading;
        std::vector<int> stringNotes;      // Each string's note, with an instrument picked
        std::vector<double> stringCents;   // Each string's last steady reading, NaN until it has one or it's gone stale
        int pinnedString = -1;
        bool measuring = false;
    };
    void getSnapshot (Snapshot&) const;

    /** How long a string's mark lasts after it was last read: by then it may have drifted. */
    static constexpr double stringMarkSeconds = 120.0;

    /** Forgets how each string was last tuned, so the marks start afresh. */
    void clearStringMarks();

    /** Reads the nearest note whatever the instrument, e.g. for an intonation check, where the
        fretted note isn't one of the open strings. Keeps the string marks. */
    void setChromaticOverride (bool shouldOverride);

    //==============================================================================
    // Settings, saved with the preset. Message thread.
    static constexpr int chromatic = -1;
    int getInstrument() const noexcept { return instrument; }      // chromatic, an index into TunerDsp::instruments(), or customInstrument()
    static int customInstrument() noexcept { return (int) TunerDsp::instruments().size(); }
    void setInstrument (int index);
    juce::String getCustomStrings() const { return customStrings; }
    bool setCustomStrings (const juce::String& text);              // e.g. "E2 A2 D3 G3 B3 E4"; false if it doesn't parse
    juce::String getInstrumentName() const;

    int getTranspose() const noexcept { return transpose; }
    void setTranspose (int semitones);
    int getTemperament() const noexcept { return temperament; }
    void setTemperament (int index);
    int getRoot() const noexcept { return root; }
    void setRoot (int pitchClass);
    int getChannel() const noexcept { return channel; }            // 0 for the input's channels summed
    void setChannel (int newChannel) noexcept { channel.store (newChannel); }

    int getPinnedString() const noexcept { return pinnedString; }
    void setPinnedString (int index);

    bool getShowsWhenMuted() const noexcept { return showWhenMuted; }
    void setShowsWhenMuted (bool shouldShow) noexcept { showWhenMuted = shouldShow; }
    struct Size { int width = 460, height = 340; };
    Size getEditorSize() const noexcept { return editorSize; }
    void setEditorSize (int width, int height) noexcept { editorSize = { width, height }; }

    /** Sets the reference so that a note just read is in tune. */
    void learnReference (double hz);

    /** What it measures against, from the settings. */
    TunerDsp::Targets makeTargets() const;

    /** Brings its window forward when it's muted and puts it away again after, if it's set to.
        Each graph, which owns the windows, adds a handler for its own Tuners, keyed by itself, and
        removes it when it goes. Every handler is called, on the message thread. */
    using ShowHandler = std::function<void (TunerNode&, bool shouldShow)>;
    static void setShowHandler (const void* owner, ShowHandler handler);
    static void removeShowHandler (const void* owner);

    static constexpr float minReference = 415.0f, maxReference = 466.0f;
    static constexpr int minEditorWidth = 90, maxEditorWidth = 2000, minEditorHeight = 50, maxEditorHeight = 1400;

private:
    void run() override;
    void parameterValueChanged (int index, float newValue) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    void requestShow (bool shouldShow);
    void targetsChanged();

    InternalParameter* muteParam = nullptr;
    InternalParameter* referenceParam = nullptr;
    InternalParameter* toneParam = nullptr;

    // The input, from the audio thread to the tuner's thread
    static constexpr int fifoSize = 1 << 16;
    juce::AbstractFifo fifo { fifoSize };
    std::vector<float> fifoSamples = std::vector<float> ((size_t) fifoSize, 0.0f);
    std::vector<float> mono;
    std::atomic<bool> measuring { false }, restart { true };
    std::atomic<bool> reading { false };       // measuring, and something that shows it can be seen
    std::atomic<double> preparedRate { 0.0 };
    std::atomic<int> channel { 0 };
    int measurers = 0, hiddenMeasurers = 0;
    void updateReading();
    juce::WaitableEvent wake;

    // The tuner's thread's own
    TunerDsp::Tuner tuner;
    double tunerRate = 0.0;
    static constexpr int chunkSize = 4096;     // The most the tuner's thread takes from the FIFO at once

    // Settings into the tuner's thread, and what it reads out of it
    mutable std::mutex lock;
    TunerDsp::Targets pendingTargets;
    bool targetsPending = true;
    Snapshot published;

    // Mute and tone, on the audio thread
    float muteGain = 1.0f, toneGain = 0.0f;
    double tonePhase = 0.0, currentRate = 48000.0;
    std::atomic<double> toneHz { 440.0 };

    // The tone's level follows the playing, so it's never much louder than the instrument: the
    // loudest 50 ms of the last 10 s, RMS, in dB; silence doesn't count. On the audio thread
    static constexpr float toneStartDb = -36.0f, toneMinDb = -46.0f, toneMaxDb = -20.0f;
    static constexpr int levelWindows = 200;        // 10 s of 50 ms windows
    std::array<float, levelWindows> windowDb = [] { std::array<float, levelWindows> a {}; a.fill (-200.0f); return a; }();
    std::atomic<bool> resetLevels { false };       // Set when it starts measuring: what was heard before is stale
    int windowIndex = 0, windowSamples = 0;
    double windowSum = 0.0;
    float toneDb = toneStartDb;
    void measureLevel (const float* samples, int count);
    float toneTargetDb() const noexcept;

    int instrument = 0;                             // Guitar, Standard
    juce::String customStrings { "E2 A2 D3 G3 B3 E4" };
    int transpose = 0, temperament = 0, root = 0, pinnedString = -1;
    bool chromaticOverride = false;
    TunerDsp::Targets sentTargets;                  // The last sent, so other changes (mute, tone) don't resend
    std::vector<double> stringOffsets;              // The strings' cents with the marks shown, kept through a chromatic override
    std::vector<double> stringMarkTimes;           // When each string's mark was set, ms, under the lock
    bool showWhenMuted = false, shownForMute = false;
    Size editorSize;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerNode)
};
