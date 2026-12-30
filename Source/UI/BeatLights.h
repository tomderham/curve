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

#pragma once

#include <JuceHeader.h>
#include "CurveColours.h"

namespace Curve
{

/** One light a beat, the one it's on lit, the first larger: as large as fits the area, in its middle
    or against its right. None is lit for beat 0. */
inline void drawBeatLights (juce::Graphics& g, juce::Rectangle<float> area, int beatsPerBar, int current, float maxGap, bool atRight)
{
    const auto beats = juce::jmax (1, beatsPerBar);
    const auto gap = juce::jmin (maxGap, area.getWidth() / (float) (beats * 4));
    // At least a dot each, however many beats and however narrow the window
    const auto size = juce::jmax (2.0f, juce::jmin (area.getHeight(), (area.getWidth() - gap * (float) (beats - 1)) / (float) beats));
    const auto width = size * (float) beats + gap * (float) (beats - 1);
    auto x = atRight ? area.getRight() - width : area.getCentreX() - width / 2.0f;

    for (int b = 1; b <= beats; ++b, x += size + gap)
    {
        const auto light = juce::Rectangle<float> (x, area.getCentreY() - size / 2.0f, size, size)
                               .reduced (b == 1 ? 0.0f : size * 0.15f);
        const bool lit = b == current;

        g.setColour (lit ? (b == 1 ? Colours::accent : Colours::accent.withAlpha (0.7f))
                         : juce::Colours::white.withAlpha (0.1f));
        g.fillEllipse (light);
    }
}

} // namespace Curve
