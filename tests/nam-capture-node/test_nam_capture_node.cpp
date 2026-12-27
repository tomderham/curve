/*  The NAM Capture: playing the test sound through copies of the plug-ins, lined up and at their best
    quality; asking when a model can't hold what they do; the trainer's progress, failures and end; saving;
    and cancelling. The trainer is a stand-in (see stand_in_trainer.sh); the real one is tested in tests/nam-trainer.
*/

#include "../../Source/Plugins/NamCaptureNode.h"
#include "../../Source/Plugins/NamCaptureSignal.h"
#include "../../Source/Plugins/InternalParameter.h"
#include <csignal>
#include <cstdio>

juce::AudioProcessorEditor* NamCaptureNode::createEditor() { return nullptr; }

static int failures = 0;
static void check (const char* what, bool ok, double value = 0.0)
{
    std::printf ("%s %s (%.4g)\n", ok ? "  ok  " : "FAILED", what, value);
    failures += ok ? 0 : 1;
}

using NodeID = juce::AudioProcessorGraph::NodeID;
using Stage = NamCapture::Stage;

/** Overdrives, with latency it reports and delay it doesn't, and if asked for a tremolo or an echo. */
struct Effect final : public juce::AudioPluginInstance
{
    struct Settings { float drive = 4.0f, tremolo = 0.0f, echo = 0.0f, out = 0.5f; int reported = 64, unreported = 0; float quality = 0.0f; bool mixes = false; } s;
    InternalParameter* oversampling = nullptr;
    static inline std::atomic<int> numAlive { 0 }, lowUsed { 0 }, realtimeUsed { 0 };
    static inline std::atomic<double> rateUsed { 0.0 };

    Effect() : AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                     .withOutput ("Out", juce::AudioChannelSet::stereo())) 
    {
        auto choice = InternalParameter::makeChoice ("oversampling", "Oversampling", { "High", "Low" }, 1);
        oversampling = choice.get();
        addHostedParameter (std::move (choice));
        ++numAlive;
    }
    ~Effect() override { --numAlive; }
    std::vector<float> line, echoes;
    size_t at = 0, echoAt = 0;
    double phase = 0.0;
    void prepareToPlay (double r, int) override { rateUsed = r; setLatencySamples (s.reported); reset(); }
    void reset() override { line.assign ((size_t) (s.reported + s.unreported) + 1, 0.0f); echoes.assign (14400, 0.0f); at = echoAt = 0; }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        lowUsed += oversampling->getIndex() == 1;
        realtimeUsed += ! isNonRealtime();
        for (int n = 0; n < b.getNumSamples(); ++n)
        {
            const float in = s.mixes ? 0.5f * (b.getSample (0, n) + b.getSample (1, n)) : b.getSample (0, n);
            float v = std::tanh (s.drive * in) + s.echo * echoes[echoAt];
            echoes[echoAt] = v;
            echoAt = (echoAt + 1) % echoes.size();
            phase += 4.0 / getSampleRate();
            v *= s.out * (1.0f - s.tremolo * (0.5f + 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * phase)));
            line[at] = v;
            at = (at + 1) % line.size();
            b.setSample (0, n, line[at]);
            b.setSample (1, n, 0.123f);     // the right side's not what's captured
        }
    }
    void getStateInformation (juce::MemoryBlock& m) override { m.append (&s, sizeof (s)); }
    void setStateInformation (const void* d, int) override { std::memcpy (&s, d, sizeof (s)); oversampling->setValueNotifyingHost (1.0f); }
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

static CaptureSource sourceOf (Effect::Settings settings)
{
    CaptureSource source;
    CaptureSource::Item item;
    item.id = NodeID (1);
    item.name = "Effect";
    item.description.pluginFormatName = "Internal";
    item.state.append (&settings, sizeof (settings));
    item.layout.inputBuses.add (juce::AudioChannelSet::stereo());
    item.layout.outputBuses.add (juce::AudioChannelSet::stereo());
    source.items.push_back (item);
    source.tool = NodeID (9);
    source.connections.push_back ({ { NodeID (9), 0 }, { NodeID (1), 0 } });
    for (int ch = 0; ch < 2; ++ch)
        source.connections.push_back ({ { NodeID (1), ch }, { NodeID (9), 0 } });
    source.create = [] (const juce::PluginDescription&, double, int, CaptureSource::Created created)
    { juce::MessageManager::callAsync ([created] { created (std::make_unique<Effect>(), {}); }); };
    source.makeGraph = [] { return std::make_unique<juce::AudioProcessorGraph>(); };
    return source;
}

/** As the node's wired, with its one pin each way. */
static void testWiring()
{
    using Connections = std::vector<juce::AudioProcessorGraph::Connection>;
    const NodeID tool (9), effect (1), other (2);
    const auto made = [&] (Connections c, bool secondEffect = false)
    {
        auto source = sourceOf ({});
        if (secondEffect)
        {
            source.items.push_back (source.items[0]);
            source.items[1].id = other;
        }
        source.connections = std::move (c);
        source.makeMono();
        std::sort (source.connections.begin(), source.connections.end());
        return source.connections;
    };
    const Connections both { { { effect, 0 }, { tool, 0 } }, { { tool, 0 }, { effect, 0 } }, { { tool, 0 }, { effect, 1 } } };
    check ("one wire: to both sides of a stereo input", made ({ both[0], both[1] }) == both);
    check ("or from its right side", made ({ both[0], both[2] }) == both);
    check ("wired to both: as it is", made (both) == both);
    check ("both outputs wired back: the left", made ({ both[0], both[1], both[2], { { effect, 1 }, { tool, 0 } } }) == both);
    check ("the right one alone: that", made ({ { { effect, 1 }, { tool, 0 } }, both[1] })[0].source.channelIndex == 1);

    const Connections parallel { { { effect, 0 }, { tool, 0 } }, { { other, 0 }, { tool, 0 } }, { { tool, 0 }, { effect, 0 } },
                                 { { tool, 0 }, { effect, 1 } }, { { tool, 0 }, { other, 0 } }, { { tool, 0 }, { other, 1 } } };
    check ("two plug-ins side by side: both heard", made (parallel, true) == parallel);

    const Connections crossed { { { effect, 0 }, { tool, 0 } }, { { other, 0 }, { effect, 1 } }, { { tool, 0 }, { effect, 0 } },
                                { { tool, 0 }, { other, 0 } }, { { tool, 0 }, { other, 1 } } };
    check ("the other side's something else's: left alone", made (crossed, true) == crossed);
}

static std::vector<float> readWav (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
    if (reader == nullptr) return {};
    std::vector<float> v ((size_t) reader->lengthInSamples);
    float* channel = v.data();
    reader->read (&channel, 1, 0, (int) v.size());
    return v;
}

static juce::File folder;
static Stage settle (NamCapture& c) { c.waitWhile (Stage::playing, 60000); c.waitWhile (Stage::training, 20000); return c.getStage(); }
static int numTemporary()   { return juce::File::getSpecialLocation (juce::File::tempDirectory).getNumberOfChildFiles (juce::File::findDirectories, "Curve NAM Capture*"); }
static bool isRunning (int pid) { return pid > 0 && kill (pid, 0) == 0; }

static void testCapture()
{
    auto& c = NamCapture::get();
    const auto target = folder.getChildFile ("target.wav"), model = folder.getChildFile ("A model, \xc3\xa9.nam");
    setenv ("STAND_IN_TARGET", target.getFullPathName().toRawUTF8(), 1);
    check ("a capture can be made", c.whyNot().isEmpty());

    Effect::Settings s;
    s.unreported = 30;
    s.mixes = true;     // at half the level, if it only got one side
    Effect::lowUsed = Effect::realtimeUsed = 0;
    model.replaceWithText ("old");
    c.start (sourceOf (s), model);
    check ("it's busy", c.isBusy() && c.getStage() == Stage::playing);
    c.start (sourceOf (s), folder.getChildFile ("other.nam"));
    check ("and done", settle (c) == Stage::done);
    check ("saved where it was to go", c.getFile() == model && ! c.wasSavedElsewhere());
    check ("one at a time", ! folder.getChildFile ("other.nam").exists());
    check ("the best epoch's error", std::abs (c.getErrorDb() + 30.0) < 0.01, c.getErrorDb());
    check ("the copies are gone", Effect::numAlive == 0, Effect::numAlive.load());
    check ("played at 48 kHz, at High, not in real time", juce::exactlyEqual (Effect::rateUsed.load(), 48000.0) && Effect::lowUsed == 0 && Effect::realtimeUsed == 0);
    check ("nothing's left in the temporary folder", numTemporary() == 0, numTemporary());

    const auto arguments = juce::StringArray::fromTokens (model.loadFileAsString(), " ", "");
    const int delay = arguments[arguments.indexOf ("--delay") + 1].getIntValue();
    check ("found the delay that isn't reported, less one", delay == 29, delay);
    check ("the model has its name", model.loadFileAsString().contains ("--name A model, \xc3\xa9 --loudness"));

    std::unique_ptr<juce::AudioFormatReader> flac (juce::FlacAudioFormat().createReaderFor (folder.getChildFile ("sounds/playing.flac").createInputStream().release(), true));
    std::vector<float> playing ((size_t) flac->lengthInSamples);
    float* channel = playing.data();
    flac->read (&channel, 1, 0, (int) playing.size());
    const auto sound = NamCaptureSignal::make (playing);
    const auto answer = readWav (target);
    check ("the target's as long as the sound", answer.size() == sound.size() && (int) sound.size() == NamCaptureSignal::totalLength);
    double worst = 0.0;
    for (size_t i = 30; i < answer.size(); ++i)
        worst = juce::jmax (worst, (double) std::abs (answer[i] - 0.5f * std::tanh (4.0f * sound[i - 30])));
    check ("and is what the plug-ins make of it, without the latency they report", worst < 1.0e-5, worst);
}

static void testAsking()
{
    auto& c = NamCapture::get();
    Effect::Settings s;
    s.tremolo = 0.6f;
    c.start (sourceOf (s), folder.getChildFile ("t.nam"));
    check ("a tremolo: asks", settle (c) == Stage::asking && c.changesOverTime() && ! c.ringsOn());
    check ("with the copies gone", Effect::numAlive == 0);
    c.cancel();
    check ("cancelled: nothing's made", c.getStage() == Stage::idle && ! folder.getChildFile ("t.nam").exists() && numTemporary() == 0);
    s.tremolo = 0.0f;
    s.echo = 0.4f;
    c.start (sourceOf (s), folder.getChildFile ("t.nam"));
    check ("an echo: asks", settle (c) == Stage::asking && c.ringsOn() && ! c.changesOverTime());
    c.trainAnyway();
    c.waitWhile (Stage::asking, 5000);
    check ("trained anyway", settle (c) == Stage::done && folder.getChildFile ("t.nam").existsAsFile());
}

static void testFailures()
{
    auto& c = NamCapture::get();
    const auto to = folder.getChildFile ("f.nam");
    Effect::Settings s;
    s.out = 0.0f;
    c.start (sourceOf (s), to);
    check ("silent: said", settle (c) == Stage::failed && c.getError().startsWith ("Nothing came back"));
    s.out = std::numeric_limits<float>::quiet_NaN();
    c.start (sourceOf (s), to);
    check ("not numbers: said", settle (c) == Stage::failed && c.getError().contains ("invalid audio"));
    s = {};
    CaptureSource none;
    none.error = "Nothing's connected";
    c.start (std::move (none), to);
    check ("nothing to capture: said", c.getStage() == Stage::failed && c.getError() == "Nothing's connected");
    c.start (sourceOf (s), juce::File ("/nonexistent/f.nam"));
    check ("a folder that isn't there: said before starting", c.getStage() == Stage::failed && c.getError().startsWith ("Couldn't save in"));

    setenv ("STAND_IN", "fails", 1);
    c.start (sourceOf (s), to);
    check ("the trainer's reason is said", settle (c) == Stage::failed && c.getError() == "Training stopped: it diverged");
    setenv ("STAND_IN", "dies", 1);
    c.start (sourceOf (s), to);
    check ("a trainer that crashes: said", settle (c) == Stage::failed && c.getError() == "Training stopped unexpectedly");

    const auto pidFile = folder.getChildFile ("pid");
    setenv ("STAND_IN", "hangs", 1);
    setenv ("STAND_IN_PID", pidFile.getFullPathName().toRawUTF8(), 1);
    c.start (sourceOf (s), to);
    c.waitWhile (Stage::playing, 60000);
    for (int i = 0; i < 500 && ! pidFile.existsAsFile(); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    const int pid = pidFile.loadFileAsString().getIntValue();
    check ("training: running, with its progress", isRunning (pid) && c.getStage() == Stage::training && c.getProgress() > 0.0, c.getProgress());
    c.cancel();
    check ("cancelled: the trainer's gone, and nothing's saved", ! isRunning (pid) && c.getStage() == Stage::idle && ! to.exists() && numTemporary() == 0);
    unsetenv ("STAND_IN");

    c.start (sourceOf (s), to);
    c.cancel();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    check ("cancelled while it's making copies", c.getStage() == Stage::idle && Effect::numAlive == 0);
    c.start (sourceOf (s), to);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
}

int main (int, char** argv)
{
    const juce::File here { juce::String (argv[1]) }, sounds { juce::String (argv[2]) };
    folder = juce::File::createTempFile ("nam-capture-test");
    folder.createDirectory();
    sounds.copyDirectoryTo (folder.getChildFile ("sounds"));
    {
        juce::ScopedJuceInitialiser_GUI juce;
        NamCapture::get().setFiles ({ here.getChildFile ("stand_in_trainer.sh"), folder.getChildFile ("sounds") });
        testWiring();
        testCapture();
        testAsking();
        testFailures();
    }   // and deleted while it's capturing, as Curve quits
    check ("quitting meanwhile leaves nothing", NamCapture::getIfExists() == nullptr && Effect::numAlive == 0 && numTemporary() == 0);
    folder.deleteRecursively();
    std::printf (failures == 0 ? "All NAM Capture node tests passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
