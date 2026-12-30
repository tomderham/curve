/*  The Harmony Ideas plug-in without its window: audio passes through it untouched, it finds a loop while
    its window's open and stops listening once it has, works out ideas, plays them in place of the input
    without clicks, and saves and restores all of it, whatever's in the state.

    Built against Curve's own HarmonyIdeasNode.cpp (see run.sh), with a stand-in for the network, which
    names a major chord on the loudest note. The engine and the player are tested in tests/harmony-engine.
*/

#include "../../Source/Plugins/HarmonyIdeasNode.h"
#include "../../Source/Plugins/ChordModel.h"

#include <cmath>
#include <cstdio>
#include <limits>

juce::AudioProcessorEditor* HarmonyIdeasNode::createEditor() { return nullptr; }

struct ChordModel::Impl { std::string error; };
ChordModel::ChordModel() : impl (std::make_unique<Impl>()) {}
ChordModel::~ChordModel() = default;
static std::atomic<int> runsSoFar { 0 };
bool ChordModel::load (const std::string&, Use)            { return true; }
bool ChordModel::isOnNeuralEngine() const noexcept         { return false; }
const std::string& ChordModel::getError() const noexcept   { return impl->error; }
bool ChordModel::run (const float* features, float* out)
{
    using namespace ChordDsp;
    ++runsSoFar;
    for (int f = 0; f < numFrames; ++f)
    {
        const float* const row = features + f * numBins;
        const auto top = std::max_element (row, row + numBins);
        const int chord = *top < -7.0f ? noChord : (int) ((top - row + 1) / 2 % 12) * numQualities + majorTriad;
        for (int c = 0; c < numChords; ++c) out[f * numChords + c] = c == chord ? -0.05f : -6.0f;
    }
    return true;
}

static int failures = 0;

static void check (const juce::String& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.toRawUTF8());
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 512;

struct Rig
{
    HarmonyIdeasNode node;
    juce::AudioBuffer<float> buffer { 2, blockSize };
    juce::MidiBuffer midi;
    int64_t position = 0;
    std::vector<float> in, out;

    Rig() { node.prepareToPlay (rate, blockSize); }

    template <typename Signal>
    void play (double seconds, Signal&& signal, bool bypassed = false, bool inRealTime = false)
    {
        in.clear();
        out.clear();
        for (int64_t end = position + (int64_t) (seconds * rate); position < end; position += blockSize)
        {
            for (int n = 0; n < blockSize; ++n)
            {
                buffer.setSample (0, n, (float) signal (position + n));
                buffer.setSample (1, n, (float) signal (position + n));
                in.push_back (buffer.getSample (0, n));
            }
            if (bypassed) node.processBlockBypassed (buffer, midi); else node.processBlock (buffer, midi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
            if (inRealTime && position / blockSize % 24 == 0)       // sped up, but time for its thread to keep up
            {
                juce::Thread::sleep (30);
                node.update();
            }
        }
    }

    bool waitForIdeas()
    {
        for (int i = 0; i < 4000 && node.isThinking(); ++i) { juce::Thread::sleep (2); node.update(); }
        return ! node.isThinking();
    }

    /** Time for its thread to work out what's been played. */
    void waitToHear (size_t numChords)
    {
        for (int i = 0; i < 400 && node.getHearing().soFar.chords.size() < numChords && ! node.hasLoop(); ++i) { juce::Thread::sleep (5); node.update(); }
    }

    void setLoop (Harmony::Progression chords)
    {
        HarmonyIdeasNode::Loop loop;
        loop.chords = std::move (chords);
        loop.bpm = 120.0;
        node.setLoop (std::move (loop));
    }
};

static float peak (const std::vector<float>& x, double from = 0.0)
{
    float p = 0.0f;
    for (size_t i = (size_t) (from * rate); i < x.size(); ++i) p = std::max (p, std::abs (x[i]));
    return p;
}

static double tone (int64_t n)     { return 0.4 * std::sin (0.02 * (double) n); }
static double nothing (int64_t)    { return 0.0; }
static const Harmony::Progression amFCG { { 9, Harmony::minorTriad }, { 5, Harmony::triad }, { 0, Harmony::triad }, { 7, Harmony::triad } };

static void testListening()
{
    std::printf ("Listening\n");
    Rig rig;

    // C, F, A and G major, two seconds each, on their roots
    const auto song = [] (int64_t n)
    {
        static const int notes[] { 60, 65, 69, 67 };
        const int note = notes[n / (int64_t) (2 * rate) % 4];
        return 0.4 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * std::exp2 ((note - 69) / 12.0) * (double) n / rate);
    };
    rig.play (4.0, song, false, true);
    check ("passes the audio through to the sample", rig.in == rig.out);
    check ("doesn't listen with its window closed", runsSoFar.load() == 0);
    check ("no latency", rig.node.getLatencySamples() == 0);

    rig.node.setWindowVisible (true);
    rig.play (2.0, song, false, true);
    check ("nor until it's told to", runsSoFar.load() == 0);
    rig.node.listen();
    rig.play (6.0, song, false, true);
    rig.waitToHear (2);
    check ("shows the last few chords before it's sure", ! rig.node.hasLoop() && rig.node.getHearing().soFar.chords.size() >= 2);
    rig.play (28.0, song, false, true);
    juce::String found;
    for (const auto& c : rig.node.getLoop().chords) found << Harmony::nameOf (c, rig.node.getLoop().home) << "(" << c.beats << ") ";
    check ("finds the loop: " + found + juce::String (rig.node.getLoop().bpm, 1) + " BPM", rig.node.getLoop().chords.size() == 4 && std::abs (rig.node.getLoop().bpm - 120.0) < 2.0);
    check ("still passing the audio through to the sample", rig.in == rig.out);

    const int runs = runsSoFar.load();
    rig.play (6.0, song, false, true);
    juce::Thread::sleep (50);
    check ("then stops listening", runsSoFar.load() - runs <= 1);
    check ("and has ideas of each kind", rig.waitForIdeas() && ! rig.node.getIdeas()[0].empty() && ! rig.node.getIdeas()[1].empty() && ! rig.node.getIdeas()[2].empty());

    rig.node.listen();
    check ("listens again when it's asked to", ! rig.node.hasLoop() && rig.node.getIdeas()[1].empty());
    rig.play (7.0, song, false, true);
    rig.waitToHear (1);
    rig.node.stopListening();
    const int stopped = runsSoFar.load();
    rig.play (4.0, song, false, true);
    check ("stops when it's told to, with what it's heard", runsSoFar.load() - stopped <= 1 && ! rig.node.getHearing().soFar.chords.empty());
    struct Reports final : public juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { count += d.nonParameterStateChanged ? 1 : 0; }
        int count = 0;
    } reports;
    rig.node.addListener (&reports);
    rig.node.useWhatsHeard();
    rig.node.removeListener (&reports);
    check ("reporting it, so the preset's marked as edited", reports.count == 1);
    check ("and goes by what it's heard so far when it's told to", rig.node.hasLoop());
}

/** The input's silent under an idea on every channel, not only the two it plays on. */
static void testMoreChannels()
{
    std::printf ("More than two channels\n");
    HarmonyIdeasNode node;
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::quadraphonic());
    layout.outputBuses.add (juce::AudioChannelSet::quadraphonic());
    check ("four channels", node.setBusesLayout (layout));
    node.prepareToPlay (rate, blockSize);
    HarmonyIdeasNode::Loop loop;
    loop.chords = amFCG;
    loop.bpm = 120.0;
    node.setLoop (std::move (loop));

    juce::MidiBuffer midi;
    const auto lastBlock = [&]
    {
        juce::AudioBuffer<float> b (4, blockSize);
        for (int i = 0; i < 100; ++i)
        {
            for (int ch = 0; ch < 4; ++ch)
                juce::FloatVectorOperations::fill (b.getWritePointer (ch), 0.25f, blockSize);
            node.processBlock (b, midi);
        }
        return b;
    };
    auto b = lastBlock();
    check ("the input passes through", b.getSample (2, 0) == 0.25f && b.getSample (3, 0) == 0.25f);
    node.playLoop();
    b = lastBlock();
    check ("3 and 4 silent while it plays", b.getMagnitude (2, 0, blockSize) == 0.0f && b.getMagnitude (3, 0, blockSize) == 0.0f);
}

static void testPlaying()
{
    std::printf ("Playing\n");
    Rig rig;
    rig.setLoop (amFCG);
    check ("ideas for a loop that's typed in", rig.waitForIdeas() && rig.node.getIdeas()[1].size() == 10 && rig.node.getIdeas()[2].size() == 18);
    const auto idea = rig.node.getIdeas()[2][0];
    check ("the loop isn't played first unless it's asked for", ! rig.node.getLoopFirstParameter().isOn());
    rig.node.getLoopFirstParameter().set (1.0f);

    rig.play (1.0, tone);
    rig.node.playIdea (idea);
    const int first = rig.node.getPlayingSpan();
    rig.play (3.0, tone);
    check ("starts with your loop", first == 0 && ! rig.node.isIdeaPart (rig.node.getScore().spans[(size_t) rig.node.getPlayingSpan()].part));
    rig.play (5.5, nothing);
    check ("then the idea", rig.node.isIdeaPart (rig.node.getScore().spans[(size_t) rig.node.getPlayingSpan()].part));
    const float level = peak (rig.out);
    check ("loud enough: " + juce::String (level, 3), level > 0.1f && level < 0.9f);

    // Without the loop, one in another key is led into, once
    rig.node.getLoopFirstParameter().set (0.0f);
    const auto& go = rig.node.getIdeas()[2];
    const auto far = std::find_if (go.begin(), go.end(), [] (const Harmony::Idea& i) { return i.from == Harmony::Idea::From::middle && ! i.lead.empty(); });
    check ("some leave for another key from halfway", far != go.end());
    const auto leadIn = rig.node.leadInTo (*far);
    juce::String names;
    for (const auto& c : leadIn) names << Harmony::nameOf (c, far->home) << "(" << c.beats << ") ";
    check ("a plain loop's led by a bar of its own and two of the new key's five: " + names, leadIn.size() == 2 && leadIn[0].root == 5 && ! leadIn[0].isNew && leadIn[1].isNew && std::abs (Harmony::beatsIn (leadIn) - 12.0) < 0.001);
    rig.node.playIdea (*far);
    rig.play (1.0, nothing);
    const bool ledIn = ! rig.node.isIdeaPart (rig.node.getScore().spans[(size_t) rig.node.getPlayingSpan()].part);
    rig.play (5.5, nothing);
    bool stays = true;
    for (int i = 0; i < 30; ++i)
    {
        rig.play (0.5, nothing);
        stays = stays && rig.node.isIdeaPart (rig.node.getScore().spans[(size_t) rig.node.getPlayingSpan()].part);
    }
    check ("played once, then the idea round and round", ledIn && stays);

    // One that goes straight to another key has the loop's last bar before it, to be heard as a change
    const auto straight = std::find_if (go.begin(), go.end(), [] (const Harmony::Idea& i) { return i.goesStraight; });
    check ("some go straight there", straight != go.end());
    if (straight != go.end())
    {
        const auto before = rig.node.leadInTo (*straight);
        check ("after the last bar of the loop", before.size() == 1 && before[0].root == 7 && ! before[0].isNew && std::abs (before[0].beats - 4.0) < 0.001);
    }

    // Another section changes only the ideas for one
    rig.node.stopPlaying();
    const auto swaps = rig.node.getIdeas()[1];
    rig.node.getSectionParameter().set ((float) Harmony::Section::ending);
    rig.node.update();
    check ("the others stay while it's worked out", rig.node.isOnlyGoNew() && rig.node.getIdeas()[1].size() == swaps.size() && rig.node.getIdeas()[2].empty());
    rig.waitForIdeas();
    const auto& ends = rig.node.getIdeas()[2];
    bool same = rig.node.getIdeas()[1].size() == swaps.size();
    for (size_t i = 0; same && i < swaps.size(); ++i) same = rig.node.getIdeas()[1][i].prog == swaps[i].prog;
    check ("and after", same);
    check ("endings come to rest", ! ends.empty() && std::all_of (ends.begin(), ends.end(), [] (const Harmony::Idea& i) { return i.prog.back().root == 9; }));

    // How the chords are played
    rig.node.getPlayingParameter().set ((float) Harmony::Playing::held);
    rig.node.playLoop();
    check ("held when that's asked for", std::any_of (rig.node.getScore().notes.begin(), rig.node.getScore().notes.end(), [] (const auto& n) { return n.isHeld; }));
    rig.node.playChord (amFCG[0]);
    check ("but a chord that's clicked is struck", std::count_if (rig.node.getScore().notes.begin(), rig.node.getScore().notes.end(), [] (const auto& n) { return ! n.isBass && ! n.isHeld && n.at < 0.01; }) == 4);
    rig.node.stopPlaying();

    // What it adds is what's left once the input's gone
    Rig with, without;
    for (auto* r : { &with, &without }) { r->setLoop (amFCG); r->node.playLoop(); }
    with.play (4.0, tone);
    without.play (4.0, nothing);
    float left = 0.0f;
    for (size_t i = (size_t) (0.1 * rate); i < with.out.size(); ++i) left = std::max (left, std::abs (with.out[i] - without.out[i]));
    check ("the input's silent under it", left < 1.0e-6f);
    with.node.getMuteInputParameter().set (0.0f);
    with.play (1.0, tone);
    without.play (1.0, nothing);
    left = 0.0f;
    for (size_t i = (size_t) (0.5 * rate); i < with.out.size(); ++i) left = std::max (left, std::abs (with.out[i] - without.out[i] - with.in[i]));
    check ("or left on", left < 1.0e-6f);

    // No jump as the input goes and comes back. A drum's hit is one, so without them
    with.node.getDrumsParameter().set (0.0f);
    with.node.stopPlaying();
    with.play (4.0, tone);
    with.node.getMuteInputParameter().set (1.0f);
    float step = 0.0f;
    with.node.playLoop();
    with.node.getLevelParameter().set (-30.0f);
    with.play (1.0, tone);
    auto all = with.out;
    with.node.stopPlaying();
    with.play (4.0, tone);
    all.insert (all.end(), with.out.begin(), with.out.end());
    for (size_t i = 1; i < all.size(); ++i) step = std::max (step, std::abs (all[i] - all[i - 1]));
    check ("biggest step as it's faded: " + juce::String (step, 4), step < 0.02f);
    with.node.getDrumsParameter().set (1.0f);
    check ("and the input's back to the sample", std::equal (with.in.end() - 48000, with.in.end(), with.out.end() - 48000));

    with.node.getLevelParameter().set (0.0f);
    with.node.playLoop();
    with.play (1.0, nothing);
    const int before = with.node.getPlayingSpan();
    with.play (1.2, nothing);
    with.node.setTempo (90.0);
    with.play (0.1, nothing);
    check ("a new tempo carries on from where it was", before == 0 && with.node.getPlayingSpan() == 1);

    with.node.getGenreParameter().set (10.0f);
    with.node.update();
    check ("another genre stops it, and has it think again", ! with.node.isPlaying() && with.node.isThinking());
    check ("and has other ideas", with.waitForIdeas() && ! with.node.getIdeas()[1].empty());

    with.node.playLoop();
    with.play (0.5, tone);
    with.play (0.5, tone, true);
    check ("bypassed, it stops", ! with.node.isPlaying());
    with.play (3.0, tone, true);
    check ("and passes the audio through", std::equal (with.in.end() - 24000, with.in.end(), with.out.end() - 24000));
    with.play (0.1, tone);

    // Left for it to play just before it's bypassed
    with.node.playLoop();
    with.play (0.3, nothing, true);
    float heardBypassed = 0.0f;
    for (float v : with.out) heardBypassed = std::max (heardBypassed, std::abs (v));
    check ("asked for just before it's bypassed, it isn't heard", heardBypassed == 0.0f && ! with.node.isPlaying());
    with.play (0.1, nothing);

    with.node.playLoop();
    with.play (0.5, nothing);
    with.play (1.0, nothing, true);
    float tail = 0.0f;
    for (size_t n = with.out.size() / 2; n < with.out.size(); ++n) tail = std::max (tail, std::abs (with.out[n]));
    check ("bypassed as it plays, it's silent within half a second", tail == 0.0f);
    with.play (0.1, nothing);

    // Changed all the time, in blocks of other sizes than it was told of
    juce::Random random (1);
    bool finite = true;
    for (int i = 0; i < 400; ++i)
    {
        switch (random.nextInt (6))
        {
            case 0: with.node.playLoop(); break;
            case 1: with.node.stopPlaying(); break;
            case 2: if (const auto& ideas = with.node.getIdeas()[(size_t) random.nextInt (3)]; ! ideas.empty()) with.node.playIdea (ideas[(size_t) random.nextInt ((int) ideas.size())]); break;
            case 3: with.node.setTempo (random.nextInt (300)); break;
            case 4: with.node.update(); break;
            default: with.node.prepareToPlay (random.nextBool() ? 44100.0 : 96000.0, 64); break;
        }
        juce::AudioBuffer<float> b (2, 1 + random.nextInt (3000));
        for (int n = 0; n < b.getNumSamples(); ++n) { b.setSample (0, n, random.nextInt (500) == 0 ? std::numeric_limits<float>::quiet_NaN() : 0.1f); b.setSample (1, n, 0.1f); }
        with.node.processBlock (b, with.midi);
        for (int n = 0; n < b.getNumSamples(); ++n) finite = finite && std::isfinite (b.getSample (0, n)) && std::abs (b.getSample (0, n)) < 1.5f;
    }
    check ("survives everything at once", finite);
}

static void testOneChord()
{
    std::printf ("One chord\n");
    Rig rig;
    const auto nothing = [] (int64_t) { return 0.0; };
    rig.node.playChord ({ 0, Harmony::triad });
    check ("starts", rig.node.isPlaying());
    rig.play (0.5, nothing);
    float peak = 0.0f;
    for (float x : rig.out) peak = std::max (peak, std::abs (x));
    check ("is heard", peak > 0.05f && rig.node.isPlaying());
    rig.play (3.0, nothing);
    check ("ends by itself", ! rig.node.isPlaying());
    rig.play (3.0, nothing);
    peak = 0.0f;
    for (float x : rig.out) peak = std::max (peak, std::abs (x));
    check ("and stays ended", peak < 0.0005f);
    rig.node.playChord ({ 7, Harmony::seven });
    rig.play (0.5, nothing);
    check ("and can be followed by another", rig.node.isPlaying());
}

static void testMidi()
{
    std::printf ("Chords by MIDI\n");
    Rig rig;
    const std::vector<std::vector<int>> chords { { 45, 60, 64, 69 }, { 41, 60, 65, 69 }, { 48, 60, 64, 67 }, { 43, 59, 62, 67 } };
    const auto send = [&rig] (const std::vector<int>& notes, bool on, int channel = 1)
    {
        rig.midi.clear();
        for (int n : notes) rig.midi.addEvent (on ? juce::MidiMessage::noteOn (channel, n, 0.8f) : juce::MidiMessage::noteOff (channel, n), 100);
        rig.play ((double) blockSize / rate, tone);
        rig.midi.clear();
    };
    const auto follow = [&rig] (double seconds)
    {
        for (double t = 0.0; t < seconds; t += 0.05) { rig.play (0.05, tone); rig.node.update(); }
    };
    const auto putIn = [&rig]
    {
        juce::String names;
        while (const auto c = rig.node.takePlayedChord()) names << Harmony::nameOf (c->chord, {}) << " ";
        return names.trim();
    };

    check ("takes MIDI, and sends none on", rig.node.acceptsMidi() && ! rig.node.producesMidi());

    // With its window closed, more than there's room for, and one left held
    for (int i = 0; i < 700; ++i) send (chords[(size_t) i % 4], i % 2 == 0);
    send ({ 45, 60, 64, 69, 41, 65, 43, 59, 62, 67, 48 }, false);
    rig.node.setWindowVisible (true);
    follow (0.5);
    check ("what's played with its window closed doesn't count", putIn().isEmpty() && ! rig.node.hasLoop());

    send (chords[0], true);
    follow (0.4);
    send (chords[0], false);
    follow (0.3);
    send (chords[1], true, 10);
    follow (0.4);
    send (chords[1], false, 10);
    check ("a chord's put in, but not from drums", putIn() == "Am" && ! rig.node.hasLoop());

    rig.node.listen();
    const auto from = rig.position;
    for (int i = 0; i < 8; ++i)
    {
        send (chords[(size_t) i % 4], true);
        follow (1.9);
        send (chords[(size_t) i % 4], false);
        follow (0.1 - blockSize * 2 / rate);
    }
    const double bpm = 32.0 * 60.0 * rate / (double) (rig.position - from);
    check ("listening, it goes by those", rig.node.getHearing().isMidi && rig.node.getHearing().soFar.chords.size() >= 3);
    for (int i = 0; i < 100 && ! rig.node.hasLoop(); ++i) follow (0.1);
    const auto& loop = rig.node.getLoop();
    juce::String found;
    for (const auto& c : loop.chords) found << Harmony::nameOf (c, loop.home) << "(" << c.beats << ") ";
    check ("and finds the loop once it's stopped: " + found + juce::String (loop.bpm, 1) + " BPM", found == "Am(4) F(4) C(4) G(4) " && std::abs (loop.bpm - bpm) < 3.0);
    check ("the audio's untouched", rig.in == rig.out);
    rig.node.listen();
    follow (0.5);
    check ("listens to either again", ! rig.node.getHearing().isMidi);

    // Everything at once, for the sanitizer
    juce::Random random (2);
    for (int i = 0; i < 3000; ++i)
    {
        rig.midi.clear();
        for (int e = random.nextInt (6); --e >= 0;)
        {
            const int channel = 1 + random.nextInt (16);
            const juce::MidiMessage any[] { juce::MidiMessage::noteOn (channel, random.nextInt (128), 1.0f), juce::MidiMessage::noteOff (channel, random.nextInt (128)), juce::MidiMessage::controllerEvent (channel, 64, random.nextInt (128)),
                                            juce::MidiMessage::allNotesOff (channel), juce::MidiMessage::pitchWheel (channel, 0), juce::MidiMessage::midiClock() };
            rig.midi.addEvent (any[random.nextInt (6)], random.nextInt (blockSize * 2));
        }
        rig.play ((double) blockSize / rate, nothing);
        if (random.nextInt (4) == 0) rig.node.update();
        if (random.nextInt (300) == 0) rig.node.listen();
    }
    check ("survives any MIDI", true);
}

static void testState()
{
    std::printf ("State\n");
    Rig a, b;
    HarmonyIdeasNode::Loop loop;
    loop.chords = amFCG;
    loop.chords[2].bass = 4;
    loop.chords[1].beats = 2;
    loop.bpm = 93.5;
    loop.beatsPerBar = 3;
    loop.sixEight = true;
    a.node.setLoop (loop);
    a.node.setHome ({ 0, Harmony::Mode::lydian });
    a.node.getGenreParameter().set (7.0f);
    a.node.getNearParameter().set (2.0f);
    a.node.getLevelParameter().set (-6.0f);
    a.node.getLoopFirstParameter().set (0.0f);
    a.node.getDrumsParameter().set (0.0f);
    a.node.getSectionParameter().set (3.0f);
    a.node.getPlayingParameter().set (2.0f);
    juce::MemoryBlock state;
    a.node.getStateInformation (state);
    b.node.setStateInformation (state.getData(), (int) state.getSize());
    const auto& back = b.node.getLoop();
    check ("the loop, its key, tempo and meter come back", back.chords == loop.chords && back.home == Harmony::Home { 0, Harmony::Mode::lydian } && back.homeIsChosen
           && juce::approximatelyEqual (back.bpm, 93.5) && juce::approximatelyEqual (back.beatsPerBar, 3.0) && back.sixEight);
    check ("the section and how it's played", b.node.getSectionParameter().getIndex() == 3 && b.node.getPlayingParameter().getIndex() == 2);
    check ("and the settings", b.node.getGenreParameter().getIndex() == 7 && b.node.getNearParameter().getIndex() == 2 && std::abs (b.node.getLevelParameter().get() + 6.0f) < 0.01f && ! b.node.getLoopFirstParameter().isOn()
           && ! b.node.getDrumsParameter().isOn() && b.node.getBassParameter().isOn());
    check ("and there are ideas for it", b.waitForIdeas() && ! b.node.getIdeas()[1].empty());

    const auto load = [&b] (const juce::String& xml)
    {
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (xml), block);
        b.node.setStateInformation (block.getData(), (int) block.getSize());
    };
    load ("<HARMONY_IDEAS_SETTINGS genre='polka' ideas='9' level='nan' section='12' chords='-3'><LOOP tonic='99' mode='-4' bpm='1e99' beatsPerBar='0'><CHORD root='3' type='' beats='4'/></LOOP></HARMONY_IDEAS_SETTINGS>");
    check ("a state that's wrong is put right", b.node.getGenreParameter().getIndex() == 0 && b.node.getLoop().home.tonic == 11 && juce::approximatelyEqual (b.node.getLoop().bpm, 100.0)
           && juce::approximatelyEqual (b.node.getLoop().beatsPerBar, 4.0) && b.node.getLoop().chords.size() == 1 && std::isfinite (b.node.getLevelParameter().get())
           && b.node.getSectionParameter().getIndex() == 4 && b.node.getPlayingParameter().getIndex() == 0 && ! b.node.getLoop().sixEight);
    for (const char* bad : { "root='12' type='' beats='4'", "root='3' type='zz' beats='4'", "root='3' type='' beats='nan'", "root='3' type='' beats='1e9'", "root='3' type='' beats='4' bass='77'" })
    {
        load (juce::String ("<HARMONY_IDEAS_SETTINGS><LOOP><CHORD ") + bad + "/></LOOP></HARMONY_IDEAS_SETTINGS>");
        check (juce::String ("no loop from ") + bad, ! b.node.hasLoop());
    }
    b.node.setStateInformation ("rubbish", 7);

    // The genres it names are the data's, and sound as it says
    Harmony::Data data;
    data.read (HarmonyIdeasNode::dataFileForTests.loadFileAsString().toStdString());
    bool same = data.genres.size() == HarmonyIdeasNode::getGenres().size();
    for (size_t i = 0; same && i < data.genres.size(); ++i)
    {
        const auto& g = data.genres[i];
        same = g.name == HarmonyIdeasNode::getGenres()[i].id && juce::approximatelyEqual (g.richness, HarmonyIdeasNode::getSound ((int) i).richness) && g.rhythm == HarmonyIdeasNode::getSound ((int) i).rhythm;
        if (! same) std::printf ("       %s\n", g.name.c_str());
    }
    check ("its genres match its data's", same);

    HarmonyIdeasNode::dataFileForTests = juce::File ("/nowhere");
    Rig c;
    c.setLoop (amFCG);
    check ("says if its data's missing", c.waitForIdeas() && c.node.getIdeasError().isNotEmpty());
}

int main (int, char** argv)
{
    HarmonyIdeasNode::dataFileForTests = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    const auto start = juce::Time::getMillisecondCounter();
    for (auto* test : { testListening, testMoreChannels, testPlaying, testOneChord, testMidi, testState })
    {
        test();
        std::printf ("       %.1f s\n", (juce::Time::getMillisecondCounter() - start) * 0.001);
    }
    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
