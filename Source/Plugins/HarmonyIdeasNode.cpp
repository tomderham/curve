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

// The node's processing, its state, and what its window shows and changes. The window's in HarmonyIdeasEditor.cpp.

#include "HarmonyIdeasNode.h"
#include "FiniteInput.h"

using namespace Harmony;

//==============================================================================
// Works out the ideas for the latest request, giving up on one that's no longer wanted
class HarmonyIdeasNode::Worker final : private juce::Thread
{
public:
    Worker() : juce::Thread ("Harmony Ideas") {}
    ~Worker() override
    {
        signalThreadShouldExit();
        wake.signal();
        stopThread (-1);
    }

    struct Result { int number = 0; Ideas ideas; juce::String error; };

    void ask (int number, Request request)
    {
        {
            const juce::ScopedLock held (lock);
            wanted = std::move (request);
            wantedNumber.store (number);
        }
        if (! isThreadRunning())
            startThread();
        wake.signal();
    }

    /** The result for the request of this number, if it's done. */
    bool take (int number, Result& result)
    {
        const juce::ScopedLock held (lock);
        if (done.number != number)
            return false;
        result = std::move (done);
        done = {};
        return true;
    }

private:
    void run() override
    {
        Data data;
        const auto file = dataFileForTests != juce::File() ? dataFileForTests
                              : juce::File::getSpecialLocation (juce::File::currentApplicationFile).getChildFile ("Contents/Resources/Assets/HarmonyIdeas.txt");
        const bool isRead = data.read (file.loadFileAsString().toStdString());
        Engine engine (data);
        int number = 0;
        engine.shouldStop = [this, &number] { return threadShouldExit() || wantedNumber.load() != number; };

        while (! threadShouldExit())
        {
            if (wantedNumber.load() == number)
            {
                wake.wait (-1);
                continue;
            }

            Request request;
            {
                const juce::ScopedLock held (lock);
                request = wanted;
                number = wantedNumber.load();
            }

            Result result;
            result.number = number;
            if (! isRead) result.error = "Its data is missing from this copy of Curve";
            else for (auto& idea : engine.ideas (request))
                result.ideas[(size_t) idea.kind].push_back (std::move (idea));
            for (auto& kind : result.ideas)
                std::stable_sort (kind.begin(), kind.end(), [] (const Idea& a, const Idea& b) { return a.order < b.order; });

            const juce::ScopedLock held (lock);
            if (number == wantedNumber.load())
                done = std::move (result);
        }
    }

    juce::CriticalSection lock;
    Request wanted;
    Result done;
    std::atomic<int> wantedNumber { 0 };
    juce::WaitableEvent wake;
};

juce::File HarmonyIdeasNode::dataFileForTests;

//==============================================================================
HarmonyIdeasNode::HarmonyIdeasNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      listener ("Harmony Ideas listener", 8.0, 90.0, [] { return ChordListener::Timing { 0.0, 2.0 }; })
{
    const auto add = [this] (std::unique_ptr<InternalParameter> p)
    {
        auto* const raw = p.get();
        addHostedParameter (std::move (p));
        return raw;
    };

    juce::StringArray genreNames;
    for (const auto& g : getGenres()) genreNames.add (g.name);
    genreParam = add (InternalParameter::makeChoice ("genre", "Genre", genreNames, 0));
    nearParam = add (InternalParameter::makeChoice ("ideas", "Ideas", getNearNames(), 1));
    loopFirstParam = add (InternalParameter::makeBool ("loopFirst", "After My Loop", false));
    muteInputParam = add (InternalParameter::makeBool ("muteInput", "Mute Input", true));
    drumsParam = add (InternalParameter::makeBool ("drums", "Drums", true));
    bassParam = add (InternalParameter::makeBool ("bass", "Bass", true));

    InternalParameter::Options options;
    options.label = "dB";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + " dB"; };
    options.textToValue = [] (const juce::String& t) { return juce::jlimit (minLevel, maxLevel, t.getFloatValue()); };
    levelParam = add (std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (minLevel, maxLevel, 0.5f), 0.0f, options));
    sectionParam = add (InternalParameter::makeChoice ("section", "Section", getSectionNames(), 0));
    playingParam = add (InternalParameter::makeChoice ("chords", "Chords", getPlayingNames(), 0));
}

HarmonyIdeasNode::~HarmonyIdeasNode() = default;

const std::vector<HarmonyIdeasNode::GenreName>& HarmonyIdeasNode::getGenres()
{
    // Saved by id, so they can be put in another order
    static const std::vector<GenreName> genres {
        { "any", "Any Genre", "" },
        { "pop", "Pop", "Pop" }, { "K-pop", "K-Pop", "Pop" }, { "J-pop", "J-Pop", "Pop" }, { "city pop", "City Pop", "Pop" },
        { "soul & funk", "Soul and Funk", "Soul and R&B" }, { "R&B", "R&B", "Soul and R&B" }, { "neo-soul", "Neo-Soul", "Soul and R&B" }, { "gospel", "Gospel", "Soul and R&B" },
        { "jazz", "Jazz", "Jazz and Blues" }, { "blues", "Blues", "Jazz and Blues" },
        { "bossa nova", "Bossa Nova", "Latin, Caribbean and African" }, { "latin", "Latin", "Latin, Caribbean and African" }, { "flamenco", "Flamenco", "Latin, Caribbean and African" },
        { "reggae", "Reggae", "Latin, Caribbean and African" }, { "afrobeats", "Afrobeats", "Latin, Caribbean and African" },
        { "trance & EDM", "Trance and EDM", "Electronic and Hip-Hop" }, { "house", "House", "Electronic and Hip-Hop" }, { "UK garage", "UK Garage", "Electronic and Hip-Hop" },
        { "trap", "Trap", "Electronic and Hip-Hop" }, { "lo-fi hip hop", "Lo-Fi Hip-Hop", "Electronic and Hip-Hop" },
        { "rock", "Rock", "Rock and Folk" }, { "prog rock", "Prog Rock", "Rock and Folk" }, { "metal", "Metal", "Rock and Folk" }, { "folk & country", "Folk and Country", "Rock and Folk" },
        { "classical", "Classical", "Score and Classical" }, { "film score", "Film Score", "Score and Classical" }, { "game score", "Game Score", "Score and Classical" } };
    return genres;
}

const juce::StringArray& HarmonyIdeasNode::getNearNames()
{
    static const juce::StringArray names { "Familiar", "Mixed", "Surprising" };
    return names;
}

const juce::StringArray& HarmonyIdeasNode::getSectionNames()
{
    static const juce::StringArray names { "Any Section", "Pre-Chorus", "Chorus", "Bridge", "Ending" };
    return names;
}

const juce::StringArray& HarmonyIdeasNode::getPlayingNames()
{
    static const juce::StringArray names { "Genre's Own", "Rhythmic", "Held", "Arpeggio", "Offbeat" };
    return names;
}

const HarmonyIdeasNode::Sound& HarmonyIdeasNode::getSound (int genre)
{
    static const std::vector<Sound> sounds {
        { 1, { 0, 1.5, 2.5 } },
        { 0, { 0, 1.5, 2.5 } }, { 1.25, { 0, 1.5, 3 } }, { 1, { 0, 1.5, 2.5 } }, { 1.5, { 0, 1.5, 2.5 } },
        { 1, { 0, 1.5, 2.5 } }, { 1.25, { 0, 1.5, 2.75 } }, { 1.25, { 0, 1.75, 2.5 } }, { 1, { 0, 1, 2, 3 } },
        { 2, { 0, 1.67 } }, { 1, { 0, 1.67, 2.67 } },
        { 1.5, { 0, 1.5, 3 } }, { 1, { 0, 1.5, 2.5 } }, { 0, { 0, 1.5, 2, 3 } },
        { 0, { 1, 3 } }, { 1, { 0, 1.5, 2.75 } },
        { 0, { 0, 0.75, 1.5, 2.25, 3, 3.5 } }, { 1, { 0, 1.5, 2.75 } }, { 1.5, { 0, 1.5, 3.5 } },
        { 0, { 0, 2.5 } }, { 1.5, { 0, 1.75, 2.5 } },
        { 0, { 0, 1.5, 3 } }, { 0, { 0, 2, 4, 5.5 } }, { 0, { 0, 0.5, 1.5, 2, 2.5, 3.5 } }, { 0, { 0, 1, 2, 2.5, 3 } },
        { 0, { 0, 1, 2, 3 } }, { 0, { 0, 2 } }, { 0, { 0, 1.5, 3 } } };
    return sounds[(size_t) juce::jlimit (0, (int) sounds.size() - 1, genre)];
}

//==============================================================================
void HarmonyIdeasNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    listener.prepare (rate);
    player.prepare (rate);
    played.setSize (2, juce::jmax (32, samplesPerBlock));
    fadeOut = (float) (1.0 / (0.05 * rate));
    fadeIn = (float) (1.0 / (0.25 * rate));
    inputNow = 1.0f;
    levelNow = juce::Decibels::decibelsToGain (levelParam->get());
    if (playing.load())
        player.play (current.get());
}

void HarmonyIdeasNode::reset()
{
    listener.forget();
}

void HarmonyIdeasNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)            { process (buffer, midi, false); }
void HarmonyIdeasNode::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)    { process (buffer, midi, true); }

void HarmonyIdeasNode::followKeys (const juce::MidiBuffer& midi, int numSamples) noexcept
{
    const double rate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const auto leave = [this] (double time)
    {
        const auto write = keyChangesFifo.write (1);
        if (write.blockSize1 + write.blockSize2 == 0)
            return;
        Harmony::KeysHeld held;
        held.time = time;
        for (size_t i = 0; i < keysDown.size(); ++i) { held.down |= keysDown[i]; held.ringing |= keysRinging[i]; }
        keyChanges[(size_t) (write.blockSize1 > 0 ? write.startIndex1 : write.startIndex2)] = held;
        keysChanged = false;
    };

    for (const auto metadata : midi)
    {
        const auto m = metadata.getMessage();
        const int channel = m.getChannel() - 1;
        if (channel < 0 || channel == 9)        // drums
            continue;

        auto& down = keysDown[(size_t) channel];
        auto& ringing = keysRinging[(size_t) channel];
        const auto pedal = (juce::uint32) 1 << channel;
        if (m.isNoteOn())
        {
            down.set ((size_t) m.getNoteNumber());
            ringing.set ((size_t) m.getNoteNumber());
        }
        else if (m.isNoteOff())
        {
            down.reset ((size_t) m.getNoteNumber());
            if ((pedalsDown & pedal) == 0) ringing.reset ((size_t) m.getNoteNumber());
        }
        else if (m.isSustainPedalOn())          pedalsDown |= pedal;
        else if (m.isSustainPedalOff())         { pedalsDown &= ~pedal; ringing = down; }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            down.reset();
            ringing.reset();
        }
        else continue;

        keysChanged = true;
        leave (keysClock + juce::jlimit (0, juce::jmax (0, numSamples - 1), metadata.samplePosition) / rate);
    }
    keysClock += numSamples / rate;
    if (keysChanged)
        leave (keysClock);
    keysTime.store (keysClock, std::memory_order_release);
}

void HarmonyIdeasNode::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, bool bypassed) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    if (isSuspended())
        return;

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto t = position->getTimeSignature(); t.hasValue() && t->numerator > 0 && t->denominator > 0)
            {
                meterTop.store (t->numerator, std::memory_order_relaxed);
                meterBottom.store (t->denominator, std::memory_order_relaxed);
            }

    followKeys (midi, buffer.getNumSamples());
    const int numSamples = buffer.getNumSamples(), allChannels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());
    const int numChannels = juce::jmin (allChannels, 2);        // heard, and played into
    if (numSamples == 0 || numChannels == 0 || played.getNumSamples() == 0)
        return;

    isBypassed.store (bypassed, std::memory_order_relaxed);
    if (bypassed)
        playing.store (false);

    replaceNonFiniteSamples (buffer, numChannels);
    listener.push (buffer, numChannels);

    if (const juce::SpinLock::ScopedTryLockType held (handoverLock); held.isLocked() && handover.isNew)
    {
        std::swap (current, handover.score);
        player.play (bypassed ? nullptr : current.get(), handover.fromBeat);
        handover.isNew = false;
        playedBeat.store (handover.fromBeat);       // first, or the window could show the last one's place in it
        heardGeneration.store (playingGeneration.load());
    }
    else if (! playing.load() && player.isPlaying())
        player.play (nullptr);

    player.setHeard (drumsParam->isOn(), bassParam->isOn());

    // Bypassed, what's sounding fades out quickly rather than ringing on
    const float level = bypassed ? 0.0f : juce::Decibels::decibelsToGain (levelParam->get());
    if (bypassed && levelNow < 1.0e-4f && player.isSounding())
        player.reset();

    for (int done = 0; done < numSamples;)
    {
        const int count = juce::jmin (numSamples - done, played.getNumSamples());
        const float levelTo = levelNow + (level - levelNow) * juce::jmin (1.0f, (float) count * fadeOut);

        // What comes through gives way to it, and comes back once it's stopped
        const float inputTo = player.isPlaying() && muteInputParam->isOn() && ! bypassed ? 0.0f : 1.0f;
        if (! juce::exactlyEqual (inputNow, 1.0f) || ! juce::exactlyEqual (inputTo, 1.0f))
            for (int n = 0; n < count; ++n)
            {
                inputNow = inputTo < inputNow ? juce::jmax (inputTo, inputNow - fadeOut) : juce::jmin (inputTo, inputNow + fadeIn);
                for (int ch = 0; ch < allChannels; ++ch)
                    buffer.getWritePointer (ch)[done + n] *= inputNow;
            }

        if (player.isSounding())
        {
            played.clear (0, count);
            player.add (played.getWritePointer (0), played.getWritePointer (1), count, levelNow, levelTo);
            if (numChannels == 1)
            {
                buffer.addFrom (0, done, played, 0, 0, count, 0.5f);
                buffer.addFrom (0, done, played, 1, 0, count, 0.5f);
            }
            else for (int ch = 0; ch < 2; ++ch)
                buffer.addFrom (ch, done, played, ch, 0, count);
        }
        levelNow = levelTo;
        done += count;
    }
    playedBeat.store (player.getBeat(), std::memory_order_relaxed);

    // A chord that's played once has ended, unless there's something new to play
    if (playing.load() && ! player.isPlaying())
        if (const juce::SpinLock::ScopedTryLockType held (handoverLock); held.isLocked() && ! handover.isNew)
            playing.store (false);
}

//==============================================================================
double HarmonyIdeasNode::beatsPerBarNow() const noexcept
{
    // In sevens and fives, its beats are whichever notes the meter counts; in 6/8 a bar's three quarters
    const int top = meterTop.load(), bottom = meterBottom.load();
    const double quarters = top * 4.0 / bottom;
    for (int n : { 3, 5, 7 })
        if (juce::approximatelyEqual (quarters, (double) n) || (top == n && n != 3))
            return n;
    return 4.0;
}

void HarmonyIdeasNode::loopChanged (bool byUser)
{
    stopPlaying();
    if (hasLoop())
        listenWanted = false;
    if (hasLoop() && ! loop.homeIsChosen)
        loop.home = LoopFinding::keyOf (loop.chords, byUser);
    setWindowVisible (windowVisible);
    requestIdeas();
    ++revision;
    if (byUser)
        updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void HarmonyIdeasNode::setLoop (Loop newLoop)
{
    loop = std::move (newLoop);
    loopChanged (true);
}

void HarmonyIdeasNode::setTempo (double bpm)
{
    loop.bpm = juce::jlimit (minTempo, maxTempo, bpm);
    ++revision;
    if (isPlaying())
    {
        shownScore.bpm = loop.bpm;
        sendScore (playedBeat.load());
    }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void HarmonyIdeasNode::setSixEight (bool isSixEight)
{
    if (std::exchange (loop.sixEight, isSixEight) == isSixEight)
        return;
    stopPlaying();
    ++revision;
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void HarmonyIdeasNode::setHome (const Home& home)
{
    loop.home = home;
    loop.homeIsChosen = true;
    loopChanged (true);
}

void HarmonyIdeasNode::setHomeAutomatic()
{
    loop.homeIsChosen = false;
    loopChanged (true);
}

void HarmonyIdeasNode::listen()
{
    stopListening();
    loop = {};
    hearing = {};
    settler.reset();
    playedChords.forget();
    listener.forget();
    listenWanted = true;
    loopChanged (false);
}

void HarmonyIdeasNode::stopListening()
{
    listenWanted = false;
    setWindowVisible (windowVisible);
    ++revision;
}

void HarmonyIdeasNode::useWhatsHeard()
{
    if (! hearing.soFar.isValid())
        return;

    loop = {};
    loop.chords = hearing.soFar.chords;
    loop.bpm = juce::jlimit (minTempo, maxTempo, hearing.soFar.bpm);
    loop.beatsPerBar = beatsPerBarNow();
    loop.sixEight = isSixEightNow();
    keepWithinLimits (loop.chords, loop.beatsPerBar);       // or it wouldn't load again
    loopChanged (false);

    // Often found some time after it was asked to listen, but still a change to what's saved
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void HarmonyIdeasNode::setWindowVisible (bool isVisible)
{
    if (isVisible && ! windowVisible)
    {
        // What was played before it could be seen doesn't count
        followMidi();
        playedChords.reset();
    }
    windowVisible = isVisible;
    if (const bool shouldListen = isVisible && listenWanted; shouldListen != listening)
    {
        listening = shouldListen;
        if (listening)
        {
            // Its clock starts again
            settler.reset();
            lastSettled = lastHeard = 0.0;
            listener.addViewer();
        }
        else
            listener.removeViewer();
    }
}

std::vector<Heard> HarmonyIdeasNode::heardChords (const ChordListener::Snapshot& s) const
{
    static constexpr int qualities[] { minorTriad, triad, diminishedTriad, augmented, minor6, sixth, minor7, minorMajor7, major7, seven, diminished7, halfDiminished7, sus2, sus4 };
    static_assert (std::size (qualities) == ChordDsp::numQualities);

    std::vector<Heard> heard;
    for (size_t i = 0; i < s.changes.size(); ++i)
    {
        const auto& c = s.changes[i];
        const double end = i + 1 < s.changes.size() ? s.changes[i + 1].start : s.settled;
        if (end <= c.start)
            continue;

        // One it can't name is taken for the one before it going on
        if (c.chord == ChordDsp::unknownChord)
        {
            if (! heard.empty()) heard.back().end = end;
        }
        else if (ChordDsp::isChord (c.chord))
            heard.push_back ({ c.start, end, ChordDsp::rootOf (c.chord), qualities[ChordDsp::qualityOf (c.chord)] });
        else
            heard.push_back ({ c.start, end, -1, triad });
    }
    return heard;
}

void HarmonyIdeasNode::followMidi()
{
    const double time = keysTime.load (std::memory_order_acquire);
    {
        const auto read = keyChangesFifo.read (keyChangesFifo.getNumReady());
        read.forEach ([this] (int i) { playedChords.add (keyChanges[(size_t) i]); });
    }
    playedChords.advanceTo (time);
}

void HarmonyIdeasNode::update()
{
    followMidi();

    const bool isNewStyle = genreParam->getIndex() != shownGenre || nearParam->getIndex() != shownNear;
    if (hasLoop() && (isNewStyle || sectionParam->getIndex() != shownSection))
    {
        stopPlaying();
        requestIdeas (! isNewStyle);
        ++revision;
    }

    if (isThinking())
        if (Worker::Result result; worker != nullptr && worker->take (wantedRequest, result))
        {
            shownRequest = wantedRequest;
            ideas = std::move (result.ideas);
            ideasError = result.error;
            ++revision;
        }

    if (! listening)
        return;

    const auto s = listener.getSnapshot();
    const auto time = juce::Time::getMillisecondCounter();
    if (! juce::exactlyEqual (s.heard, lastHeard))
    {
        lastHeard = s.heard;
        lastMoved = time;
    }
    const bool hasAudio = time - lastMoved < 500, bypassed = isBypassed.load();
    if (s.state != hearing.state || s.error != hearing.error || bypassed != hearing.bypassed || hasAudio != hearing.hasAudio)
    {
        hearing.state = s.state;
        hearing.error = s.error;
        hearing.bypassed = bypassed;
        hearing.hasAudio = hasAudio;
        ++revision;
    }

    // Chords played by MIDI are sure, so once there are any it goes by those
    const bool isMidi = playedChords.hasChords();
    if (isMidi && ! hearing.isMidi)
    {
        hearing.isMidi = true;
        settler.reset();
        lastSettled = 0.0;
        ++revision;
    }
    const double settled = isMidi ? playedChords.getTime() : s.settled, beatsPerBar = beatsPerBarNow();

    // A few times a second is plenty. Once its clock's started again, what's settled goes back
    if ((! isMidi && s.state != ChordListener::State::listening) || (settled >= lastSettled && settled < lastSettled + 0.25))
        return;
    if (settled < lastSettled)
        settler.reset();
    lastSettled = settled;

    bool isSettled = false;
    FoundLoop soFar;
    if (isMidi)
    {
        const auto byHand = playedChords.findLoop (beatsPerBar);
        isSettled = byHand.isSettled;
        soFar = byHand.chords;
    }
    else
    {
        const auto heard = heardChords (s);
        isSettled = settler.update (heard, settled, beatsPerBar);
        soFar = settler.loop.isValid() && settler.isSteady ? settler.loop : lastOf (heard, 4, beatsPerBar);
    }
    if (soFar.chords != hearing.soFar.chords || soFar.home != hearing.soFar.home)
        ++revision;
    hearing.soFar = std::move (soFar);
    if (isSettled)
        useWhatsHeard();
}

void HarmonyIdeasNode::requestIdeas (bool onlyGo)
{
    // While the others are still being worked out, they're new too
    onlyGoIsNew = onlyGo && ! isThinking();
    if (onlyGoIsNew) ideas[(size_t) Kind::go].clear();
    else             ideas = {};
    ideasError = {};
    shownGenre = genreParam->getIndex();
    shownNear = nearParam->getIndex();
    shownSection = sectionParam->getIndex();
    shownRequest = ++wantedRequest;
    if (! hasLoop())
        return;

    --shownRequest;
    Request request;
    request.loop = Engine::normal (loop.chords, loop.beatsPerBar);
    request.home = loop.home;
    request.beatsPerBar = loop.beatsPerBar;
    request.genre = getGenres()[(size_t) shownGenre].id;
    request.near = (Near) shownNear;
    request.section = (Section) shownSection;
    request.richness = shownGenre == 0 ? Engine::richnessOf (loop.chords) : getSound (shownGenre).richness;
    request.wanted = { 6, 10, 18 };
    if (worker == nullptr)
        worker = std::make_unique<Worker>();
    worker->ask (wantedRequest, std::move (request));
}

//==============================================================================
std::vector<Shape> HarmonyIdeasNode::shapesFor (const Progression& chords)
{
    std::vector<Shape> shapes;
    double cost = 0.0;
    if (chords.empty() || ! voicer.voice (chords, 0, shapes, cost))
        return {};
    return shapes;
}

void HarmonyIdeasNode::playLoop()
{
    const auto chords = Engine::normal (loop.chords, loop.beatsPerBar);
    startPlaying ({ { chords, shapesFor (chords) } }, false);
}

void HarmonyIdeasNode::playIdea (const Idea& idea)
{
    std::vector<Score::Part> newParts;
    double repeatsFrom = 0.0;
    if (loopFirstParam->isOn())
    {
        const auto first = Engine::merged (Engine::normal (loop.chords, loop.beatsPerBar), idea.lead);
        newParts.push_back ({ first, shapesFor (first) });
    }
    else if (auto leadIn = leadInTo (idea); ! leadIn.empty())
    {
        const auto shapes = shapesFor (leadIn);
        repeatsFrom = beatsIn (leadIn);
        newParts.push_back ({ std::move (leadIn), shapes });
    }
    newParts.push_back ({ idea.prog, idea.shapes });
    startPlaying (std::move (newParts), true, repeatsFrom);
}

void HarmonyIdeasNode::playChord (const Chord& chord)
{
    const Progression one { chord.lasting (2.0) };
    auto score = Score::make ({ { one, shapesFor (one) } }, { 0.0 }, Groove::forGenre ("classical"), 4.0, 100.0, Playing::rhythm);
    if (score.spans.empty() || isBypassed.load())
        return;
    shownScore = std::move (score);
    shownScore.isOnce = true;
    playsIdea = false;
    sendScore (0.0);
}

Progression HarmonyIdeasNode::leadInTo (const Idea& idea) const
{
    if (idea.lead.empty() && ! idea.goesStraight)
        return {};

    auto end = Engine::merged (Engine::normal (loop.chords, loop.beatsPerBar), idea.lead);
    double extra = beatsIn (end) - beatsIn (idea.lead) - loop.beatsPerBar;
    while (! end.empty() && extra > 0.0)
    {
        if (end.front().beats > extra)
        {
            end.front().beats -= extra;
            break;
        }
        extra -= end.front().beats;
        end.erase (end.begin());
    }
    return end;
}

void HarmonyIdeasNode::startPlaying (std::vector<Score::Part> newParts, bool isIdea, double repeatsFrom)
{
    const int genre = genreParam->getIndex();
    auto score = Score::make (newParts, getSound (genre).rhythm, Groove::forGenre (getGenres()[(size_t) genre].id), loop.beatsPerBar, loop.bpm,
                              (Playing) playingParam->getIndex(), loop.sixEight);
    if (score.spans.empty() || isBypassed.load())
        return;
    shownScore = std::move (score);
    shownScore.repeatsFrom = repeatsFrom;
    playsIdea = isIdea;
    sendScore (0.0);
}

void HarmonyIdeasNode::sendScore (double fromBeat)
{
    auto score = std::make_unique<Score> (shownScore);
    {
        const juce::SpinLock::ScopedLockType held (handoverLock);
        std::swap (handover.score, score);
        handover.fromBeat = fromBeat;
        handover.isNew = true;
        playingGeneration.fetch_add (1);
        playing.store (true);
    }
}

void HarmonyIdeasNode::stopPlaying()
{
    const juce::SpinLock::ScopedLockType held (handoverLock);
    handover.isNew = false;
    playing.store (false);
}

int HarmonyIdeasNode::getPlayingSpan() const noexcept
{
    if (! isPlaying())
        return -1;
    return shownScore.spanAt (heardGeneration.load() == playingGeneration.load() ? playedBeat.load() : 0.0);
}

//==============================================================================
bool HarmonyIdeasNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    return ! in.isDisabled() && in == layouts.getMainOutputChannelSet();
}

void HarmonyIdeasNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "HarmonyIdeas";
    description.uniqueId = 0x48524D49; // "HRMI"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void HarmonyIdeasNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("HARMONY_IDEAS_SETTINGS");
    xml.setAttribute ("genre", getGenres()[(size_t) genreParam->getIndex()].id);
    xml.setAttribute ("ideas", nearParam->getIndex());
    xml.setAttribute ("level", levelParam->get());
    xml.setAttribute ("loopFirst", loopFirstParam->isOn());
    xml.setAttribute ("muteInput", muteInputParam->isOn());
    xml.setAttribute ("drums", drumsParam->isOn());
    xml.setAttribute ("bass", bassParam->isOn());
    xml.setAttribute ("section", sectionParam->getIndex());
    xml.setAttribute ("chords", playingParam->getIndex());

    if (hasLoop())
    {
        auto* const saved = xml.createNewChildElement ("LOOP");
        saved->setAttribute ("tonic", loop.home.tonic);
        saved->setAttribute ("mode", (int) loop.home.mode);
        saved->setAttribute ("keyChosen", loop.homeIsChosen);
        saved->setAttribute ("bpm", loop.bpm);
        saved->setAttribute ("beatsPerBar", loop.beatsPerBar);
        saved->setAttribute ("sixEight", loop.sixEight);
        for (const auto& c : loop.chords)
        {
            auto* const chord = saved->createNewChildElement ("CHORD");
            chord->setAttribute ("root", c.root);
            chord->setAttribute ("type", infoFor (c.quality).id);
            chord->setAttribute ("beats", c.beats);
            if (c.bass >= 0)
                chord->setAttribute ("bass", c.bass);
        }
    }
    copyXmlToBinary (xml, destData);
}

void HarmonyIdeasNode::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("HARMONY_IDEAS_SETTINGS"))
        return;

    int genre = 0;
    for (size_t i = 0; i < getGenres().size(); ++i)
        if (xml->getStringAttribute ("genre") == getGenres()[i].id)
            genre = (int) i;
    genreParam->set ((float) genre);
    nearParam->set ((float) juce::jlimit (0, 2, xml->getIntAttribute ("ideas", 1)));
    const auto level = (float) xml->getDoubleAttribute ("level", 0.0);
    levelParam->set (std::isfinite (level) ? juce::jlimit (minLevel, maxLevel, level) : 0.0f);
    loopFirstParam->set (xml->getBoolAttribute ("loopFirst", false) ? 1.0f : 0.0f);
    muteInputParam->set (xml->getBoolAttribute ("muteInput", true) ? 1.0f : 0.0f);
    drumsParam->set (xml->getBoolAttribute ("drums", true) ? 1.0f : 0.0f);
    bassParam->set (xml->getBoolAttribute ("bass", true) ? 1.0f : 0.0f);
    sectionParam->set ((float) juce::jlimit (0, getSectionNames().size() - 1, xml->getIntAttribute ("section")));
    playingParam->set ((float) juce::jlimit (0, getPlayingNames().size() - 1, xml->getIntAttribute ("chords")));

    Loop read;
    if (const auto* const saved = xml->getChildByName ("LOOP"))
    {
        const auto numberIn = [saved] (const char* name, double low, double high, double otherwise)
        {
            const double v = saved->getDoubleAttribute (name, otherwise);
            return std::isfinite (v) && v >= low && v <= high ? v : otherwise;
        };
        read.bpm = numberIn ("bpm", minTempo, maxTempo, 100.0);
        read.beatsPerBar = std::round (numberIn ("beatsPerBar", 3.0, 7.0, 4.0));
        read.home = { juce::jlimit (0, 11, saved->getIntAttribute ("tonic")), (Mode) juce::jlimit (0, 7, saved->getIntAttribute ("mode")) };
        read.homeIsChosen = saved->getBoolAttribute ("keyChosen");
        read.sixEight = saved->getBoolAttribute ("sixEight");

        for (const auto* c : saved->getChildWithTagNameIterator ("CHORD"))
        {
            Chord chord;
            chord.root = c->getIntAttribute ("root", -1);
            chord.quality = qualityFrom (c->getStringAttribute ("type").toStdString());
            chord.beats = std::round (c->getDoubleAttribute ("beats"));
            chord.bass = c->getIntAttribute ("bass", -1);
            if (chord.root < 0 || chord.root > 11 || chord.quality < 0 || ! (chord.beats >= 1.0) || chord.bass < -1 || chord.bass > 11
                || read.chords.size() >= mostChords || beatsIn (read.chords) + chord.beats > mostBeats)
            {
                read = {};      // one with chords missing isn't the loop it was
                break;
            }
            read.chords.push_back (chord);
        }
    }

    loop = std::move (read);
    const auto home = std::exchange (loop.homeIsChosen, true);      // as it was saved, however it was found
    loopChanged (false);
    loop.homeIsChosen = home;
}
