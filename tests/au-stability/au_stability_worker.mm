#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <vector>

@interface DeallocWatcher : NSObject
@property (nonatomic, assign) std::atomic<bool>* destroyedFlag;
@end
@implementation DeallocWatcher
- (void) dealloc
{
    if (self.destroyedFlag != nullptr)
        self.destroyedFlag->store (true, std::memory_order_release);
    [super dealloc];
}
@end

namespace
{

void logLine (const juce::String& line)
{
    std::fprintf (stdout, "%s\n", line.toRawUTF8());
    std::fflush (stdout);
}

// Matches Curve's PluginGraph::callOnMessageThread wrapper for AUv3 async callbacks.
juce::AudioPluginFormat::PluginCreationCallback callOnMessageThread (juce::AudioPluginFormat::PluginCreationCallback userCallback)
{
    return [callback = std::move (userCallback)] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& error)
    {
        if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        {
            callback (std::move (instance), error);
            return;
        }

        auto heldInstance = std::make_shared<std::unique_ptr<juce::AudioPluginInstance>> (std::move (instance));
        juce::MessageManager::callAsync ([callback, heldInstance, error]
        {
            callback (std::move (*heldInstance), error);
        });
    };
}

class TestPluginWindow final : public juce::DocumentWindow
{
public:
    TestPluginWindow (const juce::String& title, juce::AudioProcessorEditor* editor, bool visible, bool displayPass)
        : juce::DocumentWindow (title, juce::Colours::black,
                                juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setSize (400, 300);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        setTopLeftPosition (64, 64);

        if (! visible)
            setAlpha (0.0f);

        setVisible (true);

        if (displayPass)
            forceDisplayAndOrderFront (visible);
    }

    ~TestPluginWindow() override
    {
        clearContentComponent();
    }

    void closeButtonPressed() override {}

    void forceDisplayAndOrderFront (bool activate)
    {
        if (auto* peer = getPeer())
        {
            if (auto* contentView = static_cast<NSView*> (peer->getNativeHandle()))
            {
                if (NSWindow* nsWin = [contentView window])
                {
                    if (activate)
                    {
                        [NSApp activateIgnoringOtherApps: YES];
                        [nsWin makeKeyAndOrderFront: nil];
                    }
                    else
                    {
                        [nsWin orderFrontRegardless];
                    }
                    [nsWin displayIfNeeded];
                    [contentView displayIfNeeded];
                }
            }
        }
    }

    void sendSyntheticMouseMove()
    {
        if (auto* peer = getPeer())
        {
            if (auto* contentView = static_cast<NSView*> (peer->getNativeHandle()))
            {
                if (NSWindow* nsWin = [contentView window])
                {
                    NSRect bounds = [contentView bounds];
                    NSPoint pt = NSMakePoint (NSMidX (bounds), NSMidY (bounds));
                    NSEvent* ev = [NSEvent mouseEventWithType: NSEventTypeMouseMoved
                                                     location: pt
                                                modifierFlags: 0
                                                    timestamp: [[NSProcessInfo processInfo] systemUptime]
                                                 windowNumber: [nsWin windowNumber]
                                                      context: nil
                                                  eventNumber: 0
                                                   clickCount: 0
                                                     pressure: 0.0f];
                    [nsWin sendEvent: ev];
                    [nsWin displayIfNeeded];
                }
            }
        }
    }

    juce::String describeNativeSubviews (std::shared_ptr<std::atomic<bool>>& destroyedFlag, juce::String& firstViewClass) const
    {
        juce::StringArray names;
        if (auto* peer = getPeer())
        {
            if (auto* contentView = static_cast<NSView*> (peer->getNativeHandle()))
            {
                for (NSView* sub in [contentView subviews])
                {
                    auto rc = CFGetRetainCount ((__bridge CFTypeRef) sub);
                    const char* cls = object_getClassName (sub);
                    names.add (juce::String::fromUTF8 (cls)
                               + "(rc=" + juce::String ((long long) rc) + ")");
                    if (firstViewClass.isEmpty())
                    {
                        firstViewClass = juce::String::fromUTF8 (cls);
                        destroyedFlag = std::make_shared<std::atomic<bool>> (false);
                        DeallocWatcher* w = [[DeallocWatcher alloc] init];
                        w.destroyedFlag = destroyedFlag.get();
                        static char kWatchKey = 0;
                        objc_setAssociatedObject (sub, &kWatchKey, w, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
                        [w release];
                    }
                }
            }
        }
        return names.joinIntoString (",");
    }
};

struct TestConfig
{
    bool listMode = false;
    juce::String pluginId;
    juce::String filtergraphPath;
    int cycles = 3;
    bool testUI = true;
    bool visibleUI = false;
    bool displayUI = true;
    bool drainPoolOnUiClose = false;
    bool audioThread = false;
    bool verbose = false;
    double sampleRate = 48000.0;
    int blockSize = 512;
    int renderBlocks = 8;
    int uiPumpMs = 150;
    int postUiDrainMs = 0;
    int postUnloadDrainMs = 150;
};

TestConfig parseArgs (const juce::StringArray& args)
{
    TestConfig cfg;

    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        auto nextVal = [&]() -> juce::String
        {
            return (i + 1 < args.size()) ? args[++i] : juce::String();
        };

        if (a == "--list")
            cfg.listMode = true;
        else if (a == "--test")
            cfg.pluginId = nextVal();
        else if (a == "--state-from-filtergraph")
            cfg.filtergraphPath = nextVal();
        else if (a == "--cycles")
            cfg.cycles = juce::jmax (1, nextVal().getIntValue());
        else if (a == "--no-ui")
            cfg.testUI = false;
        else if (a == "--visible-ui")
            cfg.visibleUI = true;
        else if (a == "--no-display-ui")
            cfg.displayUI = false;
        else if (a == "--drain-pool-on-ui-close")
            cfg.drainPoolOnUiClose = true;
        else if (a == "--audio-thread")
            cfg.audioThread = true;
        else if (a == "--verbose")
            cfg.verbose = true;
        else if (a == "--sample-rate")
            cfg.sampleRate = juce::jmax (8000.0, nextVal().getDoubleValue());
        else if (a == "--block-size")
            cfg.blockSize = juce::jmax (32, nextVal().getIntValue());
        else if (a == "--blocks")
            cfg.renderBlocks = juce::jmax (1, nextVal().getIntValue());
        else if (a == "--ui-ms")
            cfg.uiPumpMs = juce::jmax (0, nextVal().getIntValue());
        else if (a == "--post-ui-drain-ms")
            cfg.postUiDrainMs = juce::jmax (0, nextVal().getIntValue());
        else if (a == "--drain-ms")
            cfg.postUnloadDrainMs = juce::jmax (0, nextVal().getIntValue());
    }

    return cfg;
}

class StabilityTestRunner
{
public:
    StabilityTestRunner (TestConfig cfg, std::function<void (int)> onFinish)
        : config (std::move (cfg)), finishCallback (std::move (onFinish))
    {
    }

    ~StabilityTestRunner()
    {
        stopAudioThread();
    }

    void start()
    {
        startTimeMs = juce::Time::getMillisecondCounterHiRes();

        if (config.verbose)
        {
            const char* z = std::getenv ("NSZombieEnabled");
            logLine ("DEBUG NSZombieEnabled=" + juce::String (z != nullptr ? z : "<unset>"));
        }

        logPhase (0, "find_types");
        juce::OwnedArray<juce::PluginDescription> types;
        auFormat.findAllTypesForFile (types, config.pluginId);

        if (types.isEmpty())
        {
            fail ("find_types", "No PluginDescription returned for identifier");
            return;
        }

        pluginDesc = *types[0];
        logLine ("INFO name=" + pluginDesc.name
                 + " manufacturer=" + pluginDesc.manufacturerName
                 + " version=" + pluginDesc.version
                 + " category=" + pluginDesc.category
                 + " instrument=" + juce::String (pluginDesc.isInstrument ? "1" : "0"));

        if (config.filtergraphPath.isNotEmpty())
        {
            if (auto xml = juce::parseXML (juce::File (config.filtergraphPath)))
            {
                for (auto* f : xml->getChildWithTagNameIterator ("FILTER"))
                {
                    if (auto* p = f->getChildByName ("PLUGIN"))
                    {
                        if (p->getStringAttribute ("file") == config.pluginId)
                        {
                            if (auto* st = f->getChildByName ("STATE"))
                            {
                                presetState.fromBase64Encoding (st->getAllSubText());
                                if (config.verbose)
                                    logLine ("DEBUG loaded_preset_state_bytes=" + juce::String ((int) presetState.getSize()));
                            }
                            break;
                        }
                    }
                }
            }
        }

        startNextCycle();
    }

private:
    void logPhase (int cycle, const juce::String& phase)
    {
        logLine ("PHASE " + juce::String (cycle) + "/" + juce::String (config.cycles) + " " + phase);
    }

    void fail (const juce::String& phase, const juce::String& reason, int exitCode = 2)
    {
        logLine ("FAIL " + phase + ": " + reason);
        cleanupNow();
        finish (exitCode);
    }

    void finish (int exitCode)
    {
        if (finished)
            return;
        finished = true;

        auto cb = finishCallback;
        juce::MessageManager::callAsync ([cb, exitCode] { cb (exitCode); });
    }

    void startAudioThread()
    {
        if (! config.audioThread || instance == nullptr)
            return;

        stopAudioThread();
        audioRunning.store (true, std::memory_order_release);

        auto* proc = instance.get();
        const int numCh = juce::jmax (2, juce::jmax (proc->getTotalNumInputChannels(),
                                                     proc->getTotalNumOutputChannels()));
        const int bs = config.blockSize;
        const int sleepUs = juce::jmax (1000, static_cast<int> (1000000.0 * bs / config.sampleRate));

        bgAudioThread = std::thread ([this, proc, numCh, bs, sleepUs]
        {
            juce::AudioBuffer<float> buf (numCh, bs);
            juce::MidiBuffer midi;
            while (audioRunning.load (std::memory_order_acquire))
            {
                buf.clear();
                midi.clear();
                proc->processBlock (buf, midi);
                std::this_thread::sleep_for (std::chrono::microseconds (sleepUs));
            }
        });
    }

    void stopAudioThread()
    {
        audioRunning.store (false, std::memory_order_release);
        if (bgAudioThread.joinable())
            bgAudioThread.join();
    }

    void cleanupNow()
    {
        stopAudioThread();
        editorWindow.reset();
        if (instance != nullptr)
        {
            instance->releaseResources();
            instance.reset();
        }
    }

    void startNextCycle()
    {
        ++currentCycle;
        if (currentCycle > config.cycles)
        {
            const auto elapsedMs = juce::Time::getMillisecondCounterHiRes() - startTimeMs;
            logLine ("PASS elapsed_ms=" + juce::String (elapsedMs, 1)
                     + " warnings=" + juce::String (warningCount));
            finish (0);
            return;
        }

        logPhase (currentCycle, "instantiate");
        auFormat.createPluginInstanceAsync (
            pluginDesc,
            config.sampleRate,
            config.blockSize,
            callOnMessageThread ([this] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& error)
            {
                onInstantiated (std::move (inst), error);
            }));
    }

    void onInstantiated (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& error)
    {
        if (inst == nullptr)
        {
            fail ("instantiate", error.isNotEmpty() ? error : "Returned nullptr");
            return;
        }

        instance = std::move (inst);

        // Step 1: Bus configuration (matches Curve's PluginGraph::addPluginCallback)
        logPhase (currentCycle, "configure_buses");
        instance->enableAllBuses();

        if (instance->getBusCount (false) > 1)
        {
            auto layout = instance->getBusesLayout();
            for (int i = 1; i < layout.outputBuses.size(); ++i)
                layout.outputBuses.getReference (i) = juce::AudioChannelSet::disabled();
            instance->setBusesLayout (layout);
        }

        // Step 2: Prepare, render audio blocks, reset, render again
        logPhase (currentCycle, "prepare_to_play");
        instance->prepareToPlay (config.sampleRate, config.blockSize);

        logPhase (currentCycle, "process_blocks");
        renderTestBlocks (config.renderBlocks, true);

        logPhase (currentCycle, "reset");
        instance->reset();
        renderTestBlocks (2, false);

        // Step 3: State save & restore roundtrip (plus optional saved Curve preset state)
        logPhase (currentCycle, "state_roundtrip");
        if (presetState.getSize() > 0)
        {
            instance->setStateInformation (presetState.getData(), static_cast<int> (presetState.getSize()));
            renderTestBlocks (2, false);
        }
        juce::MemoryBlock state;
        instance->getStateInformation (state);
        if (state.getSize() > 0)
        {
            instance->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            renderTestBlocks (2, false);
        }

        // Optional concurrent audio thread during UI open/pump/close
        startAudioThread();

        // Step 4: Optional UI open/pump/close
        if (config.testUI && instance->hasEditor())
        {
            logPhase (currentCycle, "open_ui");
            if (auto* editor = instance->createEditorAndMakeActive())
            {
                editorWindow = std::make_unique<TestPluginWindow> (
                    pluginDesc.name, editor, config.visibleUI, config.displayUI);

                nativeViewDestroyed.reset();
                nativeViewClass.clear();
                auto subviewsDesc = editorWindow->describeNativeSubviews (nativeViewDestroyed, nativeViewClass);
                if (nativeViewDestroyed != nullptr)
                    allViewFlags.push_back (nativeViewDestroyed);
                if (config.verbose)
                    logLine ("DEBUG subviews=" + subviewsDesc);

                logPhase (currentCycle, "pump_ui");
                const int halfMs = juce::jmax (10, config.uiPumpMs / 2);
                juce::Timer::callAfterDelay (halfMs, [this, halfMs]
                {
                    if (editorWindow != nullptr && config.displayUI)
                        editorWindow->sendSyntheticMouseMove();
                    juce::Timer::callAfterDelay (halfMs, [this] { onCloseUI(); });
                });
                return;
            }
        }

        onUnloadInstance();
    }

    void onCloseUI()
    {
        logPhase (currentCycle, "close_ui");
        if (config.drainPoolOnUiClose)
        {
            @autoreleasepool
            {
                editorWindow.reset();
            }
        }
        else
        {
            editorWindow.reset();
        }

        if (config.postUiDrainMs > 0)
        {
            logPhase (currentCycle, "post_ui_drain");
            juce::Timer::callAfterDelay (config.postUiDrainMs, [this] { onUnloadInstance(); });
        }
        else
        {
            onUnloadInstance();
        }
    }

    void onUnloadInstance()
    {
        stopAudioThread();

        logPhase (currentCycle, "release_resources");
        if (instance != nullptr)
            instance->releaseResources();

        logPhase (currentCycle, "destroy_instance");
        instance.reset();

        if (nativeViewDestroyed != nullptr && ! nativeViewDestroyed->load (std::memory_order_acquire))
        {
            ++warningCount;
            logLine ("WARN cycle=" + juce::String (currentCycle) + " view_outlived_instance=" + nativeViewClass);
        }

        if (config.postUnloadDrainMs > 0)
        {
            logPhase (currentCycle, "post_unload_drain");
            juce::Timer::callAfterDelay (config.postUnloadDrainMs, [this] { startNextCycle(); });
        }
        else
        {
            startNextCycle();
        }
    }

    void renderTestBlocks (int numBlocks, bool injectSignalOnFirstBlock)
    {
        const int numCh = juce::jmax (2, juce::jmax (instance->getTotalNumInputChannels(),
                                                     instance->getTotalNumOutputChannels()));
        juce::AudioBuffer<float> buffer (numCh, config.blockSize);
        juce::MidiBuffer midi;

        bool sawNonFinite = false;

        for (int b = 0; b < numBlocks; ++b)
        {
            buffer.clear();
            midi.clear();

            if (injectSignalOnFirstBlock && b == 0)
            {
                const double phaseInc = juce::MathConstants<double>::twoPi * 440.0 / config.sampleRate;
                for (int ch = 0; ch < numCh; ++ch)
                {
                    auto* dst = buffer.getWritePointer (ch);
                    for (int s = 0; s < config.blockSize; ++s)
                        dst[s] = static_cast<float> (0.001 * std::sin (phaseInc * s));
                }

                if (pluginDesc.isInstrument)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 64), 0);
            }
            else if (injectSignalOnFirstBlock && b == 1 && pluginDesc.isInstrument)
            {
                midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
            }

            instance->processBlock (buffer, midi);

            if (! sawNonFinite)
            {
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const auto* src = buffer.getReadPointer (ch);
                    for (int s = 0; s < config.blockSize; ++s)
                    {
                        if (! std::isfinite (src[s]))
                        {
                            sawNonFinite = true;
                            ++warningCount;
                            logLine ("WARN cycle=" + juce::String (currentCycle) + " non_finite_audio_output");
                            break;
                        }
                    }
                    if (sawNonFinite)
                        break;
                }
            }
        }
    }

    TestConfig config;
    std::function<void (int)> finishCallback;
    juce::AudioUnitPluginFormat auFormat;
    juce::PluginDescription pluginDesc;
    juce::MemoryBlock presetState;
    std::unique_ptr<juce::AudioPluginInstance> instance;
    std::unique_ptr<TestPluginWindow> editorWindow;
    std::shared_ptr<std::atomic<bool>> nativeViewDestroyed;
    std::vector<std::shared_ptr<std::atomic<bool>>> allViewFlags;
    juce::String nativeViewClass;
    std::atomic<bool> audioRunning { false };
    std::thread bgAudioThread;
    int currentCycle = 0;
    int warningCount = 0;
    double startTimeMs = 0.0;
    bool finished = false;
};

} // namespace

class AUStabilityWorkerApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return "AUStabilityWorker"; }
    const juce::String getApplicationVersion() override    { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override             { return true; }

    void initialise (const juce::String&) override
    {
        auto config = parseArgs (getCommandLineParameterArray());

        if (config.listMode)
        {
            juce::AudioUnitPluginFormat auFormat;
            const auto ids = auFormat.searchPathsForPlugins ({}, false, true);

            for (const auto& id : ids)
            {
                auto* obj = new juce::DynamicObject();
                obj->setProperty ("id", id);
                obj->setProperty ("name", auFormat.getNameOfPluginFromIdentifier (id));
                logLine (juce::JSON::toString (juce::var (obj), true));
            }

            quit();
            return;
        }

        if (config.pluginId.isEmpty())
        {
            std::fprintf (stderr, "Usage: AUStabilityWorker --list | --test <au-identifier> [options]\n");
            setApplicationReturnValue (64);
            quit();
            return;
        }

        runner = std::make_unique<StabilityTestRunner> (
            std::move (config),
            [this] (int exitCode)
            {
                setApplicationReturnValue (exitCode);
                quit();
            });

        juce::MessageManager::callAsync ([this] { runner->start(); });
    }

    void shutdown() override
    {
        runner.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

private:
    std::unique_ptr<StabilityTestRunner> runner;
};

START_JUCE_APPLICATION (AUStabilityWorkerApp)
