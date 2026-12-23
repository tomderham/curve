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
#include "MenuBarPanel.h"
#include "PresetSlots.h"
#include "DockIconManager.h"
#include "../Plugins/HostTransport.h"
#include "../Plugins/DrawnState.h"
#include "../Plugins/MeterBallistics.h"

#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h> // kVK_ key codes
#import <QuartzCore/QuartzCore.h>

#include <map>
#include <set>

juce::PropertiesFile* getUserSettings();

static NSString* toNS (const juce::String& s)
{
    // Never nil, which AppKit's labels and menus would throw on
    NSString* text = [NSString stringWithUTF8String: s.toRawUTF8()];
    return text != nil ? text : @"";
}

static NSColor* toNS (juce::Colour c)
{
    return [NSColor colorWithSRGBRed: c.getFloatRed() green: c.getFloatGreen() blue: c.getFloatBlue() alpha: c.getFloatAlpha()];
}

//==============================================================================
/** Calls a function from a control's action or a menu item. Controls don't retain their targets,
    so the panel keeps these until it rebuilds its views. */
@interface CurvePanelAction : NSObject
{
@public
    std::function<void (id)> function;
}
- (void) perform: (id) sender;
@end

@implementation CurvePanelAction
- (void) perform: (id) sender
{
    // Kept until the event's done: the function may rebuild the panel, which releases this, and a
    // plug-in loading meanwhile may run the event loop (the panel isn't built with ARC)
    [[self retain] autorelease];

    if (function)
        function (sender);
}
@end

//==============================================================================
/** The panel's root view: takes the preset keys while the panel is open. */
@interface CurvePanelView : NSView
{
@public
    std::function<bool (NSEvent*)> onKey;
    std::function<void()> onEscape;
    std::function<void()> onAppearanceChange;
}
@end

@implementation CurvePanelView
- (BOOL) acceptsFirstResponder { return YES; }
- (BOOL) isFlipped             { return YES; }

- (void) keyDown: (NSEvent*) event
{
    if (! (onKey && onKey (event)))
        [super keyDown: event];
}

// Escape
- (void) cancelOperation: (id) sender
{
    if (onEscape)
        onEscape();
}

// e.g. macOS switching between light and dark while the panel is open
- (void) viewDidChangeEffectiveAppearance
{
    [super viewDidChangeEffectiveAppearance];

    if (onAppearanceChange)
        onAppearanceChange();
}
@end

//==============================================================================
// The panel's controls act on the first click, as the preset rows do, even when the panel isn't the
// key window yet, e.g. while Curve is still becoming active: otherwise that click only focuses it
// A light wash for what sits on the panel, e.g. its cards: white, so it lightens the panel in light
// mode too, where a wash of the text colour, black, would darken it under black text
static NSColor* panelWash (NSView* view, CGFloat lightAlpha, CGFloat darkAlpha)
{
    const bool dark = [[view effectiveAppearance] bestMatchFromAppearancesWithNames: @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]]
                        == NSAppearanceNameDarkAqua;
    return [[NSColor whiteColor] colorWithAlphaComponent: dark ? darkAlpha : lightAlpha];
}

//==============================================================================
// A list's scroll view. Its scroll bar overlays the list and hides when it's still, as Control
// Center's do, whatever the system's setting, rather than taking a column of the narrow panel. Its
// rows fade out at an edge with more beyond, rather than being cut off sharply there
@interface CurvePanelScrollView : NSScrollView
@end

@implementation CurvePanelScrollView

- (void) setScrollerStyle: (NSScrollerStyle) style { [super setScrollerStyle: NSScrollerStyleOverlay]; }

- (void) updateFade
{
    CALayer* layer = [self layer];
    const CGFloat height = NSHeight ([self bounds]);

    if (layer == nil || height <= 0)
        return;

    // The list is flipped, so its visible part starts at the top
    const NSRect visible = [[self contentView] bounds];
    const BOOL moreAbove = NSMinY (visible) > 0.5;
    const BOOL moreBelow = NSMaxY (visible) < NSHeight ([[self documentView] frame]) - 0.5;

    [CATransaction begin];
    [CATransaction setDisableActions: YES];

    if (! moreAbove && ! moreBelow)
    {
        [layer setMask: nil];
    }
    else
    {
        CAGradientLayer* mask = [[layer mask] isKindOfClass: [CAGradientLayer class]] ? (CAGradientLayer*) [layer mask] : [CAGradientLayer layer];
        const CGFloat fade = std::min ((CGFloat) 26, height / 4) / height;
        id opaque = (id) [[NSColor blackColor] CGColor], clear = (id) [[NSColor clearColor] CGColor];

        [mask setFrame: [layer bounds]];
        [mask setColors: @[ moreAbove ? clear : opaque, opaque, opaque, moreBelow ? clear : opaque ]];
        [mask setLocations: @[ @0, @(fade), @(1 - fade), @1 ]];

        // Top to bottom, whichever way up the layer is
        const BOOL flipped = [layer isGeometryFlipped];
        [mask setStartPoint: CGPointMake (0.5, flipped ? 0 : 1)];
        [mask setEndPoint: CGPointMake (0.5, flipped ? 1 : 0)];
        [layer setMask: mask];
    }

    [CATransaction commit];
}

- (void) reflectScrolledClipView: (NSClipView*) clip
{
    [super reflectScrolledClipView: clip];
    [self updateFade];
}

- (void) layout
{
    [super layout];
    [self updateFade];
}

// Its layer comes with the window, after the panel's first laid out, so the fade's set again then
- (void) viewDidMoveToWindow
{
    [super viewDidMoveToWindow];
    [self updateFade];
    [self setNeedsLayout: YES];
}

- (void) setFrameSize: (NSSize) size
{
    [super setFrameSize: size];
    [self updateFade];
}

@end

// A grey for what's in a list: the text colour, faded. The system's greys blend with the glass
// behind the panel, which they can't through a list's fading edges (see CurvePanelScrollView), and
// so all but vanish there. Black or white for the appearance it's drawn in, as the text colour faded
// is fixed when it's made, black in dark mode, e.g. a button's tint set as the panel's built
static NSColor* listGrey (CGFloat alpha)
{
    return [NSColor colorWithName: nil dynamicProvider: ^NSColor* (NSAppearance* appearance)
    {
        const bool dark = [appearance bestMatchFromAppearancesWithNames: @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]]
                            == NSAppearanceNameDarkAqua;
        return [NSColor colorWithWhite: dark ? 1.0 : 0.0 alpha: 0.85 * alpha];
    }];
}

@interface CurvePanelButton : NSButton
@end
@implementation CurvePanelButton
- (BOOL) acceptsFirstMouse: (NSEvent*) event { return YES; }
@end

// An on/off switch drawn here rather than an NSSwitch, which draws grey, as if off, until the panel's
// window is key: on opening, as Curve isn't made active straight away, though the windows' icons are
// already blue. As big as a small NSSwitch, and blue when on whether the panel has the keys or not
@interface CurvePanelSwitch : NSButton
@end
@implementation CurvePanelSwitch
- (instancetype) init
{
    if ((self = [super initWithFrame: NSZeroRect]))
    {
        [self setButtonType: NSButtonTypePushOnPushOff];
        [self setBordered: NO];
        [self setTitle: @""];
        [self setImagePosition: NSNoImage];
        [self setFocusRingType: NSFocusRingTypeNone];
    }

    return self;
}

- (BOOL) acceptsFirstMouse: (NSEvent*) event { return YES; }
- (NSSize) intrinsicContentSize               { return NSMakeSize (32, 18); }
- (NSAccessibilityRole) accessibilityRole       { return NSAccessibilityCheckBoxRole; }
- (NSAccessibilitySubrole) accessibilitySubrole { return NSAccessibilitySwitchSubrole; }

- (void) drawRect: (NSRect) dirty
{
    const NSRect track = NSInsetRect (NSMakeRect (0, 0, 32, 18), 0.5, 0.5);
    const BOOL on = [self state] == NSControlStateValueOn;
    const BOOL down = [[self cell] isHighlighted];
    const bool dark = [[self effectiveAppearance] bestMatchFromAppearancesWithNames: @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]]
                        == NSAppearanceNameDarkAqua;

    NSColor* fill = on ? [NSColor controlAccentColor]
                       : [(dark ? [NSColor whiteColor] : [NSColor blackColor]) colorWithAlphaComponent: dark ? 0.16 : 0.1];

    if (down)
        fill = [fill blendedColorWithFraction: 0.15 ofColor: [NSColor blackColor]];

    [fill setFill];
    [[NSBezierPath bezierPathWithRoundedRect: track xRadius: NSHeight (track) / 2 yRadius: NSHeight (track) / 2] fill];

    // The knob, at the right when on, with a faint shadow, as NSSwitch's has
    const CGFloat inset = 2, knobSize = NSHeight (track) - 2 * inset;
    const NSRect knob = NSMakeRect (on ? NSMaxX (track) - inset - knobSize : NSMinX (track) + inset,
                                    NSMinY (track) + inset, knobSize, knobSize);

    [NSGraphicsContext saveGraphicsState];
    NSShadow* shadow = [[[NSShadow alloc] init] autorelease];
    [shadow setShadowColor: [[NSColor blackColor] colorWithAlphaComponent: 0.3]];
    [shadow setShadowBlurRadius: 1.5];
    [shadow setShadowOffset: NSMakeSize (0, -0.5)];
    [shadow set];
    [[NSColor whiteColor] setFill];
    [[NSBezierPath bezierPathWithOvalInRect: knob] fill];
    [NSGraphicsContext restoreGraphicsState];
}
@end

@interface CurvePanelSlider : NSSlider
@end
@implementation CurvePanelSlider
- (BOOL) acceptsFirstMouse: (NSEvent*) event { return YES; }
@end

//==============================================================================
/** A preset, as a row: its name, its key, and whether it's the current one. */
@interface CurvePresetTile : NSView
{
@public
    NSString* name;
    NSString* shortcut;
    BOOL isCurrent, isHovered, isPressed;
    std::function<void()> onClick;
    std::function<NSMenu*()> makeMenu; // Its right-click menu
    id scrollObserver;
}
- (void) refreshHover;
@end

@implementation CurvePresetTile

- (void) dealloc
{
    [self stopObservingScrolls];
    [name release];
    [shortcut release];
    [super dealloc];
}

// Whether the pointer's over it, from where the pointer is now: entering and leaving aren't told when
// the list scrolls under a pointer that's still, so it's also asked then
- (void) refreshHover
{
    const NSPoint p = [self convertPoint: [[self window] mouseLocationOutsideOfEventStream] fromView: nil];
    // Within its bounds, as visibleRect can be more than them: the part of the list that's shown
    const BOOL inside = [self window] != nil && NSPointInRect (p, NSIntersectionRect ([self bounds], [self visibleRect]));

    if (inside != isHovered)
    {
        isHovered = inside;

        if (! inside)
            isPressed = NO;

        [self setNeedsDisplay: YES];
    }
}

- (void) stopObservingScrolls
{
    if (scrollObserver != nil)
    {
        [[NSNotificationCenter defaultCenter] removeObserver: scrollObserver];
        [scrollObserver release];
        scrollObserver = nil;
    }
}

- (void) viewDidMoveToWindow
{
    [super viewDidMoveToWindow];
    [self stopObservingScrolls];

    if (NSClipView* clip = [[self enclosingScrollView] contentView]; clip != nil && [self window] != nil)
    {
        [clip setPostsBoundsChangedNotifications: YES];

        // Not retained by the block, so it can go; it stops observing as it leaves the window
        __block CurvePresetTile* tile = self;
        scrollObserver = [[[NSNotificationCenter defaultCenter] addObserverForName: NSViewBoundsDidChangeNotification
                                                                            object: clip
                                                                             queue: nil
                                                                        usingBlock: ^(NSNotification*) { [tile refreshHover]; }] retain];
    }
}

- (BOOL) isFlipped { return YES; }
- (NSSize) intrinsicContentSize { return NSMakeSize (NSViewNoIntrinsicMetric, 30); }
- (NSMenu*) menuForEvent: (NSEvent*) event { return makeMenu ? makeMenu() : nil; }
- (BOOL) acceptsFirstMouse: (NSEvent*) event { return YES; }

- (void) updateTrackingAreas
{
    for (NSTrackingArea* area in [[[self trackingAreas] copy] autorelease])
        [self removeTrackingArea: area];

    [self addTrackingArea: [[[NSTrackingArea alloc] initWithRect: [self bounds]
                                                        options: NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect
                                                          owner: self
                                                       userInfo: nil] autorelease]];
    [super updateTrackingAreas];
}

- (void) mouseEntered: (NSEvent*) e { [self refreshHover]; }
- (void) mouseExited: (NSEvent*) e  { [self refreshHover]; }
- (void) mouseMoved: (NSEvent*) e   { [self refreshHover]; }
- (void) mouseDown: (NSEvent*) e    { isPressed = YES; [self setNeedsDisplay: YES]; }

- (void) mouseUp: (NSEvent*) e
{
    // Kept until the event's done, as a rebuild may remove it (see CurvePanelAction)
    [[self retain] autorelease];

    const bool inside = NSPointInRect ([self convertPoint: [e locationInWindow] fromView: nil], [self bounds]);
    isPressed = NO;
    [self setNeedsDisplay: YES];

    if (inside && onClick)
        onClick();
}

- (void) drawRect: (NSRect) dirty
{
    const NSRect bounds = [self bounds];

    // The current one tinted with the accent, with its checkmark, so it stands out without a solid
    // block of colour or a second edge inside its card's; the one under the pointer a quieter grey.
    // Both across the whole row, to its card's edges, which round its corners
    NSColor* accent = [NSColor controlAccentColor];

    if (isCurrent)
    {
        // With a gentle gradient
        const CGFloat strength = isPressed ? 1.3 : isHovered ? 1.15 : 1.0;
        NSGradient* tint = [[[NSGradient alloc] initWithStartingColor: [accent colorWithAlphaComponent: 0.36 * strength]
                                                          endingColor: [accent colorWithAlphaComponent: 0.26 * strength]] autorelease];
        [tint drawInRect: bounds angle: 90];
    }
    else if (isPressed || isHovered)
    {
        [[[NSColor labelColor] colorWithAlphaComponent: isPressed ? 0.1 : 0.06] setFill];
        NSRectFillUsingOperation (bounds, NSCompositingOperationSourceOver);
    }

    // A checkmark for the current one, in a column of its own, so the names line up, in the text's
    // colour, as the accent's would barely show on the accent's tint
    if (isCurrent)
    {
        NSImageSymbolConfiguration* config = [[NSImageSymbolConfiguration configurationWithPointSize: 10 weight: NSFontWeightBold]
                                                 configurationByApplyingConfiguration: [NSImageSymbolConfiguration configurationWithPaletteColors: @[ [NSColor labelColor] ]]];
        NSImage* check = [[NSImage imageWithSystemSymbolName: @"checkmark" accessibilityDescription: nil] imageWithSymbolConfiguration: config];
        const NSSize size = [check size];
        [check drawInRect: NSMakeRect (12, (bounds.size.height - size.height) / 2, size.width, size.height)];
    }

    NSMutableParagraphStyle* truncating = [[[NSMutableParagraphStyle alloc] init] autorelease];
    [truncating setLineBreakMode: NSLineBreakByTruncatingTail];

    // The key, on a keycap of its own, at least as wide as one with Option, so a lone digit's lines up
    // with those
    NSDictionary* keyAttributes = @{ NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize: 10 weight: NSFontWeightMedium],
                                     NSForegroundColorAttributeName: isCurrent ? [NSColor labelColor] : [[NSColor labelColor] colorWithAlphaComponent: 0.7] };
    const NSSize keySize = shortcut != nil ? [shortcut sizeWithAttributes: keyAttributes] : NSZeroSize;
    const CGFloat keyWidth = std::ceil (std::max (keySize.width, [@"\u2325" "0" sizeWithAttributes: keyAttributes].width)) + 10;
    const NSRect keycap = NSMakeRect (bounds.size.width - 12 - keyWidth, (bounds.size.height - 17) / 2, keyWidth, 17);

    NSDictionary* nameAttributes = @{ NSFontAttributeName: [NSFont systemFontOfSize: 12.5 weight: isCurrent ? NSFontWeightSemibold : NSFontWeightRegular],
                                      NSForegroundColorAttributeName: [NSColor labelColor],
                                      NSParagraphStyleAttributeName: truncating };

    const CGFloat left = 30, right = shortcut != nil ? bounds.size.width - NSMinX (keycap) + 6 : 14;
    const NSSize nameSize = [name sizeWithAttributes: nameAttributes];

    [name drawInRect: NSMakeRect (left, (bounds.size.height - nameSize.height) / 2, bounds.size.width - left - right, nameSize.height)
      withAttributes: nameAttributes];

    if (shortcut != nil)
    {
        // A faint wash of the text's colour with a hairline edge, the same on the current row as the
        // others, so it doesn't compete with that row's tint
        NSBezierPath* cap = [NSBezierPath bezierPathWithRoundedRect: NSInsetRect (keycap, 0.25, 0.25) xRadius: 4 yRadius: 4];
        [[[NSColor labelColor] colorWithAlphaComponent: 0.07] setFill];
        [cap fill];
        [[[NSColor labelColor] colorWithAlphaComponent: 0.14] setStroke];
        [cap setLineWidth: 0.5];
        [cap stroke];
        [shortcut drawAtPoint: NSMakePoint (NSMidX (keycap) - keySize.width / 2, NSMidY (keycap) - keySize.height / 2)
               withAttributes: keyAttributes];
    }
}

- (BOOL) isAccessibilityElement             { return YES; }
- (NSAccessibilityRole) accessibilityRole   { return NSAccessibilityButtonRole; }
- (NSString*) accessibilityLabel            { return name; }
- (BOOL) accessibilityPerformPress          { [[self retain] autorelease]; if (onClick) onClick(); return YES; }

@end

//==============================================================================
// A rounded card that rows sit on, as System Settings' and Control Center's grouped lists do. A
// scene's is tinted with its group's colour, with a bar of it inside its left edge, so a group's
// scenes, together in the list, read as a set while spaced as any other preset
@interface CurvePanelCard : NSView
{
@public
    NSColor* groupColour;
    BOOL plain; // A quieter card, e.g. the plug-ins', so its section is plainly second to the presets
}
@end

@implementation CurvePanelCard
- (void) dealloc { [groupColour release]; [super dealloc]; }
- (BOOL) isFlipped { return YES; }

- (void) drawRect: (NSRect) dirty
{
    NSBezierPath* shape = [NSBezierPath bezierPathWithRoundedRect: [self bounds] xRadius: 9 yRadius: 9];

    // A plain one, the plug-ins' list, one faint surface with no edge, to hold its rows together
    // without competing with the preset cards above. Those are lighter in light mode, to stand clear
    // of the grey glass behind them
    [(plain ? panelWash (self, 0.3, 0.05) : panelWash (self, 0.62, 0.08)) setFill];
    [shape fill];

    if (groupColour != nil)
    {
        const bool dark = [[self effectiveAppearance] bestMatchFromAppearancesWithNames: @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]]
                            == NSAppearanceNameDarkAqua;
        [[groupColour colorWithAlphaComponent: dark ? 0.09 : 0.06] setFill];
        [shape fill];

        // Inset, with round ends, clear of the card's rounded corners
        [groupColour setFill];
        [[NSBezierPath bezierPathWithRoundedRect: NSMakeRect (5, 8, 3, std::max ((CGFloat) 3, [self bounds].size.height - 16))
                                         xRadius: 1.5 yRadius: 1.5] fill];
    }
}
@end

// A hairline between rows of a card, from where their text starts
@interface CurvePanelRowDivider : NSView
{
@public
    CGFloat inset;
}
@end

@implementation CurvePanelRowDivider
- (NSSize) intrinsicContentSize { return NSMakeSize (NSViewNoIntrinsicMetric, 1); }

- (void) drawRect: (NSRect) dirty
{
    [listGrey (0.1) setFill];
    NSRectFillUsingOperation (NSMakeRect (inset, 0, [self bounds].size.width - inset - 10, 1.0 / std::max ((CGFloat) 1, [[self window] backingScaleFactor])),
                              NSCompositingOperationSourceOver);
}
@end

//==============================================================================
//==============================================================================
/** The output's level: a bar for each side, from -60 dB to 0 dB, which falls back smoothly. */
@interface CurvePanelMeter : NSView
{
@public
    MeterBallistics::FallingLevel levels[2];
    DrawnState drawn;
    BOOL vertical; // Side by side, filling upwards, rather than one above the other
}
- (void) showPeaks: (float) left right: (float) right;
@end

@implementation CurvePanelMeter

static constexpr float meterFloorDb = -60.0f, meterFallPerSecond = 45.0f;

- (instancetype) initWithFrame: (NSRect) frame
{
    if ((self = [super initWithFrame: frame]))
        levels[0] = levels[1] = MeterBallistics::FallingLevel (meterFloorDb, meterFallPerSecond);

    return self;
}

- (NSSize) intrinsicContentSize { return vertical ? NSMakeSize (9, NSViewNoIntrinsicMetric) : NSMakeSize (NSViewNoIntrinsicMetric, 9); }
- (BOOL) isFlipped              { return YES; }

- (void) showPeaks: (float) left right: (float) right
{
    const float peaks[] = { left, right };
    const auto length = vertical ? [self bounds].size.height : [self bounds].size.width;

    for (int i = 0; i < 2; ++i)
    {
        // To 0 dB at most, and nothing for a sample that isn't a number
        const auto db = peaks[i] > 0.0f && std::isfinite (peaks[i]) ? juce::jlimit (meterFloorDb, 0.0f, 20.0f * std::log10 (peaks[i]))
                                                                     : meterFloorDb;
        const auto shown = levels[i].update (db);

        // Only when a bar moves half a point, or changes colour
        drawn.add ((shown - meterFloorDb) / -meterFloorDb * length, 0.5);
        drawn.add (shown > -1.0f ? 2 : shown > -6.0f ? 1 : 0);
    }

    if (drawn.changed())
        [self setNeedsDisplay: YES];
}

- (void) drawRect: (NSRect) dirty
{
    const NSRect bounds = [self bounds];
    const CGFloat across = ((vertical ? bounds.size.width : bounds.size.height) - 1) / 2;

    for (int i = 0; i < 2; ++i)
    {
        const NSRect bar = vertical ? NSMakeRect (i * (across + 1), 0, across, bounds.size.height)
                                    : NSMakeRect (0, i * (across + 1), bounds.size.width, across);
        // A recessed trough, dark enough to read as a meter at silence
        const CGFloat round = std::min ((CGFloat) 2, across / 2);
        [[[NSColor labelColor] colorWithAlphaComponent: 0.15] setFill];
        [[NSBezierPath bezierPathWithRoundedRect: bar xRadius: round yRadius: round] fill];

        const auto levelDb = levels[i].get();
        const auto proportion = (levelDb - meterFloorDb) / -meterFloorDb;

        if (proportion <= 0.0f)
            continue;

        // Green, then amber above -6 dB, red above -1 dB
        NSColor* colour = levelDb > -1.0f ? [NSColor systemRedColor]
                        : levelDb > -6.0f ? [NSColor systemOrangeColor]
                                              : [NSColor systemGreenColor];
        [colour setFill];

        // Flipped, so a vertical bar fills up from the bottom
        const NSRect level = vertical ? NSMakeRect (bar.origin.x, bar.size.height * (1.0f - proportion), across, bar.size.height * proportion)
                                      : NSMakeRect (0, bar.origin.y, bar.size.width * proportion, across);
        [[NSBezierPath bezierPathWithRoundedRect: level xRadius: round yRadius: round] fill];
    }
}

- (BOOL) isAccessibilityElement { return NO; }

@end

//==============================================================================
/** A Meter plug-in's measurements, under its row in the panel when it's opened up, as its window
    shows them: levels (peak, with RMS within it, and the peak held), VU, or loudness. */
@interface CurvePanelMeterDetail : NSView
{
@public
    MenuBarPanelState::MeterReading reading;
    MeterBallistics::FallingLevel peaks[2], helds[2], heldTruePeak;
    DrawnState drawn;
}
- (void) show: (const MenuBarPanelState::MeterReading&) newReading;
+ (CGFloat) heightFor: (MenuBarPanelState::MeterReading::Mode) mode;
@end

@implementation CurvePanelMeterDetail

static constexpr float detailFloorDb = -60.0f;

- (instancetype) initWithFrame: (NSRect) frame
{
    if ((self = [super initWithFrame: frame]))
    {
        // Falling back gently, with the highest held for a second and a half
        using Falling = MeterBallistics::FallingLevel;
        peaks[0] = peaks[1] = Falling (detailFloorDb, meterFallPerSecond);
        helds[0] = helds[1] = heldTruePeak = Falling (detailFloorDb, meterFallPerSecond, 1.5);
    }

    return self;
}

- (BOOL) isFlipped { return YES; }

+ (CGFloat) heightFor: (MenuBarPanelState::MeterReading::Mode) mode
{
    using Mode = MenuBarPanelState::MeterReading::Mode;
    return mode == Mode::loudness ? 50 : mode == Mode::vu ? 42 : 60;
}

static float toDb (float linear)
{
    return linear > 0.0f && std::isfinite (linear) ? 20.0f * std::log10 (linear) : -200.0f;
}

- (void) show: (const MenuBarPanelState::MeterReading&) newReading
{
    reading = newReading;

    for (int i = 0; i < 2; ++i)
    {
        const auto db = std::min (0.0f, toDb (reading.peak[i]));
        peaks[i].update (db);
        helds[i].update (db);
    }

    // The higher side's true peak, held as the peaks are
    heldTruePeak.update (std::min (6.0f, toDb (std::max (reading.truePeak[0], reading.truePeak[1]))));

    // Only what its mode shows, to finer than a pixel or the numbers' one decimal
    using Mode = MenuBarPanelState::MeterReading::Mode;
    drawn.add ((int) reading.mode);

    if (reading.mode == Mode::loudness)
    {
        for (const auto lufs : { reading.momentary, reading.shortTerm, reading.integrated })
            drawn.add (lufs, 0.05);
    }
    else if (reading.mode == Mode::vu)
    {
        drawn.add (reading.vuReferenceDb);

        for (const auto vu : reading.vu)
            drawn.add (toDb (vu), 0.05);
    }
    else
    {
        drawn.add (reading.numChannels);
        drawn.add (reading.correlation, 0.005);
        drawn.add (heldTruePeak.get(), 0.05);

        for (int i = 0; i < 2; ++i)
        {
            drawn.add (peaks[i].get(), 0.05);
            drawn.add (helds[i].get(), 0.05);
            drawn.add (std::max (detailFloorDb, toDb (reading.rms[i])), 0.05);
            drawn.add (reading.over[i]);
        }
    }

    if (drawn.changed())
        [self setNeedsDisplay: YES];
}

static NSColor* levelColour (float db)
{
    return db > -1.0f ? [NSColor systemRedColor] : db > -6.0f ? [NSColor systemOrangeColor] : [NSColor systemGreenColor];
}

- (void) drawRect: (NSRect) dirty
{
    using Mode = MenuBarPanelState::MeterReading::Mode;
    const NSRect bounds = [self bounds];

    NSDictionary* small = @{ NSFontAttributeName: [NSFont systemFontOfSize: 9.5 weight: NSFontWeightMedium],
                             NSForegroundColorAttributeName: listGrey (0.6) };

    if (reading.mode == Mode::loudness)
    {
        // Momentary, short-term and integrated, side by side, as numbers
        const float values[] = { reading.momentary, reading.shortTerm, reading.integrated };
        NSString* names[] = { @"MOMENTARY", @"SHORT-TERM", @"INTEGRATED" };
        const CGFloat left = 30, width = (bounds.size.width - left - 12) / 3;

        for (int i = 0; i < 3; ++i)
        {
            const CGFloat x = left + i * width;
            NSString* value = values[i] > -100.0f ? [NSString stringWithFormat: @"%.1f", values[i]] : @"–";
            NSDictionary* big = @{ NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize: 15 weight: NSFontWeightMedium],
                                   NSForegroundColorAttributeName: [NSColor labelColor] };
            [value drawAtPoint: NSMakePoint (x, 6) withAttributes: big];
            [names[i] drawAtPoint: NSMakePoint (x, 28) withAttributes: small];
        }

        [@"LUFS" drawAtPoint: NSMakePoint (bounds.size.width - 12 - [@"LUFS" sizeWithAttributes: small].width, 9) withAttributes: small];
        return;
    }

    // Levels, or VU, as a bar for each side, with its number at the right
    const bool isVu = reading.mode == Mode::vu;
    const CGFloat left = 30, numberWidth = 54, barRight = bounds.size.width - 12 - numberWidth - 6;

    for (int i = 0; i < 2; ++i)
    {
        const CGFloat y = 7 + i * 16;
        [(i == 0 ? @"L" : @"R") drawAtPoint: NSMakePoint (left - 12, y - 1) withAttributes: small];

        const NSRect track = NSMakeRect (left, y + 1, barRight - left, 8);
        [[[NSColor labelColor] colorWithAlphaComponent: 0.08] setFill];
        [[NSBezierPath bezierPathWithRoundedRect: track xRadius: 2 yRadius: 2] fill];

        NSString* number = nil;
        NSColor* numberColour = [NSColor labelColor];

        if (isVu)
        {
            // -20 to +3 VU, from the reference that reads 0 VU
            const auto vu = toDb (reading.vu[i]) - (float) reading.vuReferenceDb;
            const auto proportion = std::clamp ((vu + 20.0f) / 23.0f, 0.0f, 1.0f);
            const auto zero = track.origin.x + track.size.width * (20.0f / 23.0f);

            [(vu > 0.0f ? [NSColor systemRedColor] : [NSColor systemGreenColor]) setFill];
            [[NSBezierPath bezierPathWithRoundedRect: NSMakeRect (track.origin.x, track.origin.y, track.size.width * proportion, track.size.height)
                                             xRadius: 2 yRadius: 2] fill];
            [[[NSColor labelColor] colorWithAlphaComponent: 0.35] setFill];
            NSRectFill (NSMakeRect (zero, track.origin.y - 1, 1, track.size.height + 2));

            number = vu > -40.0f ? [NSString stringWithFormat: @"%+.1f VU", vu] : @"– VU";
        }
        else
        {
            const auto proportion = [&] (float db) { return std::clamp ((db - detailFloorDb) / -detailFloorDb, 0.0f, 1.0f); };
            const auto rmsDb = std::max (detailFloorDb, toDb (reading.rms[i]));

            // The peak, with the RMS within it darker, and the highest held as a line
            [levelColour (peaks[i].get()) setFill];
            [[NSBezierPath bezierPathWithRoundedRect: NSMakeRect (track.origin.x, track.origin.y, track.size.width * proportion (peaks[i].get()), track.size.height)
                                             xRadius: 2 yRadius: 2] fill];
            [[[NSColor blackColor] colorWithAlphaComponent: 0.25] setFill];
            [[NSBezierPath bezierPathWithRoundedRect: NSMakeRect (track.origin.x, track.origin.y, track.size.width * proportion (rmsDb), track.size.height)
                                             xRadius: 2 yRadius: 2] fill];

            if (helds[i].get() > detailFloorDb)
            {
                [levelColour (helds[i].get()) setFill];
                NSRectFill (NSMakeRect (track.origin.x + track.size.width * proportion (helds[i].get()) - 1, track.origin.y, 2, track.size.height));
            }

            number = helds[i].get() > detailFloorDb ? [NSString stringWithFormat: @"%.1f dB", helds[i].get()] : @"– dB";

            if (reading.over[i])
                numberColour = [NSColor systemRedColor];
        }

        NSDictionary* numberAttributes = @{ NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize: 10.5 weight: NSFontWeightRegular],
                                            NSForegroundColorAttributeName: numberColour };
        const NSSize size = [number sizeWithAttributes: numberAttributes];
        [number drawAtPoint: NSMakePoint (bounds.size.width - 12 - size.width, y - 1) withAttributes: numberAttributes];
    }

    if (isVu)
        return;

    // What's worked out from them, as the meter's window has it: RMS, true peak and correlation
    NSDictionary* value = @{ NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize: 10.5 weight: NSFontWeightMedium],
                             NSForegroundColorAttributeName: [NSColor labelColor] };
    NSDictionary* overValue = @{ NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize: 10.5 weight: NSFontWeightMedium],
                                 NSForegroundColorAttributeName: [NSColor systemRedColor] };

    const auto describeDb = [] (float linear)
    {
        const auto db = toDb (linear);
        return db > detailFloorDb ? [NSString stringWithFormat: @"%.1f", db] : @"–";
    };

    NSString* rms = reading.numChannels > 1 ? [NSString stringWithFormat: @"%@ / %@", describeDb (reading.rms[0]), describeDb (reading.rms[1])]
                                            : describeDb (reading.rms[0]);
    NSString* truePeak = heldTruePeak.get() > detailFloorDb ? [NSString stringWithFormat: @"%.1f", heldTruePeak.get()] : @"–";
    NSString* correlation = reading.numChannels > 1 ? [NSString stringWithFormat: @"%+.2f", reading.correlation] : @"–";

    struct Item { NSString* name; NSString* text; NSDictionary* attributes; };
    const Item items[] = { { @"RMS", rms, value },
                           { @"TRUE PEAK", truePeak, heldTruePeak.get() > -1.0f ? overValue : value },
                           { @"CORR", correlation, reading.correlation < 0.0f && reading.numChannels > 1 ? overValue : value } };

    // RMS has both sides, so the most room
    const CGFloat y = 41, width = bounds.size.width - 18 - 12;
    const CGFloat starts[] = { 18, 18 + width * 0.42f, 18 + width * 0.73f };

    for (int i = 0; i < 3; ++i)
    {
        const CGFloat x = starts[i];
        [items[i].name drawAtPoint: NSMakePoint (x, y + 1) withAttributes: small];
        const CGFloat nameWidth = [items[i].name sizeWithAttributes: small].width;
        [items[i].text drawAtPoint: NSMakePoint (x + nameWidth + 5, y) withAttributes: items[i].attributes];
    }
}

- (BOOL) isAccessibilityElement { return NO; }

@end

//==============================================================================
/** Where a tuner's cents go across a scale, from -1 at 50 cents flat to +1 at 50 sharp: spread
    out near the middle, where tuning happens, as the Tuner's window has it. */
static CGFloat tunerScale (double cents)
{
    constexpr double k = 6.0;
    return (CGFloat) (std::asinh (std::clamp (cents, -50.0, 50.0) / k) / std::asinh (50.0 / k));
}

/** The colour a tuner reading shows in: green in tune, turning orange the further off it is,
    and faded while it's held after the note's stopped. */
static NSColor* tunerColour (const MenuBarPanelState::TunerReading& r)
{
    NSColor* colour = r.isInTune ? [NSColor systemGreenColor]
                                 : [[NSColor labelColor] blendedColorWithFraction: (CGFloat) std::clamp ((std::abs (r.cents) - 1.0) / 9.0, 0.0, 1.0)
                                                                          ofColor: [NSColor systemOrangeColor]];
    if (colour == nil)
        colour = [NSColor labelColor];

    return r.isHeld ? [colour colorWithAlphaComponent: 0.45] : colour;
}

/** Cents to one decimal, signed, without a minus on a reading that rounds to zero. */
static NSString* tunerCentsText (double cents, NSString* unit)
{
    const double shown = std::abs (cents) < 0.05 ? 0.0 : cents;
    return [NSString stringWithFormat: juce::exactlyEqual (shown, 0.0) ? @"%.1f %@" : @"%+.1f %@", shown, unit];
}

/** Follows a tuner's cents smoothly, jumping when the note changes. */
struct TunerFollower
{
    double cents = 0.0;
    juce::String note;
    int octave = 0;

    void follow (const MenuBarPanelState::TunerReading& r)
    {
        if (! r.isShown)
            return;

        if (r.note != note || r.octave != octave)
        {
            note = r.note;
            octave = r.octave;
            cents = r.cents;
            return;
        }

        cents += (r.cents - cents) * 0.4;
    }
};

//==============================================================================
/** A Tuner plug-in's reading in its row: the note, and a dot on a short scale for how far off it is. */
@interface CurvePanelTunerReadout : NSView
{
@public
    MenuBarPanelState::TunerReading reading;
    TunerFollower follower;
}
- (void) show: (const MenuBarPanelState::TunerReading&) newReading;
@end

static NSString* tunerFootswitchTip (bool muted)
{
    return muted ? @"Muted while tuning (click to go live)" : @"Live (click to mute while tuning)";
}

@implementation CurvePanelTunerReadout

- (BOOL) isFlipped { return YES; }

- (void) show: (const MenuBarPanelState::TunerReading&) newReading
{
    reading = newReading;
    follower.follow (reading);
    [self setNeedsDisplay: YES];
}

- (void) drawRect: (NSRect) dirty
{
    const NSRect bounds = [self bounds];
    const CGFloat noteWidth = 30, midY = bounds.size.height / 2;
    NSColor* colour = reading.isShown ? tunerColour (reading) : listGrey (0.4);

    NSString* note = reading.isShown ? toNS (follower.note) : @"–";
    NSDictionary* noteAttributes = @{ NSFontAttributeName: [NSFont systemFontOfSize: 12 weight: NSFontWeightSemibold],
                                      NSForegroundColorAttributeName: colour };
    const NSSize noteSize = [note sizeWithAttributes: noteAttributes];
    [note drawAtPoint: NSMakePoint ((noteWidth - noteSize.width) / 2, midY - noteSize.height / 2) withAttributes: noteAttributes];

    // The scale, with the middle marked
    const CGFloat left = noteWidth + 4, right = bounds.size.width - 3, centre = (left + right) / 2;
    [[[NSColor labelColor] colorWithAlphaComponent: 0.12] setFill];
    [[NSBezierPath bezierPathWithRoundedRect: NSMakeRect (left, midY - 1.5, right - left, 3) xRadius: 1.5 yRadius: 1.5] fill];
    [[[NSColor labelColor] colorWithAlphaComponent: 0.4] setFill];
    NSRectFill (NSMakeRect (centre - 0.5, midY - 4, 1, 8));

    if (! reading.isShown)
        return;

    const CGFloat x = centre + tunerScale (follower.cents) * (right - left) / 2;
    [colour setFill];
    [[NSBezierPath bezierPathWithOvalInRect: NSMakeRect (x - 3.5, midY - 3.5, 7, 7)] fill];
}

- (BOOL) isAccessibilityElement { return YES; }
- (NSAccessibilityRole) accessibilityRole { return NSAccessibilityStaticTextRole; }

- (NSString*) accessibilityValue
{
    if (! reading.isShown)
        return @"No note";

    return [NSString stringWithFormat: @"%@%d, %@", toNS (reading.note), reading.octave, tunerCentsText (reading.cents, @"cents")];
}

@end

//==============================================================================
/** A Tuner plug-in's reading, under its row when it's opened up: the note, a scale with a needle
    and the cents, and with an instrument picked, its strings, each marked as it was last tuned. */
@interface CurvePanelTunerDetail : NSView
{
@public
    MenuBarPanelState::TunerReading reading;
    TunerFollower follower;
}
- (void) show: (const MenuBarPanelState::TunerReading&) newReading;
+ (CGFloat) heightWithStrings: (bool) hasStrings;
@end

@implementation CurvePanelTunerDetail

+ (CGFloat) heightWithStrings: (bool) hasStrings { return hasStrings ? 66 : 46; }

- (BOOL) isFlipped { return YES; }

- (void) show: (const MenuBarPanelState::TunerReading&) newReading
{
    reading = newReading;
    follower.follow (reading);
    [self setNeedsDisplay: YES];
}

- (void) drawRect: (NSRect) dirty
{
    const NSRect bounds = [self bounds];
    const bool shown = reading.isShown;
    NSColor* colour = shown ? tunerColour (reading) : listGrey (0.35);

    // The note, large, with its octave beside it
    const CGFloat left = 22, noteBox = 46;
    NSString* note = shown ? toNS (follower.note) : @"–";
    NSDictionary* big = @{ NSFontAttributeName: [NSFont systemFontOfSize: 26 weight: NSFontWeightSemibold],
                           NSForegroundColorAttributeName: colour };
    const NSSize noteSize = [note sizeWithAttributes: big];
    [note drawAtPoint: NSMakePoint (left, 3) withAttributes: big];

    if (shown)
        [[NSString stringWithFormat: @"%d", follower.octave] drawAtPoint: NSMakePoint (left + noteSize.width + 1, 21)
                                                            withAttributes: @{ NSFontAttributeName: [NSFont systemFontOfSize: 11 weight: NSFontWeightMedium],
                                                                               NSForegroundColorAttributeName: colour }];

    // The scale, marked at the middle and 10 and 50 cents either way, with the needle
    const CGFloat scaleLeft = left + noteBox + 10, scaleRight = bounds.size.width - 14;
    const CGFloat centre = (scaleLeft + scaleRight) / 2, half = (scaleRight - scaleLeft) / 2, scaleY = 14;

    [[[NSColor labelColor] colorWithAlphaComponent: 0.1] setFill];
    NSRectFill (NSMakeRect (scaleLeft, scaleY - 0.5, scaleRight - scaleLeft, 1));

    for (const double c : { -50.0, -10.0, 0.0, 10.0, 50.0 })
    {
        const CGFloat x = centre + tunerScale (c) * half;
        const CGFloat h = c == 0.0 ? 14 : 6;
        [[[NSColor labelColor] colorWithAlphaComponent: c == 0.0 ? 0.45 : 0.2] setFill];
        NSRectFill (NSMakeRect (x - 0.5, scaleY - h / 2, 1, h));
    }

    if (shown)
    {
        const CGFloat x = centre + tunerScale (follower.cents) * half;
        [colour setFill];
        [[NSBezierPath bezierPathWithRoundedRect: NSMakeRect (x - 1.5, scaleY - 9, 3, 18) xRadius: 1.5 yRadius: 1.5] fill];
    }

    // The cents under the middle, or what it's waiting for
    NSDictionary* number = @{ NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize: 11 weight: NSFontWeightMedium],
                              NSForegroundColorAttributeName: shown ? colour : listGrey (0.45) };
    NSString* cents = shown ? tunerCentsText (follower.cents, @"¢") : @"Play a note";
    [cents drawAtPoint: NSMakePoint (centre - [cents sizeWithAttributes: number].width / 2, 26) withAttributes: number];

    // Each string, with a dot once it's been tuned: green if it ended in tune. The marks go after
    // a couple of minutes, or from the Tuner's window
    if (reading.strings.isEmpty())
        return;

    const CGFloat y = 46, gap = 12;
    NSDictionary* plain = @{ NSFontAttributeName: [NSFont systemFontOfSize: 10.5 weight: NSFontWeightMedium] };
    CGFloat total = 0;
    for (const auto& s : reading.strings)
        total += [toNS (s) sizeWithAttributes: plain].width + gap;
    CGFloat x = std::max (left, (bounds.size.width - (total - gap)) / 2);

    for (int i = 0; i < reading.strings.size(); ++i)
    {
        const double c = i < (int) reading.stringCents.size() ? reading.stringCents[(size_t) i] : std::nan ("");
        const bool current = shown && reading.string == i;
        NSColor* mark = std::abs (c) <= 1.0 ? [NSColor systemGreenColor] : [NSColor systemOrangeColor];

        NSDictionary* attributes = @{ NSFontAttributeName: [NSFont systemFontOfSize: 10.5 weight: current ? NSFontWeightBold : NSFontWeightMedium],
                                      NSForegroundColorAttributeName: current ? [NSColor labelColor] : listGrey (0.55) };
        NSString* name = toNS (reading.strings[i]);
        const CGFloat width = [name sizeWithAttributes: attributes].width;

        if (x + width > bounds.size.width - 12)
            break;

        [name drawAtPoint: NSMakePoint (x, y - 7) withAttributes: attributes];

        if (std::isfinite (c))
        {
            [mark setFill];
            [[NSBezierPath bezierPathWithOvalInRect: NSMakeRect (x + width / 2 - 2, y + 9, 4, 4)] fill];
        }

        x += width + gap;
    }
}

- (BOOL) isAccessibilityElement { return YES; }
- (NSAccessibilityRole) accessibilityRole { return NSAccessibilityStaticTextRole; }

- (NSString*) accessibilityValue
{
    if (! reading.isShown)
        return @"No note";

    return [NSString stringWithFormat: @"%@%d, %@", toNS (reading.note), reading.octave, tunerCentsText (reading.cents, @"cents")];
}

@end

//==============================================================================
/** An output switch: an icon and a name in a pill, filled with its own colour while it's on. */
@interface CurvePanelToggle : NSView
{
@public
    NSString* title;
    NSString* symbol;
    NSColor* onColour;
    BOOL isOn, isHovered, isPressed;
    BOOL compact;   // Smaller, e.g. in a section's heading
    BOOL momentary; // A button, which acts without turning on: isOn is only shown, e.g. while playing
    BOOL symbolAfter; // Its symbol after its title, e.g. a pop-up's chevrons
    std::function<void (bool)> onChange;
}
@end

@implementation CurvePanelToggle

- (void) dealloc
{
    [title release];
    [symbol release];
    [onColour release];
    [super dealloc];
}

- (BOOL) isFlipped { return YES; }
- (NSDictionary*) titleAttributes
{
    return @{ NSFontAttributeName: [NSFont systemFontOfSize: compact ? 11 : 12 weight: NSFontWeightMedium],
              NSForegroundColorAttributeName: isOn ? [NSColor whiteColor] : [NSColor labelColor] };
}

// Compact ones fit their title; the others fill what they're given
- (NSSize) intrinsicContentSize
{
    // With room for a symbol beside the title, if it has both
    if (compact)
        return NSMakeSize (std::ceil ([title sizeWithAttributes: [self titleAttributes]].width) + 20
                             + (symbol != nil && [title length] > 0 ? 15 : 0), 20);

    return NSMakeSize (NSViewNoIntrinsicMetric, 26);
}

- (BOOL) acceptsFirstMouse: (NSEvent*) event { return YES; }

- (void) updateTrackingAreas
{
    for (NSTrackingArea* area in [[[self trackingAreas] copy] autorelease])
        [self removeTrackingArea: area];

    [self addTrackingArea: [[[NSTrackingArea alloc] initWithRect: [self bounds]
                                                        options: NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect
                                                          owner: self
                                                       userInfo: nil] autorelease]];
    [super updateTrackingAreas];
}

- (void) mouseEntered: (NSEvent*) e { isHovered = YES; [self setNeedsDisplay: YES]; }
- (void) mouseExited: (NSEvent*) e  { isHovered = NO; isPressed = NO; [self setNeedsDisplay: YES]; }
- (void) mouseDown: (NSEvent*) e    { isPressed = YES; [self setNeedsDisplay: YES]; }

- (void) mouseUp: (NSEvent*) e
{
    // Kept until the event's done, as a rebuild may remove it (see CurvePanelAction)
    [[self retain] autorelease];

    const bool inside = NSPointInRect ([self convertPoint: [e locationInWindow] fromView: nil], [self bounds]);
    isPressed = NO;

    if (inside && ! momentary)
        isOn = ! isOn;

    [self setNeedsDisplay: YES];

    if (inside && onChange)
        onChange (isOn);
}

- (void) drawRect: (NSRect) dirty
{
    const NSRect bounds = [self bounds];
    const CGFloat radius = compact ? 6 : 7;
    NSBezierPath* shape = [NSBezierPath bezierPathWithRoundedRect: NSInsetRect (bounds, 0.5, 0.5) xRadius: radius yRadius: radius];

    NSColor* fill = isOn ? [onColour colorWithAlphaComponent: isPressed ? 0.7 : isHovered ? 0.95 : 0.85]
                         : isPressed || isHovered ? [[NSColor labelColor] colorWithAlphaComponent: isPressed ? 0.16 : 0.11]
                                                  : panelWash (self, 0.45, 0.08);
    [fill setFill];
    [shape fill];

    // A hairline edge when off, so it holds its shape on the glass in light mode
    if (! isOn)
    {
        [[[NSColor labelColor] colorWithAlphaComponent: 0.1] setStroke];
        [shape setLineWidth: 0.5];
        [shape stroke];
    }

    NSColor* ink = isOn ? [NSColor whiteColor] : [NSColor secondaryLabelColor];

    NSImageSymbolConfiguration* config = [[NSImageSymbolConfiguration configurationWithPointSize: 11 weight: NSFontWeightSemibold]
                                             configurationByApplyingConfiguration: [NSImageSymbolConfiguration configurationWithHierarchicalColor: ink]];
    NSImage* icon = symbol != nil ? [[NSImage imageWithSystemSymbolName: symbol accessibilityDescription: nil] imageWithSymbolConfiguration: config]
                                  : nil;

    NSDictionary* attributes = [self titleAttributes];
    const NSSize textSize = [title sizeWithAttributes: attributes];
    // Without the icon if the title doesn't fit beside it, and cut short if it doesn't fit alone. One
    // with no title is just its icon
    const CGFloat room = bounds.size.width - 12;
    const bool hasTitle = [title length] > 0;

    if (icon != nil && hasTitle && [icon size].width + 5 + textSize.width > room)
        icon = nil;

    const NSSize iconSize = icon != nil ? [icon size] : NSZeroSize;
    const CGFloat gap = icon != nil && hasTitle ? 5 : 0;
    CGFloat x = (bounds.size.width - (iconSize.width + gap + textSize.width)) / 2;

    if (icon == nil && textSize.width > room)
    {
        NSMutableParagraphStyle* style = [[[NSMutableParagraphStyle alloc] init] autorelease];
        [style setLineBreakMode: NSLineBreakByTruncatingTail];
        [style setAlignment: NSTextAlignmentCenter];
        NSMutableDictionary* cut = [[attributes mutableCopy] autorelease];
        cut[NSParagraphStyleAttributeName] = style;
        [title drawInRect: NSMakeRect (6, (bounds.size.height - textSize.height) / 2, room, textSize.height) withAttributes: cut];
        return;
    }

    const auto drawIcon = [&]
    {
        [icon drawInRect: NSMakeRect (x, (bounds.size.height - iconSize.height) / 2, iconSize.width, iconSize.height)
                fromRect: NSZeroRect operation: NSCompositingOperationSourceOver fraction: 1.0 respectFlipped: YES hints: nil];
        x += iconSize.width + gap;
    };

    if (icon != nil && ! symbolAfter)
        drawIcon();

    [title drawAtPoint: NSMakePoint (x, (bounds.size.height - textSize.height) / 2) withAttributes: attributes];

    if (icon != nil && symbolAfter)
    {
        x += textSize.width + gap;
        drawIcon();
    }
}

- (BOOL) isAccessibilityElement             { return YES; }
- (NSAccessibilityRole) accessibilityRole   { return momentary ? NSAccessibilityButtonRole : NSAccessibilityCheckBoxRole; }
- (NSString*) accessibilityLabel            { return [title length] > 0 ? title : [self toolTip]; }
- (id) accessibilityValue                   { return momentary ? nil : @(isOn ? 1 : 0); }

- (BOOL) accessibilityPerformPress
{
    [[self retain] autorelease];

    if (! momentary)
        isOn = ! isOn;

    [self setNeedsDisplay: YES];

    if (onChange)
        onChange (isOn);

    return YES;
}

@end

//==============================================================================
//==============================================================================
// A recessed well for a field, the height and shape of the panel's small buttons, so a row of both
// reads as one, though the field is still plainly something to type in
@interface CurvePanelWell : NSView
@end

@implementation CurvePanelWell
- (NSSize) intrinsicContentSize { return NSMakeSize (NSViewNoIntrinsicMetric, 20); }
- (BOOL) acceptsFirstMouse: (NSEvent*) event { return YES; }

// A click in its margin, beside the field, types in the field too
- (void) mouseDown: (NSEvent*) event
{
    if (NSView* field = [[self subviews] firstObject])
        [[self window] makeFirstResponder: field];
}

- (void) drawRect: (NSRect) dirty
{
    NSBezierPath* shape = [NSBezierPath bezierPathWithRoundedRect: NSInsetRect ([self bounds], 0.5, 0.5) xRadius: 6 yRadius: 6];
    [[[NSColor labelColor] colorWithAlphaComponent: 0.07] setFill];
    [shape fill];
    [[[NSColor labelColor] colorWithAlphaComponent: 0.12] setStroke];
    [shape setLineWidth: 0.5];
    [shape stroke];
}
@end

/** A plug-in's row, which right-clicks for its menu. */
@interface CurvePluginRow : NSStackView
{
@public
    std::function<NSMenu*()> makeMenu;
}
@end

@implementation CurvePluginRow
- (NSMenu*) menuForEvent: (NSEvent*) event
{
    return makeMenu ? makeMenu() : [super menuForEvent: event];
}
@end

//==============================================================================
@interface CurvePanelPopoverDelegate : NSObject <NSPopoverDelegate>
{
@public
    std::function<void()> onClose;
}
@end

@implementation CurvePanelPopoverDelegate
- (void) popoverDidClose: (NSNotification*) notification
{
    if (onClose)
        onClose();
}
@end

//==============================================================================
struct MenuBarPanel::Impl : private juce::Timer
{
    Impl (MenuBarPanelState::Source& s, Callbacks c) : source (s), callbacks (std::move (c))
    {
        actions = [[NSMutableArray alloc] init];
        delegate = [[CurvePanelPopoverDelegate alloc] init];
        delegate->onClose = [this] { closed(); };

        source.onChange = [this] { if (isOpen()) rebuild(); };
    }

    ~Impl() override
    {
        *alive = false;
        setPreviousApp (nil);
        source.setMetering (false);
        source.setPluginMetering (false);
        stopWatching();
        stopTimer();
        source.onChange = nullptr;
        source.setListening (false);

        // Nothing the panel's views or its delegate still hold calls back into this: AppKit can
        // keep them a moment longer, e.g. in an autorelease pool or a closing animation
        delegate->onClose = nullptr;

        if (root != nil)
        {
            root->onKey = nullptr;
            root->onEscape = nullptr;
            root->onAppearanceChange = nullptr;

            for (NSView* v in [[[root subviews] copy] autorelease])
                [v removeFromSuperview];
        }

        if (popover != nil)
        {
            [popover setDelegate: nil];
            [popover close];
            [popover release];
        }

        [anchorWindow orderOut: nil];
        [anchorWindow release];

        [controller release];
        [delegate release];
        [actions release];
    }

    bool isOpen() const { return popover != nil && [popover isShown]; }

    void toggle (void* statusItemHandle, bool fromClick)
    {
        if (isOpen())
        {
            dismiss();
            return;
        }

        // Clicking the icon closes the open panel before the click reaches Curve, so it would open again
        if (juce::Time::getMillisecondCounter() - lastCloseTime < 300)
            return;

        auto* statusItem = (NSStatusItem*) statusItemHandle;
        NSStatusBarButton* button = statusItem != nil ? [statusItem button] : nil;

        if (button == nil || [button window] == nil)
            return;

        // Before Curve is made active, which can move the icon's window to another display
        NSScreen* screen = placeAnchor (button, fromClick);

        if (popover == nil)
        {
            controller = [[NSViewController alloc] init];
            root = [[[CurvePanelView alloc] initWithFrame: NSMakeRect (0, 0, panelWidth, 100)] autorelease];
            root->onKey = [this] (NSEvent* e) { return handleKey (e); };
            root->onEscape = [this] { dismiss(); };

            // A solid background's colour is resolved for one appearance when it's set, so it's set
            // again for the new one. After the change, rather than while AppKit is making it
            root->onAppearanceChange = [this]
            {
                if (MenuBarPanel::getBackground() == MenuBarPanel::Background::solid)
                    callAsyncWhileAlive ([this]
                    {
                        // Not for the appearance it was just built in, e.g. set as it opened
                        if (isOpen() && juce::String::fromUTF8 ([[[root effectiveAppearance] name] UTF8String]) != builtAppearance)
                            rebuild();
                    });
            };
            [controller setView: root];

            popover = [[NSPopover alloc] init];
            // Closed by Curve rather than by macOS, which closes a transient popover whenever
            // another window takes the keys, as many plug-ins' windows do as they open
            [popover setBehavior: NSPopoverBehaviorApplicationDefined];
            [popover setAnimates: NO];
            [popover setContentViewController: controller];
            [popover setDelegate: delegate];
        }

        // The screen the panel opens on, which may not be the main one
        if (screen != nil)
            availableHeight = NSHeight ([screen visibleFrame]) - 24;

        // Light or dark, or as macOS is, as set in Preferences
        switch (MenuBarPanel::getAppearance())
        {
            case MenuBarPanel::Appearance::light:  [popover setAppearance: [NSAppearance appearanceNamed: NSAppearanceNameAqua]]; break;
            case MenuBarPanel::Appearance::dark:   [popover setAppearance: [NSAppearance appearanceNamed: NSAppearanceNameDarkAqua]]; break;
            case MenuBarPanel::Appearance::system: [popover setAppearance: nil]; break;
        }

        source.setListening (true);
        source.setMetering (getSetting (showMeterSetting, true));
        rebuild();

        // Curve has no Dock icon by default, so it's made active for the panel to take keys
        // While it's open, the Dock icon stays as it is: adding or taking it away changes Curve's
        // activation policy, which can move the focus and close the panel, e.g. as a plug-in window opens from it
        DockIconManager::setChangesDeferred (true);
        statusButtonWindow = [button window];

        setPreviousApp ([NSApp isActive] ? nil : [[NSWorkspace sharedWorkspace] frontmostApplication]);
        previousKeyWindow = [NSApp isActive] && [NSApp keyWindow] != nil ? [[NSApp keyWindow] windowNumber] : 0;
        [NSApp activateIgnoringOtherApps: YES];
        joinAllSpaces();
        [anchorWindow orderFrontRegardless];
        [popover showRelativeToRect: [[anchorWindow contentView] bounds] ofView: (NSView*) [anchorWindow contentView] preferredEdge: NSRectEdgeMinY];
        joinAllSpaces();
        [[root window] makeKeyWindow];
        [[root window] makeFirstResponder: root];
        watchForClicksOutside();
        keepKeysWhileActivating();

        startTimer (33);
    }

    /** Puts the window the panel hangs from over the menu bar icon, and returns the screen it's on.
        The panel doesn't hang from the icon itself: with several displays, each menu bar shows the
        icon, but it has one window, which macOS moves to the active display's menu bar. Opening the
        panel makes Curve active, so with Curve's windows on another display the icon's window went
        there, and took the panel with it */
    NSScreen* placeAnchor (NSStatusBarButton* button, bool fromClick)
    {
        NSRect frame = [[button window] convertRectToScreen: [button convertRect: [button bounds] toView: nil]];
        NSScreen* screen = [[button window] screen] != nil ? [[button window] screen] : [NSScreen mainScreen];

        // If the icon's window isn't on the display that was clicked, at the pointer in its menu bar
        if (fromClick)
        {
            const NSPoint mouse = [NSEvent mouseLocation];

            for (NSScreen* s in [NSScreen screens])
            {
                if (s != screen && NSMouseInRect (mouse, [s frame], NO))
                {
                    screen = s;
                    frame.origin = NSMakePoint (mouse.x - NSWidth (frame) * 0.5, NSMaxY ([s frame]) - NSHeight (frame));
                    break;
                }
            }
        }

        if (anchorWindow == nil)
        {
            anchorWindow = [[NSPanel alloc] initWithContentRect: frame
                                                      styleMask: NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                                        backing: NSBackingStoreBuffered
                                                          defer: NO];
            [anchorWindow setReleasedWhenClosed: NO];
            [anchorWindow setOpaque: NO];
            [anchorWindow setBackgroundColor: [NSColor clearColor]];
            [anchorWindow setHasShadow: NO];
            [anchorWindow setHidesOnDeactivate: NO];
            [anchorWindow setIgnoresMouseEvents: YES]; // so clicks reach the icon
            [anchorWindow setAccessibilityElement: NO];
            [anchorWindow setLevel: NSStatusWindowLevel];
            [anchorWindow setCollectionBehavior: NSWindowCollectionBehaviorCanJoinAllSpaces
                                               | NSWindowCollectionBehaviorFullScreenAuxiliary];
        }

        [anchorWindow setFrame: frame display: NO];
        return screen;
    }

    void close()
    {
        if (isOpen())
            [popover performClose: nil];
    }

    /** Closed without doing anything, from its icon or with Esc: the keys go to a window on the
        Space being shown. Left to macOS, as the panel closed it would make another of Curve's
        windows the key window, e.g. the editor, and go to its Space to show it; and handing them to
        an app whose windows are on another Space would go there. So, in turn: Curve's window that
        had them, if it's here; the app in front before, if it has a window here; Curve's frontmost
        window here; or, with none, Curve stops being the active app */
    void dismiss()
    {
        if (! isOpen())
            return;

        const auto isHere = [this] (NSWindow* w)
        {
            return w != nil && w != [root window] && [w isVisible] && [w isOnActiveSpace] && ! [w isMiniaturized]
                && [w level] == NSNormalWindowLevel && [w canBecomeKeyWindow];
        };

        stopKeepingKeys();

        // First, so macOS doesn't choose another as the panel closes
        if (NSWindow* before = previousKeyWindow != 0 ? [NSApp windowWithWindowNumber: previousKeyWindow] : nil; isHere (before))
        {
            [before makeKeyWindow];
            close();
            return;
        }

        if (previousApp != nil && ! [previousApp isTerminated]
            && ! [previousApp isEqual: [NSRunningApplication currentApplication]]
            && hasWindowOnActiveSpace ([previousApp processIdentifier]))
        {
            [NSApp yieldActivationToApplication: previousApp];
            [previousApp activateWithOptions: 0];
            [NSApp deactivate];
            close();
            return;
        }

        for (NSWindow* w in [NSApp orderedWindows])
        {
            if (isHere (w))
            {
                [w makeKeyAndOrderFront: nil];
                close();
                return;
            }
        }

        [NSApp deactivate];
        close();
    }

    // Whether the app has an ordinary window on screen, i.e. on a Space that's being shown
    static bool hasWindowOnActiveSpace (pid_t pid)
    {
        bool found = false;

        if (CFArrayRef list = CGWindowListCopyWindowInfo (kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID))
        {
            for (CFIndex i = 0; i < CFArrayGetCount (list) && ! found; ++i)
            {
                auto info = (CFDictionaryRef) CFArrayGetValueAtIndex (list, i);
                int owner = 0, layer = 0;

                if (auto n = (CFNumberRef) CFDictionaryGetValue (info, kCGWindowOwnerPID))
                    CFNumberGetValue (n, kCFNumberIntType, &owner);

                if (auto n = (CFNumberRef) CFDictionaryGetValue (info, kCGWindowLayer))
                    CFNumberGetValue (n, kCFNumberIntType, &layer);

                found = owner == pid && layer == 0;
            }

            CFRelease (list);
        }

        return found;
    }

    void setPreviousApp (NSRunningApplication* app)
    {
        [previousApp release];
        previousApp = [app retain];
    }

    // On whichever Space is showing, like the menu bar it hangs from. Otherwise, with Curve
    // assigned to a desktop in the Dock's Options, macOS puts it on that desktop, out of sight.
    // Its window is made as it's first shown, then kept, so it's set before and after showing
    void joinAllSpaces()
    {
        if (NSWindow* window = [root window])
            [window setCollectionBehavior: ([window collectionBehavior] & ~NSWindowCollectionBehaviorMoveToActiveSpace)
                                               | NSWindowCollectionBehaviorCanJoinAllSpaces
                                               | NSWindowCollectionBehaviorFullScreenAuxiliary];
    }

private:
    static constexpr CGFloat basePanelWidth = 320, margin = 12;

    // Wider by the Master column while the preset sends to the master (see MasterChain.h)
    static constexpr CGFloat masterColumnWidth = 150, columnGap = 10;
    CGFloat panelWidth = basePanelWidth;
    static constexpr CGFloat tileHeight = 30, tileGap = 1, pluginRowHeight = 30, pluginRowGap = 1, cardPadding = 3;

    // How tall the panel can be on the screen it opens on: below the menu bar, with room for its arrow
    CGFloat availableHeight = 800;

    // The lists' heights, which shrink, presets first, if the panel would be taller than that
    NSLayoutConstraint* presetsHeight = nil;
    NSLayoutConstraint* pluginsHeight = nil;
    NSLayoutConstraint* masterHeight = nil;

    // How tall a list may be before it scrolls: a share of the screen's height, and no more than a
    // few rows, so the panel stays short however many presets and plug-ins there are
    CGFloat getListHeightLimit (double share, int maxRows, CGFloat rowPitch) const
    {
        return std::max (3 * rowPitch, std::min ((CGFloat) share * availableHeight, maxRows * rowPitch));
    }

    // A list in a scroll view as tall as it is, up to maxHeight, which can be made shorter later
    NSScrollView* makeScrollingList (NSView* list, CGFloat contentHeight, CGFloat maxHeight, NSLayoutConstraint*& heightConstraint)
    {
        NSScrollView* scroll = [[[CurvePanelScrollView alloc] init] autorelease];
        [scroll setWantsLayer: YES];
        [scroll setScrollerStyle: NSScrollerStyleOverlay];
        [scroll setHasVerticalScroller: YES];
        [scroll setDrawsBackground: NO];
        [scroll setAutohidesScrollers: YES];

        CurvePanelView* document = [[[CurvePanelView alloc] init] autorelease]; // flipped, so the list starts at the top
        [document setTranslatesAutoresizingMaskIntoConstraints: NO];
        [list setTranslatesAutoresizingMaskIntoConstraints: NO];
        [document addSubview: list];
        [scroll setDocumentView: document];

        NSClipView* clip = [scroll contentView];
        heightConstraint = [[scroll heightAnchor] constraintEqualToConstant: std::min (contentHeight, maxHeight)];
        [NSLayoutConstraint activateConstraints: @[
            [[list leadingAnchor] constraintEqualToAnchor: [document leadingAnchor]],
            [[list trailingAnchor] constraintEqualToAnchor: [document trailingAnchor]],
            [[list topAnchor] constraintEqualToAnchor: [document topAnchor]],
            [[list bottomAnchor] constraintEqualToAnchor: [document bottomAnchor]],
            [[document leadingAnchor] constraintEqualToAnchor: [clip leadingAnchor]],
            [[document trailingAnchor] constraintEqualToAnchor: [clip trailingAnchor]],
            [[document topAnchor] constraintEqualToAnchor: [clip topAnchor]],
            heightConstraint
        ]];

        return scroll;
    }

    // Rows on a rounded card, with hairlines between them from where their text starts
    static CurvePanelCard* makeCard (NSArray<NSView*>* rows, CGFloat dividerInset, CGFloat padding = cardPadding, bool plain = false)
    {
        CurvePanelCard* card = [[[CurvePanelCard alloc] init] autorelease];
        card->plain = plain;

        // Its rows' highlights, e.g. the current preset's, go to its edges, rounded by its corners
        [card setWantsLayer: YES];
        [[card layer] setCornerRadius: 9];
        [[card layer] setMasksToBounds: YES];
        [card setTranslatesAutoresizingMaskIntoConstraints: NO];

        NSStackView* stack = [[[NSStackView alloc] init] autorelease];
        [stack setOrientation: NSUserInterfaceLayoutOrientationVertical];
        [stack setAlignment: NSLayoutAttributeLeading];
        [stack setSpacing: 0];
        [stack setEdgeInsets: NSEdgeInsetsMake (padding, 0, padding, 0)];
        [stack setTranslatesAutoresizingMaskIntoConstraints: NO];
        [card addSubview: stack];

        [NSLayoutConstraint activateConstraints: @[
            [[stack leadingAnchor] constraintEqualToAnchor: [card leadingAnchor]],
            [[stack trailingAnchor] constraintEqualToAnchor: [card trailingAnchor]],
            [[stack topAnchor] constraintEqualToAnchor: [card topAnchor]],
            [[stack bottomAnchor] constraintEqualToAnchor: [card bottomAnchor]]
        ]];

        for (NSUInteger i = 0; i < [rows count]; ++i)
        {
            // Not between a Meter or Tuner and its reading, which belongs to its row
            if (i > 0 && ! [[rows objectAtIndex: i] isKindOfClass: [CurvePanelMeterDetail class]]
                      && ! [[rows objectAtIndex: i] isKindOfClass: [CurvePanelTunerDetail class]])
            {
                CurvePanelRowDivider* divider = [[[CurvePanelRowDivider alloc] init] autorelease];
                divider->inset = dividerInset;
                [stack addArrangedSubview: divider];
                [[[divider widthAnchor] constraintEqualToAnchor: [stack widthAnchor]] setActive: YES];
                [[[divider heightAnchor] constraintEqualToConstant: 1] setActive: YES];
            }

            NSView* row = [rows objectAtIndex: i];
            [stack addArrangedSubview: row];
            [[[row widthAnchor] constraintEqualToAnchor: [stack widthAnchor]] setActive: YES];
        }

        return card;
    }

    MenuBarPanelState::Source& source;
    Callbacks callbacks;

    NSPopover* popover = nil;
    NSPanel* anchorWindow = nil;   // Invisible, over the menu bar icon: what the popover hangs from (see placeAnchor())
    NSViewController* controller = nil;
    CurvePanelView* root = nil; // Owned by the controller
    CurvePanelPopoverDelegate* delegate = nil;
    NSMutableArray* actions = nil;

    CurvePanelMeter* meter = nil;  // Owned by the view hierarchy, while the panel shows it
    int ticksSinceVolume = 0;
    bool metersDueNext = true;
    static_assert (MeterBallistics::refreshHz * 2 * 33 > 980 && MeterBallistics::refreshHz * 2 * 33 < 1020, "meters take every other 33 ms tick");
    std::function<void()> scrollAfterLayout;
    int volumeKind = 0; // What the slider shown sets
    NSSlider* volumeSlider = nil;
    NSTextField* volumeLabel = nil;
    NSButton* muteButton = nil;
    NSTextField* tempoField = nil;
    CurvePanelToggle* playButton = nil;
    CurvePanelToggle* signatureButton = nil;
    CurvePanelToggle* outputSwitches[3] { nil, nil, nil };     // Mono, Dim and Mute
    // Meter plug-ins' levels: a bar in the row, and the rest under it if it's opened up
    struct PluginMeter { juce::uint32 id; CurvePanelMeter* bar; CurvePanelMeterDetail* detail; };
    std::vector<PluginMeter> pluginMeters;
    std::set<juce::uint32> expandedMeters; // Opened up, until Curve quits: meters and tuners
    struct PluginTuner { juce::uint32 id; CurvePanelTunerReadout* readout; CurvePanelTunerDetail* detail; NSButton* footswitch; };
    std::vector<PluginTuner> pluginTuners;

    juce::Array<juce::File> presetFiles; // In the order of their keys

    // For callbacks that may run after this has gone
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    void callAsyncWhileAlive (std::function<void()> function)
    {
        juce::MessageManager::callAsync ([weak = std::weak_ptr<bool> (alive), f = std::move (function)]
        {
            if (auto isAlive = weak.lock(); isAlive != nullptr && *isAlive)
                f();
        });
    }
    juce::uint32 lastCloseTime = 0;
    NSWindow* statusButtonWindow = nil;        // The menu bar icon's, while the panel's open
    juce::String builtAppearance;              // The appearance the panel was last built in
    NSRunningApplication* previousApp = nil;   // In front before the panel opened, if another app
    NSInteger previousKeyWindow = 0;           // Curve's window with the keys then, if it was in front

    // Closes the panel on a click anywhere outside it: in another app, or in another of Curve's
    // windows (including a plug-in's, once it's been opened), and when Curve stops being active
    void watchForClicksOutside()
    {
        stopWatching();

        const auto mask = NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown | NSEventMaskOtherMouseDown;

        globalMonitor = [[NSEvent addGlobalMonitorForEventsMatchingMask: mask handler: ^(NSEvent*)
        {
            // A click on the panel itself, said to be another app's, e.g. just after Curve's Dock icon
            // has gone, as macOS catches up with that: not outside it, so it stays open
            if (NSPointInRect ([NSEvent mouseLocation], [[root window] frame]))
                return;

            close();
        }] retain];

        localMonitor = [[NSEvent addLocalMonitorForEventsMatchingMask: mask handler: ^NSEvent* (NSEvent* e)
        {
            stopKeepingKeys(); // A click can open a window that should have them

            // Within the panel, and its own menus, which are windows of their own. Not its icon,
            // whose click closes it as Esc does (see toggle()), with the keys handed back
            if ([e window] != [root window] && [e window] != statusButtonWindow
                && ! [[e window] isKindOfClass: NSClassFromString (@"NSMenuWindowManagerWindow")]
                && [[e window] level] < NSPopUpMenuWindowLevel)
                close();

            return e;
        }] retain];

        resignObserver = [[[NSNotificationCenter defaultCenter] addObserverForName: NSApplicationDidResignActiveNotification
                                                                            object: nil
                                                                             queue: nil // posted on the main thread, so run there and then
                                                                        usingBlock: ^(NSNotification*) { close(); }] retain];
    }

    /** Keeps the keys in the panel while Curve is being made active. That finishes after the panel has
        opened, and macOS then gives the keys to the window of Curve's that last had them, e.g. the
        editor on another display, so Esc and the preset keys did nothing. Only for a moment, and
        until a click or a key, as a window opened from the panel should have them */
    void keepKeysWhileActivating()
    {
        stopKeepingKeys();
        keepKeysUntil = juce::Time::getMillisecondCounter() + 1000;

        keyObserver = [[[NSNotificationCenter defaultCenter] addObserverForName: NSWindowDidBecomeKeyNotification
                                                                         object: nil
                                                                          queue: nil
                                                                     usingBlock: ^(NSNotification* note)
        {
            NSWindow* window = [note object];

            // Not from an alert, or one of the panel's own menus
            if (window == [root window] || [window level] != NSNormalWindowLevel || [NSApp modalWindow] != nil)
                return;

            // Once macOS has finished with the change
            callAsyncWhileAlive ([this]
            {
                if (keyObserver == nil || ! isOpen() || [NSApp modalWindow] != nil)
                    return;

                if (juce::Time::getMillisecondCounter() > keepKeysUntil)
                    stopKeepingKeys();
                else
                    [[root window] makeKeyWindow];
            });
        }] retain];
    }

    void stopKeepingKeys()
    {
        if (keyObserver != nil)
        {
            [[NSNotificationCenter defaultCenter] removeObserver: keyObserver];
            [keyObserver release];
            keyObserver = nil;
        }
    }

    void stopWatching()
    {
        stopKeepingKeys();

        if (globalMonitor != nil)  { [NSEvent removeMonitor: globalMonitor]; [globalMonitor release]; globalMonitor = nil; }
        if (localMonitor != nil)   { [NSEvent removeMonitor: localMonitor];  [localMonitor release];  localMonitor = nil; }

        if (resignObserver != nil)
        {
            [[NSNotificationCenter defaultCenter] removeObserver: resignObserver];
            [resignObserver release];
            resignObserver = nil;
        }
    }

    id globalMonitor = nil, localMonitor = nil, resignObserver = nil, keyObserver = nil;
    juce::uint32 keepKeysUntil = 0;

    void closed()
    {
        stopWatching();
        stopTimer();
        source.setListening (false);
        source.setMetering (false);
        source.setPluginMetering (false);
        meter = nil;
        lastCloseTime = juce::Time::getMillisecondCounter();
        statusButtonWindow = nil;
        [anchorWindow orderOut: nil];

        // Once it's closed: adding or taking away the Dock icon meanwhile would close it
        callAsyncWhileAlive ([] { DockIconManager::setChangesDeferred (false); });
    }

    void timerCallback() override
    {
        // Tuners follow every tick, meters at the rate they all share
        const bool metersDue = std::exchange (metersDueNext, ! metersDueNext);

        if (meter != nil && metersDue)
        {
            float left = 0.0f, right = 0.0f;
            source.readOutputPeaks (left, right);
            [meter showPeaks: left right: right];
        }

        for (auto& m : pluginMeters)
        {
            if (! metersDue)
                break;

            const auto reading = source.readMeter (m.id);
            if (m.bar != nil)
                [m.bar showPeaks: reading.peak[0] right: reading.peak[1]];

            if (m.detail != nil)
                [m.detail show: reading];
        }

        for (auto& t : pluginTuners)
        {
            const auto reading = source.readTuner (t.id);
            if (t.readout != nil)
                [t.readout show: reading];

            if (t.detail != nil)
                [t.detail show: reading];

            // Its footswitch, which its window or MIDI may press meanwhile
            if (reading.isValid && t.footswitch != nil)
            {
                const auto state = reading.isMuted ? NSControlStateValueOff : NSControlStateValueOn;
                if ([t.footswitch state] != state)
                {
                    [t.footswitch setState: state];
                    [t.footswitch setToolTip: tunerFootswitchTip (reading.isMuted)];
                }
            }
        }

        // The volume can change from the volume keys while the panel is open, and the tempo,
        // transport and output switches from MIDI, shortcuts or the editor
        if ((volumeSlider != nil || tempoField != nil || outputSwitches[0] != nil) && ++ticksSinceVolume >= 8)
        {
            ticksSinceVolume = 0;
            const auto state = source.getLiveState();

            if (volumeSlider != nil && [[NSApp currentEvent] type] != NSEventTypeLeftMouseDragged)
                updateVolume (state);

            updateTempo (state);
            updateOutputSwitches (state);
        }
    }

    void updateOutputSwitches (const MenuBarPanelState::State& state)
    {
        const bool on[3] { state.isMono, state.isDimmed, state.isMuted };

        for (int i = 0; i < 3; ++i)
        {
            if (auto* toggle = outputSwitches[i]; toggle != nil && (bool) toggle->isOn != on[i])
            {
                toggle->isOn = on[i];
                [toggle setNeedsDisplay: YES];
            }
        }
    }

    //==============================================================================
    // Each acts only while the panel is alive: a menu or button can outlive it, e.g. a menu still
    // open as Curve quits, and the functions refer to it
    CurvePanelAction* makeAction (std::function<void (id)> function)
    {
        auto* action = [[[CurvePanelAction alloc] init] autorelease];
        action->function = [weak = std::weak_ptr<bool> (alive), f = std::move (function)] (id sender)
        {
            if (auto isAlive = weak.lock(); isAlive != nullptr && *isAlive)
                f (sender);
        };
        [actions addObject: action];
        return action;
    }

    static NSTextField* makeLabel (NSString* text, CGFloat size, NSFontWeight weight, NSColor* colour)
    {
        NSTextField* label = [NSTextField labelWithString: text];
        [label setFont: [NSFont systemFontOfSize: size weight: weight]];
        [label setTextColor: colour];
        [label setLineBreakMode: NSLineBreakByTruncatingTail];
        [label setContentCompressionResistancePriority: NSLayoutPriorityDefaultLow forOrientation: NSLayoutConstraintOrientationHorizontal];
        return label;
    }

    NSButton* makeSymbolButton (NSString* symbol, NSString* description, std::function<void (id)> f)
    {
        NSImage* image = [NSImage imageWithSystemSymbolName: symbol accessibilityDescription: description];
        auto* action = makeAction (std::move (f));
        NSButton* button = [CurvePanelButton buttonWithImage: image target: action action: @selector (perform:)];
        [button setBordered: NO];
        [button setToolTip: description];
        [button setContentTintColor: listGrey (0.6)];
        return button;
    }

    // A small button drawn as the panel's toggles are, so the panel's buttons are all alike on its
    // glass, which the system's rounded buttons aren't in light mode. With a symbol and no title, it's
    // just the symbol, e.g. play
    static CurvePanelToggle* makeButton (NSString* title, NSString* symbol, NSString* tip, std::function<void()> f)
    {
        CurvePanelToggle* button = [[[CurvePanelToggle alloc] init] autorelease];
        button->title = [title retain];
        button->symbol = [symbol retain];
        button->onColour = [[NSColor controlAccentColor] retain];
        button->compact = YES;
        button->momentary = YES;
        button->onChange = [action = std::move (f)] (bool) { action(); };
        [button setToolTip: tip];

        if ([title length] == 0)
            [[[button widthAnchor] constraintEqualToConstant: 26] setActive: YES];

        return button;
    }

    static NSView* makeSeparator()
    {
        NSBox* line = [[[NSBox alloc] init] autorelease];
        [line setBoxType: NSBoxSeparator];
        return line;
    }

    static NSTextField* makeSectionHeader (NSString* text)
    {
        return makeLabel ([text uppercaseString], 10, NSFontWeightSemibold, [NSColor secondaryLabelColor]);
    }

    static NSStackView* makeRow (NSArray<NSView*>* views)
    {
        NSStackView* row = [NSStackView stackViewWithViews: views];
        [row setOrientation: NSUserInterfaceLayoutOrientationHorizontal];
        [row setAlignment: NSLayoutAttributeCenterY];
        [row setSpacing: 8];
        return row;
    }

    static NSView* makeSpacer()
    {
        NSView* spacer = [[[NSView alloc] init] autorelease];
        [spacer setContentHuggingPriority: 1 forOrientation: NSLayoutConstraintOrientationHorizontal];
        return spacer;
    }

    //==============================================================================
    void rebuild()
    {
        if (root == nil)
            return;

        const auto state = source.getState();
        panelWidth = state.showsMaster ? basePanelWidth + masterColumnWidth + columnGap : basePanelWidth;
        builtAppearance = juce::String::fromUTF8 ([[[root effectiveAppearance] name] UTF8String]);

        for (NSView* v in [[[root subviews] copy] autorelease])
            [v removeFromSuperview];

        [actions removeAllObjects];
        presetsHeight = nil;
        pluginsHeight = nil;
        masterHeight = nil;
        meter = nil;
        volumeSlider = nil;
        tempoField = nil;
        playButton = nil;
        signatureButton = nil;
        std::fill (std::begin (outputSwitches), std::end (outputSwitches), nil);
        pluginMeters.clear();
        pluginTuners.clear();
        volumeLabel = nil;
        muteButton = nil;

        NSStackView* stack = [[[NSStackView alloc] init] autorelease];
        [stack setOrientation: NSUserInterfaceLayoutOrientationVertical];
        [stack setAlignment: NSLayoutAttributeLeading];
        [stack setSpacing: 10];
        [stack setEdgeInsets: NSEdgeInsetsMake (margin, margin, margin, margin)];
        [stack setTranslatesAutoresizingMaskIntoConstraints: NO];
        [root addSubview: stack];

        [NSLayoutConstraint activateConstraints: @[
            [[stack leadingAnchor] constraintEqualToAnchor: [root leadingAnchor]],
            [[stack trailingAnchor] constraintEqualToAnchor: [root trailingAnchor]],
            [[stack topAnchor] constraintEqualToAnchor: [root topAnchor]],
            [[stack widthAnchor] constraintEqualToConstant: panelWidth]
        ]];

        const auto addFullWidth = [stack] (NSView* view)
        {
            [stack addArrangedSubview: view];
            [[[view widthAnchor] constraintEqualToAnchor: [stack widthAnchor] constant: -2 * margin] setActive: YES];
        };

        addFullWidth (makeHeader (state));

        if (state.audioProblem.isNotEmpty())
            addFullWidth (makeAudioProblem (state));

        addFullWidth (makeSeparator());

        // The master's presets in a column of their own, beside the presets, only while the preset
        // sends to the master
        if (state.showsMaster)
        {
            const auto makeColumn = [] (CGFloat width)
            {
                NSStackView* column = [[[NSStackView alloc] init] autorelease];
                [column setOrientation: NSUserInterfaceLayoutOrientationVertical];
                [column setAlignment: NSLayoutAttributeLeading];
                [column setSpacing: 10];
                [[[column widthAnchor] constraintEqualToConstant: width] setActive: YES];
                return column;
            };

            const CGFloat presetsWidth = panelWidth - 2 * margin - masterColumnWidth - columnGap;
            NSStackView* presetsColumn = makeColumn (presetsWidth);
            NSStackView* masterColumn = makeColumn (masterColumnWidth);

            const auto adderFor = [] (NSStackView* column, CGFloat width)
            {
                return [column, width] (NSView* view)
                {
                    [column addArrangedSubview: view];
                    [[[view widthAnchor] constraintEqualToConstant: width] setActive: YES];
                };
            };

            addPresets (state, adderFor (presetsColumn, presetsWidth));
            addMasterPresets (state, adderFor (masterColumn, masterColumnWidth));

            NSStackView* columns = [NSStackView stackViewWithViews: @[ presetsColumn, masterColumn ]];
            [columns setOrientation: NSUserInterfaceLayoutOrientationHorizontal];
            [columns setAlignment: NSLayoutAttributeTop];
            [columns setSpacing: columnGap];
            addFullWidth (columns);
        }
        else
        {
            addPresets (state, addFullWidth);
        }

        // The preset's tools, with no audio, each a button for its window
        if (getSetting (showToolsSetting, false) && ! state.tools.empty())
        {
            addFullWidth (makeSeparator());
            addFullWidth (makeTools (state));
        }

        if (getSetting (showPluginsSetting, true) && ! state.plugins.empty())
        {
            addFullWidth (makeSeparator());
            addPlugins (state, addFullWidth);
        }

        // Also while the interface is released while idle: starting the transport takes it back
        if (getSetting (showTempoSetting, false) && (state.deviceName.isNotEmpty() || state.releasedDeviceName.isNotEmpty()))
        {
            addFullWidth (makeSeparator());
            addFullWidth (makeTempo (state));
        }

        addOutput (state, addFullWidth);

        addFullWidth (makeSeparator());
        addFullWidth (makeFooter (state));

        // Frosted, as macOS's menus and the menu bar's own panels are; the popover's own clearer glass;
        // or solid, as set in Preferences
        const auto background = MenuBarPanel::getBackground();
        [root setWantsLayer: YES];
        [[root layer] setBackgroundColor: nil];

        // In the panel's own appearance, which may not be the system's: a layer's colour is fixed when
        // it's set, so the window colour is resolved for that appearance here
        if (background == MenuBarPanel::Background::solid)
        {
            NSAppearance* appearance = [popover appearance] != nil ? [popover appearance] : [NSApp effectiveAppearance];
            CALayer* layer = [root layer];
            [appearance performAsCurrentDrawingAppearance: ^{ [layer setBackgroundColor: [[NSColor windowBackgroundColor] CGColor]]; }];
        }

        if (background == MenuBarPanel::Background::frosted)
        {
            NSVisualEffectView* frost = [[[NSVisualEffectView alloc] initWithFrame: [root bounds]] autorelease];
            [frost setMaterial: NSVisualEffectMaterialMenu];
            [frost setBlendingMode: NSVisualEffectBlendingModeBehindWindow];
            [frost setState: NSVisualEffectStateActive];
            [frost setAutoresizingMask: NSViewWidthSizable | NSViewHeightSizable];
            [root addSubview: frost positioned: NSWindowBelow relativeTo: nil];
        }

        // Meter and Tuner plug-ins measure for the panel only while it shows them, without the output meter,
        // which may not be shown
        source.setPluginMetering (! pluginMeters.empty() || ! pluginTuners.empty());

        [root layoutSubtreeIfNeeded];

        // Taller than the screen allows: the lists made shorter, presets first, down to a few rows each.
        // The master's presets are beside the presets, so either may be what makes that row tall:
        // measured again after each
        if (auto excess = [stack fittingSize].height - availableHeight; excess > 0)
        {
            struct List { NSLayoutConstraint* height; CGFloat minHeight; };

            for (const auto& list : { List { presetsHeight, 3 * (tileHeight + tileGap) - tileGap },
                                      List { masterHeight, 3 * (tileHeight + tileGap) - tileGap },
                                      List { pluginsHeight, 3 * (pluginRowHeight + pluginRowGap) - pluginRowGap } })
            {
                if (list.height == nil || excess <= 0)
                    continue;

                const CGFloat by = std::min (excess, [list.height constant] - list.minHeight);

                if (by > 0)
                {
                    [list.height setConstant: [list.height constant] - by];
                    [root layoutSubtreeIfNeeded];
                    excess = [stack fittingSize].height - availableHeight;
                }
            }

            [root layoutSubtreeIfNeeded];
        }

        if (auto scroll = std::exchange (scrollAfterLayout, nullptr))
            scroll();

        const NSSize size = NSMakeSize (panelWidth, [stack fittingSize].height);
        [root setFrameSize: size];
        [popover setContentSize: size];
    }

    // Which interface the audio goes to, which matters more day to day than its buffer size
    NSView* makeHeader (const MenuBarPanelState::State& state)
    {
        NSTextField* title = makeLabel (@"Curve", 13, NSFontWeightBold, [NSColor labelColor]);

        juce::String device, tooltip;

        if (state.deviceName.isEmpty() && state.releasedDeviceName.isNotEmpty())
        {
            device = state.releasedDeviceName + " " + juce::String::fromUTF8 ("\xc2\xb7") + " Idle";
            tooltip = "Curve takes the interface back when sound starts";
        }
        else if (state.deviceName.isEmpty())
        {
            device = "No audio interface";
            tooltip = "Choose an audio interface in Audio Settings";
        }
        else
        {
            // 48 kHz, but 44.1 kHz
            const auto hz = juce::roundToInt (state.sampleRate);
            const auto rate = juce::String (state.sampleRate / 1000.0, hz % 1000 == 0 ? 0 : 1) + " kHz";
            device = state.deviceName + " " + juce::String::fromUTF8 ("\xc2\xb7") + " " + rate;
            tooltip = state.deviceName + ", " + rate + ", " + juce::String (state.bufferSize) + " samples";

            if (state.latencySamples > 0 && state.sampleRate > 0.0)
                tooltip << ", plug-in latency " << juce::String (1000.0 * state.latencySamples / state.sampleRate, 1) << " ms";
        }

        NSTextField* deviceLabel = makeLabel (toNS (device), 11, NSFontWeightRegular, [NSColor secondaryLabelColor]);
        [deviceLabel setToolTip: toNS (tooltip)];

        // A long interface name is cut short, never the app's name beside it
        [title setContentCompressionResistancePriority: NSLayoutPriorityRequired forOrientation: NSLayoutConstraintOrientationHorizontal];

        NSButton* gear = makeSymbolButton (@"gearshape", @"Settings", [this] (id sender) { showSettingsMenu ((NSView*) sender); });

        return makeRow (@[ title, deviceLabel, makeSpacer(), gear ]);
    }

    // What keeps Curve from hearing what it should, below the interface it's about, with what fixes it
    NSView* makeAudioProblem (const MenuBarPanelState::State& state)
    {
        NSImage* image = [NSImage imageWithSystemSymbolName: @"exclamationmark.triangle.fill" accessibilityDescription: @"Warning"];
        NSImageView* icon = [NSImageView imageViewWithImage: image];
        [icon setContentTintColor: [NSColor systemOrangeColor]];
        [icon setContentHuggingPriority: NSLayoutPriorityRequired forOrientation: NSLayoutConstraintOrientationHorizontal];

        NSTextField* text = [NSTextField wrappingLabelWithString: toNS (state.audioProblem)];
        [text setFont: [NSFont systemFontOfSize: 11]];
        [text setTextColor: [NSColor labelColor]];
        [text setPreferredMaxLayoutWidth: basePanelWidth - 2 * margin - 28];
        [text setToolTip: toNS (state.audioProblemDetail)];

        NSStackView* line = makeRow (@[ icon, text ]);
        [line setAlignment: NSLayoutAttributeTop];

        if (state.audioProblemFix.isEmpty())
            return line;

        auto* fix = makeButton (toNS (state.audioProblemFix), nil, toNS (state.audioProblemDetail), [this]
        {
            close();
            juce::MessageManager::callAsync (callbacks.fixAudioProblem); // after the panel has closed
        });

        NSStackView* column = [NSStackView stackViewWithViews: @[ line, makeRow (@[ makeSpacer(), fix ]) ]];
        [column setOrientation: NSUserInterfaceLayoutOrientationVertical];
        [column setAlignment: NSLayoutAttributeLeading];
        [column setSpacing: 4];

        for (NSView* row in [column arrangedSubviews])
            [[[row widthAnchor] constraintEqualToAnchor: [column widthAnchor]] setActive: YES];

        return column;
    }

    void showSettingsMenu (NSView* anchor)
    {
        NSMenu* menu = [[[NSMenu alloc] init] autorelease];

        const auto add = [this, menu] (NSString* title, std::function<void()> f)
        {
            auto* action = makeAction ([this, f] (id)
            {
                close();
                juce::MessageManager::callAsync (f); // After the menu and panel have closed. Only app-wide callbacks
            });

            NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle: title action: @selector (perform:) keyEquivalent: @""] autorelease];
            [item setTarget: action];
            [item setRepresentedObject: action]; // An item doesn't keep its target, and the panel can rebuild while its menu is open
            [menu addItem: item];
        };

        add (@"Audio Settings...", callbacks.showAudioSettings);
        add (@"Plug-in Manager", callbacks.showPluginManager);
        add (@"Preferences...", callbacks.showPreferences);
        [menu addItem: [NSMenuItem separatorItem]];

        const auto panelState = source.getState();

        // Quick to reach on stage: putting the windows back as the preset has them, and locking them
        // so they can't be knocked out of place. Saving and arranging them is set-up, in the editor
        if (panelState.hasWindowLayout)
        {
            auto* restore = makeAction ([this] (id) { source.restoreWindowLayout(); });
            NSMenuItem* restoreItem = [[[NSMenuItem alloc] initWithTitle: @"Restore Window Layout" action: @selector (perform:) keyEquivalent: @""] autorelease];
            [restoreItem setTarget: restore];
            [restoreItem setRepresentedObject: restore];
            [menu addItem: restoreItem];
        }

        const bool locked = panelState.arePluginWindowPositionsLocked;
        auto* lock = makeAction ([this, locked] (id) { source.setPluginWindowPositionsLocked (! locked); });
        NSMenuItem* lockItem = [[[NSMenuItem alloc] initWithTitle: @"Lock Plug-in Windows for This Preset" action: @selector (perform:) keyEquivalent: @""] autorelease];
        [lockItem setTarget: lock];
        [lockItem setRepresentedObject: lock];
        [lockItem setState: locked ? NSControlStateValueOn : NSControlStateValueOff];
        [menu addItem: lockItem];
        [menu addItem: [NSMenuItem separatorItem]];
        add (@"Curve Help", callbacks.showHelp);
        add (@"About Curve", callbacks.showAbout);
        [menu addItem: [NSMenuItem separatorItem]];
        add (@"Quit Curve", callbacks.quit);

        [menu popUpMenuPositioningItem: nil atLocation: NSMakePoint (0, [anchor bounds].size.height + 4) inView: anchor];
    }

    // The master's presets: choosing one loads it into the master
    template <typename AddFn>
    void addMasterPresets (const MenuBarPanelState::State& state, AddFn&& add)
    {
        NSTextField* header = makeSectionHeader (@"Master");

        // Unsaved changes, in orange, as the presets' are
        if (state.isMasterModified)
        {
            NSMutableAttributedString* text = [[[header attributedStringValue] mutableCopy] autorelease];
            NSMutableDictionary* attributes = [[[text attributesAtIndex: 0 effectiveRange: nullptr] mutableCopy] autorelease];
            attributes[NSForegroundColorAttributeName] = [NSColor systemOrangeColor];
            [text appendAttributedString: [[[NSAttributedString alloc] initWithString: @"  \u2022" attributes: attributes] autorelease]];
            [header setAttributedStringValue: text];
            [header setToolTip: @"The master preset has unsaved changes"];
        }

        add (header);

        if (state.masterPresets.isEmpty())
        {
            NSTextField* none = makeLabel (@"None saved yet. Double-click the Master node in the editor to make one.", 12, NSFontWeightRegular, [NSColor secondaryLabelColor]);
            [none setLineBreakMode: NSLineBreakByWordWrapping];
            [none setMaximumNumberOfLines: 3];
            add (none);
            return;
        }

        NSStackView* list = [[[NSStackView alloc] init] autorelease];
        [list setOrientation: NSUserInterfaceLayoutOrientationVertical];
        [list setSpacing: 5];
        [list setAlignment: NSLayoutAttributeLeading];

        for (const auto& preset : state.masterPresets)
        {
            CurvePresetTile* tile = [[[CurvePresetTile alloc] init] autorelease];
            tile->name = [toNS (preset.name) retain];
            tile->isCurrent = preset.isCurrent;
            // After the click, as a preset's are: loading plug-ins may run the event loop
            tile->onClick = [this, file = preset.file] { callAsyncWhileAlive ([this, file] { source.loadMasterPreset (file); }); };
            [tile setToolTip: toNS (preset.name)];
            [[[tile heightAnchor] constraintEqualToConstant: tileHeight] setActive: YES];

            CurvePanelCard* card = makeCard (@[ tile ], 30, 0);
            [list addArrangedSubview: card];
            [[[card widthAnchor] constraintEqualToAnchor: [list widthAnchor]] setActive: YES];
        }

        const CGFloat contentHeight = [list fittingSize].height;
        const CGFloat maxHeight = getListHeightLimit (0.4, 10, tileHeight + tileGap) + 2 * cardPadding;
        add (makeScrollingList (list, contentHeight, maxHeight, masterHeight));
    }

    template <typename AddFn>
    void addPresets (const MenuBarPanelState::State& state, AddFn&& addFullWidth)
    {
        presetFiles.clear();

        NSTextField* header = makeSectionHeader (@"Presets");

        // Unsaved changes, in orange, so they're noticed
        if (state.isPresetModified)
        {
            NSMutableAttributedString* text = [[[header attributedStringValue] mutableCopy] autorelease];
            NSMutableDictionary* attributes = [[[text attributesAtIndex: 0 effectiveRange: nullptr] mutableCopy] autorelease];
            attributes[NSForegroundColorAttributeName] = [NSColor systemOrangeColor];
            [text appendAttributedString: [[[NSAttributedString alloc] initWithString: @"  \u2022 MODIFIED" attributes: attributes] autorelease]];
            [header setAttributedStringValue: text];
            [header setToolTip: @"The current preset has unsaved changes"];
        }

        CurvePanelToggle* saveButton = makeButton (@"Save...", nil, @"Save as a preset",
                                                   [this] { close(); callAsyncWhileAlive ([this] { source.saveAsPreset(); }); });

        addFullWidth (makeRow (@[ header, makeSpacer(), saveButton ]));

        if (state.presets.isEmpty())
        {
            addFullWidth (makeLabel (@"No presets yet. Save one to switch to it here.", 12, NSFontWeightRegular, [NSColor secondaryLabelColor]));
            return;
        }

        // What each key selects, whatever order the presets are shown in (see PresetSlots)
        presetFiles.insertMultiple (0, juce::File(), 30);
        std::map<int, juce::String> keyUsers;

        for (const auto& preset : state.presets)
            if (juce::isPositiveAndBelow (preset.keySlot, 30))
            {
                presetFiles.set (preset.keySlot, preset.file);
                keyUsers[preset.keySlot] = preset.name;
            }

        // Shown in that order, but with each scene group's scenes together, where its first scene would
        // be. A name too long for its row is cut short, and shown in full as its tooltip
        std::vector<std::string> groups;

        for (const auto& preset : state.presets)
            groups.push_back (preset.group.toStdString());

        const auto order = PresetSlotsCore::groupedOrder (groups);

        NSStackView* list = [[[NSStackView alloc] init] autorelease];
        [list setOrientation: NSUserInterfaceLayoutOrientationVertical];
        [list setSpacing: 5];
        [list setAlignment: NSLayoutAttributeLeading];

        CurvePresetTile* currentTile = nil;

        // Each preset on a card of its own, evenly spaced, a scene group's included: shown by its
        // colour, as a group has no name of its own (see CurvePanelCard)
        for (size_t k = 0; k < order.size(); ++k)
        {
            const auto& preset = state.presets.getReference ((int) order[k]);

            CurvePresetTile* tile = [[[CurvePresetTile alloc] init] autorelease];
            tile->name = [toNS (preset.name) retain];
            tile->shortcut = preset.shortcut.isNotEmpty() ? [toNS (preset.shortcut) retain] : nil;
            tile->isCurrent = preset.isCurrent;
            // After the click, rather than in it: a preset loads plug-ins, which may run the event loop
            tile->onClick = [this, file = preset.file] { callAsyncWhileAlive ([this, file] { source.loadPreset (file); }); };
            tile->makeMenu = [this, preset, keyUsers] { return makeKeyMenu (preset, keyUsers); };
            [tile setToolTip: toNS (preset.name)];
            [[[tile heightAnchor] constraintEqualToConstant: tileHeight] setActive: YES];

            if (preset.isCurrent)
                currentTile = tile;

            // No padding, so the current preset's highlight reaches the card's edges
            CurvePanelCard* card = makeCard (@[ tile ], 30, 0);

            if (preset.group.isNotEmpty() && preset.groupColour.has_value())
                card->groupColour = [toNS (*preset.groupColour) retain];

            [list addArrangedSubview: card];
            [[[card widthAnchor] constraintEqualToAnchor: [list widthAnchor]] setActive: YES];
        }

        // Scrolls past about ten rows, or fewer on a short screen, or if the panel would be taller
        // than the screen (see rebuild())
        const CGFloat contentHeight = [list fittingSize].height;
        const CGFloat maxHeight = getListHeightLimit (0.4, 10, tileHeight + tileGap) + 2 * cardPadding;

        NSScrollView* scroll = makeScrollingList (list, contentHeight, maxHeight, presetsHeight);
        addFullWidth (scroll);

        // The current preset in view, once the panel's been laid out
        if (currentTile != nil)
            scrollAfterLayout = [scroll, currentTile]
            {
                const auto visible = NSHeight ([scroll frame]);
                const auto row = [[scroll documentView] convertRect: [currentTile bounds] fromView: currentTile];

                if (NSMaxY (row) > visible)
                    [[scroll documentView] scrollPoint: NSMakePoint (0, std::max ((CGFloat) 0, NSMinY (row) - (visible - NSHeight (row)) / 2))];
            };
    }

    template <typename AddFn>
    void addPlugins (const MenuBarPanelState::State& state, AddFn&& addFullWidth)
    {
        // Every effect off and back on, to hear the difference they make
        NSMutableArray<NSView*>* header = [NSMutableArray arrayWithObjects: makeSectionHeader (@"Plug-ins"), makeSpacer(), nil];

        std::vector<juce::uint32> bypassable;

        // The preset's: Bypass Effects is the preset's, and the master's plug-ins keep going
        for (const auto& p : state.plugins)
            if (p.canBypass && ! p.isInMaster)
                bypassable.push_back (p.id);

        if (! bypassable.empty())
        {
            using S = MenuBarPanelState::OutputSwitch;

            // On while comparing, or while every one is bypassed or muted however that happened
            const bool allOff = std::all_of (state.plugins.begin(), state.plugins.end(),
                                             [] (const auto& p) { return p.isInMaster || ! p.canBypass || p.isBypassed || p.isMuted; });
            const bool on = state.isBypassingAll || allOff;

            CurvePanelToggle* bypassAll = [[[CurvePanelToggle alloc] init] autorelease];
            bypassAll->compact = YES;
            // Effects only, so it says so: instruments, players, loopers and meters keep going
            bypassAll->title = [(state.isBypassingAll ? @"Turn Effects On" : allOff ? @"Turn All On" : @"Bypass Effects") retain];
            bypassAll->onColour = [[NSColor systemOrangeColor] retain];
            bypassAll->isOn = on;
            bypassAll->onChange = [this, comparing = state.isBypassingAll, allOff, bypassable] (bool)
            {
                if (comparing)
                    source.setOutputSwitch (S::bypassAll, false);   // back as they were
                else if (allOff)
                    for (const auto id : bypassable)                 // bypassed one by one, so turned on for good
                    {
                        source.setMuted (id, false);
                        source.setBypassed (id, false);
                    }
                else
                    source.setOutputSwitch (S::bypassAll, true);
            };
            [bypassAll setToolTip: state.isBypassingAll ? @"Turn the bypassed effects back on"
                                 : allOff ? @"Turns all plug-ins on"
                                          : @"Bypass all effects. Instruments keep playing"];
            [header addObject: bypassAll];
        }

        addFullWidth (makeRow (header));

        // Scrolls past five, with half of the next showing to say there are more, or fewer on a
        // short screen, so the plug-ins don't crowd out the rest of the panel however many there are
        NSMutableArray<NSView*>* rows = [NSMutableArray array];

        const CGFloat pitch = pluginRowHeight + pluginRowGap;
        const CGFloat maxHeight = getListHeightLimit (0.3, 5, pitch) + pitch / 2 - pluginRowGap + 2 * cardPadding;
        CGFloat detailsHeight = 0; // Meter and Tuner plug-ins opened up

        for (const auto& p : state.plugins)
            if (expandedMeters.count (p.id) > 0)
                detailsHeight += p.isMeter ? [CurvePanelMeterDetail heightFor: (MenuBarPanelState::MeterReading::Mode) p.meterMode]
                               : p.isTuner ? [CurvePanelTunerDetail heightWithStrings: p.tunerHasStrings] : 0;

        // The master's after the preset's, under a heading of their own
        const bool hasMasterPlugins = std::any_of (state.plugins.begin(), state.plugins.end(), [] (const auto& p) { return p.isInMaster; });
        const CGFloat masterHeadingHeight = 20;

        const CGFloat contentHeight = (CGFloat) state.plugins.size() * pitch - pluginRowGap + 2 * cardPadding + detailsHeight
                                    + (hasMasterPlugins ? masterHeadingHeight + pluginRowGap : 0);
        bool shownMasterHeading = false;

        for (const auto& plugin : state.plugins)
        {
            const auto nodeID = plugin.id;

            if (plugin.isInMaster && ! std::exchange (shownMasterHeading, true))
            {
                NSTextField* heading = makeSectionHeader (@"Master");
                [heading setToolTip: @"Plug-ins in the master"];
                NSStackView* headingRow = makeRow (@[ heading, makeSpacer() ]);
                [headingRow setEdgeInsets: NSEdgeInsetsMake (6, 12, 0, 10)];
                [[[headingRow heightAnchor] constraintEqualToConstant: masterHeadingHeight] setActive: YES];
                [rows addObject: headingRow];
            }
            const bool active = ! plugin.isBypassed && ! plugin.isMuted;

            juce::String text = plugin.label;

            // Off, for one that passes nothing on, shows by its switch
            if (plugin.isMuted && ! plugin.canTurnOff)
                text << "  (muted)";

            NSTextField* name = makeLabel (toNS (text), 12, NSFontWeightRegular,
                                           active ? [NSColor labelColor] : listGrey (0.4));
            [name setToolTip: toNS (plugin.label)];

            NSMutableArray<NSView*>* views = [NSMutableArray arrayWithObjects: name, makeSpacer(), nil];

            // A Meter plug-in's level, wherever it is in the chain
            NSView* meterBar = nil;
            NSView* meterDisclose = nil;

            if (plugin.isMeter)
            {
                const bool expanded = expandedMeters.count (nodeID) > 0;

                // A bar in the row, unless it's opened up, which shows more
                CurvePanelMeter* level = nil;

                if (! expanded)
                {
                    level = [[[CurvePanelMeter alloc] initWithFrame: NSMakeRect (0, 0, 64, 6)] autorelease];
                    [[[level widthAnchor] constraintEqualToConstant: 64] setActive: YES];
                    [[[level heightAnchor] constraintEqualToConstant: 7] setActive: YES];
                    [level setToolTip: @"Level at this Meter plug-in"];
                    [views addObject: level];
                }

                NSButton* disclose = makeSymbolButton (expanded ? @"chevron.down" : @"chevron.right",
                                                       expanded ? @"Hide readings" : @"Show readings",
                                                       [this, nodeID, expanded] (id)
                                                       {
                                                           if (expanded)
                                                               expandedMeters.erase (nodeID);
                                                           else
                                                               expandedMeters.insert (nodeID);

                                                           callAsyncWhileAlive ([this] { if (isOpen()) rebuild(); });
                                                       });
                [views addObject: disclose];
                meterBar = level;
                meterDisclose = disclose;

                CurvePanelMeterDetail* detail = nil;

                if (expanded)
                {
                    detail = [[[CurvePanelMeterDetail alloc] initWithFrame: NSMakeRect (0, 0, 100, 42)] autorelease];
                    [[[detail heightAnchor] constraintEqualToConstant: [CurvePanelMeterDetail heightFor: (MenuBarPanelState::MeterReading::Mode) plugin.meterMode]] setActive: YES];
                    [detail setToolTip: @"Readings from this Meter's window"];
                }

                pluginMeters.push_back ({ nodeID, level, detail });
            }

            // A Tuner's note, likewise, and opened up, a needle and the strings
            if (plugin.isTuner)
            {
                const bool expanded = expandedMeters.count (nodeID) > 0;
                CurvePanelTunerReadout* readout = nil;

                if (! expanded)
                {
                    readout = [[[CurvePanelTunerReadout alloc] initWithFrame: NSMakeRect (0, 0, 86, 16)] autorelease];
                    [[[readout widthAnchor] constraintEqualToConstant: 86] setActive: YES];
                    [[[readout heightAnchor] constraintEqualToConstant: 16] setActive: YES];
                    [readout setToolTip: @"Note heard, and how far off it is"];
                    [readout setAccessibilityLabel: toNS (plugin.label)];
                    [views addObject: readout];
                }

                NSButton* disclose = makeSymbolButton (expanded ? @"chevron.down" : @"chevron.right",
                                                       expanded ? @"Hide the tuner" : @"Show the tuner",
                                                       [this, nodeID, expanded] (id)
                                                       {
                                                           if (expanded)
                                                               expandedMeters.erase (nodeID);
                                                           else
                                                               expandedMeters.insert (nodeID);

                                                           callAsyncWhileAlive ([this] { if (isOpen()) rebuild(); });
                                                       });
                [views addObject: disclose];
                meterBar = readout;
                meterDisclose = disclose;

                CurvePanelTunerDetail* detail = nil;

                if (expanded)
                {
                    const CGFloat height = [CurvePanelTunerDetail heightWithStrings: plugin.tunerHasStrings];
                    detail = [[[CurvePanelTunerDetail alloc] initWithFrame: NSMakeRect (0, 0, 100, height)] autorelease];
                    [[[detail heightAnchor] constraintEqualToConstant: height] setActive: YES];
                    [detail setToolTip: @"Tuner reading"];
                    [detail setAccessibilityLabel: toNS (plugin.label)];
                }

                pluginTuners.push_back ({ nodeID, readout, detail, nil });
            }

            if (plugin.hasEditor)
            {
                NSButton* edit = makeSymbolButton (@"macwindow",
                                                   plugin.isWindowOpen ? @"Close the plug-in's window" : @"Open the plug-in's window",
                                                   [this, nodeID] (id) { callAsyncWhileAlive ([this, nodeID] { source.toggleEditor (nodeID); }); });

                if (plugin.isWindowOpen)
                    [edit setContentTintColor: [NSColor controlAccentColor]];

                [views addObject: edit];
            }

            if (plugin.canBypass)
            {
                auto* toggle = makeAction ([this, nodeID, muted = plugin.isMuted] (id sender)
                {
                    const bool on = [(NSButton*) sender state] == NSControlStateValueOn;

                    // Muted, nothing passes either, so switching it on unmutes it, and turns it on if it
                    // was bypassed too
                    if (muted && on)
                        source.setMuted (nodeID, false);

                    source.setBypassed (nodeID, ! on);
                });

                NSButton* power = [[[CurvePanelSwitch alloc] init] autorelease];
                [power setState: active ? NSControlStateValueOn : NSControlStateValueOff];
                [power setTarget: toggle];
                [power setAction: @selector (perform:)];
                [power setToolTip: active ? @"On (click to bypass)" : plugin.isMuted ? @"Muted (click to unmute)" : @"Bypassed (click to turn on)"];
                [power setAccessibilityLabel: toNS (plugin.label)];
                [views addObject: power];
            }
            else if (plugin.isTuner && plugin.tunerHasOutput)
            {
                // Its footswitch: live, passing the sound on, or muted while tuning
                auto* toggle = makeAction ([this, nodeID] (id sender)
                {
                    const bool muted = [(NSButton*) sender state] != NSControlStateValueOn;
                    source.setTunerMuted (nodeID, muted);
                    [(NSButton*) sender setToolTip: tunerFootswitchTip (muted)];
                });

                NSButton* footswitch = [[[CurvePanelSwitch alloc] init] autorelease];
                [footswitch setState: plugin.isTunerMuted ? NSControlStateValueOff : NSControlStateValueOn];
                [footswitch setTarget: toggle];
                [footswitch setAction: @selector (perform:)];
                [footswitch setToolTip: tunerFootswitchTip (plugin.isTunerMuted)];
                [footswitch setAccessibilityLabel: toNS (plugin.label)];
                [views addObject: footswitch];
                pluginTuners.back().footswitch = footswitch;
            }
            else if (plugin.canTurnOff)
            {
                // e.g. a Meter: nothing to bypass, so on or off, as the graph's Turn Off has it
                auto* toggle = makeAction ([this, nodeID] (id sender)
                {
                    source.setMuted (nodeID, [(NSButton*) sender state] != NSControlStateValueOn);
                });

                NSButton* power = [[[CurvePanelSwitch alloc] init] autorelease];
                [power setState: plugin.isMuted ? NSControlStateValueOff : NSControlStateValueOn];
                [power setTarget: toggle];
                [power setAction: @selector (perform:)];
                [power setToolTip: plugin.isMuted ? @"Off (click to turn on)" : @"On (click to turn off)"];
                [power setAccessibilityLabel: toNS (plugin.label)];
                [views addObject: power];
            }

            CurvePluginRow* row = [CurvePluginRow stackViewWithViews: views];
            [row setOrientation: NSUserInterfaceLayoutOrientationHorizontal];
            [row setAlignment: NSLayoutAttributeCenterY];
            [row setSpacing: 8];
            [row setEdgeInsets: NSEdgeInsetsMake (0, 12, 0, 10)];
            [[[row heightAnchor] constraintEqualToConstant: pluginRowHeight] setActive: YES];

            // A Meter's chevron close to its bar, which it opens up, and clear of the window's icon
            if (meterBar != nil)
                [row setCustomSpacing: 4 afterView: meterBar];

            if (meterDisclose != nil)
                [row setCustomSpacing: 14 afterView: meterDisclose];

            row->makeMenu = [this, plugin, nodeID]
            {
                NSMenu* menu = [[[NSMenu alloc] init] autorelease];

                const auto add = [this, menu] (NSString* title, bool enabled, std::function<void()> f)
                {
                    auto* action = makeAction ([f] (id) { f(); });
                    NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle: title action: @selector (perform:) keyEquivalent: @""] autorelease];
                    [item setTarget: action];
            [item setRepresentedObject: action]; // An item doesn't keep its target, and the panel can rebuild while its menu is open
                    [item setEnabled: enabled];
                    [menu setAutoenablesItems: NO];
                    [menu addItem: item];
                };

                add (plugin.isWindowOpen ? @"Close Plug-in Window" : @"Open Plug-in Window", plugin.hasEditor, [this, nodeID] { callAsyncWhileAlive ([this, nodeID] { source.toggleEditor (nodeID); }); });

                if (plugin.hasEditor)
                {
                    add (@"Keep Window on Top", true, [this, nodeID, onTop = plugin.isWindowKeptOnTop] { source.setWindowKeptOnTop (nodeID, ! onTop); });
                    [[menu itemArray].lastObject setState: plugin.isWindowKeptOnTop ? NSControlStateValueOn : NSControlStateValueOff];

                    // Not while the windows are locked, when their edges can't be dragged
                    // Once it's cropped, named so it's plain the crop can be changed or undone
                    add (plugin.isEditingWindowCrop ? @"Done Cropping Window" : plugin.isWindowCropped ? @"Change Window Crop" : @"Crop Window",
                         plugin.isEditingWindowCrop || ! source.getState().arePluginWindowPositionsLocked,
                         [this, nodeID, editing = plugin.isEditingWindowCrop] { source.setWindowCropEditing (nodeID, ! editing); });

                    if (plugin.isWindowCropped)
                        add (@"Remove Window Crop", true, [this, nodeID] { source.removeWindowCrop (nodeID); });
                }

                if (plugin.canBypass)
                {
                    add (plugin.isBypassed ? @"Turn On" : @"Bypass", true, [this, nodeID, b = plugin.isBypassed] { source.setBypassed (nodeID, ! b); });
                    add (plugin.isMuted ? @"Unmute" : @"Mute", true, [this, nodeID, m = plugin.isMuted] { source.setMuted (nodeID, ! m); });
                }
                else if (plugin.isTuner && plugin.tunerHasOutput)
                {
                    // As it is now, which its window or MIDI may have changed since the row was made
                    const auto reading = source.readTuner (nodeID);
                    const bool isMuted = reading.isValid ? reading.isMuted : plugin.isTunerMuted;
                    add (isMuted ? @"Unmute Output" : @"Mute Output", true, [this, nodeID, isMuted] { source.setTunerMuted (nodeID, ! isMuted); });
                }
                else if (plugin.canTurnOff)
                {
                    add (plugin.isMuted ? @"Turn On" : @"Turn Off", true, [this, nodeID, m = plugin.isMuted] { source.setMuted (nodeID, ! m); });
                }

                [menu addItem: [NSMenuItem separatorItem]];
                add (@"Hide from Menu Bar Panel", true, [this, nodeID] { source.hideFromPanel (nodeID); });
                return menu;
            };

            [rows addObject: row];

            // Opened up, its measurements under it
            if (! pluginMeters.empty() && pluginMeters.back().id == nodeID && pluginMeters.back().detail != nil)
                [rows addObject: pluginMeters.back().detail];

            if (! pluginTuners.empty() && pluginTuners.back().id == nodeID && pluginTuners.back().detail != nil)
                [rows addObject: pluginTuners.back().detail];
        }

        // In a scroll view even when it fits, so it can be made shorter if the panel's too tall for the screen
        addFullWidth (makeScrollingList (makeCard (rows, 12, cardPadding, true), contentHeight, maxHeight, pluginsHeight));
    }

    // What Curve plays out: switches for checking it and its volume, with its level at the right
    template <typename AddFn>
    void addOutput (const MenuBarPanelState::State& state, AddFn&& addFullWidth)
    {
        const bool showSwitches = getSetting (showOutputSetting, true);
        const bool showVolume = getSetting (showVolumeSetting, true) && state.volumeKind != MenuBarPanelState::State::VolumeKind::none;
        const bool showMeter = getSetting (showMeterSetting, true);

        // Nothing to show, so no heading either. Shown while the interface is released while idle, as
        // the switches and volume still apply, and it's taken back when sound starts
        if ((state.deviceName.isEmpty() && state.releasedDeviceName.isEmpty()) || ! (showSwitches || showVolume || showMeter))
            return;

        addFullWidth (makeSeparator());

        NSMutableArray<NSView*>* rows = [NSMutableArray arrayWithObject: makeSectionHeader (@"Output")];

        if (showSwitches)
            [rows addObject: makeOutputSwitches (state)];

        if (showVolume)
            [rows addObject: makeVolume (state)];

        if (showMeter)
        {
            meter = [[[CurvePanelMeter alloc] initWithFrame: NSMakeRect (0, 0, 9, 9)] autorelease];
            [meter setToolTip: @"Output level"];
        }

        // With nothing but the heading, the meter runs across under it
        if ([rows count] == 1)
        {
            addFullWidth ([rows objectAtIndex: 0]);

            if (meter != nil)
                addFullWidth (meter);

            return;
        }

        NSStackView* column = [NSStackView stackViewWithViews: rows];
        [column setOrientation: NSUserInterfaceLayoutOrientationVertical];
        [column setAlignment: NSLayoutAttributeLeading];
        [column setSpacing: 8];

        for (NSView* row in rows)
            [[[row widthAnchor] constraintEqualToAnchor: [column widthAnchor]] setActive: YES];

        if (meter == nil)
        {
            addFullWidth (column);
            return;
        }

        // At the far right, as tall as the section
        meter->vertical = YES;
        [[[meter widthAnchor] constraintEqualToConstant: 10] setActive: YES];

        constexpr CGFloat meterWidth = 10, meterGap = 12;

        NSStackView* body = [NSStackView stackViewWithViews: @[ column, meter ]];
        [body setOrientation: NSUserInterfaceLayoutOrientationHorizontal];
        [body setAlignment: NSLayoutAttributeTop];
        [body setSpacing: meterGap];
        [[[meter heightAnchor] constraintEqualToAnchor: [column heightAnchor]] setActive: YES];

        // The controls take all the width the meter leaves; with no width of their own, they'd collapse
        [[[column widthAnchor] constraintEqualToConstant: panelWidth - 2 * margin - meterWidth - meterGap] setActive: YES];
        addFullWidth (body);
    }

    // The preset's tools: a button each, lit while its window is open, which opens or closes it
    NSView* makeTools (const MenuBarPanelState::State& state)
    {
        NSMutableArray<NSView*>* buttons = [NSMutableArray array];

        // Their icons only if every title fits beside its own, so the buttons stay alike
        const auto count = (CGFloat) juce::jmax ((size_t) 1, state.tools.size());
        const CGFloat buttonRoom = (panelWidth - 2 * margin - 8 * (count - 1)) / count - 12;
        NSDictionary* titleFont = @{ NSFontAttributeName: [NSFont systemFontOfSize: 12 weight: NSFontWeightMedium] };
        bool iconsFit = true;

        for (const auto& tool : state.tools)
            iconsFit = iconsFit && [toNS (tool.label) sizeWithAttributes: titleFont].width + 18 <= buttonRoom;

        for (const auto& tool : state.tools)
        {
            CurvePanelToggle* toggle = [[[CurvePanelToggle alloc] init] autorelease];
            toggle->title = [toNS (tool.label) retain];

            if (iconsFit)
                toggle->symbol = [(tool.toolName == "Transport" ? @"metronome"
                                   : tool.toolName == "Score Viewer" ? @"music.note.list" : @"music.note") retain];

            toggle->onColour = [[NSColor controlAccentColor] retain];
            toggle->isOn = tool.isWindowOpen;
            toggle->onChange = [this, id = tool.id] (bool) { callAsyncWhileAlive ([this, id] { source.toggleEditor (id); }); };
            [toggle setToolTip: toNS ((tool.isWindowOpen ? "Close the " : "Open the ") + tool.label + " window")];
            [[[toggle heightAnchor] constraintEqualToConstant: 26] setActive: YES];
            [buttons addObject: toggle];
        }

        NSStackView* row = makeRow (buttons);
        [row setDistribution: NSStackViewDistributionFillEqually];
        [row setSpacing: 8];

        NSStackView* section = [NSStackView stackViewWithViews: @[ makeRow (@[ makeSectionHeader (@"Tools"), makeSpacer() ]), row ]];
        [section setOrientation: NSUserInterfaceLayoutOrientationVertical];
        [section setAlignment: NSLayoutAttributeLeading];
        [section setSpacing: 8];

        for (NSView* v in [section arrangedSubviews])
            [[[v widthAnchor] constraintEqualToAnchor: [section widthAnchor]] setActive: YES];

        return section;
    }

    // Mono, Dim and Mute, from the least to the most drastic, each in its own colour when on
    NSView* makeOutputSwitches (const MenuBarPanelState::State& state)
    {
        using S = MenuBarPanelState::OutputSwitch;

        const auto make = [this] (NSString* title, NSString* symbol, NSColor* colour, NSString* tip, S which, bool on)
        {
            CurvePanelToggle* toggle = [[[CurvePanelToggle alloc] init] autorelease];
            toggle->title = [title retain];
            toggle->symbol = [symbol retain];
            toggle->onColour = [colour retain];
            toggle->isOn = on;
            toggle->onChange = [this, which] (bool isOn) { source.setOutputSwitch (which, isOn); };
            outputSwitches[which == S::mono ? 0 : which == S::dim ? 1 : 2] = toggle;
            [toggle setToolTip: tip];
            [[[toggle heightAnchor] constraintEqualToConstant: 26] setActive: YES];
            return toggle;
        };

        NSStackView* row = makeRow (@[
            make (@"Mono", @"circle.lefthalf.filled", [NSColor systemBlueColor],
                  @"Mix each pair of outputs to mono", S::mono, state.isMono),
            make (@"Dim", @"speaker.wave.1.fill", [NSColor systemOrangeColor],
                  @"Turn Curve's output down by 20 dB", S::dim, state.isDimmed),
            make (@"Mute", @"speaker.slash.fill", [NSColor systemRedColor],
                  @"Mute Curve's output", S::mute, state.isMuted)
        ]);
        [row setDistribution: NSStackViewDistributionFillEqually];
        [row setSpacing: 8];
        return row;
    }

    // Curve's own volume, or the interface's, whichever sets the level (see VolumeKeyManager)
    NSView* makeVolume (const MenuBarPanelState::State& state)
    {
        using Kind = MenuBarPanelState::State::VolumeKind;
        const bool isInterface = state.volumeKind == Kind::interface;

        // Shows whether the volume is muted, by the volume keys. Mute is with the switches above
        muteButton = makeSymbolButton (@"speaker.wave.2.fill", @"Volume", [] (id) {});
        [muteButton setEnabled: NO];

        auto* change = makeAction ([this, isInterface] (id sender)
        {
            const auto value = [(NSSlider*) sender doubleValue];

            if (isInterface)
                source.setInterfaceVolume ((float) value);
            else
                source.setVolume ((int) std::lround (value), false);

            updateVolume (source.getState());
        });

        volumeSlider = [CurvePanelSlider sliderWithValue: 0 minValue: 0 maxValue: isInterface ? 1.0 : state.maxVolumeSteps
                                          target: change action: @selector (perform:)];
        [volumeSlider setContinuous: YES];
        [volumeSlider setControlSize: NSControlSizeSmall];
        [volumeSlider setAccessibilityLabel: isInterface ? @"Interface volume" : @"Curve's volume"];
        [volumeSlider setToolTip: isInterface ? @"Output interface volume"
                                              : @"Curve output volume"];

        volumeLabel = makeLabel (@"", 11, NSFontWeightRegular, [NSColor secondaryLabelColor]);
        [volumeLabel setFont: [NSFont monospacedDigitSystemFontOfSize: 11 weight: NSFontWeightRegular]];
        [volumeLabel setAlignment: NSTextAlignmentRight];
        [[[volumeLabel widthAnchor] constraintEqualToConstant: 62] setActive: YES];

        volumeKind = (int) state.volumeKind;
        updateVolume (state);
        return makeRow (@[ muteButton, volumeSlider, volumeLabel ]);
    }

    // A preset's right-click menu: which key selects it
    NSMenu* makeKeyMenu (const MenuBarPanelState::Preset& preset, const std::map<int, juce::String>& keyUsers)
    {
        NSMenu* keys = [[[NSMenu alloc] initWithTitle: @"Key"] autorelease];
        [keys setAutoenablesItems: NO];

        const auto add = [this, keys] (NSString* title, bool ticked, std::function<void()> f)
        {
            auto* action = makeAction ([f] (id) { f(); });
            NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle: title action: @selector (perform:) keyEquivalent: @""] autorelease];
            [item setTarget: action];
            [item setRepresentedObject: action]; // An item doesn't keep its target, and the panel can rebuild while its menu is open
            [item setState: ticked ? NSControlStateValueOn : NSControlStateValueOff];
            [keys addItem: item];
        };

        const auto assign = [this, file = preset.file] (int slot)
        {
            source.assignKey (file, slot);
            callAsyncWhileAlive ([this] { if (isOpen()) rebuild(); });
        };

        add (@"Automatic, from Its Place in the List", ! preset.isKeyAssigned, [assign] { assign (-1); });

        for (int slot = 0; slot < 30; ++slot)
        {
            if (slot % 10 == 0)
                [keys addItem: [NSMenuItem separatorItem]];

            juce::String title = PresetSlots::describeKey (slot);

            // Whose it is now, as giving it to this one takes it from them
            if (auto user = keyUsers.find (slot); user != keyUsers.end() && user->second != preset.name)
                title << "    " << user->second;

            add (toNS (title), preset.isKeyAssigned && preset.keySlot == slot, [assign, slot] { assign (slot); });
        }

        NSMenu* menu = [[[NSMenu alloc] init] autorelease];
        NSMenuItem* keyItem = [[[NSMenuItem alloc] initWithTitle: preset.keySlot >= 0 ? toNS ("Key: " + preset.shortcut) : @"Key"
                                                          action: nil keyEquivalent: @""] autorelease];
        [keyItem setSubmenu: keys];
        [menu addItem: keyItem];
        return menu;
    }

    // The preset's tempo, which a click types, Tap, and the transport's Play/Stop
    NSView* makeTempo (const MenuBarPanelState::State& state)
    {
        playButton = makeButton (nil, @"play.fill", @"Start the transport", [this]
        {
            source.setTransportPlaying (! source.getState().isTransportPlaying);
            updateTempo (source.getState());
        });

        auto* typed = makeAction ([this] (id sender)
        {
            if (const auto bpm = [[(NSTextField*) sender stringValue] doubleValue]; bpm > 0.0)
                source.setTempo (bpm);

            [[root window] makeFirstResponder: root]; // So the number keys select presets again
            updateTempo (source.getState());
        });

        // Borderless, in a well drawn as the buttons beside it are
        tempoField = [NSTextField textFieldWithString: @""];
        [tempoField setFont: [NSFont monospacedDigitSystemFontOfSize: 11 weight: NSFontWeightMedium]];
        [tempoField setAlignment: NSTextAlignmentRight];
        [tempoField setBezeled: NO];
        [tempoField setBordered: NO];
        [tempoField setDrawsBackground: NO];
        [tempoField setFocusRingType: NSFocusRingTypeNone];
        [tempoField setTarget: typed];
        [tempoField setAction: @selector (perform:)];
        [tempoField setToolTip: @"Preset tempo"];
        [tempoField setTranslatesAutoresizingMaskIntoConstraints: NO];

        CurvePanelWell* tempoWell = [[[CurvePanelWell alloc] init] autorelease];
        [tempoWell addSubview: tempoField];
        [NSLayoutConstraint activateConstraints: @[
            [[tempoWell widthAnchor] constraintEqualToConstant: 50],
            [[tempoWell heightAnchor] constraintEqualToConstant: 20],
            [[tempoField leadingAnchor] constraintEqualToAnchor: [tempoWell leadingAnchor] constant: 4],
            [[tempoField trailingAnchor] constraintEqualToAnchor: [tempoWell trailingAnchor] constant: -6],
            [[tempoField centerYAnchor] constraintEqualToAnchor: [tempoWell centerYAnchor]]
        ]];

        CurvePanelToggle* tap = makeButton (@"Tap", nil, @"Tap tempo", [this]
        {
            source.tapTempo();
            updateTempo (source.getState());
        });

        // A button like the others, with a pop-up's chevrons, whose menu lists the signatures
        signatureButton = makeButton (toNS (state.timeSignature), @"chevron.up.chevron.down",
                                      @"Preset time signature",
                                      [this] { showSignatureMenu(); });
        signatureButton->symbolAfter = YES;

        NSStackView* row = makeRow (@[ makeSectionHeader (@"Tempo"), makeSpacer(), playButton, tempoWell,
                                       makeLabel (@"BPM", 11, NSFontWeightRegular, [NSColor secondaryLabelColor]),
                                       signatureButton, tap ]);
        [row setSpacing: 6];
        updateTempo (state);
        return row;
    }

    // The common signatures, and the preset's if it isn't one of them, e.g. from a preset edited by
    // hand, with the preset's ticked and over the button, as a pop-up's would be
    void showSignatureMenu()
    {
        if (signatureButton == nil)
            return;

        const auto current = source.getState().timeSignature;
        NSMenu* menu = [[[NSMenu alloc] init] autorelease];
        [menu setAutoenablesItems: NO];
        NSMenuItem* ticked = nil;

        juce::StringArray names;

        for (const auto& sig : HostTransport::getCommonTimeSignatures())
            names.add (sig.describe());

        if (! names.contains (current))
            names.add (current);

        juce::String lastBeat;

        for (const auto& name : names)
        {
            // A line between the halves, quarters and eighths
            const auto beat = name.fromFirstOccurrenceOf ("/", false, false);

            if (lastBeat.isNotEmpty() && beat != lastBeat)
                [menu addItem: [NSMenuItem separatorItem]];

            lastBeat = beat;

            auto* action = makeAction ([this, name] (id)
            {
                source.setTimeSignature (name);
                updateTempo (source.getState());
            });

            NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle: toNS (name) action: @selector (perform:) keyEquivalent: @""] autorelease];
            [item setTarget: action];
            [item setRepresentedObject: action]; // An item doesn't keep its target, and the panel can rebuild while its menu is open
            [item setState: name == current ? NSControlStateValueOn : NSControlStateValueOff];
            [menu addItem: item];

            if (name == current)
                ticked = item;
        }

        [menu popUpMenuPositioningItem: ticked atLocation: NSMakePoint (-12, 0) inView: signatureButton];

        // The menu tracks the mouse itself, so the button isn't told the pointer left it meanwhile.
        // It may have gone in a rebuild, by a choice in the menu
        if (signatureButton != nil)
        {
            const NSPoint p = [signatureButton convertPoint: [[signatureButton window] mouseLocationOutsideOfEventStream] fromView: nil];
            signatureButton->isHovered = NSPointInRect (p, [signatureButton bounds]);
            signatureButton->isPressed = NO;
            [signatureButton setNeedsDisplay: YES];
        }
    }

    void updateTempo (const MenuBarPanelState::State& state)
    {
        if (tempoField == nil)
            return;

        // Not while it's being typed in
        if ([[tempoField window] firstResponder] != [tempoField currentEditor] || [tempoField currentEditor] == nil)
        {
            const auto whole = std::abs (state.tempo - std::round (state.tempo)) < 0.05;
            [tempoField setStringValue: toNS (juce::String (state.tempo, whole ? 0 : 1))];
        }

        if (signatureButton != nil && ! [signatureButton->title isEqualToString: toNS (state.timeSignature)])
        {
            [signatureButton->title release];
            signatureButton->title = [toNS (state.timeSignature) retain];
            [signatureButton invalidateIntrinsicContentSize];
            [signatureButton setNeedsDisplay: YES];
        }

        // On, in the accent, while playing, with the symbol for what a click does. Only when that
        // changes, as this runs every few ticks, and setting the tooltip again upsets its timing
        const bool playing = state.isTransportPlaying;

        if (playButton == nil || ((bool) playButton->isOn == playing && playButton->symbol != nil))
            return;

        [playButton->symbol release];
        playButton->symbol = [(playing ? @"stop.fill" : @"play.fill") retain];
        playButton->isOn = playing;
        [playButton setToolTip: playing ? @"Stop the transport" : @"Start the transport"];
        [playButton setNeedsDisplay: YES];
    }

    void updateVolume (const MenuBarPanelState::State& state)
    {
        using Kind = MenuBarPanelState::State::VolumeKind;

        if (volumeSlider == nil)
            return;

        // What the slider sets has changed, e.g. the interface or the keys' mode: rebuilt to match
        if ((int) state.volumeKind != volumeKind)
        {
            callAsyncWhileAlive ([this] { if (isOpen()) rebuild(); });
            return;
        }

        const bool isInterface = state.volumeKind == Kind::interface;
        const bool silent = isInterface ? state.interfaceVolume <= 0.0f : (state.isVolumeMuted || state.volumeSteps == 0);

        [volumeSlider setDoubleValue: isInterface ? (double) state.interfaceVolume : (double) state.volumeSteps];
        [volumeLabel setStringValue: toNS (state.volumeDescription)];
        [muteButton setImage: [NSImage imageWithSystemSymbolName: silent ? @"speaker.slash.fill" : @"speaker.wave.2.fill"
                                        accessibilityDescription: @"Volume"]];
        [muteButton setToolTip: ! isInterface && state.isVolumeMuted ? @"Muted by the volume keys" : @"Volume"];
    }

    NSView* makeFooter (const MenuBarPanelState::State& state)
    {
        CurvePanelToggle* editor = makeButton (! state.isEditorShowing ? @"Show Editor"
                                               : state.isEditorInView ? @"Hide Editor" : @"Bring Editor to Front",
                                               nil, nil, [this] { close(); callAsyncWhileAlive ([this] { source.toggleGraphEditor(); }); });

        if (state.numPluginWindows == 0)
            return makeRow (@[ editor, makeSpacer() ]);

        // The preset's plug-in windows, as a set, e.g. to get them out of the way and back
        CurvePanelToggle* windows = makeButton (state.arePluginWindowsHidden ? @"Show Plug-in Windows" : @"Hide Plug-in Windows",
                                                nil, nil, [this] { source.togglePluginWindows(); });

        return makeRow (@[ editor, makeSpacer(), windows ]);
    }

    //==============================================================================
    // The preset keys, as the menu had them: 1-9 and 0, then with Option, then with Shift
    bool handleKey (NSEvent* event)
    {
        stopKeepingKeys();

        static const std::map<unsigned short, int> digits { { kVK_ANSI_1, 0 }, { kVK_ANSI_2, 1 }, { kVK_ANSI_3, 2 },
                                                            { kVK_ANSI_4, 3 }, { kVK_ANSI_5, 4 }, { kVK_ANSI_6, 5 },
                                                            { kVK_ANSI_7, 6 }, { kVK_ANSI_8, 7 }, { kVK_ANSI_9, 8 },
                                                            { kVK_ANSI_0, 9 } };

        if ([event keyCode] == kVK_Escape)
        {
            dismiss();
            return true;
        }

        const auto digit = digits.find ([event keyCode]);

        if (digit == digits.end())
            return false;

        const auto flags = [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;

        // Shift and Option together aren't a bank
        if ((flags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0
            || (flags & (NSEventModifierFlagShift | NSEventModifierFlagOption)) == (NSEventModifierFlagShift | NSEventModifierFlagOption))
            return false;

        const int bank = (flags & NSEventModifierFlagShift) != 0 ? 2 : (flags & NSEventModifierFlagOption) != 0 ? 1 : 0;
        const int index = bank * 10 + digit->second;

        if (! juce::isPositiveAndBelow (index, presetFiles.size()) || presetFiles[index] == juce::File())
            return false;

        // Once the key's been handled: loading a plug-in can run the event loop
        callAsyncWhileAlive ([this, file = presetFiles[index]] { source.loadPreset (file); });
        return true;
    }

    JUCE_DECLARE_NON_COPYABLE (Impl)
};

//==============================================================================
MenuBarPanel::MenuBarPanel (MenuBarPanelState::Source& source, Callbacks callbacks)
    : impl (std::make_unique<Impl> (source, std::move (callbacks)))
{
}

MenuBarPanel::~MenuBarPanel() = default;

void MenuBarPanel::toggle (void* statusItem, bool fromClick)    { impl->toggle (statusItem, fromClick); }
void MenuBarPanel::close()                      { impl->close(); }
bool MenuBarPanel::isOpen() const               { return impl->isOpen(); }

bool MenuBarPanel::getSetting (const char* key, bool defaultValue)
{
    if (auto* settings = getUserSettings())
        return settings->getBoolValue (key, defaultValue);

    return defaultValue;
}

MenuBarPanel::Background MenuBarPanel::getBackground()
{
    if (auto* settings = getUserSettings())
    {
        if (settings->containsKey ("menuBarPanelBackground"))
            return (Background) juce::jlimit (0, 2, settings->getIntValue ("menuBarPanelBackground"));

        if (settings->getBoolValue (solidBackgroundSetting, false))
            return Background::solid;
    }

    return Background::frosted;
}

MenuBarPanel::Appearance MenuBarPanel::getAppearance()
{
    if (auto* settings = getUserSettings())
        return (Appearance) juce::jlimit (0, 2, settings->getIntValue ("menuBarPanelAppearance", 0));

    return Appearance::system;
}

void MenuBarPanel::setAppearance (Appearance appearance)
{
    if (auto* settings = getUserSettings())
    {
        settings->setValue ("menuBarPanelAppearance", (int) appearance);
        settings->saveIfNeeded();
    }
}

void MenuBarPanel::setBackground (Background background)
{
    if (auto* settings = getUserSettings())
    {
        settings->setValue ("menuBarPanelBackground", (int) background);
        settings->saveIfNeeded();
    }
}

void MenuBarPanel::setSetting (const char* key, bool value)
{
    if (auto* settings = getUserSettings())
    {
        settings->setValue (key, value);
        settings->saveIfNeeded();
    }
}
