/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#define DONT_SET_USING_JUCE_NAMESPACE 1
#include "DockIconManager.h"

#include <set>

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

juce::PropertiesFile* getUserSettings();

static std::function<void()> dockReopenCallback;

@interface CurveDockReopenHandler : NSObject
- (void) handleReopen: (NSAppleEventDescriptor*) event withReplyEvent: (NSAppleEventDescriptor*) reply;
@end

@implementation CurveDockReopenHandler
- (void) handleReopen: (NSAppleEventDescriptor*) event withReplyEvent: (NSAppleEventDescriptor*) reply
{
    juce::ignoreUnused (event, reply);

    if (dockReopenCallback)
        dockReopenCallback();
}
@end

//==============================================================================
static std::function<std::vector<DockIconManager::MenuItem>()> dockMenuItems;

@interface CurveDockMenuAction : NSObject
{
@public
    std::function<void()> action;
}
- (void) perform: (id) sender;
@end

@implementation CurveDockMenuAction
- (void) perform: (id) sender
{
    juce::ignoreUnused (sender);

    // After the menu's closed, and held meanwhile, as the menu owning it may go first
    auto f = action;
    juce::MessageManager::callAsync ([f] { if (f) f(); });
}
@end

// Added to JUCE's app delegate, which has no Dock menu of its own
static NSMenu* applicationDockMenu (id, SEL, NSApplication*)
{
    if (! dockMenuItems)
        return nil;

    NSMenu* menu = [[[NSMenu alloc] init] autorelease];

    for (const auto& item : dockMenuItems())
    {
        CurveDockMenuAction* target = [[[CurveDockMenuAction alloc] init] autorelease];
        target->action = item.action;

        NSString* title = [NSString stringWithUTF8String: item.title.toRawUTF8()];
        NSMenuItem* menuItem = [[[NSMenuItem alloc] initWithTitle: title != nil ? title : @""
                                                           action: @selector (perform:)
                                                    keyEquivalent: @""] autorelease];
        [menuItem setTarget: target];
        [menuItem setRepresentedObject: target]; // A menu item doesn't keep its target
        [menu addItem: menuItem];
    }

    return menu;
}

// Counts changes to the Dock icon, so one superseded while it waits to finish doesn't
static unsigned int dockChangeGeneration = 0;

static bool setActivationPolicy (bool showInDock)
{
    const auto policy = showInDock ? NSApplicationActivationPolicyRegular
                                   : NSApplicationActivationPolicyAccessory;

    if ([NSApp activationPolicy] == policy)
        return false;

    [NSApp setActivationPolicy: policy];
    return true;
}

// Activates Curve, then brings back the windows that were showing. Activation can be declined
// since macOS 14 (e.g. while the Dock still has focus), which would leave them behind other apps,
// so they're ordered to the front explicitly, which works whether or not Curve is active.
static void reactivate (NSArray<NSWindow*>* windows, NSWindow* keyWindow)
{
    if (@available (macOS 14.0, *))
        [NSApp activate];
    else
        [NSApp activateIgnoringOtherApps: YES];

    // Only those still open: one closed meanwhile, e.g. the editor, stays closed
    for (NSWindow* window in windows)
        if ([window isVisible])
            [window orderFrontRegardless];

    if (keyWindow != nil && [keyWindow isVisible])
        [keyWindow makeKeyAndOrderFront: nil];
}

static NSArray<NSWindow*>* getVisibleWindows()
{
    NSMutableArray<NSWindow*>* visible = [NSMutableArray array];

    // Back to front, so ordering each to the front keeps their stacking
    for (NSWindow* window in [[NSApp orderedWindows] reverseObjectEnumerator])
        if ([window isVisible] && ! [window isKindOfClass: [NSPanel class]])
            [visible addObject: window];

    return visible;
}

static void installReopenHandler()
{
    static CurveDockReopenHandler* handler = [[CurveDockReopenHandler alloc] init];

    [[NSAppleEventManager sharedAppleEventManager] setEventHandler: handler
                                                       andSelector: @selector (handleReopen:withReplyEvent:)
                                                     forEventClass: kCoreEventClass
                                                        andEventID: kAEReopenApplication];
}

namespace DockIconManager
{
    void setShowInDock (bool showInDock, std::function<void()> onceDone)
    {
        // Retained: the block below runs after this returns, and Curve is built without ARC
        NSArray<NSWindow*>* windows = [getVisibleWindows() retain];
        NSWindow* keyWindow = [[NSApp keyWindow] retain];
        const bool wasActive = [NSApp isActive];

        if (! setActivationPolicy (showInDock))
        {
            [windows release];
            [keyWindow release];

            if (onceDone)
                onceDone();

            return;
        }

        // Not in front, e.g. as a preset's plug-in windows open at login: the icon's added or taken
        // away and that's all, so Curve doesn't come in front of the app that is
        if (! wasActive)
        {
            ++dockChangeGeneration;
            [windows release];
            [keyWindow release];

            if (onceDone)
                onceDone();

            return;
        }

        if (showInDock)
        {
            // The Dock isn't made active to take the focus back from it, as was once done for a menu bar
            // that didn't respond after becoming Regular: that could leave the Dock stuck, the display black
            // but for it, until it was restarted. Curve's windows are brought back once the icon's added.

            // Copied, as a block keeps a copy of what it uses. Done only if nothing's changed the Dock
            // icon since, e.g. the editor opened and closed again within the moment it takes
            auto done = std::make_shared<std::function<void()>> (std::move (onceDone));
            const auto generation = ++dockChangeGeneration;

            dispatch_after (dispatch_time (DISPATCH_TIME_NOW, (int64_t) (0.1 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
                const bool current = generation == dockChangeGeneration;

                if (current)
                    reactivate (windows, keyWindow);

                [windows release];
                [keyWindow release];

                if (current && *done)
                    (*done)();
            });
        }
        else
        {
            ++dockChangeGeneration; // A show still waiting to finish, e.g. the editor's, is over

            // Changing policy can deactivate the app, which leaves its windows behind
            // other apps; bring it back to the front so open windows stay visible.
            // With none left, it isn't: macOS gives the focus to the app that had it.
            if ([windows count] > 0)
                reactivate (windows, keyWindow);

            [windows release];
            [keyWindow release];

            if (onceDone)
                onceDone();
        }
    }

    static bool editorOpen = false, pluginWindowsOpen = false, changesDeferred = false, changeWaiting = false;
    static unsigned int pluginWindowsGeneration = 0;

    Mode getMode()
    {
        if (auto* settings = getUserSettings())
        {
            if (settings->containsKey ("dockIcon"))
                return (Mode) juce::jlimit (0, 2, settings->getIntValue ("dockIcon"));

            if (settings->getBoolValue ("showInDock", false))
                return Mode::always;
        }

        return Mode::whileWindowsOpen;
    }

    static bool isWanted()
    {
        const auto mode = getMode();
        return mode == Mode::always || (mode == Mode::whileWindowsOpen && (editorOpen || pluginWindowsOpen));
    }

    // Changes are also held while the Mac or its displays sleep, the screensaver runs or the screen's
    // locked, and for a moment once they're back: changing the activation policy while the Dock rebuilds
    // the displays' Spaces, as it does at wake, is suspected of leaving it stuck, the display black but
    // for the Dock, until it's restarted.
    static bool machineAsleep = false, screensAsleep = false, screensaverRunning = false, screenLocked = false,
                settlingAfterAway = false;
    static unsigned int awayGeneration = 0;

    static bool areChangesHeld()
    {
        return changesDeferred || machineAsleep || screensAsleep || screensaverRunning || screenLocked
            || settlingAfterAway;
    }

    static void applyWaitingChange()
    {
        if (! areChangesHeld() && std::exchange (changeWaiting, false))
            setShowInDock (isWanted());
    }

    static void setAway (bool& flag, bool isAway)
    {
        flag = isAway;
        const auto generation = ++awayGeneration;

        if (isAway)
        {
            settlingAfterAway = false;
            return;
        }

        settlingAfterAway = true;

        dispatch_after (dispatch_time (DISPATCH_TIME_NOW, (int64_t) (2.0 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            if (generation != awayGeneration)
                return;

            settlingAfterAway = false;
            applyWaitingChange();
        });
    }

    static void watchForAway()
    {
        static bool watching = false;

        if (std::exchange (watching, true))
            return;

        // The centers keep the observers for as long as Curve runs
        const auto observe = [] (NSNotificationCenter* center, NSNotificationName name, bool& flag, bool isAway)
        {
            bool* f = &flag;
            [center addObserverForName: name object: nil queue: [NSOperationQueue mainQueue] usingBlock: ^(NSNotification*) {
                setAway (*f, isAway);
            }];
        };

        auto* workspace = [[NSWorkspace sharedWorkspace] notificationCenter];
        observe (workspace, NSWorkspaceWillSleepNotification, machineAsleep, true);
        observe (workspace, NSWorkspaceDidWakeNotification, machineAsleep, false);
        observe (workspace, NSWorkspaceScreensDidSleepNotification, screensAsleep, true);
        observe (workspace, NSWorkspaceScreensDidWakeNotification, screensAsleep, false);

        auto* distributed = [NSDistributedNotificationCenter defaultCenter];
        observe (distributed, @"com.apple.screensaver.didstart", screensaverRunning, true);
        observe (distributed, @"com.apple.screensaver.didstop", screensaverRunning, false);
        observe (distributed, @"com.apple.screenIsLocked", screenLocked, true);
        observe (distributed, @"com.apple.screenIsUnlocked", screenLocked, false);
    }

    void setMode (Mode mode)
    {
        if (auto* settings = getUserSettings())
        {
            settings->setValue ("dockIcon", (int) mode);
            settings->saveIfNeeded();
        }

        setShowInDock (isWanted());
    }

    void setEditorOpen (bool isOpen, std::function<void()> onceDone)
    {
        if (editorOpen == isOpen || getMode() != Mode::whileWindowsOpen)
        {
            editorOpen = isOpen;

            if (onceDone)
                onceDone();

            return;
        }

        editorOpen = isOpen;

        // E.g. opened from the menu bar panel: shown now, and the icon follows once the panel's closed
        if (areChangesHeld())
        {
            changeWaiting = true;

            if (onceDone)
                onceDone();

            return;
        }

        setShowInDock (isWanted(), std::move (onceDone));
    }

    void setPluginWindowsOpen (const void* graph, bool areOpen)
    {
        static std::set<const void*> graphsWithWindows;

        if (areOpen)
            graphsWithWindows.insert (graph);
        else
            graphsWithWindows.erase (graph);

        if (pluginWindowsOpen == ! graphsWithWindows.empty())
            return;

        pluginWindowsOpen = ! graphsWithWindows.empty();

        if (getMode() != Mode::whileWindowsOpen)
            return;

        // A moment later, as it's then: switching presets closes one's windows and opens the next's,
        // which would take the icon away and put it back
        const auto generation = ++pluginWindowsGeneration;

        dispatch_after (dispatch_time (DISPATCH_TIME_NOW, (int64_t) (0.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            if (generation != pluginWindowsGeneration)
                return;

            changeWaiting = true;
            applyWaitingChange();
        });
    }

    void setChangesDeferred (bool shouldDefer)
    {
        changesDeferred = shouldDefer;
        applyWaitingChange();
    }

    void applyCurrentSetting()
    {
        // Called at launch, before AppKit finishes launching: setting the policy now
        // is enough, and Curve shouldn't take focus when it opens at login.
        setActivationPolicy (isWanted());
        watchForAway();
    }

    void setMenuItems (std::function<std::vector<MenuItem>()> getItems)
    {
        dockMenuItems = std::move (getItems);

        const auto install = []
        {
            if (id delegate = [NSApp delegate])
                class_addMethod ([delegate class], @selector (applicationDockMenu:), (IMP) applicationDockMenu, "@@:@");
        };

        if ([NSApp delegate] != nil)
        {
            install();
            return;
        }

        static id observer = nil;

        if (observer != nil)
            return;

        observer = [[NSNotificationCenter defaultCenter] addObserverForName: NSApplicationDidFinishLaunchingNotification
                                                                     object: nil
                                                                      queue: [NSOperationQueue mainQueue]
                                                                 usingBlock: ^(NSNotification*) {
            install();
            [[NSNotificationCenter defaultCenter] removeObserver: observer];
            observer = nil;
        }];
    }

    void setReopenCallback (std::function<void()> onReopen)
    {
        dockReopenCallback = std::move (onReopen);

        // AppKit installs its own reopen handler while it finishes launching, which
        // would replace ours, so wait until launching has finished.
        if ([[NSRunningApplication currentApplication] isFinishedLaunching])
        {
            installReopenHandler();
            return;
        }

        static id observer = nil;

        if (observer != nil)
            return;

        observer = [[NSNotificationCenter defaultCenter] addObserverForName: NSApplicationDidFinishLaunchingNotification
                                                                     object: nil
                                                                      queue: [NSOperationQueue mainQueue]
                                                                 usingBlock: ^(NSNotification*) {
            installReopenHandler();
            [[NSNotificationCenter defaultCenter] removeObserver: observer];
            observer = nil;
        }];
    }
}
