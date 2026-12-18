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

// The A/B Switch's window: two large buttons, A and B; the A, B and Space keys switch too.

#include "ABSwitchNode.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"

namespace
{
class ABSwitchEditor final : public Curve::ScalingEditor
{
public:
    explicit ABSwitchEditor (ABSwitchNode& owner)
        : ScalingEditor (owner, 240, 150, Bypass::none),
          node (owner)
    {
        setCompactName ("A/B");

        const std::array<const char*, 2> tips {
            "Listen to A: what's connected to the first two input pins (key A)",
            "Listen to B: what's connected to the last two input pins (key B)"
        };
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            auto& b = buttons[i];
            b.setButtonText (i == 0 ? "A" : "B");
            b.setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setTooltip (tips[i]);
            b.setWantsKeyboardFocus (false);
            content.addAndMakeVisible (b);
        }

        hint.setText ("Click, or press A, B or Space", juce::dontSendNotification);
        hint.setFont (juce::FontOptions (11.0f));
        hint.setJustificationType (juce::Justification::centred);
        hint.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (hint);

        setWantsKeyboardFocus (true);
        openAtBaseSize();
    }

    ~ABSwitchEditor() override
    {
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        constexpr int margin = 12, width = 240 - 2 * margin;
        buttons[0].setBounds (margin, margin, width / 2, 96);
        buttons[1].setBounds (margin + width / 2, margin, width - width / 2, 96);
        hint.setBounds (margin, 116, width, 20);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
        if (c == 'a' || c == 'b')
        {
            node.select (c == 'b');
            return true;
        }
        if (key == juce::KeyPress::spaceKey)
        {
            node.select (! node.isB());
            return true;
        }
        return false;
    }

    void visibilityChanged() override
    {
        if (isShowing())
            grabKeyboardFocus();
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        grabKeyboardFocus();
    }

private:
    ABSwitchNode& node;
    std::array<juce::TextButton, 2> buttons;
    juce::Label hint;

    InternalChoiceButtonsBinding binding { node.getSelectParameter(), { &buttons[0], &buttons[1] }, 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABSwitchEditor)
};
}

juce::AudioProcessorEditor* ABSwitchNode::createEditor()
{
    return new ABSwitchEditor (*this);
}
