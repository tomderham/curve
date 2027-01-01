/*
  ==============================================================================

    Curve
    Copyright (c) Thomas Derham

    The modifications for Curve are licensed to you solely under the terms of the 
    AGPLv3 license terms.

    CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
    WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
    MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================
*/

#import <AppKit/AppKit.h>

#define DONT_SET_USING_JUCE_NAMESPACE 1
#include "MacApps.h"

namespace
{
    constexpr int iconSize = 40; // drawn at half that, for Retina displays

    juce::Image toImage (NSImage* icon)
    {
        juce::Image image (juce::Image::ARGB, iconSize, iconSize, true, juce::SoftwareImageType());

        if (icon == nil)
            return image;

        juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
        const auto space = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
        const auto context = CGBitmapContextCreate (data.data, iconSize, iconSize, 8, (size_t) data.lineStride, space,
                                                    (CGBitmapInfo) kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        CGColorSpaceRelease (space);

        if (context != nullptr)
        {
            [NSGraphicsContext saveGraphicsState];
            [NSGraphicsContext setCurrentContext: [NSGraphicsContext graphicsContextWithCGContext: (CGContextRef _Nonnull) context flipped: NO]];
            [icon drawInRect: NSMakeRect (0, 0, iconSize, iconSize)];
            [NSGraphicsContext restoreGraphicsState];
            CGContextRelease (context);
        }

        return image;
    }

    juce::String toString (NSString* _Nullable text) { return text != nil ? juce::String::fromUTF8 (text.UTF8String) : juce::String(); }
    
    NSString* _Nonnull toNSString (const juce::String& text)
    {
        NSString* converted = [NSString stringWithUTF8String: text.toRawUTF8()];
        return converted != nil ? converted : @"";
    }

    std::optional<MacApps::App> readBundle (NSURL* url)
    {
        NSString* path = url.path;

        if (path == nil)
            return {};

        const auto bundleID = toString ([[NSBundle bundleWithURL: url] bundleIdentifier]);

        if (bundleID.isEmpty())
            return {};

        // Its name as Finder shows it, but never with .app
        const auto name = toString ([[NSFileManager defaultManager] displayNameAtPath: path]);
        return MacApps::App { bundleID, name.endsWithIgnoreCase (".app") ? name.dropLastCharacters (4) : name,
                              toImage ([[NSWorkspace sharedWorkspace] iconForFile: path]) };
    }
}

std::vector<MacApps::App> MacApps::getOpen (const juce::StringArray& playingBundleIDs)
{
    std::vector<App> apps;
    juce::StringArray seen { toString ([[NSBundle mainBundle] bundleIdentifier]) };

    @autoreleasepool
    {
        for (NSRunningApplication* running in [[NSWorkspace sharedWorkspace] runningApplications])
        {
            const auto bundleID = toString (running.bundleIdentifier);

            if (bundleID.isEmpty() || seen.contains (bundleID)
                || (running.activationPolicy != NSApplicationActivationPolicyRegular && ! playingBundleIDs.contains (bundleID)))
                continue;

            seen.add (bundleID);

            // Some names begin with an invisible mark for the direction of the text, which would sort first
            const auto name = toString (running.localizedName).removeCharacters (juce::String::charToString (0x200e));
            apps.push_back ({ bundleID, name.isNotEmpty() ? name : bundleID, toImage (running.icon) });
        }
    }

    std::sort (apps.begin(), apps.end(), [] (const auto& a, const auto& b) { return a.name.compareNatural (b.name) < 0; });
    return apps;
}

std::optional<MacApps::App> MacApps::find (const juce::String& bundleID)
{
    @autoreleasepool
    {
        NSURL* url = [[NSWorkspace sharedWorkspace] URLForApplicationWithBundleIdentifier: toNSString (bundleID)];
        return url != nil ? readBundle (url) : std::nullopt;
    }
}

std::optional<MacApps::App> MacApps::read (const juce::File& bundle)
{
    @autoreleasepool
    {
        return bundle.hasFileExtension ("app") ? readBundle ([NSURL fileURLWithPath: toNSString (bundle.getFullPathName())]) : std::nullopt;
    }
}
