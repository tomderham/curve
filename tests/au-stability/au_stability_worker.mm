#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#include <JuceHeader.h>
#include "WindowArrangement.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <vector>

// Attached to a plug-in's NSView as an associated object, so it's deallocated with the view
@interface DeallocWatcher : NSObject
@property (nonatomic, copy) void (^onDealloc)(void);
@end
@implementation DeallocWatcher
- (void) dealloc
{
    if (self.onDealloc != nil)
        self.onDealloc();
    [_onDealloc release];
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

/*  How the editor and the AU are torn down, as Curve does it:

    preset      PluginGraph::clear() on a preset change: every plug-in window is deleted, then
                graph.clear() disposes of the AU, in the same message
    removeNode  PluginGraph::removeNode(): the window holds the node's last reference, so the AU
                is disposed inside ~PluginWindow, just after the editor is deleted and before the
                window's peer is
    deferred    A candidate fix: the window is deleted, then the AU is disposed in a later
                message, after the autorelease pool the window was deleted in has drained
*/
enum class Teardown { preset, removeNode, deferred };

/*  Where an autorelease pool is drained as the window is deleted:

    none    As Curve and JUCE are now
    editor  Around deleting the editor only, which is what the proposed JUCE fix to
            ~AudioUnitPluginWindowCocoa does
    window  Around deleting the whole window, which is what a ScopedAutoReleasePool around
            PluginGraph's activePluginWindows.clear() does
*/
enum class PoolScope { none, editor, window };

const char* toString (Teardown t)
{
    switch (t)
    {
        case Teardown::preset:     return "preset";
        case Teardown::removeNode: return "remove-node";
        case Teardown::deferred:   return "deferred";
    }
    return "?";
}

const char* toString (PoolScope p)
{
    switch (p)
    {
        case PoolScope::none:   return "none";
        case PoolScope::editor: return "editor";
        case PoolScope::window: return "window";
    }
    return "?";
}

// What became of one cycle's plug-in NSView, relative to the AU being disposed
struct ViewTrack
{
    enum Fate { alive = 0, beforeDispose, afterDisposeSameMessage, afterDisposeLater };

    int cycle = 0;
    juce::String viewClass;
    std::atomic<bool> disposed { false };
    std::atomic<bool> disposeMessageEnded { false };
    std::atomic<int> fate { alive };

    void viewDeallocated()
    {
        if (! disposed.load())
            fate = beforeDispose;
        else if (! disposeMessageEnded.load())
            fate = afterDisposeSameMessage; // freed as the dispose message's autorelease pool drained
        else
            fate = afterDisposeLater;
    }

    static const char* fateName (int f)
    {
        switch (f)
        {
            case beforeDispose:           return "before_dispose";
            case afterDisposeSameMessage: return "after_dispose_same_message";
            case afterDisposeLater:       return "after_dispose_later";
            default:                      return "not_freed";
        }
    }
};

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
    TestPluginWindow (const juce::String& title, juce::AudioProcessorEditor* editor, bool visible, bool displayPass,
                      bool poolAroundEditorDeletion, bool withoutTitleBar = false)
        : juce::DocumentWindow (title, juce::Colours::black,
                                juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton),
          poolAroundEditor (poolAroundEditorDeletion),
          borderless (withoutTitleBar)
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
        if (poolAroundEditor)
        {
            @autoreleasepool
            {
                clearContentComponent();
            }
        }
        else
        {
            clearContentComponent();
        }

        // As ~PluginWindow releasing the node's last reference: after the editor, before the peer
        if (ownedInstance != nullptr)
        {
            ownedInstance.reset();
            if (onInstanceDisposed != nullptr)
                onInstanceDisposed();
        }
    }

    // Set for Teardown::removeNode, so the window disposes of the AU as it's deleted
    std::unique_ptr<juce::AudioPluginInstance> ownedInstance;
    std::function<void()> onInstanceDisposed;

    void closeButtonPressed() override {}

    int getDesktopWindowStyleFlags() const override
    {
        auto flags = juce::DocumentWindow::getDesktopWindowStyleFlags();
        if (borderless)
            flags &= ~(juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowHasCloseButton
                       | juce::ComponentPeer::windowHasMinimiseButton | juce::ComponentPeer::windowHasMaximiseButton);
        return flags;
    }

    NSWindow* getNSWindow() const
    {
        if (auto* peer = getPeer())
            return [(NSView*) peer->getNativeHandle() window];
        return nil;
    }

    // As WindowArrangement::setTitleBar() once did for a locked window in Curve. Changing whether
    // a window is titled makes AppKit detach and re-attach the window's views, the plug-in's included
    void setTitleBarHidden (bool shouldHide)
    {
        if (NSWindow* window = getNSWindow())
        {
            const auto mask = [window styleMask];
            const auto titled = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
            const NSRect content = [window contentRectForFrameRect: [window frame]];
            [window setStyleMask: shouldHide ? (mask & ~titled) : (mask | titled)];
            [window setFrame: [window frameRectForContentRect: content] display: YES];
            [window setHasShadow: YES];
            [window invalidateShadow];
        }
    }

    /*  Window changes a host may make while a plug-in's view is in the window:

        hide-after   Hide the title bar by changing the style mask, as Curve does for a locked window
        hide-before  Create the window without a title bar, before the plug-in's view is added
        toggle       Hide the title bar, then show it again
        reattach     Recreate the window's peer, which moves the view to a new window
        lock         Lock it as Curve does, with WindowArrangement's own code
        lock-toggle  Lock it, unlock it, and lock it again
        lock-name    As lock-toggle, the title bar showing only the window's name
    */
    void applyWindowChange (const juce::String& mode)
    {
        if (mode == "hide-after")
        {
            setTitleBarHidden (true);
        }
        else if (mode == "toggle")
        {
            setTitleBarHidden (true);
            setTitleBarHidden (false);
        }
        else if (mode == "reattach")
        {
            removeFromDesktop();
            addToDesktop (getDesktopWindowStyleFlags());
            setVisible (true);
        }
        else if (mode == "lock" || mode == "lock-toggle" || mode == "lock-name")
        {
            // As PluginWindow::applyLock, for an editor that can be resized from its edges or not
            const auto lock = [this, &mode] (bool isLocked, bool editorIsResizable)
            {
                using TitleBar = WindowArrangement::TitleBar;
                WindowArrangement::setMovable (*this, ! isLocked);
                WindowArrangement::setResizableByEdges (*this, ! isLocked && editorIsResizable);
                WindowArrangement::setTitleBar (*this, ! isLocked ? TitleBar::full : mode == "lock-name" ? TitleBar::nameOnly : TitleBar::hidden);
            };

            const auto before = getScreenBounds();

            if (NSWindow* window = getNSWindow())
                logLine ("INFO unlocked_before title_field=" + describeTitleField (titleBarOf (window)));

            lock (true, isResizable());

            // Unlocked as if it could be resized, so that switches too, whatever the editor reports
            if (mode == "lock-toggle" || mode == "lock-name")
            {
                lock (false, true);

                // Unlocked, no name of Curve's own drawing is left over the title bar, and AppKit's
                // title is where it was before (see WindowArrangement's showLockedTitle())
                if (NSWindow* window = getNSWindow())
                {
                    [[[window contentView] superview] layoutSubtreeIfNeeded];
                    [window displayIfNeeded];
                    logLine ("INFO unlocked locked_titles=" + juce::String (countLockedTitles ([[window contentView] superview]))
                             + " title_field=" + describeTitleField (titleBarOf (window)));
                }

                lock (true, true);
            }

            describeLockedWindow (before);
        }
    }

    // Where AppKit's own title is, and its font, so one left out of place after unlocking shows
    static juce::String describeTitleField (NSView* view)
    {
        if ([view isKindOfClass: [NSTextField class]] && ! [view isHidden])
        {
            NSTextField* field = (NSTextField*) view;
            const NSRect r = [view convertRect: [view bounds] toView: nil];
            return juce::String::formatted ("%.0f,%.0f,%.0fx%.0f", r.origin.x, r.origin.y, r.size.width, r.size.height)
                   + " font=" + juce::String ([[[field font] fontName] UTF8String]) + "/" + juce::String ([[field font] pointSize]);
        }

        for (NSView* child in [view subviews])
            if (const auto found = describeTitleField (child); found.isNotEmpty())
                return found;

        return {};
    }

    static NSView* titleBarOf (NSWindow* window)
    {
        for (NSView* view in [[[window contentView] superview] subviews])
            if ([NSStringFromClass ([view class]) isEqualToString: @"NSTitlebarContainerView"])
                return view;

        return nil;
    }

    static int countLockedTitles (NSView* view)
    {
        int count = [NSStringFromClass ([view class]) isEqualToString: @"CurveLockedTitleView"] ? 1 : 0;

        for (NSView* child in [view subviews])
            count += countLockedTitles (child);

        return count;
    }

    // Where the content went, and what a click in the title bar's place would reach
    void describeLockedWindow (juce::Rectangle<int> contentBefore)
    {
        NSWindow* window = getNSWindow();
        if (window == nil)
            return;

        NSView* frameView = [[window contentView] superview];
        const NSRect frame = [frameView bounds];
        const NSPoint top = NSMakePoint (NSMidX (frame), NSMaxY (frame) - 8);
        NSView* hit = [frameView hitTest: top];
        NSView* content = [window contentView];
        const bool reachesContent = hit != nil && content != nil && [hit isDescendantOf: content];

        logLine ("INFO lock content_before=" + contentBefore.toString()
                 + " content_after=" + getScreenBounds().toString()
                 + " top_click_hits=" + juce::String (hit != nil ? object_getClassName (hit) : "nil")
                 + " reaches_content=" + juce::String (reachesContent ? 1 : 0)
                 + " closable=" + juce::String (([window styleMask] & NSWindowStyleMaskClosable) != 0 ? 1 : 0)
                 + " resizable=" + juce::String (([window styleMask] & NSWindowStyleMaskResizable) != 0 ? 1 : 0)
                 + " editor_resizable=" + juce::String (isResizable() ? 1 : 0));
    }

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

    // Watches the first subview of the window's content view, which is the plug-in's own NSView
    juce::String watchPluginView (const std::shared_ptr<ViewTrack>& track) const
    {
        juce::StringArray names;

        // So the subviews array doesn't keep the plug-in's view alive in the caller's pool
        @autoreleasepool
        {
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
                        if (track->viewClass.isEmpty())
                        {
                            track->viewClass = juce::String::fromUTF8 (cls);
                            DeallocWatcher* w = [[DeallocWatcher alloc] init];
                            auto t = track;
                            w.onDealloc = ^{ t->viewDeallocated(); };
                            static char kWatchKey = 0;
                            objc_setAssociatedObject (sub, &kWatchKey, w, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
                            [w release];
                        }
                    }
                }
            }
        }
        return names.joinIntoString (",");
    }

private:
    const bool poolAroundEditor;
    const bool borderless;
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
    Teardown teardown = Teardown::preset;
    PoolScope pool = PoolScope::none;
    bool releaseBeforeDispose = false;
    juce::String windowChange; // see TestPluginWindow::applyWindowChange
    bool audioThread = false;
    bool verbose = false;
    double sampleRate = 48000.0;
    int blockSize = 512;
    int renderBlocks = 8;
    int uiPumpMs = 150;
    int postUiDrainMs = 0;
    int postUnloadDrainMs = 150;
    juce::String badArgument;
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
        else if (a == "--drain-pool-on-ui-close") // The earlier name for --pool window
            cfg.pool = PoolScope::window;
        else if (a == "--teardown")
        {
            const auto v = nextVal();
            if (v == "preset")           cfg.teardown = Teardown::preset;
            else if (v == "remove-node") cfg.teardown = Teardown::removeNode;
            else if (v == "deferred")    cfg.teardown = Teardown::deferred;
            else                         cfg.badArgument = "--teardown " + v;
        }
        else if (a == "--pool")
        {
            const auto v = nextVal();
            if (v == "none")        cfg.pool = PoolScope::none;
            else if (v == "editor") cfg.pool = PoolScope::editor;
            else if (v == "window") cfg.pool = PoolScope::window;
            else                    cfg.badArgument = "--pool " + v;
        }
        else if (a == "--release-before-dispose")
            cfg.releaseBeforeDispose = true;
        else if (a == "--hide-title-bar") // As --window-change hide-after
            cfg.windowChange = "hide-after";
        else if (a == "--window-change")
        {
            cfg.windowChange = nextVal();
            if (! juce::StringArray { "hide-after", "hide-before", "toggle", "reattach", "lock", "lock-toggle", "lock-name" }.contains (cfg.windowChange))
                cfg.badArgument = "--window-change " + cfg.windowChange;
        }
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
        *alive = false;
        stopAudioThread();
    }

    // A callback for later that does nothing once the runner's gone, e.g. as the app quits
    std::function<void()> whileAlive (std::function<void()> function)
    {
        return [weak = std::weak_ptr<bool> (alive), f = std::move (function)]
        {
            if (auto isAlive = weak.lock(); isAlive != nullptr && *isAlive)
                f();
        };
    }

    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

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
        logLine ("INFO teardown=" + juce::String (toString (config.teardown))
                 + " pool=" + juce::String (toString (config.pool))
                 + " release_before_dispose=" + juce::String (config.releaseBeforeDispose ? "1" : "0"));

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
                    pluginDesc.name, editor, config.visibleUI, config.displayUI,
                    config.pool == PoolScope::editor, config.windowChange == "hide-before");

                if (config.windowChange.isNotEmpty())
                    editorWindow->applyWindowChange (config.windowChange);

                auto track = std::make_shared<ViewTrack>();
                track->cycle = currentCycle;
                auto subviewsDesc = editorWindow->watchPluginView (track);
                if (track->viewClass.isNotEmpty())
                    viewTrack = track;
                if (config.verbose)
                    logLine ("DEBUG subviews=" + subviewsDesc);

                logPhase (currentCycle, "pump_ui");
                const int halfMs = juce::jmax (10, config.uiPumpMs / 2);
                juce::Timer::callAfterDelay (halfMs, [this, halfMs]
                {
                    if (editorWindow != nullptr && config.displayUI)
                        editorWindow->sendSyntheticMouseMove();
                    juce::Timer::callAfterDelay (halfMs, whileAlive ([this] { onCloseUI(); }));
                });
                return;
            }
        }

        onUnloadInstance();
    }

    void deleteWindow()
    {
        if (config.pool == PoolScope::window)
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
    }

    void onCloseUI()
    {
        if (config.teardown == Teardown::removeNode)
        {
            // The window disposes of the AU as it's deleted, as ~PluginWindow does
            stopAudioThread();

            // As the other teardowns do, when asked: before the window takes the instance
            if (config.releaseBeforeDispose && instance != nullptr)
            {
                logPhase (currentCycle, "release_resources");
                instance->releaseResources();
            }

            logPhase (currentCycle, "remove_node");
            editorWindow->ownedInstance = std::move (instance);
            editorWindow->onInstanceDisposed = [this] { markDisposed(); };
            deleteWindow();
            afterDispose();
            return;
        }

        logPhase (currentCycle, "close_ui");
        deleteWindow();

        if (config.teardown == Teardown::deferred)
        {
            logPhase (currentCycle, "deferred_dispose");
            juce::MessageManager::callAsync (whileAlive ([this] { onUnloadInstance(); }));
        }
        else if (config.postUiDrainMs > 0)
        {
            logPhase (currentCycle, "post_ui_drain");
            juce::Timer::callAfterDelay (config.postUiDrainMs, whileAlive ([this] { onUnloadInstance(); }));
        }
        else
        {
            onUnloadInstance();
        }
    }

    void onUnloadInstance()
    {
        stopAudioThread();

        // Curve's graph doesn't, as the AU uninitialises itself as it's disposed
        if (config.releaseBeforeDispose && instance != nullptr)
        {
            logPhase (currentCycle, "release_resources");
            instance->releaseResources();
        }

        logPhase (currentCycle, "destroy_instance");
        instance.reset();
        markDisposed();
        afterDispose();
    }

    void markDisposed()
    {
        if (auto track = viewTrack)
        {
            track->disposed = true;

            // Delivered after the autorelease pool of the message the AU was disposed in drains
            juce::MessageManager::callAsync ([track] { track->disposeMessageEnded = true; });
        }
    }

    void afterDispose()
    {
        logPhase (currentCycle, "post_unload_drain");

        auto next = whileAlive ([this]
        {
            reportViews();
            startNextCycle();
        });

        if (config.postUnloadDrainMs > 0)
            juce::Timer::callAfterDelay (config.postUnloadDrainMs, next);
        else
            juce::MessageManager::callAsync (next);
    }

    // What became of this cycle's plug-in view, by the end of its drain
    void reportViews()
    {
        auto t = std::move (viewTrack);
        if (t == nullptr)
            return;

        const int f = t->fate.load();
        logLine ("VIEW cycle=" + juce::String (t->cycle) + " class=" + t->viewClass
                 + " fate=" + ViewTrack::fateName (f));

        if (f == ViewTrack::afterDisposeSameMessage || f == ViewTrack::afterDisposeLater)
        {
            ++warningCount;
            logLine ("WARN cycle=" + juce::String (t->cycle) + " view_freed_" + ViewTrack::fateName (f)
                     + "=" + t->viewClass);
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
    std::shared_ptr<ViewTrack> viewTrack;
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

        if (config.badArgument.isNotEmpty())
        {
            std::fprintf (stderr, "Unknown value: %s\n", config.badArgument.toRawUTF8());
            setApplicationReturnValue (64);
            quit();
            return;
        }

        if (config.pluginId.isEmpty())
        {
            std::fprintf (stderr, "Usage: AUStabilityWorker --list | --test <au-identifier> [--teardown preset|remove-node|deferred] [--pool none|editor|window] [options]\n");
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
