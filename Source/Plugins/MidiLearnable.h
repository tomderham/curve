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

//==============================================================================
/**
    Marks the controls that MIDI Learn picks up when they're clicked or moved, so that Curve's
    tooltips can say so. The bindings in InternalParameter.h mark theirs; a control that sets its
    parameter itself is marked by its window.

    The note is added only where Curve shows a tooltip, not to the tooltip's own text, as Curve's
    effects are plug-ins for other hosts too (see fx/), which have no MIDI Learn.
*/
namespace MidiLearnable
{
    inline const juce::Identifier& markId()
    {
        static const juce::Identifier id ("curveMidiLearnable");
        return id;
    }

    inline void mark (juce::Component& c)   { c.getProperties().set (markId(), true); }

    /** For a control inside a marked one that isn't learnable itself. */
    inline void unmark (juce::Component& c) { c.getProperties().set (markId(), false); }

    /** Whether it, or the control it's part of (a slider's text box, say), is marked. One that's
        disabled can't be clicked, so it doesn't count. */
    inline bool isMarked (const juce::Component& c)
    {
        for (auto* p = &c; p != nullptr; p = p->getParentComponent())
            if (p->getProperties().contains (markId()))
                return p->isEnabled() && (bool) p->getProperties()[markId()];

        return false;
    }

    /** A control's tooltip, with the note if it's marked and the text doesn't already mention MIDI. */
    inline juce::String describe (const juce::Component& c, const juce::String& tip)
    {
        return tip.isNotEmpty() && isMarked (c) && ! tip.contains ("MIDI") ? tip + " (MIDI-learnable)" : tip;
    }
}
