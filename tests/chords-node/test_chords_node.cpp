/*  The Chords plug-in's audio and timing: it holds the audio back by its delay exactly,
    reports that as latency unless it's bypassed, moves to a new delay without a click, listens only while something shows
    it, and has each chord ready before it's heard, lined up with the audio that comes out.

    Built against Curve's own ChordsNode.cpp (see run.sh), with a stand-in for the network, which names
    a major chord on the loudest note. The detection itself is tested in tests/chord-dsp.
*/

#include "../../Source/Plugins/ChordsNode.h"
#include "../../Source/Plugins/ChordModel.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <mutex>
#include <thread>

juce::AudioProcessorEditor* ChordsNode::createEditor() { return nullptr; }

struct ChordModel::Impl { std::string error; };
ChordModel::ChordModel() : impl (std::make_unique<Impl>()) {}
ChordModel::~ChordModel() = default;
static std::atomic<int> loadMilliseconds { 0 };
static std::atomic<bool> loads { true }, runs { true };
bool ChordModel::load (const std::string&, Use)
{
    juce::Thread::sleep (loadMilliseconds.load());
    if (! loads.load()) impl->error = "can't load";
    return loads.load();
}
bool ChordModel::isOnNeuralEngine() const noexcept         { return false; }
const std::string& ChordModel::getError() const noexcept   { return impl->error; }
bool ChordModel::run (const float* features, float* out)
{
    using namespace ChordDsp;
    if (! runs.load())
    {
        impl->error = "can't run";
        return false;
    }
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

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-58s %9.3f (expected %.3f to %.3f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 512;

struct Rig
{
    ChordsNode node;
    juce::AudioBuffer<float> buffer { 2, blockSize };
    juce::MidiBuffer midi;
    int64_t position = 0;

    Rig() { node.prepareToPlay (rate, blockSize); }

    template <typename Signal, typename Heard>
    void play (double seconds, Signal&& signal, Heard&& heard)
    {
        for (int64_t end = position + (int64_t) (seconds * rate); position < end; position += blockSize)
        {
            for (int n = 0; n < blockSize; ++n)
            {
                buffer.setSample (0, n, (float) signal (position + n));
                buffer.setSample (1, n, (float) -0.5f * (float) signal (position + n));
            }
            node.processBlock (buffer, midi);
            heard (position, buffer);
        }
    }

    /** Lets the thread catch up, as it has time to in real time. */
    void waitUntilSettled (double upTo) const
    {
        for (int i = 0; i < 2000 && node.getSnapshot().settled < upTo; ++i)
            juce::Thread::sleep (2);
    }
};

static double noise (int64_t n)    { return n < 0 ? 0.0 : 0.5 * std::sin ((double) (n * n % 100003)); }

static void testDelay()
{
    Rig rig;
    bool exact = true;
    const auto expect = [&] (double delay) { return [&exact, delay] (int64_t at, const juce::AudioBuffer<float>& b)
    {
        for (int n = 0; n < blockSize; ++n)
        {
            const int64_t from = at + n - (int64_t) std::llround (delay * rate);
            if (from >= 0 && from < (int64_t) (0.03 * rate))
                continue;      // fading in
            const auto want = (float) noise (from);
            exact = exact && b.getSample (0, n) == want && b.getSample (1, n) == -0.5f * want;
        }
    }; };

    rig.play (5.0, noise, expect (3.0));
    check ("held back 3 s to the sample, both channels", exact);
    check ("reported as latency", rig.node.getLatencySamples() == (int) (3.0 * rate));

    rig.node.getDelayParameter().set (4.5f);
    rig.play (0.05, noise, [] (auto, auto&) {});
    rig.play (5.0, noise, expect (4.5));
    check ("the same after moving to 4.5 s", exact);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
    check ("and its latency follows", rig.node.getLatencySamples() == (int) (4.5 * rate));

    rig.node.reset();
    float loudest = 0.0f;
    rig.play (4.5, [] (int64_t) { return 0.0; }, [&] (int64_t, const juce::AudioBuffer<float>& b) { loudest = std::max (loudest, b.getMagnitude (0, blockSize)); });
    check ("reset forgets what was held back", loudest == 0.0f);

    // At the longest there is
    Rig longest;
    longest.node.getDelayParameter().set (ChordsNode::maxDelay);
    longest.node.prepareToPlay (rate, blockSize);
    exact = true;
    longest.play (9.0, noise, expect (ChordsNode::maxDelay));
    check ("held back the longest, 6 s, at full level", exact);

    Rig slow;
    float last = 0.0f, step = 0.0f;
    const auto tone = [] (int64_t n) { return 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 100.0 * (double) n / rate); };
    const auto measure = [&] (int64_t, const juce::AudioBuffer<float>& b)
    {
        for (int n = 0; n < blockSize; ++n) { step = std::max (step, std::abs (b.getSample (0, n) - last)); last = b.getSample (0, n); }
    };
    slow.play (6.0, tone, measure);
    for (float d : { 1.5f, 2.3f, 5.9f, 3.1f }) { slow.node.getDelayParameter().set (d); slow.play (0.5, tone, measure); }
    checkRange ("biggest step while the delay moves (the tone's own: 0.0065)", step, 0.0, 0.009);
}

// Bypassed for a while, then turned back on: it must carry on from its delay ago, not from what it had
// when it was bypassed
static void testBypass()
{
    Rig rig;
    rig.play (4.0, noise, [] (int64_t, auto&) {});

    bool through = true, resumed = true;
    juce::AudioBuffer<float> in (2, blockSize);
    for (int b = 0; b < (int) (5.0 * rate / blockSize); ++b, rig.position += blockSize)
    {
        for (int n = 0; n < blockSize; ++n)
        {
            in.setSample (0, n, (float) noise (rig.position + n));
            in.setSample (1, n, 0.25f);
        }
        rig.buffer.makeCopyOf (in);
        rig.node.processBlockBypassed (rig.buffer, rig.midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < blockSize; ++n)
                through = through && juce::exactlyEqual (rig.buffer.getSample (ch, n), in.getSample (ch, n));
    }
    check ("bypassed, passes the audio through at once", through && rig.node.getSnapshot().bypassed);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
    check ("and reports no latency", rig.node.getLatencySamples() == 0);

    rig.node.reset();      // as PluginGraph::applyBypass() does
    rig.play (2.0, noise, [&] (int64_t at, const juce::AudioBuffer<float>& b)
    {
        for (int n = 0; n < blockSize; ++n)
            resumed = resumed && juce::exactlyEqual (b.getSample (0, n), (float) noise (at + n - (int64_t) (3.0 * rate)));
    });
    check ("turned back on, carries on from 3 s ago", resumed && ! rig.node.getSnapshot().bypassed);

    // Muted for a while when it's bypassed: suspended, then reset, as PluginGraph does on unmuting
    rig.node.processBlockBypassed (rig.buffer, rig.midi);
    rig.position += blockSize;
    rig.node.suspendProcessing (true);
    rig.node.reset();
    rig.node.suspendProcessing (false);
    float old = 0.0f;
    rig.play (2.9, [] (int64_t) { return 0.0; }, [&] (int64_t, const juce::AudioBuffer<float>& b) { old = std::max (old, b.getMagnitude (0, blockSize)); });
    check ("but starts afresh when unmuted", old == 0.0f);

    // Its own Bypass, as its window's button sets it: faded, with the same sound either side
    const auto tone = [] (int64_t n) { return 0.1 * std::sin (juce::MathConstants<double>::twoPi * 100.0 * (double) n / rate); };
    Rig own;
    own.play (5.0, tone, [] (int64_t, auto&) {});
    float last = 0.0f, step = 0.0f;
    bool hasLast = false, straight = true, delayed = true;
    const auto measure = [&] (int64_t, const juce::AudioBuffer<float>& b)
    {
        for (int n = 0; n < blockSize; ++n)
        {
            const float value = b.getSample (0, n);
            if (hasLast) step = std::max (step, std::abs (value - last));
            last = value;
            hasLast = true;
        }
    };
    own.node.getBypassParam().set (1.0f);
    own.play (0.1, tone, measure);
    own.play (1.0, noise, [&] (int64_t at, const juce::AudioBuffer<float>& b)
    {
        for (int n = 0; n < blockSize; ++n) straight = straight && juce::exactlyEqual (b.getSample (0, n), (float) noise (at + n));
    });
    check ("its own Bypass passes the audio through too", straight && own.node.getSnapshot().bypassed);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
    check ("and reports no latency", own.node.getLatencySamples() == 0);

    juce::MemoryBlock state;
    own.node.getStateInformation (state);
    Rig loaded;
    loaded.node.setStateInformation (state.getData(), (int) state.getSize());
    check ("saved bypassed, it loads bypassed, with no latency", loaded.node.getBypassParam().isOn() && loaded.node.getLatencySamples() == 0);

    own.play (5.0, tone, [] (int64_t, auto&) {});
    hasLast = false;
    own.play (0.1, tone, measure);
    own.node.getBypassParam().set (0.0f);
    own.play (0.1, tone, measure);
    checkRange ("biggest step as it's switched either way (the tone's own: 0.0013)", step, 0.0, 0.003);
    own.play (1.0, tone, [&] (int64_t at, const juce::AudioBuffer<float>& b)
    {
        for (int n = 0; n < blockSize; ++n) delayed = delayed && juce::exactlyEqual (b.getSample (0, n), (float) tone (at + n - (int64_t) (3.0 * rate)));
    });
    juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
    check ("turned back on, it carries on from 3 s ago, with its latency", delayed && own.node.getLatencySamples() == (int) (3.0 * rate));

    // Bad samples from a plug-in before it
    bool finite = true;
    const auto isFinite = [&] (int64_t, const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < blockSize; ++n)
                finite = finite && std::isfinite (b.getSample (ch, n));
    };
    rig.play (0.1, [] (int64_t n) { return n % 2 == 0 ? std::numeric_limits<double>::quiet_NaN() : std::numeric_limits<double>::infinity(); }, isFinite);
    rig.play (4.0, noise, isFinite);
    check ("samples that aren't numbers don't get through", finite);
}

// Everything that can happen at once, for the sanitizers: blocks of odd sizes, bypassing, the delay
// moving, resets, the window opening and closing, new rates, and going while it's listening
static void testAtOnce()
{
    for (int round = 0; round < 4; ++round)
    {
        ChordsNode node;
        node.prepareToPlay (rate, 1024);
        std::atomic<bool> stop { false };
        std::mutex callback;

        std::thread audio ([&]
        {
            juce::Random random (round + 1);
            juce::MidiBuffer midi;
            while (! stop.load())
            {
                juce::AudioBuffer<float> b (2, 1 + random.nextInt (1024));
                for (int ch = 0; ch < 2; ++ch)
                    for (int n = 0; n < b.getNumSamples(); ++n)
                        b.setSample (ch, n, random.nextFloat() - 0.5f);

                const std::lock_guard<std::mutex> held (callback);     // as the graph holds the callback lock
                if (random.nextInt (4) == 0) node.processBlockBypassed (b, midi);
                else                         node.processBlock (b, midi);
            }
        });

        juce::Random random (round + 100);
        bool viewed = false;
        for (int i = 0; i < 300; ++i)
        {
            switch (random.nextInt (6))
            {
                case 0: if (std::exchange (viewed, ! viewed)) node.removeViewer(); else node.addViewer(); break;
                case 1: node.getDelayParameter().set (1.5f + 4.5f * random.nextFloat()); break;
                case 2: node.reset(); if (random.nextBool()) node.getBypassParam().set (random.nextBool() ? 1.0f : 0.0f); break;
                case 3: if (i % 10 == 0) { const std::lock_guard<std::mutex> held (callback); node.prepareToPlay (random.nextBool() ? 44100.0 : 96000.0, 1024); } break;
                default: node.getSnapshot(); break;
            }
            juce::Thread::sleep (2);
        }

        stop.store (true);
        audio.join();
        if (! viewed) node.addViewer();     // so it goes with its thread at work
    }
    check ("survives everything at once", true);
}

static void testChords()
{
    // C, then F at 6 s, then G at 9 s
    static const double hz[] { 261.6256, 349.2282, 391.9954 };
    const auto song = [] (int64_t n) { const double t = (double) n / rate; return 0.4 * std::sin (2.0 * juce::MathConstants<double>::pi * hz[t < 6.0 ? 0 : t < 9.0 ? 1 : 2] * t); };
    const auto nothing = [] (int64_t, const juce::AudioBuffer<float>&) {};

    Rig rig;
    rig.play (1.0, song, nothing);
    check ("not listening with nothing showing it", rig.node.getSnapshot().state == ChordsNode::State::idle && rig.node.getSnapshot().changes.empty());

    Rig heard;
    heard.node.addViewer();
    for (int i = 0; i < 2000 && heard.node.getSnapshot().state != ChordsNode::State::listening; ++i) juce::Thread::sleep (2);

    double worstLine = 0.0, notice = 100.0;
    bool named = true;
    const char* const names[] { "C", "F", "G" };
    const double starts[] { 0.0, 6.0, 9.0 };

    for (double t = 0.5; t <= 13.0; t += 0.5)
    {
        heard.play (0.5, song, nothing);
        heard.waitUntilSettled (std::max (0.0, (double) heard.position / rate - 1.5 - 0.4));
        const auto s = heard.node.getSnapshot();

        // What's heard is the song's time less the delay
        worstLine = std::max (worstLine, std::abs (s.heard - ((double) heard.position / rate - 3.0)));
        if (s.heard > 0.3)
            notice = std::min (notice, s.settled - s.heard);

        const int part = s.heard < 6.0 ? 0 : s.heard < 9.0 ? 1 : 2;
        if (s.heard > starts[part] + 0.3)
        {
            int current = ChordDsp::noChord;
            for (const auto& c : s.changes) if (c.start <= s.heard) current = c.chord;
            named = named && ChordDsp::chordName (current) == names[part];
        }
    }

    checkRange ("its clock against what's heard, s", worstLine, 0.0, 0.001);
    check ("each chord named as it's heard", named);
    checkRange ("least notice of a chord, s", notice, 1.0, 1.6);

    heard.node.removeViewer();
    for (int i = 0; i < 1000 && heard.node.getSnapshot().state != ChordsNode::State::idle; ++i) juce::Thread::sleep (2);
    const double before = heard.node.getSnapshot().settled;
    heard.play (1.0, song, nothing);
    juce::Thread::sleep (50);
    check ("stops listening once nothing shows it", juce::exactlyEqual (before, heard.node.getSnapshot().settled)
                                                        && heard.node.getSnapshot().state == ChordsNode::State::idle);

    // Opened again, at 14 s, with nothing more played: from 4 s before what's heard, at 11 s, a G
    const auto chordAtOnce = [] (Rig& r)
    {
        r.node.addViewer();
        for (int i = 0; i < 15000 && r.node.getSnapshot().state != ChordsNode::State::listening; ++i) juce::Thread::sleep (2);
        const auto s = r.node.getSnapshot();
        int current = ChordDsp::noChord;
        for (const auto& c : s.changes) if (c.start <= s.heard) current = c.chord;
        return ChordDsp::chordName (current);
    };
    check ("its chords are there as soon as it's opened again", chordAtOnce (heard) == "G");
    const auto again = heard.node.getSnapshot();
    checkRange ("from a little before what's heard, s", again.heard, 3.99, 4.01);
    checkRange ("known this far past what's heard, s", again.settled - again.heard, 1.0, 1.6);

    Rig first;
    first.play (8.0, song, nothing);
    check ("and the first time", chordAtOnce (first) == "C");

    Rig cleared;
    cleared.play (8.0, song, nothing);
    cleared.node.reset();
    cleared.play (0.5, song, nothing);
    check ("but none from before it was reset", chordAtOnce (cleared).empty() && cleared.node.getSnapshot().heard < 0.0);
}

static bool waitFor (ChordsNode& node, ChordsNode::State state)
{
    for (int i = 0; i < 15000 && node.getSnapshot().state != state; ++i) juce::Thread::sleep (2);
    return node.getSnapshot().state == state;
}

static void testModel()
{
    const auto c = [] (int64_t n) { return 0.4 * std::sin (2.0 * juce::MathConstants<double>::pi * 261.6256 * (double) n / rate); };
    const auto nothing = [] (int64_t, const juce::AudioBuffer<float>&) {};

    // Removed while it's loading
    loadMilliseconds.store (1500);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    {
        Rig rig;
        rig.node.addViewer();
        check ("loading", waitFor (rig.node, ChordsNode::State::loading));
    }
    checkRange ("removed while it's loading, without waiting, s", (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0, 0.0, 0.7);
    loadMilliseconds.store (0);

    // Never prepared, as with no audio device
    {
        ChordsNode node;
        node.addViewer();
        check ("done loading with no audio yet", waitFor (node, ChordsNode::State::listening) && node.getSnapshot().changes.empty());
    }

    // Can't load, then can when it's opened again; then stops working
    Rig rig;
    loads.store (false);
    rig.node.addViewer();
    check ("says it can't load", waitFor (rig.node, ChordsNode::State::failed) && rig.node.getSnapshot().error == "can't load");
    rig.node.removeViewer();
    loads.store (true);
    juce::Thread::sleep (50);
    rig.node.addViewer();
    check ("tries again when it's opened again", waitFor (rig.node, ChordsNode::State::listening));
    runs.store (false);
    rig.play (4.0, c, nothing);
    check ("says it's stopped working", waitFor (rig.node, ChordsNode::State::failed) && rig.node.getSnapshot().error == "can't run");
    runs.store (true);
}

// Named right after each change of sample rate, however it falls against the thread
static void testRates()
{
    ChordsNode node;
    node.addViewer();
    bool right = true;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> b (2, 512);
    for (const double r : { 44100.0, 48000.0, 96000.0, 44100.0, 48000.0 })
    {
        node.prepareToPlay (r, 512);
        for (int64_t n = 0; n < (int64_t) (6.0 * r); n += 512)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    b.setSample (ch, i, 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 261.6256 * (double) (n + i) / r));
            node.processBlock (b, midi);
        }

        // Until it's on the new clock, on which 3 s has been heard, and has got through it
        auto s = node.getSnapshot();
        const auto caughtUp = [&s] { return s.state == ChordsNode::State::listening && std::abs (s.heard - 3.0) < 0.05 && s.settled > 4.0; };
        for (int i = 0; i < 5000 && ! caughtUp(); ++i, s = node.getSnapshot()) juce::Thread::sleep (2);
        const auto name = s.changes.empty() ? std::string() : ChordDsp::chordName (s.changes.back().chord);
        if (! caughtUp() || name != "C")
        {
            std::printf ("         at %.0f Hz: %s, heard %.3f, settled %.3f\n", r, name.c_str(), s.heard, s.settled);
            right = false;
        }
    }
    check ("named right at each new sample rate", right);
}

static void testState()
{
    ChordsNode a, b;
    a.getDelayParameter().set (4.2f);
    a.getCapoParameter().set (11.0f);
    a.getSpellingParameter().set (2.0f);
    juce::MemoryBlock state;
    a.getStateInformation (state);
    b.setStateInformation (state.getData(), (int) state.getSize());
    check ("saves its delay and capo", std::abs (b.getDelayParameter().get() - 4.2f) < 0.01f && b.getSemitonesDown() == -2);
    check ("and its spelling", b.getSpellingParameter().getCurrentValueAsText() == "Flats");
    a.getCapoParameter().set (3.0f);
    const auto restore = [&b] (const juce::String& text)
    {
        juce::MemoryBlock block;
        if (const auto xml = juce::parseXML (text)) juce::AudioProcessor::copyXmlToBinary (*xml, block);
        b.setStateInformation (block.getData(), (int) block.getSize());
    };
    restore ("<CHORDS_SETTINGS delay=\"nan\" capo=\"99\" spelling=\"7\"/>");
    check ("a state that's wrong is put right", std::abs (b.getDelayParameter().get() - ChordsNode::defaultDelay) < 0.01f && b.getSemitonesDown() == -3);
    restore ("<CHORDS_SETTINGS/>");
    check ("and one that's empty is the defaults", b.getSemitonesDown() == 0 && b.getSpellingParameter().getIndex() == 0);
    check ("a capo at the third fret", a.getSemitonesDown() == 3 && a.getCapoParameter().getCurrentValueAsText() == "Capo 3");
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    testDelay();
    testBypass();
    testAtOnce();
    testChords();
    testModel();
    testRates();
    testState();
    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
