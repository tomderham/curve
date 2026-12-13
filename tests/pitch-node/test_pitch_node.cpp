/*  The Pitch node: the latency it reports for each model, quality and engine, and that the report follows a
    switch (with the graph's latency after a rebuild); that a switch dips rather than clicks; that bypassed it
    passes the input delayed by the latency, bit-exact; Match, end to end, from the Key pins and from the main
    input; that its settings are saved and restored, all but a held footswitch.

    Built against Curve's own PitchNode.cpp (see run.sh). The engines themselves are tested in
    tests/pitch-dsp.
*/

#include "../../Source/Plugins/PitchNode.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

juce::AudioProcessorEditor* PitchNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-62s %9.2f (expected %.2f to %.2f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 256;

static void pump() { juce::MessageManager::getInstance()->runDispatchLoopUntil (5); }

//==============================================================================
/** The node with a stereo input and a stereo Key input, fed block by block. */
struct Rig
{
    PitchNode node;
    juce::AudioBuffer<float> buffer { 4, blockSize };
    juce::MidiBuffer midi;
    int64_t position = 0;

    Rig()
    {
        node.prepareToPlay (rate, blockSize);
    }

    /** Runs input(t) on the main pins and key(t) on the Key pins; returns the left output. */
    std::vector<float> run (double seconds, const std::function<float (int64_t)>& input,
                            const std::function<float (int64_t)>& key = {})
    {
        std::vector<float> out;
        const int blocks = (int) std::ceil (seconds * rate / blockSize);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto t = position + i;
                const float x = input ? input (t) : 0.0f;
                const float k = key ? key (t) : 0.0f;
                buffer.setSample (0, i, x);
                buffer.setSample (1, i, x);
                buffer.setSample (2, i, k);
                buffer.setSample (3, i, k);
            }
            node.processBlock (buffer, midi);
            for (int i = 0; i < blockSize; ++i)
                out.push_back (buffer.getSample (0, i));
            position += blockSize;
        }
        return out;
    }
};

static double ms (int samples) { return 1000.0 * samples / rate; }

static float noise (int64_t t)
{
    // Deterministic white noise from the sample index
    uint32_t x = (uint32_t) t * 2654435761u + 12345u;
    x ^= x >> 13; x *= 0x5bd1e995; x ^= x >> 15;
    return (float) ((double) (x & 0xffffff) / (double) 0x800000 - 1.0) * 0.3f;
}

/** A chord of harmonic tones, detuned by the given cents from A440. */
static float chord (int64_t t, double cents)
{
    static const double notes[] = { 110.0, 164.81, 220.0, 277.18, 329.63 };
    const double detune = std::exp2 (cents / 1200.0);
    double v = 0.0;
    for (double hz : notes)
        for (int k = 1; k <= 8; ++k)
            v += 0.03 / k * std::sin (2.0 * juce::MathConstants<double>::pi * k * hz * detune * (double) t / rate + k * hz);
    return (float) v;
}

//==============================================================================
static void testLatency()
{
    std::printf ("\nLatency for each model, quality and engine\n");
    Rig rig;
    auto& n = rig.node;
    checkRange ("Shift, Live (Delay 10 ms, the default), ms", ms (n.getLatencySamples()), 10.5, 11.0);

    const auto switchTo = [&] (const char* id, float value)
    {
        n.parameter (id).set (value);
        rig.run (0.05, noise);   // the dip, and the switch
        pump();                  // the report, on the message thread
    };

    switchTo ("delay", 0.0f);
    checkRange ("Shift, Live, Delay 5 ms, ms", ms (n.getLatencySamples()), 5.0, 5.5);
    switchTo ("quality", 1.0f);
    checkRange ("Shift, High (Delay doesn't apply), ms", ms (n.getLatencySamples()), 150.0, 250.0);
    switchTo ("model", 1.0f);
    checkRange ("Bend, Classic (Delay doesn't apply), ms", ms (n.getLatencySamples()), 9.5, 10.5);
    switchTo ("engine", 1.0f);
    checkRange ("Bend, Chords, Delay 5 ms, ms", ms (n.getLatencySamples()), 5.0, 5.5);
    switchTo ("delay", 1.0f);
    checkRange ("Bend, Chords, Delay 10 ms, ms", ms (n.getLatencySamples()), 10.5, 11.0);
    switchTo ("model", 0.0f);
    checkRange ("Back to Shift (still High), ms", ms (n.getLatencySamples()), 150.0, 250.0);

    // Moving a knob doesn't change it
    const int before = n.getLatencySamples();
    n.parameter ("semitones").set (7.0f);
    n.parameter ("cents").set (-30.0f);
    rig.run (0.1, noise);
    pump();
    check ("Semitones and Cents don't change the latency", n.getLatencySamples() == before);
}

static void testSwitchDips()
{
    std::printf ("\nA switch dips instead of clicking\n");
    Rig rig;
    rig.node.parameter ("semitones").set (3.0f);
    const auto tone = [] (int64_t t) { return (float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (double) t / rate)); };
    rig.run (0.5, tone);
    rig.node.parameter ("quality").set (1.0f);
    const auto out = rig.run (0.5, tone);

    // The largest step between samples, against a 220 Hz sine shifted up 3 semitones at 0.5 (at most about 0.017)
    double largest = 0.0;
    for (size_t i = 1; i < out.size(); ++i)
        largest = std::max (largest, (double) std::abs (out[i] - out[i - 1]));
    checkRange ("Largest step through a Live to High switch", largest, 0.0, 0.03);

    // It came back: the last 0.1 s isn't silent
    double energy = 0.0;
    for (size_t i = out.size() - 4800; i < out.size(); ++i) energy += out[i] * out[i];
    check ("Sound after the switch", energy > 1.0);
}

static void testBypass()
{
    std::printf ("\nBypassed: the input straight through, no latency, bit-exact\n");
    for (int config = 0; config < 6; ++config)
    {
        Rig rig;
        auto& n = rig.node;
        n.parameter ("model").set (config == 2 || config == 3 || config == 5 ? 1.0f : 0.0f);
        n.parameter ("quality").set (config == 1 ? 1.0f : 0.0f);
        n.parameter ("engine").set (config == 3 || config == 5 ? 1.0f : 0.0f);
        n.parameter ("delay").set (config >= 4 ? 0.0f : 1.0f);
        n.parameter ("semitones").set (5.0f);
        n.parameter ("treadle").set (60.0f);
        rig.run (0.05, noise);
        pump();
        n.parameter ("bypass").set (1.0f);
        rig.run (0.3, noise);   // the fade, and past the longest latency
        const auto start = rig.position;
        const auto out = rig.run (0.5, noise);
        pump();                 // the report of no latency, on the message thread
        const int latency = n.getLatencySamples();
        bool exact = latency == 0;
        int firstWrong = -1;
        for (size_t i = 0; i < out.size(); ++i)
            if (out[i] != noise (start + (int64_t) i)) { if (exact) firstWrong = (int) i; exact = false; }
        if (firstWrong >= 0) std::printf ("       first difference at %d: %g, expected %g\n", firstWrong, out[(size_t) firstWrong], noise (start + firstWrong));
        const char* names[] = { "Shift Live 10 ms", "Shift High", "Bend Classic", "Bend Chords 10 ms", "Shift Live 5 ms", "Bend Chords 5 ms" };
        char what[96];
        std::snprintf (what, sizeof what, "%s: bypassed, latency %d and the output is the input", names[config], latency);
        check (what, exact);

        // Switched back on: the latency comes back, and the input stands in while the engine warms up, so the
        // only gap is the dip
        const auto tone = [] (int64_t t) { return (float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (double) t / rate)); };
        n.parameter ("bypass").set (0.0f);
        const auto back = rig.run (0.5, tone);
        pump();
        int quiet = 0, longestQuiet = 0;
        for (size_t i = 0; i < back.size(); ++i)
        {
            quiet = std::abs (back[i]) < 0.01f ? quiet + 1 : 0;
            longestQuiet = std::max (longestQuiet, quiet);
        }
        std::snprintf (what, sizeof what, "%s: switched on, the latency comes back (samples)", names[config]);
        check (what, n.getLatencySamples() > 0);
        std::snprintf (what, sizeof what, "%s: switched on, longest near-silence, ms", names[config]);
        checkRange (what, ms (longestQuiet), 0.0, 12.0);
    }
}

static void testNoShift()
{
    std::printf ("\nNo shift: the input, delayed by the latency, bit-exact\n");
    Rig rig;
    rig.run (0.2, noise);
    const auto start = rig.position;
    const auto out = rig.run (0.5, noise);
    const int latency = rig.node.getLatencySamples();
    bool exact = true;
    for (size_t i = 0; i < out.size(); ++i)
        exact = exact && out[i] == noise (start + (int64_t) i - latency);
    check ("Shift at 0 semitones and 0 cents", exact);
}

static void testMatch()
{
    std::printf ("\nMatch\n");
    {
        // Pitch on the instrument, the track on the Key pins, 15 cents flat: Cents goes to about -15
        Rig rig;
        rig.node.startMatch();
        rig.run (PitchNode::matchSeconds + 0.5, noise, [] (int64_t t) { return chord (t, -15.0); });
        pump();
        const auto status = rig.node.getMatchStatus();
        check ("From the Key pins: applied", status.state == PitchNode::MatchStatus::State::applied && status.fromKey);
        checkRange ("From the Key pins: Cents", rig.node.parameter ("cents").get(), -16.0, -14.0);
    }
    {
        // Pitch on the track, 22 cents sharp, nothing on the Key pins: Cents goes to about -22
        Rig rig;
        rig.node.startMatch();
        rig.run (8.0, [] (int64_t t) { return chord (t, 22.0); });
        rig.node.stopMatch();
        rig.run (0.1, [] (int64_t t) { return chord (t, 22.0); });
        pump();
        const auto status = rig.node.getMatchStatus();
        check ("From the main input, stopped after 8 s: applied", status.state == PitchNode::MatchStatus::State::applied && ! status.fromKey);
        checkRange ("From the main input: Cents", rig.node.parameter ("cents").get(), -23.0, -21.0);
    }
    {
        // Noise alone: refused, Cents untouched
        Rig rig;
        rig.node.parameter ("cents").set (4.0f);
        rig.node.startMatch();
        rig.run (PitchNode::matchSeconds + 0.5, noise);
        pump();
        check ("Noise: refused", rig.node.getMatchStatus().state == PitchNode::MatchStatus::State::refused);
        checkRange ("Noise: Cents unchanged", rig.node.parameter ("cents").get(), 3.99, 4.01);
    }
    {
        // Stopped too soon: refused
        Rig rig;
        rig.node.startMatch();
        rig.run (2.0, [] (int64_t t) { return chord (t, 10.0); });
        rig.node.stopMatch();
        rig.run (0.1, noise);
        pump();
        check ("Stopped after 2 s: refused", rig.node.getMatchStatus().state == PitchNode::MatchStatus::State::refused);
    }
}

static void testState()
{
    std::printf ("\nSaved and restored\n");
    Rig a;
    a.node.parameter ("model").set (1.0f);
    a.node.parameter ("setting").set (8.0f);
    a.node.parameter ("treadle").set (42.0f);
    a.node.parameter ("momentary").set (1.0f);
    a.node.parameter ("engage").set (1.0f);
    a.node.parameter ("cents").set (-12.3f);
    juce::MemoryBlock state;
    a.node.getStateInformation (state);

    Rig b;
    b.node.setStateInformation (state.getData(), (int) state.getSize());
    check ("Model, setting, treadle, momentary and cents restored",
           b.node.getModel() == PitchNode::Model::bend && b.node.parameter ("setting").getIndex() == 8
               && std::abs (b.node.parameter ("treadle").get() - 42.0f) < 0.01f && b.node.parameter ("momentary").isOn()
               && std::abs (b.node.parameter ("cents").get() + 12.3f) < 0.01f);
    check ("A held footswitch isn't saved as held", ! b.node.parameter ("engage").isOn());
}

static void testGraphFollowsLatency()
{
    std::printf ("\nA graph's latency after its rebuild follows a switch\n");
    juce::AudioProcessorGraph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);
    graph.prepareToPlay (rate, blockSize);
    using IO = juce::AudioProcessorGraph::AudioGraphIOProcessor;
    auto in = graph.addNode (std::make_unique<IO> (IO::audioInputNode));
    auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode));
    auto pitchNode = graph.addNode (std::make_unique<PitchNode>());
    for (int ch = 0; ch < 2; ++ch)
    {
        graph.addConnection ({ { in->nodeID, ch }, { pitchNode->nodeID, ch } });
        graph.addConnection ({ { pitchNode->nodeID, ch }, { out->nodeID, ch } });
    }
    pump();
    checkRange ("Graph latency with Live, ms", ms (graph.getLatencySamples()), 10.5, 11.0);

    auto& pitch = *dynamic_cast<PitchNode*> (pitchNode->getProcessor());
    pitch.parameter ("quality").set (1.0f);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (int i = 0; i < 20; ++i)
    {
        buffer.clear();
        graph.processBlock (buffer, midi);
    }
    pump();              // the node reports its new latency
    graph.rebuild();     // as PluginGraph's LatencyWatcher does on that report
    pump();
    checkRange ("Graph latency with High, after the rebuild, ms", ms (graph.getLatencySamples()), 150.0, 250.0);
    graph.releaseResources();
}

int main()
{
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    testLatency();
    testSwitchDips();
    testBypass();
    testNoShift();
    testMatch();
    testState();
    testGraphFollowsLatency();

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();
    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "All passed" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
