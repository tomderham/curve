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
#include "WindowArrangement.h"

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>

namespace WindowArrangement
{

static std::string getDisplayUUID (CGDirectDisplayID displayID)
{
    std::string result;

    if (CFUUIDRef uuid = CGDisplayCreateUUIDFromDisplayID (displayID))
    {
        if (CFStringRef string = CFUUIDCreateString (kCFAllocatorDefault, uuid))
        {
            result = juce::String::fromCFString (string).toStdString();
            CFRelease (string);
        }

        CFRelease (uuid);
    }

    // Some virtual displays have no UUID; their number is the best there is
    return result.empty() ? "display-" + std::to_string (displayID) : result;
}

std::vector<Curve::WindowPlacement::Display> getDisplays()
{
    std::vector<Curve::WindowPlacement::Display> displays;

    NSArray<NSScreen*>* screens = [NSScreen screens];

    if ([screens count] == 0)
        return displays;

    // AppKit's y goes up from the bottom of the primary display (the first screen, with the menu
    // bar), and JUCE's goes down from its top, as WindowPlacement's does
    const CGFloat primaryHeight = [[screens objectAtIndex: 0] frame].size.height;
    const CGDirectDisplayID mainID = CGMainDisplayID();

    const auto toRect = [primaryHeight] (NSRect r)
    {
        return Curve::WindowPlacement::Rect { (int) std::lround (r.origin.x),
                                              (int) std::lround (primaryHeight - (r.origin.y + r.size.height)),
                                              (int) std::lround (r.size.width),
                                              (int) std::lround (r.size.height) };
    };

    for (NSScreen* screen in screens)
    {
        NSNumber* number = [[screen deviceDescription] objectForKey: @"NSScreenNumber"];

        if (number == nil)
            continue;

        const auto displayID = (CGDirectDisplayID) [number unsignedIntValue];

        Curve::WindowPlacement::Display display;
        display.id = getDisplayUUID (displayID);
        display.frame = toRect ([screen frame]);
        display.usable = toRect ([screen visibleFrame]);
        display.isMain = displayID == mainID;
        displays.push_back (std::move (display));
    }

    return displays;
}

static NSWindow* getWindow (juce::Component& component)
{
    if (auto* peer = component.getPeer())
        return [(NSView*) peer->getNativeHandle() window];

    return nil;
}

void bringToFront (const juce::Array<juce::Component*>& backToFront)
{
    NSWindow* frontmost = nil;
    NSWindow* keyWindow = [NSApp keyWindow];
    bool keyIsAmongThem = keyWindow == nil;

    for (auto* component : backToFront)
    {
        if (component == nullptr || ! component->isVisible())
            continue;

        NSWindow* window = getWindow (*component);

        if (window == nil || [window isMiniaturized])
            continue;

        [window orderFrontRegardless];
        frontmost = window;
        keyIsAmongThem = keyIsAmongThem || window == keyWindow;
    }

    // Not from another of Curve's windows, such as the graph editor or the menu bar panel, which a
    // plug-in window taking the keys would close
    if (frontmost != nil && [NSApp isActive] && keyIsAmongThem && [frontmost canBecomeKeyWindow])
        [frontmost makeKeyWindow];
}

void bringInFrontOf (const juce::Array<juce::Component*>& backToFront, const juce::Array<juce::Component*>& others)
{
    // Those kept on top, at a level of their own, are in front already
    NSMutableArray<NSWindow*>* ordered = [NSMutableArray array];

    for (auto* component : backToFront)
        if (component != nullptr && component->isVisible())
            if (NSWindow* w = getWindow (*component))
                if ([w isVisible] && ! [w isMiniaturized] && [w isOnActiveSpace] && [w level] == NSNormalWindowLevel)
                    [ordered addObject: w];

    NSMutableSet* plugInWindows = [NSMutableSet setWithArray: ordered];

    for (auto* component : others)
        if (component != nullptr)
            if (NSWindow* w = getWindow (*component))
                [plugInWindows addObject: w];

    // Another of Curve's windows in front here, as in Backdrop::show()
    NSWindow* front = [NSApp keyWindow] != nil ? [NSApp keyWindow] : [NSApp mainWindow];

    if ([plugInWindows containsObject: front] || ! [front isVisible] || ! [front isOnActiveSpace] || [front level] != NSNormalWindowLevel)
        front = nil;

    const auto orderIn = [front] (NSWindow* w)
    {
        if (front != nil)
            [w orderWindow: NSWindowBelow relativeTo: [front windowNumber]];
        else
            [w orderFrontRegardless];
    };

    // The backdrop first, which brings its windows with it
    NSWindow* backdrop = nil;

    for (NSWindow* w in ordered)
        if (NSWindow* parent = [w parentWindow]; parent != nil && parent != backdrop)
        {
            backdrop = parent;
            orderIn (backdrop);
        }

    for (NSWindow* w in ordered)
        orderIn (w);
}

bool isOnActiveSpace (juce::Component& component)
{
    NSWindow* window = getWindow (component);
    return window == nil || [window isOnActiveSpace];
}

void moveToActiveSpace (juce::Component& component)
{
    NSWindow* window = getWindow (component);

    if (window == nil || [window isOnActiveSpace] || [window isMiniaturized])
        return;

    // There's no call to move a window to a Space, but one shown on every Space while it's ordered
    // in stays on the one being shown when that's undone
    const auto behaviour = [window collectionBehavior];
    [window setCollectionBehavior: (behaviour & ~(NSWindowCollectionBehaviorMoveToActiveSpace | NSWindowCollectionBehaviorStationary))
                                       | NSWindowCollectionBehaviorCanJoinAllSpaces];
    [window orderFrontRegardless];
    [window setCollectionBehavior: behaviour];
}

// As moveToActiveSpace(), for any of Curve's windows
static void moveWindowToActiveSpace (NSWindow* window)
{
    if (window == nil || [window isOnActiveSpace] || [window isMiniaturized] || ! [window isVisible])
        return;

    const auto behaviour = [window collectionBehavior];
    [window setCollectionBehavior: (behaviour & ~(NSWindowCollectionBehaviorMoveToActiveSpace | NSWindowCollectionBehaviorStationary))
                                       | NSWindowCollectionBehaviorCanJoinAllSpaces];
    [window orderFrontRegardless];
    [window setCollectionBehavior: behaviour];
}

void keepPanelsOnActiveSpace()
{
    static id observer = nil;

    if (observer != nil)
        return;

    observer = [[[NSNotificationCenter defaultCenter] addObserverForName: NSWindowDidBecomeKeyNotification
                                                                  object: nil
                                                                   queue: nil
                                                              usingBlock: ^(NSNotification* note)
    {
        NSWindow* window = [note object];

        // Panels only: alerts, Open and Save. A plug-in window or the editor is where it was put
        if ([window isKindOfClass: [NSPanel class]] && [window level] < NSPopUpMenuWindowLevel)
            moveWindowToActiveSpace (window);
    }] retain];
}

void setOnAllSpaces (juce::Component& component, bool shouldBeOnAll)
{
    NSWindow* window = getWindow (component);

    if (window == nil)
        return;

    auto behaviour = [window collectionBehavior] & ~(NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorMoveToActiveSpace);

    if (shouldBeOnAll)
        behaviour |= NSWindowCollectionBehaviorCanJoinAllSpaces;

    [window setCollectionBehavior: behaviour];
}

void setDocumentEdited (juce::Component& component, bool isEdited)
{
    if (NSWindow* window = getWindow (component); window != nil && [window isDocumentEdited] != (BOOL) isEdited)
        [window setDocumentEdited: isEdited];
}

bool isInView (juce::Component& component)
{
    NSWindow* window = getWindow (component);

    if (window == nil || ! [window isVisible] || [window isMiniaturized] || ! [window isOnActiveSpace])
        return false;

    const auto number = (CGWindowID) [window windowNumber];
    CGRect own = CGRectNull;

    if (CFArrayRef self = CGWindowListCopyWindowInfo (kCGWindowListOptionIncludingWindow, number))
    {
        if (CFArrayGetCount (self) > 0)
            CGRectMakeWithDictionaryRepresentation ((CFDictionaryRef) CFDictionaryGetValue ((CFDictionaryRef) CFArrayGetValueAtIndex (self, 0),
                                                                                         kCGWindowBounds), &own);
        CFRelease (self);
    }

    if (CGRectIsNull (own) || own.size.width <= 0 || own.size.height <= 0)
        return true;

    // The ordinary windows in front of it, of any app (not the menu bar, the Dock, or Curve's panel,
    // which are on higher layers), and how much of it they cover. Overlaps are added up, so it's an
    // overestimate where they overlap each other, which is fine for "mostly behind"
    CGFloat covered = 0;

    if (CFArrayRef above = CGWindowListCopyWindowInfo (kCGWindowListOptionOnScreenAboveWindow | kCGWindowListExcludeDesktopElements, number))
    {
        for (CFIndex i = 0; i < CFArrayGetCount (above); ++i)
        {
            auto info = (CFDictionaryRef) CFArrayGetValueAtIndex (above, i);
            int layer = 0;

            if (auto layerNumber = (CFNumberRef) CFDictionaryGetValue (info, kCGWindowLayer))
                CFNumberGetValue (layerNumber, kCFNumberIntType, &layer);

            CGRect bounds;

            if (layer != 0 || ! CGRectMakeWithDictionaryRepresentation ((CFDictionaryRef) CFDictionaryGetValue (info, kCGWindowBounds), &bounds))
                continue;

            const auto overlap = CGRectIntersection (own, bounds);

            if (! CGRectIsNull (overlap))
                covered += overlap.size.width * overlap.size.height;
        }

        CFRelease (above);
    }

    return covered < 0.5 * own.size.width * own.size.height;
}

void setMovable (juce::Component& component, bool canMove)
{
    if (NSWindow* window = getWindow (component))
        [window setMovable: canMove];
}

// What holds a titled window's title and buttons, over its content when that covers the title bar
static NSView* getTitleBarContainer (NSWindow* window)
{
    for (NSView* view in [[[window contentView] superview] subviews])
        if ([NSStringFromClass ([view class]) isEqualToString: @"NSTitlebarContainerView"])
            return view;

    return nil;
}

} // namespace WindowArrangement

/*  A locked window's name, over its title bar: centered, light and bold on a dark bar, in Curve's
    colours, so the name stands out and the layout looks of a piece. It takes the clicks there, so
    a double-click doesn't zoom or minimise the window. */
@interface CurveLockedTitleView : NSView
@end

@implementation CurveLockedTitleView

- (BOOL) isOpaque                   { return YES; }
- (BOOL) mouseDownCanMoveWindow     { return NO; }
- (void) mouseDown: (NSEvent*) event { juce::ignoreUnused (event); }

- (void) drawRect: (NSRect) dirtyRect
{
    juce::ignoreUnused (dirtyRect);
    const NSRect bounds = [self bounds];

    [[NSColor colorWithSRGBRed: 0x17 / 255.0 green: 0x18 / 255.0 blue: 0x1b / 255.0 alpha: 1.0] setFill];
    NSRectFill (bounds);

    // Its edge against the plug-in, as Curve's panels have
    [[NSColor colorWithSRGBRed: 0x47 / 255.0 green: 0x48 / 255.0 blue: 0x4f / 255.0 alpha: 1.0] setFill];
    NSRectFill (NSMakeRect (0, [self isFlipped] ? NSMaxY (bounds) - 1 : 0, NSWidth (bounds), 1));

    NSMutableParagraphStyle* paragraph = [[[NSMutableParagraphStyle alloc] init] autorelease];
    [paragraph setAlignment: NSTextAlignmentCenter];
    [paragraph setLineBreakMode: NSLineBreakByTruncatingTail];

    NSDictionary* attributes = @{ NSFontAttributeName: [NSFont systemFontOfSize: 15 weight: NSFontWeightSemibold],
                                  NSForegroundColorAttributeName: [NSColor colorWithSRGBRed: 0xf4 / 255.0 green: 0xf4 / 255.0 blue: 0xf7 / 255.0 alpha: 1.0],
                                  NSParagraphStyleAttributeName: paragraph };

    NSString* title = [[self window] title];

    if (title == nil)
        return;

    const CGFloat height = [title sizeWithAttributes: attributes].height;
    [title drawInRect: NSMakeRect (8, NSMidY (bounds) - height / 2, NSWidth (bounds) - 16, height) withAttributes: attributes];
}

@end

namespace WindowArrangement
{

static CurveLockedTitleView* findLockedTitle (NSView* frameView)
{
    for (NSView* view in [frameView subviews])
        if ([view isKindOfClass: [CurveLockedTitleView class]])
            return (CurveLockedTitleView*) view;

    return nil;
}

// Over the title bar, in front of AppKit's own views there, which it may have made again. In the
// title bar's container: a view of the window's frame itself makes AppKit lay the title bar out
// as it once did, which it then keeps doing once the window's unlocked, the title off its left end
static void showLockedTitle (NSWindow* window, bool shouldShow)
{
    NSView* container = getTitleBarContainer (window);

    if (container == nil)
        return;

    CurveLockedTitleView* title = findLockedTitle (container);

    if (! shouldShow)
    {
        [title removeFromSuperview];
        return;
    }

    if (title == nil)
    {
        title = [[[CurveLockedTitleView alloc] initWithFrame: [container bounds]] autorelease];
        [title setAutoresizingMask: NSViewWidthSizable | NSViewHeightSizable];
    }
    else
    {
        [title setFrame: [container bounds]];
    }

    if ([[container subviews] lastObject] != title)
    {
        [title retain];
        [title removeFromSuperview];
        [container addSubview: title positioned: NSWindowAbove relativeTo: nil];
        [title release];
    }

    [title setNeedsDisplay: YES];
}

void setTitleBar (juce::Component& component, TitleBar style)
{
    NSWindow* window = getWindow (component);

    if (window == nil)
        return;

    const auto mask = [window styleMask];
    const bool isHidden = (mask & NSWindowStyleMaskFullSizeContentView) != 0;
    const bool shouldHide = style == TitleBar::hidden;
    const bool hasButtons = style == TitleBar::full;
    const auto buttons = NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;

    if (isHidden != shouldHide)
    {
        // The window stays titled. Making it untitled, or titled again, rebuilds its views, which
        // takes a plug-in's view out of the window and back, and some plug-ins' views are then
        // over-released when closed. Instead the content covers the title bar, which is emptied
        // and hidden, so clicks there reach the plug-in and don't drag or zoom the window.
        // The frame changes by the title bar's height, so the content stays put
        const NSRect content = [window contentRectForFrameRect: [window frame]];

        [window setStyleMask: shouldHide ? ((mask | NSWindowStyleMaskFullSizeContentView) & ~buttons)
                                         : ((mask & ~NSWindowStyleMaskFullSizeContentView) | buttons)];
        [window setTitlebarAppearsTransparent: shouldHide];
        [window setTitleVisibility: shouldHide ? NSWindowTitleHidden : NSWindowTitleVisible];
        [window setFrame: [window frameRectForContentRect: content] display: YES];

        // Without the title bar's, a shadow sets it apart from the windows beside it
        [window setHasShadow: YES];
        [window invalidateShadow];
    }
    else if (! shouldHide && (mask & buttons) != buttons)
    {
        // Closable and minimisable with a title bar, the name only too: taking them away from a
        // titled window that keeps its title bar, then giving them back, leaves AppKit laying the
        // title bar out as it once did, the title pushed off its left end. The name only covers
        // the buttons instead (see showLockedTitle()), and PluginWindow doesn't close while locked
        [window setStyleMask: mask | buttons];
    }

    // Found after the style changes, which can make the frame's views again, as AppKit also does
    // e.g. as the window becomes or stops being the key window, so they're hidden again then too
    [getTitleBarContainer (window) setHidden: shouldHide];

    for (const auto kind : { NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton })
        [[window standardWindowButton: kind] setHidden: ! hasButtons];

    showLockedTitle (window, style == TitleBar::nameOnly);
}

void setResizableByEdges (juce::Component& component, bool canResize)
{
    if (NSWindow* window = getWindow (component))
        [window setStyleMask: canResize ? ([window styleMask] | NSWindowStyleMaskResizable)
                                        : ([window styleMask] & ~NSWindowStyleMaskResizable)];
}

void setContentSizeFixed (juce::Component& component, bool shouldFix)
{
    if (NSWindow* window = getWindow (component))
    {
        const NSSize size = [window contentRectForFrameRect: [window frame]].size;
        [window setContentMinSize: shouldFix ? size : NSMakeSize (1, 1)];
        [window setContentMaxSize: shouldFix ? size : NSMakeSize (FLT_MAX, FLT_MAX)];
    }
}

void setClipsContent (juce::Component& component)
{
    if (auto* peer = component.getPeer())
        [(NSView*) peer->getNativeHandle() setClipsToBounds: YES];
}

void detachFromBackdrop (juce::Component& component)
{
    NSWindow* window = getWindow (component);

    if (window != nil && [window parentWindow] != nil)
        [[window parentWindow] removeChildWindow: window];
}

//==============================================================================
struct Backdrop::Impl
{
    ~Impl()
    {
        hide();
        [window release];
    }

    void hide()
    {
        if (window == nil)
            return;

        for (NSWindow* child in [[[window childWindows] copy] autorelease])
            [window removeChildWindow: child];

        [window orderOut: nil];
    }

    NSWindow* window = nil;

    id spaceObserver = nil;
    std::shared_ptr<std::function<void()>> spaceCallback = std::make_shared<std::function<void()>>();
};

Backdrop::Backdrop() : impl (std::make_unique<Impl>())
{
    // The block owns the callback holder, not this, and the destructor empties it
    auto holder = impl->spaceCallback;

    impl->spaceObserver = [[[[NSWorkspace sharedWorkspace] notificationCenter]
                              addObserverForName: NSWorkspaceActiveSpaceDidChangeNotification
                                          object: nil
                                           queue: [NSOperationQueue mainQueue]
                                      usingBlock: ^(NSNotification*)
                              {
                                  if (*holder)
                                      (*holder)();
                              }] retain];

    *impl->spaceCallback = [this] { if (onActiveSpaceChanged != nullptr) onActiveSpaceChanged(); };
}

Backdrop::~Backdrop()
{
    *impl->spaceCallback = nullptr;

    if (impl->spaceObserver != nil)
    {
        [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver: impl->spaceObserver];
        [impl->spaceObserver release];
    }
}

void Backdrop::hide()   { impl->hide(); }

void Backdrop::show (const Curve::WindowPlacement::Rect& area, const juce::Array<juce::Component*>& windows,
                     juce::Colour colour, bool onAllSpaces)
{
    NSArray<NSScreen*>* screens = [NSScreen screens];

    if (area.w <= 0 || area.h <= 0 || [screens count] == 0)
    {
        hide();
        return;
    }

    // Only the windows on the Space being shown, or already in front of it: attaching one on another
    // Space would bring it here, away from where it was put. With none here, it waits for theirs
    if (! onAllSpaces)
    {
        const bool isShowing = impl->window != nil && [impl->window isVisible];
        bool anyToShowFor = false;

        for (auto* component : windows)
            if (component != nullptr)
                if (NSWindow* w = getWindow (*component))
                    anyToShowFor = anyToShowFor || [w isOnActiveSpace] || (isShowing && [w parentWindow] == impl->window);

        if (! anyToShowFor)
        {
            hide();
            return;
        }
    }

    // From the desktop's y downwards to AppKit's upwards, from the bottom of the primary display
    const CGFloat primaryHeight = [[screens objectAtIndex: 0] frame].size.height;
    const NSRect frame = NSMakeRect (area.x, primaryHeight - (area.y + area.h), area.w, area.h);

    if (impl->window == nil)
    {
        impl->window = [[NSWindow alloc] initWithContentRect: frame
                                                   styleMask: NSWindowStyleMaskBorderless
                                                     backing: NSBackingStoreBuffered
                                                       defer: NO];
        [impl->window setReleasedWhenClosed: NO];
        [impl->window setOpaque: NO];
        [impl->window setBackgroundColor: [NSColor clearColor]];
        [impl->window setHasShadow: YES];

        // Rounded, as macOS's own windows are
        NSView* content = [impl->window contentView];
        [content setWantsLayer: YES];
        [[content layer] setCornerRadius: 12];
        [[content layer] setMasksToBounds: YES];
    }

    NSWindow* backdrop = impl->window;

    [[[backdrop contentView] layer] setBackgroundColor: [[NSColor colorWithSRGBRed: colour.getFloatRed()
                                                                             green: colour.getFloatGreen()
                                                                              blue: colour.getFloatBlue()
                                                                             alpha: 1.0] CGColor]];
    [backdrop setCollectionBehavior: onAllSpaces ? NSWindowCollectionBehaviorCanJoinAllSpaces : NSWindowCollectionBehaviorDefault];

    // Its windows are where they should be already, and move along with it: put back
    if (! NSEqualRects ([backdrop frame], frame))
    {
        NSArray<NSWindow*>* children = [[[backdrop childWindows] copy] autorelease];
        std::vector<NSPoint> origins;

        for (NSWindow* child in children)
            origins.push_back ([child frame].origin);

        [backdrop setFrame: frame display: YES];

        for (NSUInteger i = 0; i < [children count]; ++i)
            if (NSWindow* child = [children objectAtIndex: i]; ! NSEqualPoints ([child frame].origin, origins[i]))
                [child setFrameOrigin: origins[i]];
    }

    // Its windows now, back to front, and no longer any that aren't
    NSMutableArray<NSWindow*>* ordered = [NSMutableArray array];

    for (auto* component : windows)
        if (component != nullptr)
            if (NSWindow* w = getWindow (*component))
                if (onAllSpaces || [w isOnActiveSpace] || [w parentWindow] == backdrop)
                    [ordered addObject: w];

    NSSet* wanted = [NSSet setWithArray: ordered];

    // Another of Curve's windows in front here, e.g. the editor just brought forward, which took
    // macOS to this Space: the backdrop and its windows go in behind it, not over it
    NSWindow* front = [NSApp keyWindow] != nil ? [NSApp keyWindow] : [NSApp mainWindow];

    if (front == backdrop || [wanted containsObject: front] || [front parentWindow] == backdrop
        || ! [front isVisible] || ! [front isOnActiveSpace] || [front level] != NSNormalWindowLevel)
        front = nil;

    const auto orderIn = [front] (NSWindow* w)
    {
        if (front != nil)
            [w orderWindow: NSWindowBelow relativeTo: [front windowNumber]];
        else
            [w orderFrontRegardless];
    };

    for (NSWindow* child in [[[backdrop childWindows] copy] autorelease])
        if (! [wanted containsObject: child])
            [backdrop removeChildWindow: child];

    const bool wasShowing = [backdrop isVisible];

    if (! wasShowing)
        orderIn (backdrop);

    // Windows that came to the Space being shown, e.g. as a scene opened more of them there, take
    // the backdrop with them, rather than it taking them back to its own
    if (! onAllSpaces && wasShowing && ! [backdrop isOnActiveSpace])
    {
        bool anyHere = false;

        for (NSWindow* w in ordered)
            anyHere = anyHere || [w isOnActiveSpace];

        if (anyHere)
        {
            const auto behaviour = [backdrop collectionBehavior];
            [backdrop setCollectionBehavior: behaviour | NSWindowCollectionBehaviorCanJoinAllSpaces];
            orderIn (backdrop);
            [backdrop setCollectionBehavior: behaviour];
        }
    }

    bool attached = false;

    for (NSWindow* w in ordered)
    {
        if ([w parentWindow] != backdrop)
        {
            if ([w parentWindow] != nil)
                [[w parentWindow] removeChildWindow: w];

            [backdrop addChildWindow: w ordered: NSWindowAbove];
            attached = true;
        }
    }

    // Attaching puts each in front of the others, so they're put back in the order they were stacked
    if (attached)
        for (NSWindow* w in ordered)
            orderIn (w);
}

bool isMouseButtonDown()
{
    return [NSEvent pressedMouseButtons] != 0;
}

}
