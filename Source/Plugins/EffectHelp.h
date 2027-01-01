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
#include <functional>

namespace Curve
{

/** For a tooltip: how to move a control with an expression pedal. The Curve FX plug-ins have no MIDI
    Learn of their own. */
inline juce::String mapPedalHint()
{
   #if CURVE_FX
    return "Automate it, or map an expression pedal to it in your host";
   #else
    return "Map an expression pedal with MIDI Learn";
   #endif
}

//==============================================================================
namespace EffectHelp
{
    /** Opens the guide at an effect's section, given its anchor. Set by whoever can show the
        guide: Curve, its Help book. While it's not set, effect windows have no help button. */
    inline std::function<void (const juce::String& anchor)>& handler()
    {
        static std::function<void (const juce::String&)> h;
        return h;
    }

    /** An effect's anchor in the guide, from its name, as scripts/build_help.py makes it for an
        effect's entry: "plugin-" then the name in lower case, with a hyphen for each run of
        anything but letters and digits, e.g. "plugin-bbd-modulation". */
    inline juce::String anchorFor (const juce::String& effectName)
    {
        juce::String slug;
        bool gap = false;
        for (auto c : effectName.toLowerCase())
        {
            if (juce::CharacterFunctions::isLetterOrDigit (c))
            {
                if (gap && slug.isNotEmpty())
                    slug << '-';
                slug << juce::String::charToString (c);
                gap = false;
            }
            else
            {
                gap = true;
            }
        }
        return "plugin-" + slug;
    }
}

}
