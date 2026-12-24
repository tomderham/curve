/*  AudioDiagnostics itself, with a graph rendered as the app renders it: while it's off it writes
    nothing; a block that overruns is logged with the node behind it; a late callback and the
    loopback's troubles are logged; a flood of them is cut short, and it carries on after; the file
    starts again when it's full; and it carries on, or not, the next time Curve opens.

    run.sh gives it a home folder of its own, so it never touches the real log.
*/

#include "../../Source/AudioDiagnostics.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static std::unique_ptr<juce::PropertiesFile> settings;
juce::PropertiesFile* getUserSettings() { return settings.get(); }

struct BusyNode final : public juce::AudioProcessor
{
    BusyNode() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo())) {}

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        b.clear();
        const auto start = juce::Time::getMillisecondCounterHiRes();
        while (juce::Time::getMillisecondCounterHiRes() - start < busyMs) {}
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Busy"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    double busyMs = 0.0;
};

static void runFor (int ms)   { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static juce::String readLog() { return AudioDiagnostics::getLogFile().loadFileAsString(); }

int main()
{
    const juce::File home (juce::String (std::getenv ("CURVE_TEST_HOME")));
    const auto log = AudioDiagnostics::getLogFile();

    if (! home.isDirectory() || ! log.isAChildOf (home))
    {
        std::printf ("FAILED not in a home folder of its own: %s\n", log.getFullPathName().toRawUTF8());
        return 1;
    }

    juce::MessageManager::getInstance();
    settings = std::make_unique<juce::PropertiesFile> (home.getChildFile ("test.settings"), juce::PropertiesFile::Options());

    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;      // 5.33 ms
    using Graph = juce::AudioProcessorGraph;
    Graph graph;
    graph.setPlayConfigDetails (0, 2, rate, blockSize);
    const auto out = graph.addNode (std::make_unique<Graph::AudioGraphIOProcessor> (Graph::AudioGraphIOProcessor::audioOutputNode));
    const auto busy = graph.addNode (std::make_unique<BusyNode>());
    graph.addConnection ({ { busy->nodeID, 0 }, { out->nodeID, 0 } });
    graph.prepareToPlay (rate, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    const auto render = [&] (double busyMs)
    {
        static_cast<BusyNode*> (busy->getProcessor())->busyMs = busyMs;
        const auto c = AudioDiagnostics::beginCallback (blockSize, rate);
        graph.processBlock (buffer, midi);
        AudioDiagnostics::endCallback (c, &graph, nullptr);
    };

    auto& diagnostics = AudioDiagnostics::getInstance();
    AudioDiagnostics::Sources sources;
    int setups = 0, dropouts = 5;
    juce::String setup ("      Buffer 256");
    sources.describeSetup = [&] { ++setups; return setup; };
    sources.describeLoad = [] { return juce::String ("the loads"); };
    sources.describeNode = [&] (int, juce::uint32 id) { return (id == busy->nodeID.uid ? "Busy #" : "other #") + juce::String (id); };
    sources.getDeviceDropouts = [&] { return dropouts; };
    diagnostics.setSources (sources);

    //==============================================================================
    diagnostics.startFromSettings();
    render (7.0);
    AudioDiagnostics::recordFifoUnderrun (256, 0);
    CURVE_AUDIO_LOG ("not written %d", 1);
    runFor (300);
    check ("while it's off, there's no log", ! AudioDiagnostics::isRecording() && ! log.exists());

    //==============================================================================
    diagnostics.setRecording (true);
    runFor (1200);
    dropouts = 7;
    render (0.0);
    render (7.0);                                   // an overrun
    render (0.0);
    juce::Thread::sleep (25);
    render (0.0);                                   // late
    AudioDiagnostics::recordFifoUnderrun (256, 100);
    AudioDiagnostics::recordFifoDrop (3000, 2000, 1500);
    AudioDiagnostics::recordFifoLevel (640);
    AudioDiagnostics::recordTapDelivery (512);
    AudioDiagnostics::recordTapLevel (0.5f);
    AudioDiagnostics::recordOutputGuard (2, -3.5, -20.0);
    AudioDiagnostics::recordTapLevel (0.1f);
    CURVE_AUDIO_LOG ("[Test] a line from %s", "the app");
    setup = "      Buffer 128";
    runFor (2500);
    auto text = readLog();
    check ("turned on, it starts with a header and how to read it", text.contains ("=== Curve audio diagnostics") && text.contains ("How to read this log"));
    check ("the setup is written, and again as it changes, but only then", text.contains ("Buffer 256") && text.contains ("Buffer 128")
                                                                             && setups >= 2 && text.indexOf ("Buffer 256") == text.lastIndexOf ("Buffer 256"));
    const auto overrun = text.fromFirstOccurrenceOf ("OVERRUN  ", false, false).fromFirstOccurrenceOf ("OVERRUN  ", false, false);
    check ("a block that overran is logged once", text.contains ("(256 samples), with") && text.indexOf ("(256 samples), with") == text.lastIndexOf ("(256 samples), with"));
    check ("with the node behind it first", overrun.fromFirstOccurrenceOf ("\n", false, false).upToFirstOccurrenceOf ("\n", false, false).contains ("Busy #"));
    check ("a late callback is logged once, and not the one after the overrun", text.contains ("after the last") && text.indexOf ("after the last") == text.lastIndexOf ("after the last"));
    check ("the loopback running dry, and dropping", text.contains ("256 samples needed, 100 there") && text.contains ("dropped 1500 samples"));
    check ("the figures, with macOS's dropouts since it was turned on", text.contains ("Overruns 1, late callbacks 1, dropouts macOS counted 2") && text.contains ("the loads"));
    check ("the loopback's highest level", text.contains ("peak -6.02 dB"));
    check ("the output guard muting", text.contains ("muted the output: -3.5 dBFS, against -20.0 dBFS before"));
    check ("and the app's own lines", text.contains ("[Test] a line from the app"));

    //==============================================================================
    // One node switched on and another deleted, of several
    setup = "      Buffer 128\n        #1 A\n        #2 B, bypassed\n        #3 C\n        #4 D\n        #5 E";
    runFor (2300);
    setup = "      Buffer 128\n        #1 A\n        #2 B\n        #3 C\n        #4 D";
    runFor (2300);
    const auto changed = readLog().fromFirstOccurrenceOf ("SETUP changed, now:\n", false, false);
    check ("a small change to the setup is written as only what changed", changed.startsWith ("        #2 B\n        #5 E  (gone)\n") && ! changed.contains ("#3 C"));

    for (int i = 0; i < 10000; ++i)
        AudioDiagnostics::recordFifoUnderrun (256, 1);

    runFor (1500);
    text = readLog();
    check ("a flood of events is cut short, the rest counted", text.contains ("more events not listed") && text.contains ("events lost") && text.length() < 20000);
    AudioDiagnostics::recordFifoUnderrun (256, 99);
    runFor (600);
    check ("and those after it are logged", readLog().contains ("256 samples needed, 99 there"));

    //==============================================================================
    // Every block overrunning, as with too heavy a chain, seen by the message thread now and then
    const auto numNodeLines = []
    {
        const auto all = readLog();
        return (all.length() - all.replace ("Busy #", {}).length()) / 6;
    };
    const auto before = numNodeLines();

    for (int i = 0; i < 350; ++i)
    {
        render (6.0);

        if (i % 40 == 39)
            runFor (5);
    }

    runFor (1200);
    const auto listed = numNodeLines() - before;
    std::printf ("        (listed %d times)\n", listed);
    check ("while every block overruns, the nodes behind it are listed about twice a second", listed >= 3 && listed <= 6);

    //==============================================================================
    const auto older = log.getSiblingFile ("Audio Diagnostics (older).log");
    const auto line = juce::String::repeatedString ("x", 500);
    for (int i = 0; i < 22000; ++i)
        CURVE_AUDIO_LOG ("%s", line.toRawUTF8());

    check ("a full log is kept as the older one, and the new one has the header and setup",
           older.getSize() > 10000000 && older.getSize() < 11000000 && log.getSize() < 2000000
               && readLog().contains ("How to read this log") && readLog().contains ("SETUP\n      Buffer 128\n        #1 A\n        #2 B\n"));

    //==============================================================================
    diagnostics.shutdown();
    check ("quitting stops it", ! AudioDiagnostics::isRecording() && readLog().contains ("Curve quit"));
    diagnostics.startFromSettings();
    check ("and opening carries on", AudioDiagnostics::isRecording());
    diagnostics.setRecording (false);
    diagnostics.startFromSettings();
    check ("turned off, it stays off", ! AudioDiagnostics::isRecording());

    settings->setValue ("audioDiagnosticsUntil", juce::String (juce::Time::currentTimeMillis() + 600));
    diagnostics.startFromSettings();
    const auto wasOn = AudioDiagnostics::isRecording();
    runFor (1200);
    check ("and once its day is over it turns itself off", wasOn && ! AudioDiagnostics::isRecording() && settings->getValue ("audioDiagnosticsUntil") == "0");

    diagnostics.shutdown();
    graph.clear();
    settings = nullptr;
    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d audio diagnostics recorder checks failed\n", failures);
        return 1;
    }

    std::printf ("All audio diagnostics tests passed\n");
    return 0;
}
