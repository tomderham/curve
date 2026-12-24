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

#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>

//==============================================================================
/**
    Plays loops from the user's loop folders, in time with the preset's Transport. It has outputs
    only, as an instrument does: connected beside a chain, the graph adds it in.

    It has eight slots, each holding a loop and its level, filled from its window's browser, and one
    more for the browser's audition. Each slot's loop is read and rendered at the Transport's tempo
    ahead of time, on a worker thread (see LoopRender): drums by slices, pitched loops by Stretch.
    Loops with no known tempo, and slots not synced, play at their own speed (or faster or slower, as
    set). A tempo, pitch or speed change renders them again, and the audio thread crossfades to the
    new render in place.

    The clock: while the Transport plays, its position; a loop chosen then starts on the next bar (or
    beat, or at once: the launch setting), and the Transport stopping stops it, to start again with
    the Transport. Started while the Transport is stopped, it plays at once, free-running at the
    Transport's tempo, until the Transport starts, when it starts again from bar 1 with it.

    The audio thread never reads files, renders or frees: renders are made on the worker, handed over
    through atomics and freed on the message thread once the audio thread has let them go.

    Paused, a loop keeps its place, and plays on from there; in time, if the Transport's playing.

    MIDI-mappable through its parameters: Slot (choosing one plays it), Next, Previous, Stop/Play,
    Play/Pause, Level, and the Pitch, Speed, Sync and Time of what plays. Its state in a preset: the slots (one
    element, the loop set, kept apart so it can move into a set of its own), the launch setting, the
    level, and what the browser shows.
*/
class LoopPlayerNode final : public juce::AudioPluginInstance,
                             public juce::ChangeBroadcaster,
                             private juce::AudioProcessorParameter::Listener,
                             private juce::AsyncUpdater,
                             private juce::Timer
{
public:
    LoopPlayerNode();
    ~LoopPlayerNode() override;

    static constexpr int numSlots = 8;
    static constexpr int auditionSlot = numSlots;       // the browser's, not saved

    /** A loop: where it is, and what the library knew of it when it was chosen, so a slot plays
        without the library. */
    struct Loop
    {
        juce::String root;          // the library folder it's in
        juce::String path;          // from the root, with '/'
        juce::int64 size = 0;       // to know it again if it moves
        double tempo = 0;           // its own; 0 if not known: it plays at its own speed
        int beatsPerBar = 4;
        int kind = 0;               // Loops::Kind
        int keyRoot = -1;           // its key, for pitched loops: 0 is C; -1 not known
        bool keyMinor = false;
        double kickNote = 0;        // its kick's note (MIDI, with cents), for drum loops; 0 not known

        bool isEmpty() const                { return path.isEmpty(); }
        juce::File getFile() const;
        juce::String getName() const        { return path.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false); }
        bool operator== (const Loop& o) const { return root == o.root && path == o.path; }
        bool operator!= (const Loop& o) const { return ! operator== (o); }
    };

    /** A slot: its loop, its level, and its pitch: semitones and cents, and whether it follows the
        node's targets (the song's key for pitched loops, the kick's note for drums). */
    struct Slot
    {
        Loop loop;
        float level = 1.0f;
        int semitones = 0;
        float cents = 0.0f;
        bool follow = true;
        bool sync = true;           // to the Transport's tempo; if not, at its own, times speed
        float speed = 1.0f;         // not synced: 0.5 to 2
        float time = 1.0f;          // synced: 0.5 is half-time against the Transport, 2 double-time

        // The part that plays, as shares of the whole loop
        double rangeStart = 0.0, rangeEnd = 1.0;

        bool isWhole() const        { return rangeStart <= 0.0 && rangeEnd >= 1.0; }
    };

    /** A slot's loop, to draw: its loudest sample in each of many even steps through its cycle (the
        whole file, if its tempo isn't known). Made once when it's read. */
    struct Overview
    {
        std::vector<float> peaks;
        double seconds = 0;         // the file's length
        double beats = 0;           // the whole loop's, as it was recorded; 0 with no tempo known
    };

    enum class SlotState { empty, loading, ready, missing, failed };

    /** How a slot's loop is rendered. */
    enum class Rendering { none, slices, stretch, ownSpeed };

    struct SlotStatus
    {
        SlotState state = SlotState::empty;
        Rendering rendering = Rendering::none;
        double beats = 0;           // its cycle; 0 if it isn't synced
        double semitones = 0;       // the shift it's rendered at
        bool synced = false;        // to the Transport's tempo
        double speed = 1;           // how fast it plays, against its own tempo
        juce::String problem;       // why it's missing or failed
    };

    /** When a chosen loop starts, while another plays or the Transport runs. */
    enum class Launch { bar, beat, now };

    //==============================================================================
    // Message thread

    /** What's known of a slot's loop changed (a tempo detected or fixed, its key, its kick): taken,
        and rendered again if it makes a difference. Not if it's another loop. */
    void refreshSlot (int index, const Loop& loop);

    const Slot& getSlot (int index) const;
    SlotStatus getSlotStatus (int index) const;

    /** A slot's pitch: semitones (-12 to 12) and cents (-50 to 50), and whether it follows the
        targets. Rendered again, and crossfaded to in place if it's playing. */
    void setSlotPitch (int index, int semitones, float cents);
    void setSlotFollow (int index, bool follow);

    /** Whether a slot follows the Transport's tempo (if its own is known), and, if not, how fast it
        plays against its own (0.5 to 2; its pitch kept). Not synced, it starts at once and plays on
        when the Transport starts or stops. */
    void setSlotSync (int index, bool sync);
    void setSlotSpeed (int index, float speed);

    static constexpr float slowest = 0.5f, fastest = 2.0f;

    /** Synced, how it counts against the Transport: 0.5 (half-time), 1, or 2 (double-time). */
    void setSlotTime (int index, float time);

    /** The part of its loop a slot plays, round and round, as shares of the whole (0 to 1), and
        no shorter than shortestPart. From anywhere: the window keeps it to the beat. */
    void setSlotRange (int index, double start, double end);

    static constexpr double shortestPart = 0.05;    // seconds

    /** What's drawn of a slot's loop; null until it's been read. */
    std::shared_ptr<const Overview> getOverview (int index) const;

    /** How far through its part of the loop the slot playing is, 0 to 1; negative with none. */
    float getPlayPosition() const noexcept          { return playPosition.load (std::memory_order_relaxed); }

    /** The shift a slot plays at: its own, and its target's (see setSongKey(), setKickTarget()). */
    double getEffectiveSemitones (int index) const;

    /** The song's key, which pitched loops that follow are moved to (the nearest way); -1 none. */
    void setSongKey (int root, bool minor);
    int getSongKeyRoot() const                      { return songKeyRoot; }
    bool isSongKeyMinor() const                     { return songKeyMinor; }

    /** The note (a pitch class, 0 is C) drum loops that follow tune their kick to; -1 none. */
    void setKickTarget (int pitchClass);
    int getKickTarget() const                       { return kickTarget; }

    /** Puts a loop in a slot (an empty Loop clears it), and starts reading and rendering it. If the
        slot is playing, the new loop takes over at the next bar. Another loop plays whole. */
    void setSlot (int index, const Loop&);

    /** Puts a loop from the browser in a slot, to play as it does from there: with the browser's
        pitch and tempo settings, and the part of it that plays, if it's the one last played. */
    void keepInSlot (int index, const Loop&);

    /** Readies a loop from the browser without playing it, so it's drawn, can be set up, and plays
        at once when asked. Only while nothing plays. */
    void cue (const Loop&);
    void setSlotLevel (int index, float level);

    /** Empties every slot; what plays from one stops. */
    void emptySlots();

    /** Plays a slot (on the launch setting), and selects it. Playing the one playing restarts it. */
    void launch (int index);
    void stop();
    void next()                                     { step (1); }
    void previous()                                 { step (-1); }

    /** What a click on a slot, or its Play Slot parameter, does: stops it if it's playing or about
        to, plays it on if it's paused, otherwise plays it. */
    void playOrStopSlot (int index);

    /** What the window's Play button, or the Stop/Play parameter, does: stops whatever is playing
        or about to; otherwise plays the loop the controls act on: a slot's, or the one chosen in
        the browser, or the selected slot if none is chosen or its file is gone. */
    void playOrStop();

    /** Stops what plays where it is, to play on from there with resume(). Forgotten once anything
        else is chosen, or it's stopped. */
    void pause();

    /** Plays the loop paused, from where it was. With the Transport playing, a synced loop keeps in
        time: launching at once, it moves by up to half a beat; otherwise it waits for the point
        in the beat or bar it was paused at. */
    void resume();

    /** What the window's round button, or the Play/Pause parameter, does: pauses what plays, plays
        on what's paused, or plays as playOrStop() does. */
    void playOrPause();

    /** The slot paused (auditionSlot for the browser's), or -1; and where, as a share of its whole loop. */
    int getPausedSlot() const noexcept              { return pausedSlot.load(); }
    double getPausedPosition() const noexcept       { return pausedPosition.load(); }

    /** The loop chosen in the browser, kept with the preset, so it plays without the window. */
    void setChosenLoop (const Loop& loop)           { chosenLoop = loop; }
    const Loop& getChosenLoop() const               { return chosenLoop; }

    /** Plays a loop from the browser (on the launch setting), stretched to the Transport's tempo
        once it's rendered. False if it isn't there. */
    bool audition (const Loop&);
    void stopAudition();

    /** The slot sounding (auditionSlot for the browser's), or -1. */
    int getPlayingSlot() const noexcept             { return playingSlot.load(); }

    /** The slot waiting to start: for its render, the bar, or the Transport. -1 if none. */
    int getQueuedSlot() const noexcept              { return queuedSlot.load(); }

    /** Whether anything plays or waits to: what Stop stops. */
    bool isActive() const noexcept                  { return getPlayingSlot() >= 0 || getQueuedSlot() >= 0; }

    bool isAuditioning() const noexcept             { return getPlayingSlot() == auditionSlot || getQueuedSlot() == auditionSlot; }
    juce::File getAuditionFile() const              { return slots[(size_t) auditionSlot].loop.getFile(); }
    const Loop& getAuditionLoop() const             { return slots[(size_t) auditionSlot].loop; }

    /** The slot selected (the last one played), 0 to 7. */
    int getSelectedSlot() const                     { return slotParam->getIndex(); }

    Launch getLaunch() const                        { return (Launch) launchParam->getIndex(); }
    void setLaunch (Launch);

    /** The Transport's tempo and state, as last seen by the audio thread. */
    double getTransportTempo() const                { return transportTempo.load(); }
    bool isTransportPlaying() const                 { return transportPlaying.load(); }

    /** The slots as one element (the loop set), and back. */
    std::unique_ptr<juce::XmlElement> slotsToXml() const;
    void slotsFromXml (const juce::XmlElement&);

    /** What the browser shows and has chosen, kept with the preset. Its properties are the
        editor's to set (search, filters, sort, the chosen loop's root and path). */
    juce::ValueTree& getBrowserState()              { return browserState; }

    /** Changes when a saved state is loaded, and with it what the browser shows. */
    int getStatesLoaded() const noexcept            { return statesLoaded; }

    InternalParameter& getLevelParameter() noexcept { return *levelParam; }
    InternalParameter& getSlotParameter() noexcept  { return *slotParam; }

    /** Each acts when it's set on, then goes back off. */
    InternalParameter& getNextParameter() noexcept      { return *nextParam; }
    InternalParameter& getPreviousParameter() noexcept  { return *previousParam; }
    InternalParameter& getStopPlayParameter() noexcept  { return *stopParam; }
    InternalParameter& getPlayPauseParameter() noexcept { return *playPauseParam; }
    InternalParameter& getPlaySlotParameter (int index) { return *playSlotParams[(size_t) index]; }

    /** The semitones, speed and sync of the slot the window's controls act on, for MIDI. */
    InternalParameter& getPitchParameter() noexcept { return *pitchParam; }
    InternalParameter& getSpeedParameter() noexcept { return *speedParam; }
    InternalParameter& getSyncParameter() noexcept  { return *syncParam; }

    InternalParameter& getTimeParameter() noexcept  { return *timeParam; }

    /** The slot the window's pitch and tempo controls (and their parameters) act on: the one asked
        for with editSlot(), until something is launched; otherwise the one playing or about to (the
        browser's too), or the last one played. */
    int getControlSlot() const;
    void editSlot (int index);

    /** Takes the worker's renders, re-renders for a new tempo, and frees what the audio thread let
        go. Its timer calls it; tests may call it themselves. */
    void update();

    /** Waits for the worker to finish what it has to do (for tests). */
    bool waitUntilRendered (int timeoutMs);

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                 { return true; }
    const juce::String getName() const override     { return "Loop Player"; }
    bool acceptsMidi() const override               { return false; }
    bool producesMidi() const override              { return false; }
    double getTailLengthSeconds() const override    { return 0.0; }
    int getNumPrograms() override                   { return 1; }
    int getCurrentProgram() override                { return 0; }
    void setCurrentProgram (int) override           {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    void fillInPluginDescription (juce::PluginDescription& d) const override   { describe (d); }

    /** Its description, without making one, which starts a thread to read files with. */
    static void describe (juce::PluginDescription&);

    /** Longer files aren't played: they aren't loops, and would take a lot of memory. */
    static constexpr double longestSeconds = 120.0, longestRender = 1200.0;     // as read, and slowed down to a tempo
    static constexpr double maxFileRate = 768000.0;   // the highest sample rate a file is read at

private:
    //==============================================================================
    /** One cycle of a loop, ready to play: made on the worker, read by the audio thread, freed on
        the message thread. Never changed once handed over. */
    struct Render
    {
        juce::AudioBuffer<float> audio;     // stereo
        double beats = 0;                   // 0: not synced, plays at its own speed
        double tempo = 0;                   // what it was rendered for
        juce::uint64 loop = 0;              // which loop put in its slot (see wantedLoops)
        double semitones = 0;
        juce::int64 source = 0;             // which reading of which file it was made from
        double partStart = 0, partEnd = 1;  // the part of the whole loop it is
    };

    struct Voice
    {
        Render* render = nullptr;
        int slot = -1;
        juce::int64 position = 0;
        float gain = 0.0f, step = 0.0f;     // fading in (step > 0) or out (< 0)
        float level = 1.0f;                 // the slot's, as it was
        bool active() const noexcept        { return render != nullptr; }
    };

    struct Command
    {
        enum Type { launch, arm, stop, pause, resume } type = stop;
        int slot = -1;
    };

    // What the worker is asked to make, a slot each, and what it made
    struct Job
    {
        Loop loop;
        double tempo = 120.0, rate = 48000.0, semitones = 0.0, speed = 1.0, time = 1.0;
        double rangeStart = 0.0, rangeEnd = 1.0;
        bool sync = true;
        juce::uint64 generation = 0, loopId = 0;
    };

    struct Result
    {
        int slot = 0;
        juce::uint64 generation = 0;
        std::unique_ptr<Render> render;
        SlotStatus status;
        std::shared_ptr<const Overview> overview;
        juce::String movedTo;               // the path it was found at again, if it had moved
        bool searched = false;      // its folder, for a loop that wasn't where it was
    };

    class Worker;
    friend class Worker;

    //==============================================================================
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    void timerCallback() override                   { update(); }

    void step (int delta);
    void assign (int slot, const Loop&);
    void send (Command);
    void requestRender (int slot);
    void requestAll();
    void retire (Render*);
    void freeRetired (bool all);

    // Audio thread
    void takeCommands();
    void startVoice (int slot, Render*, double phaseBeats);
    void startResumed (int slot, Render*, double share);
    void fadeOut (Voice&);
    void renderVoices (juce::AudioBuffer<float>&, int start, int count);
    void publishUsed();

    //==============================================================================
    std::array<Slot, (size_t) numSlots + 1> slots;
    std::array<SlotStatus, (size_t) numSlots + 1> statuses;
    std::array<juce::uint64, (size_t) numSlots + 1> generations {};
    std::array<std::shared_ptr<const Overview>, (size_t) numSlots + 1> overviews;

    // Which loop each slot holds, counted as they're put in: a launch waits for that one's render,
    // rather than starting what the slot held before
    std::array<std::atomic<juce::uint64>, (size_t) numSlots + 1> wantedLoops {};

    // Handed to the audio thread: each slot's render, and its level
    std::array<std::atomic<Render*>, (size_t) numSlots + 1> published {};
    std::array<std::atomic<float>, (size_t) numSlots + 1> levels {};

    // Renders the audio thread may still hold: freed when it's done a block or two since, if it isn't
    struct Retired { Render* render; juce::uint64 block; };
    std::vector<Retired> retired;
    std::atomic<Render*> usedMain { nullptr }, usedOld { nullptr };
    std::atomic<juce::uint32> usedVersion { 0 };   // odd while the two are being changed
    std::atomic<juce::uint64> blocksDone { 0 };

    // Commands to the audio thread
    juce::AbstractFifo commandFifo { 64 };
    std::array<Command, 64> commands;

    // The worker
    std::mutex jobsLock;
    std::condition_variable jobsChanged;
    std::array<Job, (size_t) numSlots + 1> jobs;
    std::vector<Result> results;
    std::unique_ptr<Worker> worker;

    // The audio thread's own
    Voice main, old;
    int pendingSlot = -1;                   // to start
    double pendingBeat = -1.0;              // when, once its render is ready; -1 not worked out yet
    bool pendingNow = false;                // as soon as it's ready, whatever the launch setting
    double pendingFrom = -1.0;              // resumed: from where, as a share of its whole loop; -1 not
    int armedSlot = -1;                     // stopped with the Transport, to start with it again
    bool freeRunning = false;
    bool wasTransportPlaying = false;
    double expectedPpq = 0.0;               // where the Transport is next, if this node's run each block
    double clock = 0.0;                     // beats: the Transport's position, or free-running
    double anchor = 0.0;                    // the beat the main voice's cycle started on
    juce::LinearSmoothedValue<float> level { 1.0f };

    juce::uint64 pausedLoop = 0;            // which loop the slot paused held

    // Told to the message thread
    std::atomic<int> playingSlot { -1 }, queuedSlot { -1 };
    std::atomic<float> playPosition { -1.0f };
    std::atomic<int> pausedSlot { -1 };     // cleared by the message thread too, for when no audio runs
    std::atomic<double> pausedPosition { 0.0 };
    std::atomic<double> transportTempo { 120.0 };
    std::atomic<bool> transportPlaying { false };

    // Parameters
    InternalParameter* levelParam = nullptr;
    InternalParameter* slotParam = nullptr;
    InternalParameter* launchParam = nullptr;
    InternalParameter* nextParam = nullptr;
    InternalParameter* previousParam = nullptr;
    InternalParameter* stopParam = nullptr;
    InternalParameter* playPauseParam = nullptr;
    InternalParameter* pitchParam = nullptr;
    InternalParameter* speedParam = nullptr;
    InternalParameter* syncParam = nullptr;
    InternalParameter* timeParam = nullptr;
    std::array<InternalParameter*, (size_t) numSlots> playSlotParams {};
    std::array<std::atomic<int>, (size_t) numSlots> pressedSlots {};
    Loop chosenLoop;
    std::atomic<bool> speedMoved { false }, syncMoved { false }, timeMoved { false };
    int lastLaunched = auditionSlot;
    int editedSlot = -1;                    // see editSlot()
    std::atomic<int> pressedNext { 0 }, pressedPrevious { 0 }, pressedStop { 0 }, pressedPlayPause { 0 }, chosenSlot { -1 };
    std::atomic<bool> pitchMoved { false };
    std::atomic<bool> settingControlsQuietly { false }, wakeWanted { false };
    int songKeyRoot = -1, kickTarget = -1;
    bool songKeyMinor = false;
    void showControlsOf (int slot);
    void takeControlParameters();

    juce::ValueTree browserState { "BROWSER" };
    int statesLoaded = 0;
    double currentSampleRate = 48000.0;
    double renderedTempo = 120.0;           // what the slots were last asked to render at
    double renderedRate = 0.0;
    int missingCheckCountdown = 0;
    std::array<bool, (size_t) numSlots + 1> searchedFor {};     // a missing loop, since its folder was connected
    int lastShown = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopPlayerNode)
};
