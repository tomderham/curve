/*  Rendering a graph on several threads (AudioProcessorGraph::setParallelProcessing(), in Curve's
    JUCE fork): random graphs render the same, bit for bit, on one thread and on several; a node
    kept on the rendering thread stays there; the ops are grouped into tasks as expected; the
    automatic mode starts rendering in parallel when the load is high; the graph can be rebuilt,
    and everything about it changed, while it renders; the workers start and stop cleanly; and,
    run by hand (soak.sh), a heavy graph renders in real time without blocks being late.
*/

#include <JuceHeader.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <random>
#include <string>
#include <thread>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

using Graph = juce::AudioProcessorGraph;
using IO = Graph::AudioGraphIOProcessor;
using Update = Graph::UpdateKind;
using Mode = Graph::ParallelMode;

constexpr double rate = 48000.0;
constexpr int blockSize = 256;

//==============================================================================
// What a random node is: its channels, latency, MIDI, and how much it works
struct NodeSpec
{
    int numIns = 2, numOuts = 2, latency = 0;
    bool acceptsMidi = false, producesMidi = false;
    uint32_t seed = 1;
    int work = 0;           // a loop's length, to make it take some time
    double busySeconds = 0; // or a time to spend, for the automatic mode's test
};

// Deterministic: what it puts out depends only on what it's been given, so any two renders of
// the same graph, given the same, put out the same, bit for bit
struct TestNode final : public juce::AudioProcessor
{
    explicit TestNode (NodeSpec s)
        : AudioProcessor (makeBuses (s)), spec (s)
    {
        setLatencySamples (spec.latency);
    }

    static BusesProperties makeBuses (const NodeSpec& s)
    {
        BusesProperties buses;

        if (s.numIns > 0)
            buses = buses.withInput ("In", juce::AudioChannelSet::discreteChannels (s.numIns));

        if (s.numOuts > 0)
            buses = buses.withOutput ("Out", juce::AudioChannelSet::discreteChannels (s.numOuts));

        return buses;
    }

    void prepareToPlay (double, int) override
    {
        state = 0.0;
        delay.assign ((size_t) spec.latency + 1, 0.0f);
        delayIndex = 0;
        blocks = 0;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        renderedOn = std::this_thread::get_id();

        if (spec.busySeconds > 0.0)
        {
            const auto start = juce::Time::getMillisecondCounterHiRes();
            while (juce::Time::getMillisecondCounterHiRes() - start < spec.busySeconds * 1000.0) {}
        }

        volatile double sink = 0.0;

        for (int i = 0; i < spec.work; ++i)
            sink = sink + std::sin ((double) i);

        // What it hears of MIDI
        double midiEnergy = 0.0;

        if (spec.acceptsMidi)
            for (const auto event : midi)
                midiEnergy += event.getMessage().getNoteNumber() * 0.001 + event.samplePosition * 0.00001;

        const auto numSamples = buffer.getNumSamples();
        const auto numChannels = buffer.getNumChannels();

        for (int i = 0; i < numSamples; ++i)
        {
            double in = 0.0;

            for (int ch = 0; ch < std::min (spec.numIns, numChannels); ++ch)
                in += buffer.getSample (ch, i) * (0.3 + 0.1 * ch);

            state = state * 0.97 + in * 0.05 + (spec.seed % 7) * 0.0001 + midiEnergy * 0.01;

            // Delayed by its latency, as a plug-in with latency would be
            const auto value = (float) std::tanh (state);
            delay[delayIndex] = value;
            delayIndex = (delayIndex + 1) % delay.size();
            const auto delayed = delay[delayIndex];

            for (int ch = 0; ch < std::min (spec.numOuts, numChannels); ++ch)
                buffer.setSample (ch, i, delayed * (1.0f - 0.2f * (float) ch) + 0.001f * (float) ((spec.seed + (uint32_t) ch) % 5));
        }

        if (spec.producesMidi)
        {
            if (! spec.acceptsMidi)
                midi.clear();

            midi.addEvent (juce::MidiMessage::noteOn (1, 36 + (int) ((spec.seed + blocks) % 40), 0.8f),
                           (int) (spec.seed % (uint32_t) std::max (1, numSamples)));
        }
        else if (! spec.acceptsMidi)
        {
            midi.clear();
        }

        ++blocks;
    }

    // Passes what comes in straight through (JUCE's own asks a node with latency for its own)
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        for (int ch = spec.numIns; ch < spec.numOuts; ++ch)
            buffer.clear (ch, 0, buffer.getNumSamples());
    }

    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Test node"; }
    bool acceptsMidi() const override { return spec.acceptsMidi; }
    bool producesMidi() const override { return spec.producesMidi; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    NodeSpec spec;
    double state = 0.0;
    std::vector<float> delay;
    size_t delayIndex = 0;
    uint32_t blocks = 0;
    std::atomic<std::thread::id> renderedOn {};
};

//==============================================================================
// A random graph, the same for the same seed
struct RandomGraph
{
    explicit RandomGraph (uint32_t seed)
    {
        std::mt19937 rng (seed);
        const auto pick = [&rng] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
        const auto chance = [&rng] (double p) { return std::uniform_real_distribution<double> (0.0, 1.0) (rng) < p; };

        graph.setPlayConfigDetails (2, 2, rate, blockSize);

        const auto audioIn = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
        const auto midiIn = graph.addNode (std::make_unique<IO> (IO::midiInputNode), {}, Update::none);
        const auto audioOut = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
        const auto midiOut = graph.addNode (std::make_unique<IO> (IO::midiOutputNode), {}, Update::none);

        struct Source { Graph::NodeID id; int numOuts; bool midi; };
        std::vector<Source> sources { { audioIn->nodeID, 2, false }, { midiIn->nodeID, 0, true } };

        const auto numNodes = pick (3, 24);

        for (int n = 0; n < numNodes; ++n)
        {
            NodeSpec spec;
            spec.numIns = pick (0, 3);
            spec.numOuts = pick (0, 3);
            spec.latency = chance (0.25) ? pick (1, 64) : 0;
            spec.acceptsMidi = chance (0.3);
            spec.producesMidi = chance (0.25);
            spec.seed = (uint32_t) pick (1, 1000000);
            spec.work = pick (0, 3000);

            auto node = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::none);
            nodes.push_back (node);

            // Each input from none, one or several of the nodes before it
            for (int ch = 0; ch < spec.numIns; ++ch)
            {
                const auto numSources = pick (0, 3);

                for (int k = 0; k < numSources; ++k)
                {
                    const auto& src = sources[(size_t) pick (0, (int) sources.size() - 1)];

                    if (src.numOuts > 0)
                        graph.addConnection ({ { src.id, pick (0, src.numOuts - 1) }, { node->nodeID, ch } }, Update::none);
                }
            }

            if (spec.acceptsMidi)
                for (const auto& src : sources)
                    if (src.midi && chance (0.5))
                        graph.addConnection ({ { src.id, Graph::midiChannelIndex }, { node->nodeID, Graph::midiChannelIndex } }, Update::none);

            sources.push_back ({ node->nodeID, spec.numOuts, spec.producesMidi });
        }

        // Now and then a connection back to an earlier node: feedback, which the graph renders
        // as silence from the node not yet rendered
        for (int k = 0; k < 2; ++k)
        {
            if (! chance (0.3) || nodes.size() < 2)
                continue;

            auto& later = nodes[(size_t) pick (1, (int) nodes.size() - 1)];
            auto& earlier = nodes[(size_t) pick (0, (int) nodes.size() - 2)];
            const auto* l = later->getProcessor();
            const auto* e = earlier->getProcessor();

            if (l->getTotalNumOutputChannels() > 0 && e->getTotalNumInputChannels() > 0)
                graph.addConnection ({ { later->nodeID, 0 }, { earlier->nodeID, 0 } }, Update::none);
        }

        // The outputs: each channel from a few of the nodes
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto numSources = pick (1, 4);

            for (int k = 0; k < numSources; ++k)
            {
                const auto& src = sources[(size_t) pick (0, (int) sources.size() - 1)];

                if (src.numOuts > 0)
                    graph.addConnection ({ { src.id, pick (0, src.numOuts - 1) }, { audioOut->nodeID, ch } }, Update::none);
            }
        }

        for (const auto& src : sources)
            if (src.midi && chance (0.5))
                graph.addConnection ({ { src.id, Graph::midiChannelIndex }, { midiOut->nodeID, Graph::midiChannelIndex } }, Update::none);

        // Which nodes are bypassed, muted or suspended, and when, the same for every render
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            Change c;
            c.node = i;
            c.block = pick (5, 50);
            c.kind = pick (0, 2);
            c.until = c.block + pick (1, 20);

            if (chance (0.4))
                changes.push_back (c);
        }
    }

    struct Change { size_t node; int block, until, kind; };

    // Renders some blocks and returns everything it put out, audio and MIDI, as bytes. In double
    // precision, as Curve renders, the nodes (single precision only, like hosted plug-ins) each
    // convert to and from single precision
    template <typename Sample = float>
    std::vector<uint8_t> render (juce::AudioGraphWorkers* workers, Mode mode)
    {
        graph.setProcessingPrecision (std::is_same_v<Sample, double> ? juce::AudioProcessor::doublePrecision
                                                                     : juce::AudioProcessor::singlePrecision);
        graph.setParallelProcessing (workers, mode);
        graph.prepareToPlay (rate, blockSize);
        graph.rebuild();

        std::vector<uint8_t> result;
        juce::AudioBuffer<Sample> buffer (2, 1024);
        juce::MidiBuffer midi;

        for (int b = 0; b < 64; ++b)
        {
            for (const auto& c : changes)
            {
                const auto on = b >= c.block && b < c.until;
                auto& node = nodes[c.node];

                if (c.kind == 0)       node->setBypassed (on);
                else if (c.kind == 1)  node->setOutputMuted (on);
                else                   node->getProcessor()->suspendProcessing (on);
            }

            // Mostly whole blocks, some shorter, and one longer than prepared for, which the
            // graph renders in parts
            const auto numSamples = b == 30 ? 600 : (b % 7 == 3 ? 100 + b : blockSize);
            buffer.setSize (2, numSamples, false, false, true);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < numSamples; ++i)
                    buffer.setSample (ch, i, (Sample) std::sin (0.01 * (b * 1000 + i) * (ch + 1)));

            midi.clear();

            if (b % 3 == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 40 + b % 30, 0.5f), b % numSamples);

            graph.processBlock (buffer, midi);

            for (int ch = 0; ch < 2; ++ch)
            {
                const auto* data = reinterpret_cast<const uint8_t*> (buffer.getReadPointer (ch));
                result.insert (result.end(), data, data + sizeof (Sample) * (size_t) numSamples);
            }

            for (const auto event : midi)
            {
                result.insert (result.end(), event.data, event.data + event.numBytes);
                result.push_back ((uint8_t) event.samplePosition);
            }
        }

        graph.releaseResources();
        return result;
    }

    Graph graph;
    std::vector<Graph::Node::Ptr> nodes;
    std::vector<Change> changes;
};

//==============================================================================
static void testSameOutput()
{
    juce::AudioGraphWorkers none (0), one (1), three (3);
    int mismatches = 0, rendersOnWorkers = 0;
    const int numGraphs = 40;

    for (uint32_t seed = 1; seed <= (uint32_t) numGraphs; ++seed)
    {
        const auto serial = RandomGraph (seed).render (nullptr, Mode::off);

        const std::pair<juce::AudioGraphWorkers*, Mode> variants[]
        {
            { &none, Mode::always },        // the tasks in their order, on this thread
            { &one, Mode::always },
            { &three, Mode::always },
            { &three, Mode::automatic },
        };

        for (const auto& [workers, mode] : variants)
        {
            const auto before = workers->getStats().tasksOnWorkers;
            const auto output = RandomGraph (seed).render (workers, mode);

            if (output != serial)
            {
                ++mismatches;
                std::printf ("        graph %u differs with %d workers, %s\n", seed, workers->getNumWorkers(),
                             mode == Mode::always ? "always" : "automatic");
            }

            rendersOnWorkers += workers->getStats().tasksOnWorkers > before ? 1 : 0;
        }
    }

    check ("random graphs render the same, bit for bit, on one thread and on several", mismatches == 0);
    std::printf ("        (renders where the workers ran tasks: %d)\n", rendersOnWorkers);
    check ("and the workers did run some of their tasks", rendersOnWorkers > 0);
}

// The same in double precision, where each node converts to single precision and back: two nodes
// converting at once mustn't share a buffer
static void testSameOutputInDouble()
{
    juce::AudioGraphWorkers none (0), three (3);
    int mismatches = 0, rendersOnWorkers = 0;
    const int numGraphs = 40;

    for (uint32_t seed = 1; seed <= (uint32_t) numGraphs; ++seed)
    {
        const auto serial = RandomGraph (seed).render<double> (nullptr, Mode::off);

        const std::pair<juce::AudioGraphWorkers*, Mode> variants[]
        {
            { &none, Mode::always },
            { &three, Mode::always },
            { &three, Mode::automatic },
        };

        for (const auto& [workers, mode] : variants)
        {
            const auto before = workers->getStats().tasksOnWorkers;
            const auto output = RandomGraph (seed).render<double> (workers, mode);

            if (output != serial)
            {
                ++mismatches;
                size_t at = 0;
                while (at < output.size() && at < serial.size() && output[at] == serial[at]) ++at;
                std::printf ("        graph %u differs in double precision with %d workers, %s (at byte %zu of %zu)\n", seed,
                             workers->getNumWorkers(), mode == Mode::always ? "always" : "automatic", at, serial.size());
            }

            rendersOnWorkers += workers->getStats().tasksOnWorkers > before ? 1 : 0;
        }
    }

    check ("in double precision too, random graphs render the same on one thread and on several", mismatches == 0);
    std::printf ("        (renders where the workers ran tasks: %d)\n", rendersOnWorkers);
    check ("and the workers ran tasks in double precision", rendersOnWorkers > 0);
}

//==============================================================================
// Two instruments (no inputs) into the output, and one of them kept on the rendering thread
static void testPinned()
{
    juce::AudioGraphWorkers workers (3);
    Graph graph;
    graph.setPlayConfigDetails (0, 2, rate, blockSize);

    const auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    std::vector<Graph::Node::Ptr> instruments;

    for (int i = 0; i < 4; ++i)
    {
        NodeSpec spec;
        spec.numIns = 0;
        spec.seed = (uint32_t) i + 1;
        spec.work = 20000;
        auto node = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::none);
        graph.addConnection ({ { node->nodeID, 0 }, { out->nodeID, 0 } }, Update::none);
        graph.addConnection ({ { node->nodeID, 1 }, { out->nodeID, 1 } }, Update::none);
        instruments.push_back (node);
    }

    instruments[0]->setRunsOnRenderingThread (true);
    graph.setParallelProcessing (&workers, Mode::always);
    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    bool stayed = true, othersMoved = false;
    const auto here = std::this_thread::get_id();

    for (int b = 0; b < 200; ++b)
    {
        graph.processBlock (buffer, midi);
        stayed = stayed && dynamic_cast<TestNode*> (instruments[0]->getProcessor())->renderedOn.load() == here;

        for (size_t i = 1; i < instruments.size(); ++i)
            othersMoved = othersMoved || dynamic_cast<TestNode*> (instruments[i]->getProcessor())->renderedOn.load() != here;
    }

    const auto info = graph.getParallelInfo();
    std::printf ("        (four instruments: %d ops, %d tasks, at most %d at once)\n", info.numOps, info.numTasks, info.width);
    check ("four instruments into the output can render four at once", info.width >= 4);
    check ("a node kept on the rendering thread always renders there", stayed);
    check ("and the others render on the workers too", othersMoved);

    graph.setParallelProcessing (nullptr, Mode::off);
    graph.releaseResources();
}

//==============================================================================
// A chain is one task; branches are several
static void testTasks()
{
    juce::AudioGraphWorkers workers (0);

    const auto build = [&] (bool branches)
    {
        auto graph = std::make_unique<Graph>();
        graph->setPlayConfigDetails (2, 2, rate, blockSize);
        const auto in = graph->addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
        const auto out = graph->addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);

        std::vector<Graph::NodeID> chain;

        for (int i = 0; i < 3; ++i)
            chain.push_back (graph->addNode (std::make_unique<TestNode> (NodeSpec{}), {}, Update::none)->nodeID);

        for (int ch = 0; ch < 2; ++ch)
        {
            if (branches)
            {
                // The input to each of the three, and each to the output
                for (auto id : chain)
                {
                    graph->addConnection ({ { in->nodeID, ch }, { id, ch } }, Update::none);
                    graph->addConnection ({ { id, ch }, { out->nodeID, ch } }, Update::none);
                }
            }
            else
            {
                graph->addConnection ({ { in->nodeID, ch }, { chain[0], ch } }, Update::none);
                graph->addConnection ({ { chain[0], ch }, { chain[1], ch } }, Update::none);
                graph->addConnection ({ { chain[1], ch }, { chain[2], ch } }, Update::none);
                graph->addConnection ({ { chain[2], ch }, { out->nodeID, ch } }, Update::none);
            }
        }

        graph->setParallelProcessing (&workers, Mode::always);
        graph->prepareToPlay (rate, blockSize);
        graph->rebuild();
        const auto info = graph->getParallelInfo();
        graph->setParallelProcessing (nullptr, Mode::off);
        graph->releaseResources();
        return info;
    };

    const auto chain = build (false);
    const auto branches = build (true);

    std::printf ("        (a chain of three: %d ops in %d tasks; three branches: %d ops in %d tasks, %d at once)\n",
                 chain.numOps, chain.numTasks, branches.numOps, branches.numTasks, branches.width);
    check ("a chain of nodes from the input to the output is one task", chain.numTasks == 1 && chain.width == 1);
    check ("three branches between the input and the output can render three at once", branches.width >= 3);
}

//==============================================================================
// Heavy instruments on their own branches: the automatic mode renders them in parallel at once,
// as soon as their loads are known, and light ones stay on one thread
static void testAutomatic()
{
    juce::AudioGraphWorkers workers (3);

    const auto run = [&] (double busySeconds, float hint, int blocks, bool excluded = false, int numNodes = 4)
    {
        Graph graph;
        graph.setPlayConfigDetails (0, 2, rate, blockSize);
        const auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);

        for (int i = 0; i < numNodes; ++i)
        {
            NodeSpec spec;
            spec.numIns = 0;
            spec.busySeconds = busySeconds;
            auto node = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::none);
            node->setBusyLoadHint (hint);
            node->setRunsOnRenderingThread (excluded);
            graph.addConnection ({ { node->nodeID, 0 }, { out->nodeID, 0 } }, Update::none);
        }

        graph.setParallelProcessing (&workers, Mode::automatic);
        graph.prepareToPlay (rate, blockSize);
        graph.rebuild();

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int b = 0; b < blocks; ++b)
            graph.processBlock (buffer, midi);

        const auto info = graph.getParallelInfo();
        graph.setParallelProcessing (nullptr, Mode::off);
        graph.releaseResources();
        return info;
    };

    const auto blockSeconds = blockSize / rate;
    const auto heavy = run (0.2 * blockSeconds, 0.0f, 20);
    const auto light = run (0.0, 0.0f, 20);
    const auto waiting = run (0.0, 0.3f, 1);   // idle instruments, which were busy when last played
    const auto excluded = run (0.2 * blockSeconds, 0.0f, 20, true);
    const auto justLoaded = run (0.0, 0.0f, 1, false, 16);   // before any of them has been measured
    const auto longLoaded = run (0.0, 0.0f, (int) (16.0 / blockSeconds), false, 16);

    std::printf ("        (heavy: load %.2f, longest chain %.2f; light: load %.3f; waiting for notes: load %.2f)\n",
                 heavy.expectedLoad, heavy.criticalPath, light.expectedLoad, waiting.expectedLoad);
    check ("four heavy instruments render in parallel", heavy.renderingInParallel);
    check ("four light ones render on one thread", ! light.renderingInParallel);
    check ("instruments idle now, but busy when last played, render in parallel from the first block", waiting.renderingInParallel);
    check ("a large graph just loaded renders in parallel from its first block", justLoaded.renderingInParallel);
    check ("and on one thread again once its nodes are known to be light", ! longLoaded.renderingInParallel);
    check ("four heavy instruments all kept on the rendering thread don't wake the workers for nothing",
           ! excluded.renderingInParallel && excluded.criticalPath >= 0.75f * excluded.expectedLoad);
}

//==============================================================================
// A light node's one slow block, e.g. its thread held up, doesn't count it as busy: the busy load
// is its highest average, so the graph isn't kept rendering in parallel for minutes after
static void testOneSlowBlock()
{
    Graph graph;
    graph.setPlayConfigDetails (0, 2, rate, blockSize);
    auto node = graph.addNode (std::make_unique<TestNode> (NodeSpec{}), {}, Update::none);
    const auto blockSeconds = blockSize / rate;

    for (int i = 0; i < 200; ++i)
        node->updateProcessingLoad (0.005f, blockSeconds, true);

    node->updateProcessingLoad (0.45f, blockSeconds, true);   // the one slow block

    for (int i = 0; i < 10; ++i)
        node->updateProcessingLoad (0.005f, blockSeconds, true);

    const auto slowOnce = node->getProcessingLoad();

    for (int i = 0; i < 2000; ++i)
        node->updateProcessingLoad (0.3f, blockSeconds, true);   // played, as an instrument is

    const auto played = node->getProcessingLoad();

    std::printf ("        (after one slow block: busy %.3f, peak %.2f; played for a while: busy %.2f)\n",
                 slowOnce.busy, slowOnce.peak, played.busy);
    check ("one slow block of a light node doesn't count it as busy", slowOnce.busy < 0.03f && slowOnce.peak > 0.3f);
    check ("a node played for a while counts as busy as it is", played.busy > 0.28f);
}

//==============================================================================
// One heavy node, the only root, branching into three heavy ones: the workers woken at the start
// of the block have long gone back to sleep when the root finishes, and must be woken again for
// the branches
static void testFanOut()
{
    juce::AudioGraphWorkers workers (3);
    const auto blockSeconds = blockSize / rate;

    Graph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);
    const auto in = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    const auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);

    NodeSpec rootSpec;
    rootSpec.busySeconds = 0.2 * blockSeconds;
    const auto root = graph.addNode (std::make_unique<TestNode> (rootSpec), {}, Update::none);
    graph.addConnection ({ { in->nodeID, 0 }, { root->nodeID, 0 } }, Update::none);

    for (int i = 0; i < 3; ++i)
    {
        NodeSpec spec;
        spec.seed = (uint32_t) i + 2;
        spec.busySeconds = 0.2 * blockSeconds;
        const auto branch = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::none);
        graph.addConnection ({ { root->nodeID, 0 }, { branch->nodeID, 0 } }, Update::none);
        graph.addConnection ({ { branch->nodeID, 0 }, { out->nodeID, i % 2 } }, Update::none);
    }

    graph.setParallelProcessing (&workers, Mode::always);
    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    const auto before = workers.getStats().tasksOnWorkers;
    const int blocks = 40;

    for (int b = 0; b < blocks; ++b)
    {
        graph.processBlock (buffer, midi);
        juce::Thread::sleep (2);   // long enough between blocks for the workers to sleep
    }

    const auto onWorkers = workers.getStats().tasksOnWorkers - before;
    graph.setParallelProcessing (nullptr, Mode::off);
    graph.releaseResources();

    std::printf ("        (one root branching three ways: %llu tasks on the workers in %d blocks)\n",
                 (unsigned long long) onWorkers, blocks);
    check ("a lone root's branches still go to the workers", onWorkers >= (juce::uint64) blocks);
}

//==============================================================================
// Taps on nodes the workers render, given and taken away while another thread renders: once
// Node::setTap() returns, what the tap was given can be read without a race, and it can be
// deleted (both checked under the sanitizers)
static void testTapsWhileRendering()
{
    // Plain counts, not atomics: the thread sanitizer reports reading them after setTap() if
    // taking the tap away didn't wait for the block that was using it
    struct CountingTap final : public Graph::NodeTap
    {
        int inputs = 0, outputs = 0;
        void nodeInput (const juce::AudioBuffer<float>&, int, double) noexcept override    { ++inputs; }
        void nodeOutput (const juce::AudioBuffer<float>&, int, double) noexcept override   { ++outputs; }
        void nodeInput (const juce::AudioBuffer<double>&, int, double) noexcept override   { ++inputs; }
        void nodeOutput (const juce::AudioBuffer<double>&, int, double) noexcept override  { ++outputs; }
    };

    juce::AudioGraphWorkers workers (3);

    Graph graph;
    graph.setPlayConfigDetails (2, 2, rate, blockSize);
    const auto in = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
    const auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);
    const auto root = graph.addNode (std::make_unique<TestNode> (NodeSpec {}), {}, Update::none);
    graph.addConnection ({ { in->nodeID, 0 }, { root->nodeID, 0 } }, Update::none);

    std::vector<Graph::Node::Ptr> branches;

    for (int i = 0; i < 3; ++i)
    {
        NodeSpec spec;
        spec.seed = (uint32_t) i + 2;
        spec.work = 200;
        branches.push_back (graph.addNode (std::make_unique<TestNode> (spec), {}, Update::none));
        graph.addConnection ({ { root->nodeID, 0 }, { branches.back()->nodeID, 0 } }, Update::none);
        graph.addConnection ({ { branches.back()->nodeID, 0 }, { out->nodeID, i % 2 } }, Update::none);
    }

    graph.setParallelProcessing (&workers, Mode::always);
    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    std::atomic<bool> stop { false };

    std::thread renderer ([&]
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        while (! stop)
        {
            buffer.clear();
            graph.processBlock (buffer, midi);
        }
    });

    auto calls = 0, unmatched = 0;

    for (int i = 0; i < 300; ++i)
    {
        std::vector<std::unique_ptr<CountingTap>> taps;

        for (auto& branch : branches)
        {
            taps.push_back (std::make_unique<CountingTap>());
            branch->setTap (taps.back().get());
        }

        // A sleep, which orders nothing between the threads: waiting on the block count would
        // order the renderer's writes before the reads below, and hide a missing wait in setTap()
        std::this_thread::sleep_for (std::chrono::microseconds (100 + 37 * (i % 7)));

        for (size_t b = 0; b < branches.size(); ++b)
        {
            branches[b]->setTap (nullptr);
            calls += taps[b]->inputs;
            unmatched += taps[b]->inputs != taps[b]->outputs ? 1 : 0;
        }
    }

    stop = true;
    renderer.join();

    graph.setParallelProcessing (nullptr, Mode::off);
    graph.releaseResources();

    std::printf ("        (taps on nodes rendered by the workers: %d blocks seen)\n", calls);
    check ("taps on nodes the workers render are called", calls > 0);
    check ("and once taken away, each has had its output for every input", unmatched == 0);
}

//==============================================================================
// The graph changed, and its parallel rendering turned on and off, while another thread renders
// it: nothing's used after it's gone (checked under the sanitizers)
static void testRebuildWhileRendering()
{
    juce::AudioGraphWorkers workers (3);
    RandomGraph random (12345);
    auto& graph = random.graph;

    graph.setParallelProcessing (&workers, Mode::always);
    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    std::atomic<bool> stop { false };
    std::atomic<int> blocksRendered { 0 };

    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        while (! stop.load())
        {
            midi.clear();
            graph.processBlock (buffer, midi);
            blocksRendered.fetch_add (1);
        }
    });

    std::mt19937 rng (7);
    std::vector<Graph::Node::Ptr> added;
    const auto endTime = juce::Time::getMillisecondCounter() + 2000;
    int changes = 0;

    while (juce::Time::getMillisecondCounter() < endTime)
    {
        switch (rng() % 4)
        {
            case 0:
            {
                NodeSpec spec;
                spec.seed = rng();
                spec.work = 500;
                auto node = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::sync);

                if (! random.nodes.empty())
                    graph.addConnection ({ { random.nodes[rng() % random.nodes.size()]->nodeID, 0 }, { node->nodeID, 0 } }, Update::sync);

                added.push_back (node);
                break;
            }

            case 1:
                if (! added.empty())
                {
                    graph.removeNode (added.back().get(), Update::sync);
                    added.pop_back();
                }
                break;

            case 2:
                graph.setParallelProcessing (&workers, (rng() % 3) == 0 ? Mode::off : Mode::always);
                break;

            default:
                if (! random.nodes.empty())
                    random.nodes[rng() % random.nodes.size()]->setBypassed ((rng() % 2) == 0);
                break;
        }

        ++changes;
        juce::Thread::sleep (2);
    }

    stop.store (true);
    audio.join();

    // The rendering thread no longer renders, so the workers can be taken away
    graph.setParallelProcessing (nullptr, Mode::off);
    graph.releaseResources();

    std::printf ("        (%d changes while %d blocks rendered)\n", changes, blocksRendered.load());
    check ("the graph changed while it rendered on several threads, and nothing went wrong", blocksRendered.load() > 0);
}

//==============================================================================
// Everything that can change while Curve plays, changing at random while another thread renders,
// in double precision as Curve renders: nodes added and removed, connections made and broken,
// nodes bypassed, muted, suspended, excluded and given load hints, the mode switched, and the
// device's details changed. Nothing hangs (a watchdog checks the rendering thread keeps going),
// the output stays finite, and the sanitizers see nothing go wrong
static void testChaos (double seconds)
{
    juce::AudioGraphWorkers workers (3);
    RandomGraph random (424242);
    auto& graph = random.graph;

    graph.setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    graph.setParallelProcessing (&workers, Mode::automatic);
    graph.prepareToPlay (rate, blockSize);
    graph.rebuild();

    std::atomic<bool> stop { false }, notFinite { false };
    std::atomic<int> blocksRendered { 0 };

    std::thread audio ([&]
    {
        juce::AudioBuffer<double> buffer (2, blockSize);
        juce::MidiBuffer midi;
        std::mt19937 rng (99);

        while (! stop.load())
        {
            const auto numSamples = (rng() % 5) == 0 ? (int) (rng() % (uint32_t) blockSize) + 1 : blockSize;
            buffer.setSize (2, numSamples, false, false, true);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < numSamples; ++i)
                    buffer.setSample (ch, i, std::sin (0.003 * (blocksRendered.load() * blockSize + i)));

            midi.clear();

            if ((rng() % 4) == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 30 + (int) (rng() % 60), 0.7f), (int) (rng() % (uint32_t) numSamples));

            graph.processBlock (buffer, midi);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < numSamples; ++i)
                    if (! std::isfinite (buffer.getSample (ch, i)))
                        notFinite.store (true);

            blocksRendered.fetch_add (1);
        }
    });

    // A hang anywhere stops the rendering thread: say so and stop, rather than wait forever
    std::thread watchdog ([&]
    {
        auto last = -1;
        auto stalledSince = juce::Time::getMillisecondCounterHiRes();

        while (! stop.load())
        {
            juce::Thread::sleep (100);
            const auto now = blocksRendered.load();

            if (now != last)
            {
                last = now;
                stalledSince = juce::Time::getMillisecondCounterHiRes();
            }
            else if (juce::Time::getMillisecondCounterHiRes() - stalledSince > 5000.0)
            {
                std::printf ("FAILED the rendering thread rendered nothing for 5 s, after %d blocks: a hang\n", now);
                std::fflush (stdout);
                std::_Exit (2);
            }
        }
    });

    std::mt19937 rng (2024);
    std::vector<Graph::Node::Ptr> added;
    const auto endTime = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
    int changes = 0;

    const auto anyNode = [&]() -> Graph::Node::Ptr
    {
        if (random.nodes.empty() && added.empty())
            return nullptr;

        const auto i = rng() % (uint32_t) (random.nodes.size() + added.size());
        return i < random.nodes.size() ? random.nodes[i] : added[i - random.nodes.size()];
    };

    while (juce::Time::getMillisecondCounterHiRes() < endTime)
    {
        switch (rng() % 10)
        {
            case 0:
            {
                NodeSpec spec;
                spec.seed = rng();
                spec.numIns = (int) (rng() % 3);
                spec.numOuts = 1 + (int) (rng() % 2);
                spec.latency = (rng() % 4) == 0 ? (int) (rng() % 32) : 0;
                spec.acceptsMidi = (rng() % 3) == 0;
                spec.work = (int) (rng() % 2000);
                auto node = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::sync);

                if (auto from = anyNode(); from != nullptr && spec.numIns > 0
                                           && from->getProcessor()->getTotalNumOutputChannels() > 0)
                    graph.addConnection ({ { from->nodeID, 0 }, { node->nodeID, 0 } }, Update::sync);

                added.push_back (node);
                break;
            }

            case 1:
                if (! added.empty())
                {
                    const auto i = rng() % (uint32_t) added.size();
                    graph.removeNode (added[i].get(), Update::sync);
                    added.erase (added.begin() + (long) i);
                }
                break;

            case 2:
            {
                auto from = anyNode(), to = anyNode();

                if (from != nullptr && to != nullptr && from != to
                    && from->getProcessor()->getTotalNumOutputChannels() > 0
                    && to->getProcessor()->getTotalNumInputChannels() > 0)
                {
                    const Graph::Connection c { { from->nodeID, 0 }, { to->nodeID, 0 } };

                    if (graph.isConnected (c))
                        graph.removeConnection (c, Update::sync);
                    else
                        graph.addConnection (c, Update::sync);
                }
                break;
            }

            case 3:
            {
                const auto r = rng() % 6;
                graph.setParallelProcessing (r == 0 ? nullptr : &workers,
                                             r == 0 ? Mode::off : (r < 3 ? Mode::always : Mode::automatic));
                break;
            }

            case 4:
            {
                // As on a change of device, sample rate or buffer size (the graph's own aren't
                // changed while it renders, as Curve stops the device first)
                const double rates[] { 44100.0, 48000.0, 96000.0 };
                const int sizes[] { 32, 64, 128, 256, 512 };
                workers.setDeviceDetails ({}, rates[rng() % 3], sizes[rng() % 5]);
                break;
            }

            case 5:
                if (auto node = anyNode())
                    node->setRunsOnRenderingThread ((rng() % 2) == 0);
                break;

            case 6:
                if (auto node = anyNode())
                    node->setBusyLoadHint ((float) (rng() % 100) / 100.0f);
                break;

            case 7:
                if (auto node = anyNode())
                    node->setOutputMuted ((rng() % 2) == 0);
                break;

            case 8:
                if (auto node = anyNode())
                    node->getProcessor()->suspendProcessing ((rng() % 4) == 0);
                break;

            default:
                if (auto node = anyNode())
                    node->setBypassed ((rng() % 2) == 0);
                break;
        }

        ++changes;
        juce::Thread::sleep ((int) (rng() % 3));
    }

    stop.store (true);
    audio.join();
    watchdog.join();

    const auto stats = workers.getStats();
    graph.setParallelProcessing (nullptr, Mode::off);
    graph.releaseResources();

    std::printf ("        (%.0f s: %d changes while %d blocks rendered, %llu of them on several threads)\n",
                 seconds, changes, blocksRendered.load(), (unsigned long long) stats.parallelBlocks);
    check ("everything changing while it renders on several threads, nothing hangs or goes wrong",
           blocksRendered.load() > 0 && stats.parallelBlocks > 0);
    check ("and the output stays finite", ! notFinite.load());
}

//==============================================================================
// The workers started and stopped over and over, as Curve does when Multi-Core Processing is
// turned on and off or a preset's graph is released: they always stop, promptly
static void testWorkersComeAndGo()
{
    RandomGraph random (777);
    auto& graph = random.graph;
    graph.prepareToPlay (rate, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    const auto start = juce::Time::getMillisecondCounterHiRes();
    double slowest = 0.0;

    for (int i = 0; i < 40; ++i)
    {
        auto workers = std::make_unique<juce::AudioGraphWorkers> (1 + i % 3);
        graph.setParallelProcessing (workers.get(), Mode::always);
        graph.rebuild();

        for (int b = 0; b < (i % 4) * 20; ++b)
            graph.processBlock (buffer, midi);

        // Some while the workers wait for work, some while they're asleep
        if (i % 2 == 0)
            juce::Thread::sleep (5);

        graph.setParallelProcessing (nullptr, Mode::off);
        graph.rebuild();

        const auto before = juce::Time::getMillisecondCounterHiRes();
        workers.reset();
        slowest = std::max (slowest, juce::Time::getMillisecondCounterHiRes() - before);
    }

    graph.releaseResources();

    std::printf ("        (40 times in %.0f ms; the slowest to stop took %.1f ms)\n",
                 juce::Time::getMillisecondCounterHiRes() - start, slowest);
    check ("the workers start and stop over and over, and stop promptly", slowest < 500.0);
}

//==============================================================================
// Rendering in real time, block by block on a real-time thread, a graph like a heavy preset: a
// long chain of light effects, and three heavy instruments on branches of their own, together
// half as much again as one core can render in time. On one thread nearly every block is late;
// on several, Automatic should keep up, even with the instruments muted and unmuted as they're
// played. Timing, so it's only meaningful without the address or thread sanitizers
static void testRealTime (double seconds)
{
    constexpr int rtBlockSize = 128;
    const auto blockSeconds = rtBlockSize / rate;

    struct Result { int blocks = 0, late = 0; double median = 0, p99 = 0, worst = 0; bool parallel = false; };

    const auto run = [&] (Mode mode)
    {
        juce::AudioGraphWorkers workers (3);
        workers.setDeviceDetails ({}, rate, rtBlockSize);

        Graph graph;
        graph.setPlayConfigDetails (2, 2, rate, rtBlockSize);
        graph.setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        const auto in = graph.addNode (std::make_unique<IO> (IO::audioInputNode), {}, Update::none);
        const auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);

        // The chain: 12 effects, 4% of the block each
        auto previous = in;

        for (int i = 0; i < 12; ++i)
        {
            NodeSpec spec;
            spec.busySeconds = 0.04 * blockSeconds;
            auto node = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::none);

            for (int ch = 0; ch < 2; ++ch)
                graph.addConnection ({ { previous->nodeID, ch }, { node->nodeID, ch } }, Update::none);

            previous = node;
        }

        for (int ch = 0; ch < 2; ++ch)
            graph.addConnection ({ { previous->nodeID, ch }, { out->nodeID, ch } }, Update::none);

        // The instruments: 30% of the block each
        std::vector<Graph::Node::Ptr> instruments;

        for (int i = 0; i < 3; ++i)
        {
            NodeSpec spec;
            spec.numIns = 0;
            spec.busySeconds = 0.3 * blockSeconds;
            auto node = graph.addNode (std::make_unique<TestNode> (spec), {}, Update::none);

            for (int ch = 0; ch < 2; ++ch)
                graph.addConnection ({ { node->nodeID, ch }, { out->nodeID, ch } }, Update::none);

            instruments.push_back (node);
        }

        graph.setParallelProcessing (&workers, mode);
        graph.prepareToPlay (rate, rtBlockSize);
        graph.rebuild();

        std::vector<double> times;
        times.reserve ((size_t) (seconds / blockSeconds) + 16);

        struct RenderThread final : juce::Thread
        {
            explicit RenderThread (std::function<void()> f) : Thread ("Render"), body (std::move (f)) {}
            void run() override { body(); }
            std::function<void()> body;
        };

        RenderThread thread ([&]
        {
            juce::AudioBuffer<double> buffer (2, rtBlockSize);
            juce::MidiBuffer midi;
            const auto numBlocks = (int) (seconds / blockSeconds);
            auto next = std::chrono::steady_clock::now();
            const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration> (std::chrono::duration<double> (blockSeconds));

            for (int b = 0; b < numBlocks; ++b)
            {
                // An instrument muted, then played again, now and then, which Automatic should
                // see coming (its busy load holds while it's muted)
                if (b % 150 == 0)
                    instruments[(size_t) (b / 150) % 3]->setOutputMuted ((b / 150) % 2 == 1);

                const auto before = std::chrono::steady_clock::now();
                midi.clear();
                graph.processBlock (buffer, midi);
                const auto taken = std::chrono::duration<double> (std::chrono::steady_clock::now() - before).count();

                // The first half second is for measuring each node's load
                if (b * blockSeconds > 0.5)
                    times.push_back (taken / blockSeconds);

                next += period;
                std::this_thread::sleep_until (next);
            }
        });

        thread.startRealtimeThread (juce::Thread::RealtimeOptions{}.withApproximateAudioProcessingTime (rtBlockSize, rate));
        thread.waitForThreadToExit (-1);

        Result r;
        r.parallel = graph.getParallelInfo().renderingInParallel;
        graph.setParallelProcessing (nullptr, Mode::off);
        graph.releaseResources();

        r.blocks = (int) times.size();
        r.late = (int) std::count_if (times.begin(), times.end(), [] (double t) { return t > 1.0; });
        std::sort (times.begin(), times.end());

        if (! times.empty())
        {
            r.median = times[times.size() / 2];
            r.p99 = times[(size_t) ((double) times.size() * 0.99)];
            r.worst = times.back();
        }

        return r;
    };

    const auto serial = run (Mode::off);
    const auto automatic = run (Mode::automatic);

    const auto print = [] (const char* name, const Result& r)
    {
        std::printf ("        (%s: %d of %d blocks late; time taken, of the block: median %.2f, 99th percentile %.2f, worst %.2f)\n",
                     name, r.late, r.blocks, r.median, r.p99, r.worst);
    };

    print ("one thread", serial);
    print ("Automatic", automatic);
    check ("on one thread, the heavy graph is late, as it should be", serial.late > serial.blocks / 2);
    check ("with Automatic, it renders in parallel", automatic.parallel);
    check ("and at most 1 block in 1000 is late", automatic.late * 1000 <= automatic.blocks);
}

// When and where each node was processed in the last block, for finding what made it late
static void testTimings()
{
    juce::AudioGraphWorkers workers (2);
    Graph graph;
    graph.setPlayConfigDetails (0, 2, rate, blockSize);
    const auto out = graph.addNode (std::make_unique<IO> (IO::audioOutputNode), {}, Update::none);

    NodeSpec light, heavy;
    light.numIns = heavy.numIns = 0;
    heavy.busySeconds = 0.002;
    const auto a = graph.addNode (std::make_unique<TestNode> (light), {}, Update::none);
    const auto b = graph.addNode (std::make_unique<TestNode> (heavy), {}, Update::none);

    for (const auto& node : { a, b })
        graph.addConnection ({ { node->nodeID, 0 }, { out->nodeID, 0 } }, Update::none);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (const auto mode : { Mode::off, Mode::always })
    {
        graph.setParallelProcessing (mode == Mode::off ? nullptr : &workers, mode);
        graph.prepareToPlay (rate, blockSize);
        graph.rebuild();

        Graph::NodeTiming timings[8];
        bool rightBlock = true, rightNodes = true;

        for (int i = 0; i < 20; ++i)
        {
            const auto start = juce::Time::getHighResolutionTicks();
            graph.processBlock (buffer, midi);
            const auto end = juce::Time::getHighResolutionTicks();
            const auto num = graph.getLastBlockTimings (timings, 8);
            bool foundHeavy = false;

            for (int j = 0; j < num; ++j)
            {
                const auto& t = timings[j];
                rightBlock = rightBlock && t.startTicks >= start && t.endTicks >= t.startTicks && t.endTicks <= end && t.threadID != nullptr;
                foundHeavy = foundHeavy || (t.nodeID == b->nodeID
                                            && juce::Time::highResolutionTicksToSeconds (t.endTicks - t.startTicks) >= 0.0019);
            }

            rightNodes = rightNodes && num == 3 && foundHeavy;
        }

        check (mode == Mode::off ? "on one thread, every node's time in the last block is known" : "and on several", rightBlock && rightNodes);
        check ("at most as many as there's room for", graph.getLastBlockTimings (timings, 1) == 1);
    }

    graph.setParallelProcessing (nullptr, Mode::off);
}

static void testCoreCounts()
{
    const auto performance = juce::AudioGraphWorkers::getNumCoresForWorkers (true);
    const auto physical = juce::AudioGraphWorkers::getNumCoresForWorkers (false);
    const auto workers = juce::AudioGraphWorkers::getDefaultNumWorkers();

    std::printf ("        (performance cores %d, physical cores %d, workers %d)\n", performance, physical, workers);
    check ("the cores counted without performance levels, as on Intel, are the physical cores", physical >= performance && physical >= 1);
    check ("the workers are one fewer than the cores, at most 3", workers == std::min (3, performance - 1));
}

// With no arguments, all the tests, briefly. --soak SECONDS: only everything changing while it
// renders, for that long. --realtime SECONDS: only rendering in real time, for that long
int main (int argc, char** argv)
{
    juce::MessageManager::getInstance();

    const auto option = argc >= 3 ? std::string (argv[1]) : std::string();
    const auto seconds = argc >= 3 ? std::atof (argv[2]) : 0.0;

    if (option == "--soak")
    {
        testChaos (seconds);
    }
    else if (option == "--realtime")
    {
        testRealTime (seconds);
    }
    else
    {
        testSameOutput();
        testSameOutputInDouble();
        testPinned();
        testTasks();
        testAutomatic();
        testOneSlowBlock();
        testFanOut();
        testTapsWhileRendering();
        testRebuildWhileRendering();
        testChaos (3.0);
        testWorkersComeAndGo();
        testTimings();
        testCoreCounts();
    }

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d parallel graph rendering checks failed\n", failures);
        return 1;
    }

    std::printf ("All parallel graph rendering tests passed\n");
    return 0;
}
