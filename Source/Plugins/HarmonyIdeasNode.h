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
#include "ChordListener.h"
#include "HarmonyEngine.h"
#include "HarmonyLoop.h"
#include "HarmonyMidi.h"
#include "HarmonyPlayer.h"
#include "InternalParameter.h"

//==============================================================================
/**
    An internal AudioProcessor that listens to a loop played through it, or to chords played by MIDI, and suggests
    where to take them: a richer color, a chord or two swapped, or a new section. It plays the ideas too,
    in place of what comes through; otherwise its audio passes straight through.

    It listens when it's told to, until it has a loop, while its window's open (see ChordListener), and works
    the ideas out on a thread of its own (HarmonyEngine).
*/
class HarmonyIdeasNode : public juce::AudioPluginInstance
{
public:
    HarmonyIdeasNode();
    ~HarmonyIdeasNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Harmony Ideas"; }
    bool acceptsMidi() const override { return true; }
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
    /** The genres, in the order of the parameter's choices. The id is the one in the engine's data. */
    struct GenreName { const char* id; const char* name; const char* group; };
    static const std::vector<GenreName>& getGenres();
    static const juce::StringArray& getNearNames();
    static const juce::StringArray& getSectionNames();     // in the order of Harmony::Section
    static const juce::StringArray& getPlayingNames();     // and Harmony::Playing

    /** How a genre's played, as in the engine's data, which is read only once there are ideas to work out. */
    struct Sound { double richness; std::vector<double> rhythm; };
    static const Sound& getSound (int genre);

    static constexpr float minLevel = -30.0f, maxLevel = 6.0f;
    static constexpr double minTempo = 40.0, maxTempo = 240.0;

    InternalParameter& getGenreParameter() noexcept       { return *genreParam; }     // an index into getGenres()
    InternalParameter& getNearParameter() noexcept        { return *nearParam; }      // an index into getNearNames()
    InternalParameter& getLevelParameter() noexcept       { return *levelParam; }     // dB
    InternalParameter& getLoopFirstParameter() noexcept   { return *loopFirstParam; } // plays the loop before the idea
    InternalParameter& getMuteInputParameter() noexcept   { return *muteInputParam; } // while it plays
    InternalParameter& getDrumsParameter() noexcept       { return *drumsParam; }
    InternalParameter& getBassParameter() noexcept        { return *bassParam; }
    InternalParameter& getSectionParameter() noexcept     { return *sectionParam; }   // what the Go ideas are for: an index into getSectionNames()
    InternalParameter& getPlayingParameter() noexcept     { return *playingParam; }   // how chords are played: an index into getPlayingNames()

    /** Whether the genre has drums at all. */
    bool hasDrums() const                                 { return ! Harmony::Groove::forGenre (getGenres()[(size_t) genreParam->getIndex()].id).drums.empty(); }

    //==============================================================================
    // What's below is for the message thread

    /** The loop it goes by. */
    struct Loop
    {
        Harmony::Progression chords;    // none until there's a loop
        Harmony::Home home;
        bool homeIsChosen = false;      // rather than worked out
        double bpm = 100.0, beatsPerBar = 4.0;
        bool sixEight = false;          // bars of three quarters are 6/8 rather than 3/4
    };
    const Loop& getLoop() const noexcept        { return loop; }
    bool hasLoop() const noexcept               { return ! loop.chords.empty(); }

    /** Changes it, e.g. a chord put right, and works out new ideas. Its key's worked out again unless it's chosen. */
    void setLoop (Loop newLoop);
    void setTempo (double bpm);
    void setSixEight (bool);
    void setHome (const Harmony::Home&);
    void setHomeAutomatic();

    /** Forgets the loop, and listens for another in what's played from now on. */
    void listen();
    void stopListening();
    bool wantsToListen() const noexcept         { return listenWanted; }

    /** Goes by the chords heard so far, without waiting to be sure of them. */
    void useWhatsHeard();

    /** The next chord that's been played by MIDI, for putting it in. */
    std::optional<Harmony::PlayedChords::Played> takePlayedChord()    { return playedChords.take(); }

    /** It listens only while its window can be seen. */
    void setWindowVisible (bool);

    /** Call regularly while the window can be seen. */
    void update();

    struct Hearing
    {
        ChordListener::State state = ChordListener::State::idle;
        juce::String error;
        bool bypassed = false, hasAudio = false;
        bool isMidi = false;            // chords have come by MIDI, so it goes by those instead
        Harmony::FoundLoop soFar;       // the loop if it's heard one, else the last few chords
    };
    const Hearing& getHearing() const noexcept  { return hearing; }

    /** The ideas for the loop, a list for each Harmony::Kind, best first. */
    using Ideas = std::array<std::vector<Harmony::Idea>, 3>;
    const Ideas& getIdeas() const noexcept      { return ideas; }
    bool isThinking() const noexcept            { return wantedRequest != shownRequest; }
    int getIdeasNumber() const noexcept         { return wantedRequest; }        // a new one whenever they're worked out afresh
    bool isOnlyGoNew() const noexcept           { return onlyGoIsNew; }          // the last time, so the others are as they were
    const juce::String& getIdeasError() const noexcept    { return ideasError; }

    /** Goes up whenever the loop, the ideas or what's been heard so far changes. */
    int getRevision() const noexcept            { return revision; }

    //==============================================================================
    /** Plays the loop alone, or an idea, after the loop if that's set, round and round. */
    void playLoop();
    void playIdea (const Harmony::Idea&);

    /** Plays one chord, once, to hear what it is. */
    void playChord (const Harmony::Chord&);

    /** For an idea in another key: how the loop ends on the way there, from a bar before it changes. It's
        played before the idea, once, if the whole loop isn't. */
    Harmony::Progression leadInTo (const Harmony::Idea&) const;
    void stopPlaying();
    bool isPlaying() const noexcept             { return playing.load(); }

    /** The host's meter, for chords that aren't in a loop yet. */
    double beatsPerBarNow() const noexcept;
    bool isSixEightNow() const noexcept         { return meterTop.load() == 6 && meterBottom.load() == 8; }

    /** The chord that's sounding: its place in what's being played, or -1. */
    int getPlayingSpan() const noexcept;
    const Harmony::Score& getScore() const noexcept    { return shownScore; }

    /** Whether a part of the score is an idea rather than the loop. */
    bool isIdeaPart (int part) const noexcept   { return playsIdea && part == (int) shownScore.spans.back().part; }

    /** How chords would be played, for showing them. */
    std::vector<Harmony::Shape> shapesFor (const Harmony::Progression&);

    /** For tests: its data from somewhere else than the app's Resources. */
    static juce::File dataFileForTests;

private:
    class Worker;

    void loopChanged (bool byUser);
    void requestIdeas (bool onlyGo = false);
    void startPlaying (std::vector<Harmony::Score::Part>, bool isIdea, double repeatsFrom = 0.0);
    void sendScore (double fromBeat);
    std::vector<Harmony::Heard> heardChords (const ChordListener::Snapshot&) const;
    void followMidi();
    void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&, bool bypassed) noexcept;
    void followKeys (const juce::MidiBuffer&, int numSamples) noexcept;

    InternalParameter* genreParam = nullptr;
    InternalParameter* nearParam = nullptr;
    InternalParameter* levelParam = nullptr;
    InternalParameter* loopFirstParam = nullptr;
    InternalParameter* muteInputParam = nullptr;
    InternalParameter* drumsParam = nullptr;
    InternalParameter* bassParam = nullptr;
    InternalParameter* sectionParam = nullptr;
    InternalParameter* playingParam = nullptr;

    // The message thread's
    Loop loop;
    Hearing hearing;
    Harmony::LoopSettler settler;
    Harmony::PlayedChords playedChords;
    Ideas ideas;
    juce::String ideasError;
    Harmony::Voicer voicer;
    int revision = 0, wantedRequest = 0, shownRequest = 0, shownGenre = 0, shownNear = 0, shownSection = 0;
    bool onlyGoIsNew = false;
    bool windowVisible = false, listening = false, listenWanted = false, playsIdea = false;
    double lastHeard = 0.0, lastSettled = 0.0;
    juce::uint32 lastMoved = 0;
    std::vector<Harmony::Score::Part> parts;
    Harmony::Score shownScore;

    ChordListener listener;
    std::unique_ptr<Worker> worker;

    // To the audio thread: a score's left here for it to swap with the one it has, which is freed on the
    // message thread when the next is left
    struct Handover { std::unique_ptr<Harmony::Score> score; double fromBeat = 0.0; bool isNew = false; };
    juce::SpinLock handoverLock;
    Handover handover;
    std::atomic<bool> playing { false };
    std::atomic<int> playingGeneration { 0 };           // of the score last left for it, and
    std::atomic<int> heardGeneration { 0 };             // of the one it's playing
    std::atomic<double> playedBeat { 0.0 };
    std::atomic<int> meterTop { 4 }, meterBottom { 4 };
    std::atomic<bool> isBypassed { false };

    // From the audio thread: the keys each time they change. If there's no room, the next that fits says how they are
    static constexpr int mostKeyChanges = 512;
    std::array<Harmony::KeysHeld, mostKeyChanges> keyChanges;
    juce::AbstractFifo keyChangesFifo { mostKeyChanges };
    std::atomic<double> keysTime { 0.0 };               // the clock they're told by, in seconds

    // The audio thread's
    std::array<Harmony::Keys, 16> keysDown, keysRinging;        // for each MIDI channel
    juce::uint32 pedalsDown = 0;
    bool keysChanged = false;
    double keysClock = 0.0;
    std::unique_ptr<Harmony::Score> current;
    Harmony::Player player;
    juce::AudioBuffer<float> played;
    float levelNow = 0.0f, inputNow = 1.0f, fadeOut = 0.0f, fadeIn = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonyIdeasNode)
};
