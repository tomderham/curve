/*  The IR Capture node: which plug-ins its connections pick out; copying them and measuring them;
    saving what it finds; and an IR Loader with that file sounding as the plug-ins do. Also
    cancelling, being deleted meanwhile, and plug-ins that can't be copied.

    Built against Curve's own IRCaptureNode.cpp and IRLoaderNode.cpp (see run.sh). The measurement
    itself is tested in tests/ir-capture-dsp, and leaving its input out of the graph in
    tests/graph-rendering.
*/

#include "../../Source/Plugins/IRCaptureNode.h"
#include "../../Source/Plugins/IRCapturePath.h"
#include "../../Source/Plugins/IRLoaderNode.h"
#include <cstdio>

juce::AudioProcessorEditor* IRLoaderNode::createEditor() { return nullptr; }
juce::AudioProcessorEditor* IRCaptureNode::createEditor() { return nullptr; }
juce::PropertiesFile* getUserSettings() { return nullptr; }

static int failures = 0;
static void check (const char* what, bool ok, double value = 0.0)
{
    std::printf ("%s %s (%.4g)\n", ok ? "  ok  " : "FAILED", what, value);
    failures += ok ? 0 : 1;
}

using NodeID = juce::AudioProcessorGraph::NodeID;
using Connection = juce::AudioProcessorGraph::Connection;
static constexpr double rate = 48000.0;

/** Mixes its sides, delays them, and rings: an effect with settings, a state and latency, which it
    says only once it's played, as some do. */
struct Effect final : public juce::AudioPluginInstance
{
    Effect() : AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                     .withOutput ("Out", juce::AudioChannelSet::stereo())) { ++numAlive; }
    ~Effect() override { --numAlive; }

    float gain = 1.0f, cross = 0.0f, clipAt = 100.0f;
    int latency = 0;
    std::vector<float> line[2];
    float held[2] {};
    size_t at = 0;
    static inline std::atomic<int> numAlive { 0 };
    static inline std::atomic<bool> sawRealtime { false };

    void prepareToPlay (double, int) override { reset(); }
    void reset() override { for (auto& l : line) l.assign ((size_t) latency + 1, 0.0f); at = 0; held[0] = held[1] = 0.0f; }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        sawRealtime = sawRealtime || ! isNonRealtime();
        if (getLatencySamples() != latency) setLatencySamples (latency);
        if (line[0].size() != (size_t) latency + 1) reset();
        for (int n = 0; n < b.getNumSamples(); ++n)
        {
            const float l = b.getSample (0, n), r = b.getSample (1, n);
            const float in[2] = { l + cross * r, r - cross * l };
            for (int ch = 0; ch < 2; ++ch)
            {
                held[ch] = 0.995f * held[ch] + in[ch];
                line[ch][at] = juce::jlimit (-clipAt, clipAt, gain * (in[ch] + 0.1f * held[ch]));
                b.setSample (ch, n, line[ch][(at + 1) % line[ch].size()]);
            }
            at = (at + 1) % line[0].size();
        }
    }
    void getStateInformation (juce::MemoryBlock& m) override { m.append (&gain, 4); m.append (&cross, 4); m.append (&clipAt, 4); m.append (&latency, 4); }
    void setStateInformation (const void* d, int) override
    {
        auto* p = static_cast<const char*> (d);
        std::memcpy (&gain, p, 4); std::memcpy (&cross, p + 4, 4); std::memcpy (&clipAt, p + 8, 4); std::memcpy (&latency, p + 12, 4);
    }
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Effect"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Effect"; d.pluginFormatName = "Internal"; }
};

static IRCaptureSource::Item itemFor (juce::uint32 id, const Effect& e, const juce::String& name)
{
    IRCaptureSource::Item item;
    item.id = NodeID (id);
    e.fillInPluginDescription (item.description);
    item.name = name;
    const_cast<Effect&> (e).getStateInformation (item.state);
    item.layout = e.getBusesLayout();
    return item;
}

static void wire (std::vector<Connection>& c, juce::uint32 from, juce::uint32 to, int channels = 3)
{
    for (int ch = 0; ch < 2; ++ch)
        if ((channels & (1 << ch)) != 0)
            c.push_back ({ { NodeID (from), ch }, { NodeID (to), ch } });
}

static IRCaptureSource sourceOf (std::vector<IRCaptureSource::Item> items, std::vector<Connection> connections)
{
    IRCaptureSource s;
    s.items = std::move (items);
    s.connections = std::move (connections);
    s.tool = NodeID (9);
    // Later, as an AUv3 is made
    s.create = [] (const juce::PluginDescription&, double, int, IRCaptureSource::Created created)
    {
        juce::MessageManager::callAsync ([created] { created (std::make_unique<Effect>(), {}); });
    };
    s.makeGraph = [] { return std::make_unique<juce::AudioProcessorGraph>(); };
    return s;
}

static void testPath()
{
    std::vector<Connection> c;
    // in 1 -> 2 -> 3 -> out 4, with 5 beside 3, 6 a dead end, 7 feeding 3 from elsewhere; the tool 9 around 2 to 3
    wire (c, 1, 2); wire (c, 2, 3); wire (c, 3, 4); wire (c, 2, 5); wire (c, 5, 9); wire (c, 2, 6); wire (c, 7, 3);
    wire (c, 9, 2); wire (c, 3, 9);
    const auto notMuted = [] (NodeID) { return false; };
    auto f = IRCapturePath::find (c, NodeID (9), notMuted);
    check ("the plug-ins between its output and input", f.nodes.size() == 3 && f.nodes[0] == NodeID (2), (double) f.nodes.size());
    check ("and only the connections between those", f.connections.size() == 10, (double) f.connections.size());
    f = IRCapturePath::find (c, NodeID (9), [] (NodeID n) { return n == NodeID (5); });
    check ("a muted branch is left out", f.nodes.size() == 2 && ! f.blockedByMute);
    f = IRCapturePath::find (c, NodeID (9), [] (NodeID n) { return n == NodeID (2); });
    check ("all through a muted one: nothing, and said why", f.nodes.empty() && f.blockedByMute);
    f = IRCapturePath::find ({}, NodeID (9), notMuted);
    check ("not connected: nothing", f.nodes.empty() && ! f.blockedByMute);
}

static juce::AudioBuffer<float> noise (int length)
{
    juce::AudioBuffer<float> b (2, length);
    juce::Random random (4);
    for (int ch = 0; ch < 2; ++ch)
        for (int n = 0; n < length; ++n)
            b.setSample (ch, n, 0.2f * (random.nextFloat() - 0.5f));
    return b;
}

static void playThrough (juce::AudioProcessor& p, juce::AudioBuffer<float>& b)
{
    juce::MidiBuffer midi;
    for (int at = 0; at < b.getNumSamples(); at += 64)
    {
        juce::AudioBuffer<float> piece (b.getArrayOfWritePointers(), 2, at, juce::jmin (64, b.getNumSamples() - at));
        p.processBlock (piece, midi);
    }
}

static void testCaptureAndLoad()
{
    Effect one, two;
    one.gain = 0.5f; one.cross = 0.4f; one.latency = 100;
    two.gain = 3.0f; two.latency = 37;

    std::vector<Connection> c;
    wire (c, 9, 1); wire (c, 1, 2); wire (c, 2, 9);
    IRCaptureNode node;
    node.prepareToPlay (rate, 512);
    node.getSource = [&] { return sourceOf ({ itemFor (1, one, "One"), itemFor (2, two, "Two") }, c); };
    node.capture();
    check ("capturing", node.getStage() == IRCaptureNode::Stage::capturing);
    check ("done", node.waitUntilDone (60000) && node.getStage() == IRCaptureNode::Stage::done);
    check ("true stereo", node.getResult().ir.size() == 4, (double) node.getResult().ir.size());
    check ("named after its plug-ins", node.getChainName() == "One + Two");
    check ("rendered as not in real time", ! Effect::sawRealtime);
    check ("the copies are gone", Effect::numAlive == 2, Effect::numAlive.load());

    const auto file = juce::File::createTempFile (".wav");
    check ("saved", node.save (file).isEmpty() && node.getSavedFile() == file);
    check ("a folder that isn't there: said", node.save (juce::File ("/nonexistent/a.wav")).isNotEmpty());

    IRLoaderNode loader;
    loader.getAutoLevelParameter().set (0.0f);
    loader.setFile (file);
    loader.prepareToPlay (rate, 64);
    check ("the IR Loader opens it", loader.waitUntilLoaded (10000) && loader.getInfo().status == IRLoaderNode::Info::Status::loaded
                                         && loader.getInfo().numChannels == 4);
    juce::AudioBuffer<float> warmUp (2, 48000);
    warmUp.clear();
    playThrough (loader, warmUp);

    auto wet = noise (24000), direct = wet;
    playThrough (loader, wet);
    one.prepareToPlay (rate, 64); two.prepareToPlay (rate, 64);
    playThrough (one, direct); playThrough (two, direct);
    double e = 0.0, p = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int n = 0; n < 24000 - 137; ++n)
        {
            const double d = direct.getSample (ch, n + 137);
            e += juce::square (wet.getSample (ch, n) - d);
            p += d * d;
        }
    const double error = 10.0 * std::log10 (e / p);
    check ("and sounds as the plug-ins do, without their latency (dB)", error < -70.0, error);
    file.deleteFile();
}

static void testWiresAndClipping()
{
    Effect clips;
    clips.clipAt = 0.05f;
    std::vector<Connection> c;
    wire (c, 9, 1, 1); wire (c, 1, 9, 1);
    IRCaptureNode node;
    node.prepareToPlay (rate, 512);
    node.getSource = [&] { return sourceOf ({ itemFor (1, clips, "Clips") }, c); };
    node.capture();
    check ("one wire each way: done", node.waitUntilDone (60000) && node.getStage() == IRCaptureNode::Stage::done);
    const auto& r = node.getResult();
    check ("as mono to stereo, the same on both sides", r.ir.size() == 2 && r.ir[0] == r.ir[1]);
    check ("measured below where it clips", r.levelDb < IRCaptureDsp::loudestDb && ! r.distorts(), r.levelDb);
}

static void testStoppingAndFailing()
{
    Effect effect;
    std::vector<Connection> c;
    wire (c, 9, 1); wire (c, 1, 9);
    const auto good = [&] { return sourceOf ({ itemFor (1, effect, "Fine") }, c); };
    {
        IRCaptureNode node;
        node.prepareToPlay (rate, 512);
        node.getSource = good;
        node.capture();
        node.cancel();
        check ("cancelled while it's making copies", node.getStage() == IRCaptureNode::Stage::idle);
        const auto untilMeasuring = [&]
        {
            for (int i = 0; i < 1000 && node.getProgress() <= 0.0 && node.getStage() == IRCaptureNode::Stage::capturing; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
        };
        node.capture();
        untilMeasuring();
        check ("cancelled while it's measuring", node.getStage() == IRCaptureNode::Stage::capturing);
        node.cancel();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        check ("and nothing's left", Effect::numAlive == 1 && node.getStage() == IRCaptureNode::Stage::idle, Effect::numAlive.load());
        node.capture();
        untilMeasuring();
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    check ("deleted while capturing", Effect::numAlive == 1, Effect::numAlive.load());

    IRCaptureNode node;
    node.prepareToPlay (rate, 512);
    node.getSource = [&]
    {
        auto s = good();
        s.create = [] (const juce::PluginDescription&, double, int, IRCaptureSource::Created created) { created (nullptr, "No license"); };
        return s;
    };
    node.capture();
    check ("a plug-in that can't be made: said which and why", node.waitUntilDone (5000) && node.getStage() == IRCaptureNode::Stage::failed
                                                                 && node.getError().contains ("Fine") && node.getError().contains ("No license"));
    node.getSource = [] { IRCaptureSource s; s.error = "Nothing's connected"; return s; };
    node.capture();
    check ("nothing to measure: said", node.getStage() == IRCaptureNode::Stage::failed && node.getError() == "Nothing's connected");
    effect.gain = 0.0f;
    node.getSource = good;
    node.capture();
    check ("silent: said", node.waitUntilDone (60000) && node.getStage() == IRCaptureNode::Stage::failed && node.getError().startsWith ("Nothing came back"));

    node.getModeParameter().set (0.0f);
    juce::MemoryBlock state;
    node.getStateInformation (state);
    IRCaptureNode other;
    other.setStateInformation (state.getData(), (int) state.getSize());
    check ("its setting is saved", other.getModeParameter().getIndex() == 0);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    testPath();
    testCaptureAndLoad();
    testWiresAndClipping();
    testStoppingAndFailing();
    std::printf (failures == 0 ? "All IR Capture node tests passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
