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
#include "UI/CurveLookAndFeel.h"

//==============================================================================
/** Curve's look, as the default for this plug-in's windows, menus and tooltips, while any of
    its windows is open. Each plug-in has its own copy of JUCE, so this changes nothing
    for other plug-ins in the host.
*/
struct CurveFxLook
{
    CurveFxLook()
    {
        juce::Font::setDefaultMinimumHorizontalScaleFactor (1.0f);   // as Curve sets it
        juce::LookAndFeel::setDefaultLookAndFeel (&look);
    }

    ~CurveFxLook() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); }

    CurveLookAndFeel look;
};

//==============================================================================
/**
    Turns one of Curve's built-in effects into an AU or VST3 plug-in for other hosts.

    The effect is used as it is in Curve: its processing, parameters, saved state and window
    are the same code. This only adds what Curve itself supplies around it: Curve's look and a
    tooltip window.
*/
template <typename Node>
class CurveFxProcessor final : public Node
{
public:
    juce::AudioProcessorEditor* createEditor() override
    {
        // Kept by the window, which is made and deleted on the message thread, rather than by the
        // processor, which some hosts make or delete on another. Shared by this plug-in's windows
        // open in the host. Made first, so the window's made with the look
        juce::ReferenceCountedObjectPtr<Shared> shared (new Shared());
        auto* editor = Node::createEditor();

        if (editor != nullptr)
            editor->getProperties().set ("curveFxShared", juce::var (shared.get()));

        return editor;
    }

private:
    struct Shared final : public juce::ReferenceCountedObject
    {
        juce::SharedResourcePointer<CurveFxLook> look;          // before the tooltips, which use it
        juce::SharedResourcePointer<juce::TooltipWindow> tooltips;
    };
};
