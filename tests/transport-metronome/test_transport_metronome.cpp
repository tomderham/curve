/*  The transport's time signature and positions, and where the Metronome clicks: on each beat of
    the time signature at the tempo, the first of a bar higher, from the first beat of bar 1 when
    the transport starts, whatever the block size, and through a graph as Curve plays it.

    Built against Curve's own HostTransport.h and MetronomeNode.cpp (see run.sh).
*/

#include "../../Source/Plugins/HostTransport.h"
#include "../../Source/Plugins/MetronomeNode.h"
#include "../../Source/Plugins/ClickSound.h"
#include <cstdio>
#include <vector>

// The window isn't built here (see MetronomeEditor.cpp)
juce::AudioProcessorEditor* MetronomeNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;

//==============================================================================
static void testTimeSignature()
{
    using Sig = HostTransport::TimeSignature;

    check ("6/8 is read as written", Sig::parse ("6/8") == Sig { 6, 8 });
    check ("spaces around it are allowed", Sig::parse (" 3 / 4 ") == Sig { 3, 4 });
    check ("a beat that isn't a note value is 4/4", Sig::parse ("7/3") == Sig {});
    check ("nothing is 4/4", Sig::parse ("") == Sig {});
    check ("too many beats is 4/4", Sig::parse ("33/4") == Sig {});
    check ("it's written back as read", Sig { 12, 8 }.describe() == "12/8");
    check ("a 6/8 bar is 3 quarter notes", juce::approximatelyEqual (Sig { 6, 8 }.getQuarterNotesPerBar(), 3.0));
    check ("a 3/4 bar is 3 quarter notes", juce::approximatelyEqual (Sig { 3, 4 }.getQuarterNotesPerBar(), 3.0));

    bool allValid = true;

    for (const auto& sig : HostTransport::getCommonTimeSignatures())
        allValid = allValid && sig.isValid() && Sig::parse (sig.describe()) == sig;

    check ("every one offered is valid, and reads back as itself", allValid);

    HostTransport t;
    t.setTimeSignature ({ 5, 3 });
    check ("setting an invalid one sets 4/4", t.getTimeSignature() == Sig {});
}

//==============================================================================
static void testTransportPositions()
{
    HostTransport t;
    t.setTempo (120.0);

    t.beginBlock (rate);
    t.endBlock (48000);
    check ("stopped, the position doesn't move", juce::approximatelyEqual (t.getPosition()->getPpqPosition().orFallback (-1.0), 0.0));

    t.setPlaying (true);
    t.beginBlock (rate);
    check ("it starts from the start of bar 1", juce::approximatelyEqual (t.getPosition()->getPpqPosition().orFallback (-1.0), 0.0));
    check ("and says it's playing", t.getPosition()->getIsPlaying());
    t.endBlock (48000);

    t.beginBlock (rate);
    check ("a second at 120 BPM is 2 beats", juce::approximatelyEqual (t.getPosition()->getPpqPosition().orFallback (-1.0), 2.0));

    t.setTimeSignature ({ 3, 4 });

    // To 7.5 quarter notes: two bars of 3/4 and one and a half beats
    t.endBlock (132000);
    t.beginBlock (rate);
    const auto pos = t.getPosition();
    check ("plug-ins are told the time signature",
           pos->getTimeSignature().hasValue() && pos->getTimeSignature()->numerator == 3 && pos->getTimeSignature()->denominator == 4);
    check ("bars are counted in it", pos->getBarCount().orFallback (-1) == 2);
    check ("the last bar started at 6 quarter notes", juce::approximatelyEqual (pos->getPpqPositionOfLastBarStart().orFallback (-1.0), 6.0));

    t.setPlaying (false);
    t.beginBlock (rate);
    t.endBlock (4800);
    t.setPlaying (true);
    t.beginBlock (rate);
    check ("started again, it's back at the start of bar 1", juce::approximatelyEqual (t.getPosition()->getPpqPosition().orFallback (-1.0), 0.0));

    t.setTempo (500.0);
    check ("the tempo is at most 300", juce::approximatelyEqual (t.getTempo(), HostTransport::maxTempo));
    t.setTempo (5.0);
    check ("and at least 20", juce::approximatelyEqual (t.getTempo(), HostTransport::minTempo));

    // A change made during a block applies from the next, so every plug-in in it sees the same
    t.setTempo (120.0);
    t.beginBlock (rate);
    t.setTempo (60.0);
    check ("a tempo set during a block applies from the next", juce::approximatelyEqual (t.getPosition()->getBpm().orFallback (0.0), 120.0));
}

//==============================================================================
// The Metronome's output, as the transport plays it for this long, in blocks of this size. Runs
// are two bars and a little more, so they end just after the first beat of bar 3
struct Run
{
    std::vector<float> out;
    std::vector<int> onsets; // where each click starts

    // A click's first sample is silent (it starts at a sine's zero), so it starts the sample
    // before the first that sounds. Clicks are 50 ms long; a gap of more than 20 ms is a new one
    void findOnsets()
    {
        int lastSounding = -100000;

        for (int i = 0; i < (int) out.size(); ++i)
        {
            if (out[(size_t) i] == 0.0f)
                continue;

            if (i - lastSounding > (int) (0.02 * rate))
                onsets.push_back (i - 1);

            lastSounding = i;
        }
    }

    // A click starting there is the first beat's, matching its sound at that volume
    bool isFirstBeatAt (int onset, float gain = 1.0f) const
    {
        const auto expected = Curve::Click::sample (5.0, rate, true) * gain;
        return std::abs (out[(size_t) onset + 5] - expected) < 1.0e-4f;
    }

    bool isOtherBeatAt (int onset, float gain = 1.0f) const
    {
        const auto expected = Curve::Click::sample (5.0, rate, false) * gain;
        return std::abs (out[(size_t) onset + 5] - expected) < 1.0e-4f;
    }
};

static Run play (MetronomeNode& m, HostTransport& t, int numSamples, int blockSize, bool startPlaying = true)
{
    Run run;
    m.setPlayHead (&t);
    m.prepareToPlay (rate, blockSize);
    t.setPlaying (startPlaying);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int done = 0; done < numSamples; done += blockSize)
    {
        const auto n = std::min (blockSize, numSamples - done);
        buffer.setSize (2, n, false, false, true);
        t.beginBlock (rate);
        m.processBlock (buffer, midi);
        t.endBlock (n);

        for (int i = 0; i < n; ++i)
            run.out.push_back (buffer.getSample (0, i));
    }

    run.findOnsets();
    return run;
}

static bool onsetsAre (const Run& run, int spacing, int count)
{
    if ((int) run.onsets.size() != count)
        return false;

    for (int k = 0; k < count; ++k)
        if (run.onsets[(size_t) k] != k * spacing)
            return false;

    return true;
}

static void testMetronomeBeats()
{
    {
        MetronomeNode m;
        HostTransport t;
        t.setTempo (120.0);
        const auto run = play (m, t, 2 * 96000 + 1000, 512);

        check ("4/4 at 120: a click every 24000 samples, from the first sample", onsetsAre (run, 24000, 9));
        check ("the first beat of each bar is higher", run.isFirstBeatAt (0) && run.isFirstBeatAt (96000));
        check ("the other beats aren't", run.isOtherBeatAt (24000) && run.isOtherBeatAt (48000) && run.isOtherBeatAt (72000));
    }

    {
        MetronomeNode m;
        HostTransport t;
        t.setTempo (120.0);
        const auto run = play (m, t, 2 * 96000 + 1000, 333);
        check ("the same with blocks of 333 samples, which beats fall inside", onsetsAre (run, 24000, 9));
    }

    {
        MetronomeNode m;
        HostTransport t;
        t.setTempo (120.0);
        t.setTimeSignature ({ 6, 8 });
        const auto run = play (m, t, 2 * 72000 + 1000, 512);

        check ("6/8 at 120: a click every eighth note, 12000 samples", onsetsAre (run, 12000, 13));
        check ("6/8: higher on the first of each six", run.isFirstBeatAt (0) && run.isFirstBeatAt (72000) && run.isOtherBeatAt (60000));
    }

    {
        MetronomeNode m;
        HostTransport t;
        t.setTempo (90.0);
        t.setTimeSignature ({ 3, 4 });
        const auto run = play (m, t, 2 * 96000 + 1000, 256);

        check ("3/4 at 90: a click every 32000 samples", onsetsAre (run, 32000, 7));
        check ("3/4: higher on beats 1 and 4", run.isFirstBeatAt (0) && run.isFirstBeatAt (96000) && run.isOtherBeatAt (64000));
    }
}

static void testMetronomeOptions()
{
    {
        MetronomeNode m;
        m.getClicksParameter().set ((float) MetronomeNode::Clicks::firstBar);
        HostTransport t;
        t.setTempo (120.0);
        const auto run = play (m, t, 4 * 96000, 512);
        check ("First bar only: the first bar's four clicks, then none", onsetsAre (run, 24000, 4));
    }

    {
        MetronomeNode m;
        m.getAccentParameter().set (0.0f);
        HostTransport t;
        t.setTempo (120.0);
        const auto run = play (m, t, 96000 + 1000, 512);
        check ("without the accent, the first beat is like the others", run.isOtherBeatAt (0) && run.isOtherBeatAt (96000));
    }

    {
        MetronomeNode m;
        m.getLevelParameter().set (-6.0f);
        HostTransport t;
        t.setTempo (120.0);
        const auto run = play (m, t, 24000, 512);
        check ("the volume scales the click", run.onsets.size() == 1 && run.isFirstBeatAt (0, juce::Decibels::decibelsToGain (-6.0f)));
    }

    {
        MetronomeNode m;
        HostTransport t;
        t.setTempo (120.0);
        const auto run = play (m, t, 96000, 512, false);
        check ("with the transport stopped, it's silent", run.onsets.empty());
    }

    {
        MetronomeNode a;
        a.getLevelParameter().set (-12.5f);
        a.getAccentParameter().set (0.0f);
        a.getClicksParameter().set ((float) MetronomeNode::Clicks::firstBar);

        juce::MemoryBlock state;
        a.getStateInformation (state);

        MetronomeNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        check ("its settings are saved and restored",
               juce::approximatelyEqual (b.getLevelParameter().get(), -12.5f) && ! b.getAccentParameter().isOn()
                   && b.getClicksParameter().getIndex() == (int) MetronomeNode::Clicks::firstBar);
    }
}

//==============================================================================
// As Curve plays a preset: the Metronome a node in a TransportGraph, connected to its output
static void testMetronomeInGraph()
{
    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    constexpr int blockSize = 480;

    TransportGraph graph;
    graph.setPlayConfigDetails (0, 2, rate, blockSize);

    auto output = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, juce::AudioProcessorGraph::UpdateKind::none);
    auto metronome = graph.addNode (std::make_unique<MetronomeNode>(), {}, juce::AudioProcessorGraph::UpdateKind::none);

    for (int ch = 0; ch < 2; ++ch)
        graph.addConnection ({ { metronome->nodeID, ch }, { output->nodeID, ch } }, juce::AudioProcessorGraph::UpdateKind::none);

    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();
    graph.transport.setTempo (120.0);
    graph.transport.setPlaying (true);

    Run run;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int done = 0; done < 96000 + 1000; done += blockSize)
    {
        buffer.clear();
        graph.processBlock (buffer, midi);

        for (int i = 0; i < blockSize; ++i)
            run.out.push_back (buffer.getSample (0, i));
    }

    run.findOnsets();
    check ("through a graph, the graph's transport sets where it clicks", onsetsAre (run, 24000, 5));
    check ("and the first beat of the second bar is higher", run.onsets.size() == 5 && run.isFirstBeatAt (96000));

    graph.releaseResources();
}

// The Master's graph plays the block its preset's graph has just played, so it's told where that one
// started, rather than where the Transport is by then
static void testMasterPlayHead()
{
    HostTransport transport;
    transport.setTempo (120.0);
    transport.setPlaying (true);
    transport.beginBlock (rate);
    const auto start = transport.getPosition()->getPpqPosition().orFallback (-1.0);
    transport.endBlock (24000);
    transport.beginBlock (rate);
    const auto second = transport.getPosition()->getPpqPosition().orFallback (-1.0);
    transport.endBlock (24000);
    const auto master = transport.getMasterPlayHead().getPosition();
    check ("Master: told where its block started, not where it ended",
           start == 0.0 && std::abs (second - 1.0) < 1.0e-9
               && std::abs (transport.getPosition()->getPpqPosition().orFallback (-1.0) - 2.0) < 1.0e-9
               && std::abs (master->getPpqPosition().orFallback (-1.0) - 1.0) < 1.0e-9 && master->getTimeInSamples().orFallback (-1) == 24000);
}

// The beat the windows' lights show, which is the one heard, later than the one rendered
static void testBeatHeard()
{
    HostTransport t;
    t.setTempo (120.0);
    const auto play = [&t] (int numSamples) { t.beginBlock (rate); t.endBlock (numSamples); };

    play (480);
    check ("stopped, no beat is lit", t.getBeatHeard (0.0).beat == 0 && t.getBeatHeard (0.0).beatsPerBar == 4);

    t.setPlaying (true);
    check ("nor before its first block", t.getBeatHeard (0.0).beat == 0);

    play (4800);    // 0.1 s
    check ("beat 1 once it has started", t.getBeatHeard (0.0).beat == 1);
    check ("but not until it's heard", t.getBeatHeard (0.15).beat == 0 && t.getBeatHeard (0.05).beat == 1);

    play (24000);   // 0.6 s, 1.2 beats
    check ("beat 2 after half a second", t.getBeatHeard (0.0).beat == 2);
    check ("and still beat 1 if it's heard 0.15 s later", t.getBeatHeard (0.15).beat == 1);

    play (72000);   // 2.1 s, 4.2 beats
    check ("the second bar is from beat 1 again", t.getBeatHeard (0.0).beat == 1 && t.getBeatHeard (0.0).bar == 1);
    check ("and the last beat of the first until it's heard", t.getBeatHeard (0.15).beat == 4 && t.getBeatHeard (0.15).bar == 0);

    t.setPlaying (false);
    check ("stopped, it goes out at once", t.getBeatHeard (0.0).beat == 0);
    play (480);
    t.setPlaying (true);
    check ("started again, it doesn't show where it stopped", t.getBeatHeard (0.0).beat == 0);

    t.setTimeSignature (HostTransport::TimeSignature { 6, 8 });
    play (4800);
    play (24000);   // 1.2 quarter notes, 2.4 eighths
    check ("6/8 has six beats, each an eighth", t.getBeatHeard (0.0).beatsPerBar == 6 && t.getBeatHeard (0.0).beat == 3);
}

int main()
{
    // The graph and parameters post to the message thread, which needs to exist
    juce::MessageManager::getInstance();

    testTimeSignature();
    testTransportPositions();
    testBeatHeard();
    testMetronomeBeats();
    testMetronomeOptions();
    testMetronomeInGraph();
    testMasterPlayHead();

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d transport and Metronome checks failed\n", failures);
        return 1;
    }

    std::printf ("All transport and Metronome tests passed\n");
    return 0;
}
