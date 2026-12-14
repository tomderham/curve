/*  Renders several copies of one installed Audio Unit at the same time, on several threads, as
    Curve's Multi-Core Processing does, to find plug-ins that don't stand it. Run by run.py, one
    plug-in per process, so a crash or a hang only ends that plug-in's run.

    The copies sit side by side in a graph rendered in double precision, as Curve renders: each
    gets the same audio, or the same notes if it's an instrument, and its own output channels.
    The graph renders in real time on a real-time thread: first a warm-up on one thread, not
    measured, as some plug-ins load samples or models in the background, then three phases:

      serial     on one thread, for reference
      parallel   on several threads (Always)
      switching  between several threads and one (Always and Automatic), as Automatic does when a
                 preset's load comes and goes, with one copy bypassed and unbypassed

    It reports each copy's level in each phase (a copy that goes silent or changes level only on
    several threads doesn't stand being run alongside itself), any output that isn't finite, the
    time blocks take, and how many are late. Prints PASS, WARN or FAIL, and exits 0, 1 or 2; 3 if
    the rendering thread stops (a hang).

    Usage: AUParallelWorker --list
           AUParallelWorker --test <au-identifier> [--copies 3] [--seconds 12] [--warm-up 5] [--sample-rate 48000]
                            [--block-size 128] [--state-from-filtergraph <preset>]
*/

#include <JuceHeader.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <vector>

namespace
{

void logLine (const juce::String& line)
{
    std::fprintf (stdout, "%s\n", line.toRawUTF8());
    std::fflush (stdout);
}

using Graph = juce::AudioProcessorGraph;
using IO = Graph::AudioGraphIOProcessor;
using Mode = Graph::ParallelMode;

struct Config
{
    bool list = false;
    juce::String pluginId, filtergraph, badArgument;
    int copies = 3;
    double seconds = 12.0;
    double warmUpSeconds = 5.0; // on one thread, not measured: some plug-ins load samples or models in the background
    double sampleRate = 48000.0;
    int blockSize = 128;
};

Config parseArgs (const juce::StringArray& args)
{
    Config c;

    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        const auto next = [&] { return i + 1 < args.size() ? args[++i] : juce::String(); };

        if (a == "--list")                         c.list = true;
        else if (a == "--test")                    c.pluginId = next();
        else if (a == "--state-from-filtergraph")  c.filtergraph = next();
        else if (a == "--copies")                  c.copies = juce::jlimit (2, 8, next().getIntValue());
        else if (a == "--seconds")                 c.seconds = juce::jmax (3.0, next().getDoubleValue());
        else if (a == "--warm-up")                 c.warmUpSeconds = juce::jmax (0.0, next().getDoubleValue());
        else if (a == "--sample-rate")             c.sampleRate = juce::jmax (8000.0, next().getDoubleValue());
        else if (a == "--block-size")              c.blockSize = juce::jlimit (16, 4096, next().getIntValue());
        else if (a.startsWith ("--"))              c.badArgument = a;
    }

    return c;
}

// The phases, in order
enum Phase { warmUp, serial, parallel, switching, numPhases };
const char* phaseNames[] { "warm-up", "serial", "parallel", "switching" };

struct PhaseStats
{
    std::vector<double> sumSquares;  // each copy's
    std::vector<double> blockTimes;  // as fractions of the block's duration
    int64_t samples = 0;
    int late = 0, nonFinite = 0;
};

class RenderThread final : public juce::Thread
{
public:
    explicit RenderThread (std::function<void (RenderThread&)> f) : Thread ("AU parallel render"), body (std::move (f)) {}
    void run() override { body (*this); }

private:
    std::function<void (RenderThread&)> body;
};

class Runner final : private juce::Timer
{
public:
    Runner (Config c, std::function<void (int)> onFinish) : config (std::move (c)), finishCallback (std::move (onFinish)) {}

    ~Runner() override
    {
        stopTimer();
        stopRendering();
    }

    void start()
    {
        juce::OwnedArray<juce::PluginDescription> types;
        format.findAllTypesForFile (types, config.pluginId);

        if (types.isEmpty())
            return fail ("No plug-in found for the identifier");

        description = *types[0];
        logLine ("INFO name=" + description.name + " manufacturer=" + description.manufacturerName
                 + " version=" + description.version + " instrument=" + juce::String (description.isInstrument ? 1 : 0)
                 + " copies=" + juce::String (config.copies) + " block=" + juce::String (config.blockSize)
                 + " rate=" + juce::String (config.sampleRate));

        if (config.filtergraph.isNotEmpty())
            if (auto xml = juce::parseXML (juce::File (config.filtergraph)))
                for (auto* f : xml->getChildWithTagNameIterator ("FILTER"))
                    if (auto* p = f->getChildByName ("PLUGIN"); p != nullptr && p->getStringAttribute ("file") == config.pluginId)
                        if (auto* st = f->getChildByName ("STATE"))
                        {
                            state.fromBase64Encoding (st->getAllSubText());
                            logLine ("INFO preset_state_bytes=" + juce::String ((int) state.getSize()));
                            break;
                        }

        instantiateNext();
    }

private:
    void fail (const juce::String& reason)
    {
        logLine ("FAIL " + reason);
        finish (2);
    }

    void finish (int code)
    {
        if (std::exchange (finished, true))
            return;

        auto cb = finishCallback;
        juce::MessageManager::callAsync ([cb, code] { cb (code); });
    }

    // One copy at a time, on the message thread, as Curve does
    void instantiateNext()
    {
        if ((int) instances.size() == config.copies)
            return buildGraph();

        logLine ("PHASE instantiate " + juce::String ((int) instances.size() + 1));
        format.createPluginInstanceAsync (description, config.sampleRate, config.blockSize,
            [this] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& error)
            {
                juce::MessageManager::callAsync ([this, raw = instance.release(), error]
                {
                    std::unique_ptr<juce::AudioPluginInstance> i (raw);

                    if (i == nullptr)
                        return fail ("instantiate: " + (error.isNotEmpty() ? error : juce::String ("nullptr")));

                    instances.push_back (std::move (i));
                    instantiateNext();
                });
            });
    }

    void buildGraph()
    {
        logLine ("PHASE build_graph");
        graph = std::make_unique<Graph>();
        graph->setPlayConfigDetails (2, 2 * config.copies, config.sampleRate, config.blockSize);
        graph->setProcessingPrecision (juce::AudioProcessor::doublePrecision);

        const auto in = graph->addNode (std::make_unique<IO> (IO::audioInputNode), {}, Graph::UpdateKind::none);
        const auto midiIn = graph->addNode (std::make_unique<IO> (IO::midiInputNode), {}, Graph::UpdateKind::none);
        const auto out = graph->addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Graph::UpdateKind::none);

        for (size_t i = 0; i < instances.size(); ++i)
        {
            auto instance = std::move (instances[i]);

            // As Curve's graph sets up a plug-in: all buses on, only the main output
            instance->enableAllBuses();

            if (instance->getBusCount (false) > 1)
            {
                auto layout = instance->getBusesLayout();

                for (int b = 1; b < layout.outputBuses.size(); ++b)
                    layout.outputBuses.getReference (b) = juce::AudioChannelSet::disabled();

                instance->setBusesLayout (layout);
            }

            if (state.getSize() > 0)
                instance->setStateInformation (state.getData(), (int) state.getSize());

            const auto numIns = instance->getTotalNumInputChannels();
            const auto numOuts = instance->getTotalNumOutputChannels();
            const auto midi = instance->acceptsMidi();

            auto node = graph->addNode (std::move (instance), {}, Graph::UpdateKind::none);
            nodes.push_back (node);

            for (int ch = 0; ch < std::min (2, numIns); ++ch)
                graph->addConnection ({ { in->nodeID, ch }, { node->nodeID, ch } }, Graph::UpdateKind::none);

            if (midi)
                graph->addConnection ({ { midiIn->nodeID, Graph::midiChannelIndex }, { node->nodeID, Graph::midiChannelIndex } }, Graph::UpdateKind::none);

            for (int ch = 0; ch < std::min (2, numOuts); ++ch)
                graph->addConnection ({ { node->nodeID, ch }, { out->nodeID, 2 * (int) i + ch } }, Graph::UpdateKind::none);
        }

        workers = std::make_unique<juce::AudioGraphWorkers> (3);
        workers->setDeviceDetails ({}, config.sampleRate, config.blockSize);

        graph->setParallelProcessing (workers.get(), Mode::off);
        graph->prepareToPlay (config.sampleRate, config.blockSize);
        graph->rebuild();

        for (auto& s : stats)
            s.sumSquares.assign ((size_t) config.copies, 0.0);

        startRendering();
        phaseStart = juce::Time::getMillisecondCounterHiRes();
        logLine ("PHASE render warm-up");
        startTimer (100);
    }

    double phaseSeconds (int p) const
    {
        const double share[] { 0.0, 0.3, 0.35, 0.35 };
        return p == warmUp ? config.warmUpSeconds : config.seconds * share[p];
    }

    // The message thread moves through the phases, and switches modes as Curve's would
    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto inPhase = (now - phaseStart) / 1000.0;
        const auto p = phase.load();

        if (p == switching)
        {
            const auto step = (int) (inPhase / 0.5);

            if (step != lastSwitchStep)
            {
                lastSwitchStep = step;
                graph->setParallelProcessing (workers.get(), step % 2 == 0 ? Mode::always : Mode::automatic);

                if (step % 2 == 0)
                    nodes[0]->setBypassed (step % 4 == 2);
            }
        }

        if (inPhase < phaseSeconds (p))
            return;

        if (p + 1 < numPhases)
        {
            if (p == serial)
            {
                workersBefore = workers->getStats();
                graph->setParallelProcessing (workers.get(), Mode::always);
            }

            phaseStart = now;
            phase.store (p + 1);
            logLine (juce::String ("PHASE render ") + phaseNames[p + 1]);
            return;
        }

        stopTimer();
        report();
    }

    void startRendering()
    {
        watchdog = std::thread ([this]
        {
            auto last = blocksRendered.load();
            auto since = juce::Time::getMillisecondCounterHiRes();

            while (! stopWatchdog.load())
            {
                juce::Thread::sleep (200);
                const auto now = blocksRendered.load();

                if (now != last)
                {
                    last = now;
                    since = juce::Time::getMillisecondCounterHiRes();
                }
                else if (juce::Time::getMillisecondCounterHiRes() - since > 10000.0)
                {
                    logLine (juce::String ("FAIL hang: no block rendered for 10 s, in the ") + phaseNames[phase.load()]
                             + " phase, after " + juce::String (now) + " blocks");
                    std::_Exit (3);
                }
            }
        });

        renderer = std::make_unique<RenderThread> ([this] (RenderThread& thread) { render (thread); });
        renderer->startRealtimeThread (juce::Thread::RealtimeOptions{}.withApproximateAudioProcessingTime (config.blockSize, config.sampleRate));
    }

    void stopRendering()
    {
        if (renderer != nullptr)
        {
            renderer->signalThreadShouldExit();
            renderer->waitForThreadToExit (-1);
            renderer.reset();
        }

        stopWatchdog.store (true);

        if (watchdog.joinable())
            watchdog.join();
    }

    // In real time, block by block: audio for effects, chords for instruments
    void render (RenderThread& thread)
    {
        const auto numOut = 2 * config.copies;
        const auto block = config.blockSize;
        juce::AudioBuffer<double> buffer (juce::jmax (2, numOut), block);
        juce::MidiBuffer midi;
        const auto blockSeconds = block / config.sampleRate;
        const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration> (std::chrono::duration<double> (blockSeconds));
        auto next = std::chrono::steady_clock::now();
        const int chordLength = (int) (0.25 * config.sampleRate);
        const int chords[][3] { { 48, 52, 55 }, { 50, 53, 57 }, { 43, 47, 50 }, { 45, 48, 52 }, { 36, 60, 64 } };
        int64_t position = 0;
        int lastPhase = -1;
        double warmUntil = 0.0;

        while (! thread.threadShouldExit())
        {
            const auto p = phase.load();

            // Each phase's first half second is left out: the mode settling, and any note's start
            if (p != lastPhase)
            {
                lastPhase = p;
                warmUntil = (double) position / config.sampleRate + 0.5;
            }

            buffer.clear();

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                    buffer.setSample (ch, i, 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (ch + 1) * (double) (position + i) / config.sampleRate)
                                             + 0.02 * std::sin (0.37 * (double) (position + i)));

            midi.clear();

            for (int i = 0; i < block; ++i)
            {
                const auto at = position + i;

                if (at % chordLength == 0)
                {
                    const auto chord = (int) ((at / chordLength) % 5);
                    const auto previous = (chord + 4) % 5;

                    for (auto note : chords[previous])
                        midi.addEvent (juce::MidiMessage::noteOff (1, note), i);

                    for (auto note : chords[chord])
                        midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), i);
                }
            }

            const auto before = std::chrono::steady_clock::now();
            graph->processBlock (buffer, midi);
            const auto taken = std::chrono::duration<double> (std::chrono::steady_clock::now() - before).count() / blockSeconds;

            if ((double) position / config.sampleRate >= warmUntil)
            {
                auto& s = stats[(size_t) p];

                for (int c = 0; c < config.copies; ++c)
                    for (int ch = 2 * c; ch < 2 * c + 2 && ch < buffer.getNumChannels(); ++ch)
                    {
                        const auto* data = buffer.getReadPointer (ch);

                        for (int i = 0; i < block; ++i)
                        {
                            if (! std::isfinite (data[i]))
                                ++s.nonFinite;
                            else
                                s.sumSquares[(size_t) c] += data[i] * data[i];
                        }
                    }

                s.samples += block;
                s.blockTimes.push_back (taken);
                s.late += taken > 1.0 ? 1 : 0;
            }

            position += block;
            blocksRendered.fetch_add (1);

            next += period;
            const auto now = std::chrono::steady_clock::now();

            if (next < now)
                next = now; // late: start again from now, as a device would
            else
                std::this_thread::sleep_until (next);
        }
    }

    void report()
    {
        stopRendering();

        const auto workersAfter = workers->getStats();
        graph->setParallelProcessing (nullptr, Mode::off);
        graph->releaseResources();

        int warnings = 0;
        const auto toDb = [] (double sumSquares, int64_t samples)
        {
            return samples > 0 ? 10.0 * std::log10 (sumSquares / (2.0 * (double) samples) + 1.0e-20) : -200.0;
        };

        for (int c = 0; c < config.copies; ++c)
        {
            juce::String line = "RESULT copy=" + juce::String (c + 1);
            const auto reference = toDb (stats[serial].sumSquares[(size_t) c], stats[serial].samples);

            for (int p = serial; p < numPhases; ++p)
            {
                const auto db = toDb (stats[(size_t) p].sumSquares[(size_t) c], stats[(size_t) p].samples);
                line << " " << phaseNames[p] << "_db=" << juce::String (db, 1);

                // Copy 1 is bypassed for part of the switching phase, so its level can change
                const auto comparable = p == parallel || (p == switching && c > 0);

                if (comparable && reference > -90.0 && std::abs (db - reference) > 12.0)
                {
                    ++warnings;
                    logLine ("WARN copy " + juce::String (c + 1) + " level " + juce::String (db, 1) + " dB in the "
                             + phaseNames[p] + " phase, against " + juce::String (reference, 1) + " dB on one thread");
                }
            }

            logLine (line);
        }

        for (int p = serial; p < numPhases; ++p)
        {
            auto& s = stats[(size_t) p];
            std::sort (s.blockTimes.begin(), s.blockTimes.end());
            const auto at = [&s] (double q) { return s.blockTimes.empty() ? 0.0 : s.blockTimes[std::min (s.blockTimes.size() - 1, (size_t) (q * (double) s.blockTimes.size()))]; };

            logLine (juce::String ("TIMING phase=") + phaseNames[p] + " blocks=" + juce::String ((int) s.blockTimes.size())
                     + " late=" + juce::String (s.late) + " median=" + juce::String (at (0.5), 3)
                     + " p99=" + juce::String (at (0.99), 3) + " worst=" + juce::String (s.blockTimes.empty() ? 0.0 : s.blockTimes.back(), 3));

            if (s.nonFinite > 0)
            {
                ++warnings;
                logLine ("WARN " + juce::String (s.nonFinite) + " samples not finite in the " + phaseNames[p] + " phase");
            }
        }

        const auto tasks = workersAfter.tasksOnWorkers - workersBefore.tasksOnWorkers;
        logLine ("INFO tasks_on_workers=" + juce::String ((juce::int64) tasks)
                 + " parallel_blocks=" + juce::String ((juce::int64) (workersAfter.parallelBlocks - workersBefore.parallelBlocks))
                 + " max_wake_us=" + juce::String ((int) workersAfter.maxWakeMicroseconds));

        if (tasks == 0)
        {
            ++warnings;
            logLine ("WARN the workers rendered nothing: the copies never ran at the same time");
        }

        // The plug-ins go with the graph, on the message thread
        nodes.clear();
        graph.reset();
        instances.clear();

        logLine (warnings == 0 ? juce::String ("PASS") : "WARN total=" + juce::String (warnings));
        finish (warnings == 0 ? 0 : 1);
    }

    Config config;
    std::function<void (int)> finishCallback;
    juce::AudioUnitPluginFormat format;
    juce::PluginDescription description;
    juce::MemoryBlock state;
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> instances; // until the graph takes them
    std::unique_ptr<juce::AudioGraphWorkers> workers;
    std::unique_ptr<Graph> graph;
    std::vector<Graph::Node::Ptr> nodes;
    std::unique_ptr<RenderThread> renderer;
    std::thread watchdog;
    std::atomic<bool> stopWatchdog { false };
    std::atomic<int> phase { warmUp };
    std::atomic<int64_t> blocksRendered { 0 };
    PhaseStats stats[numPhases];
    juce::AudioGraphWorkers::Stats workersBefore;
    double phaseStart = 0.0;
    int lastSwitchStep = -1;
    bool finished = false;
};

} // namespace

class AUParallelWorkerApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override     { return "AUParallelWorker"; }
    const juce::String getApplicationVersion() override  { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override           { return true; }

    void initialise (const juce::String&) override
    {
        auto config = parseArgs (getCommandLineParameterArray());

        if (config.list)
        {
            juce::AudioUnitPluginFormat format;

            for (const auto& id : format.searchPathsForPlugins ({}, false, true))
            {
                auto* obj = new juce::DynamicObject();
                obj->setProperty ("id", id);
                obj->setProperty ("name", format.getNameOfPluginFromIdentifier (id));
                logLine (juce::JSON::toString (juce::var (obj), true));
            }

            quit();
            return;
        }

        if (config.badArgument.isNotEmpty() || config.pluginId.isEmpty())
        {
            std::fprintf (stderr, "Usage: AUParallelWorker --list | --test <au-identifier> [--copies N] [--seconds S] [--warm-up S] "
                                  "[--sample-rate R] [--block-size B] [--state-from-filtergraph <preset>]\n");
            setApplicationReturnValue (64);
            quit();
            return;
        }

        runner = std::make_unique<Runner> (std::move (config), [this] (int code)
        {
            setApplicationReturnValue (code);
            quit();
        });

        juce::MessageManager::callAsync ([this] { runner->start(); });
    }

    void shutdown() override              { runner.reset(); }
    void systemRequestedQuit() override   { quit(); }

private:
    std::unique_ptr<Runner> runner;
};

START_JUCE_APPLICATION (AUParallelWorkerApp)
