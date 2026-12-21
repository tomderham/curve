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
#include "InternalParameter.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"

namespace Curve
{
//==============================================================================
/**
    An effect window's knobs, switches and rows of choice buttons, each bound to one of its
    parameters by ID, for an editor with many of them: knobs[id] and toggles[id] find them.

    An editor derives from it alongside ScalingEditor, giving it the editor's content and a way to
    find a parameter. The controls start hidden: the editor shows those its model uses.
*/
class ParameterControls
{
public:
    using ParameterLookup = std::function<InternalParameter& (const juce::String&)>;

    ParameterControls (juce::Component& contentToUse, ParameterLookup lookup, int knobTextBoxWidth = 80)
        : controlsContent (contentToUse), parameterFor (std::move (lookup)), textBoxWidth (knobTextBoxWidth)
    {
    }

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<InternalSliderBinding> binding;
    };

    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<InternalButtonBinding> binding;
    };

    /** A row of buttons, one per choice, with an optional caption over them. */
    struct Group
    {
        juce::Label caption;
        juce::OwnedArray<juce::TextButton> buttons;
        std::unique_ptr<InternalChoiceButtonsBinding> binding;
    };

    static void styleCaption (juce::Label& l)
    {
        l.setFont (juce::FontOptions (11.0f));
        l.setJustificationType (juce::Justification::centred);
        l.setColour (juce::Label::textColourId, Curve::Colours::dimText);
    }

    void addKnob (const juce::String& id, const juce::String& name, const juce::String& tooltip)
    {
        auto k = std::make_unique<Knob>();
        auto& parameter = parameterFor (id);
        k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textBoxWidth, 18);
        k->slider.setTooltip (tooltip);
        k->binding = std::make_unique<InternalSliderBinding> (parameter, k->slider);
        k->slider.setDoubleClickReturnValue (true, parameter.getRange().convertFrom0to1 (parameter.getDefaultValue()));
        controlsContent.addChildComponent (k->slider);

        k->label.setText (name, juce::dontSendNotification);
        styleCaption (k->label);
        controlsContent.addChildComponent (k->label);
        knobs[id] = std::move (k);
    }

    void addToggle (const juce::String& id, const juce::String& name, const juce::String& tooltip)
    {
        auto t = std::make_unique<Toggle>();
        t->button.setButtonText (name);
        t->button.setTooltip (tooltip);
        t->binding = std::make_unique<InternalButtonBinding> (parameterFor (id), t->button);
        controlsContent.addChildComponent (t->button);
        toggles[id] = std::move (t);
    }

    void makeGroup (Group& g, const juce::String& id, const juce::String& caption, const juce::StringArray& names,
                    int radioGroup, const juce::StringArray& tips)
    {
        g.caption.setText (caption, juce::dontSendNotification);
        styleCaption (g.caption);
        controlsContent.addChildComponent (g.caption);

        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = g.buttons.add (new juce::TextButton (names[i]));
            int edges = 0;
            if (i > 0)                 edges |= juce::Button::ConnectedOnLeft;
            if (i < names.size() - 1)  edges |= juce::Button::ConnectedOnRight;
            b->setConnectedEdges (edges);
            b->setTooltip (tips[i]);
            controlsContent.addChildComponent (b);
        }

        std::vector<juce::Button*> buttons;
        for (auto* b : g.buttons)
            buttons.push_back (b);
        g.binding = std::make_unique<InternalChoiceButtonsBinding> (parameterFor (id), std::move (buttons), radioGroup);
    }

    /** The group's buttons side by side, sharing the width. */
    static void placeGroup (Group& g, int x, int y, int width, int height)
    {
        const int each = width / juce::jmax (1, g.buttons.size());
        for (int i = 0; i < g.buttons.size(); ++i)
            g.buttons[i]->setBounds (x + i * each, y, each, height);
    }

    /** The group with its caption over it, in a column width wide. */
    static void placeGroupWithCaption (Group& g, int x, int y, int width, int height = 20)
    {
        g.caption.setBounds (x, y, width, 16);
        placeGroup (g, x, y + 16, width, height);
    }

    static void showGroup (Group& g, bool visible)
    {
        g.caption.setVisible (visible && g.caption.getText().isNotEmpty());
        for (auto* b : g.buttons)
            b->setVisible (visible);
    }

    /** A knob with its name over it, in a slot slotWidth wide (see Faceplate::Layout::placeKnob). */
    void placeKnob (const juce::String& id, int x, int y, int slotWidth, int height = Faceplate::Layout::knobHeight)
    {
        auto& k = *knobs[id];
        Faceplate::Layout::placeKnob (k.slider, k.label, x, y, slotWidth, height);
    }

    void showKnob (const juce::String& id, bool visible)
    {
        knobs[id]->slider.setVisible (visible);
        knobs[id]->label.setVisible (visible);
    }

    void showKnobs (bool visible, std::initializer_list<const char*> ids)
    {
        for (const auto* id : ids)
            showKnob (id, visible);
    }

    std::map<juce::String, std::unique_ptr<Knob>> knobs;
    std::map<juce::String, std::unique_ptr<Toggle>> toggles;

private:
    juce::Component& controlsContent;
    ParameterLookup parameterFor;
    int textBoxWidth;
};
} // namespace Curve
