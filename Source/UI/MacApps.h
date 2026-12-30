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

#pragma once

#include <JuceHeader.h>
#include <optional>
#include <vector>

/** Apps on this Mac, for choosing one. Message thread. */
namespace MacApps
{
    struct App
    {
        juce::String bundleID, name;
        juce::Image icon;
    };

    /** Those open now that have windows or a Dock icon, and any other with sound playing, but not Curve. By name. */
    std::vector<App> getOpen (const juce::StringArray& playingBundleIDs);

    /** Nothing if it isn't on this Mac. */
    std::optional<App> find (const juce::String& bundleID);

    /** Nothing if it isn't an app, or has no bundle ID. */
    std::optional<App> read (const juce::File& bundle);
}
