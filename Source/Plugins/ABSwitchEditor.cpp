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

// The A/B Switch's window: a large button for each input, A to D, and how many inputs there are;
// the A to D (or 1 to 4) keys switch too, and Space goes back to the one before.

#include "ABSwitchNode.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"

namespace
{
class ABSwitchEditor final : public Curve::ScalingEditor,
                             private juce::Timer
{
public:
    explicit ABSwitchEditor (ABSwitchNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::none),
          node (owner)
    {
        setCompactName ("A/B");

        for (size_t i = 0; i < buttons.size(); ++i)
        {
            auto& b = buttons[i];
            const auto name = ABSwitchNode::inputName ((int) i);
            b.setButtonText (name);
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setTooltip ("Listen to " + name + ": what's connected to input pins " + juce::String (2 * i + 1)
                          + "-" + juce::String (2 * i + 2) + " (key " + name + " or " + juce::String (i + 1) + ")");
            b.setWantsKeyboardFocus (false);
            content.addChildComponent (b);
        }

        inputsLabel.setText ("Inputs", juce::dontSendNotification);
        inputsLabel.setFont (juce::FontOptions (12.0f));
        inputsLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (inputsLabel);

        for (size_t i = 0; i < counts.size(); ++i)
        {
            auto& b = counts[i];
            const int count = ABSwitchNode::minInputs + (int) i;
            b.setButtonText (juce::String (count));
            b.setClickingTogglesState (true);
            b.setRadioGroupId (2);
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < counts.size() ? juce::Button::ConnectedOnRight : 0));
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setTooltip ("Compare " + juce::String (count) + " inputs; a new one starts unconnected, and a removed one's connections go");
            b.setWantsKeyboardFocus (false);
            b.onClick = [this, count, &b]
            {
                if (b.getToggleState())
                    node.setNumInputs (count);
                showInputs();
            };
            content.addAndMakeVisible (b);
        }

        hint.setFont (juce::FontOptions (11.0f));
        hint.setJustificationType (juce::Justification::centredRight);
        hint.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        hint.setTooltip ("A to D, or 1 to 4, choose an input; Space goes back to the one before");
        content.addAndMakeVisible (hint);

        setWantsKeyboardFocus (true);
        showInputs();
        openAtBaseSize();
        startTimerHz (5);   // the inputs can change elsewhere: a preset, Configure Audio I/O
    }

    ~ABSwitchEditor() override
    {
        node.editorBeingDeleted (this);
    }

    // The A and B buttons fill the top
    bool hasTitleRow() const override { return false; }

    void layoutContent() override
    {
        constexpr int margin = 12, width = baseWidth - 2 * margin;
        const int n = shown;
        for (int i = 0; i < n; ++i)
        {
            const int x0 = margin + width * i / n, x1 = margin + width * (i + 1) / n;
            buttons[(size_t) i].setBounds (x0, margin, x1 - x0, 92);
        }

        constexpr int rowY = 118, rowHeight = 22;
        inputsLabel.setBounds (margin, rowY, 44, rowHeight);
        for (size_t i = 0; i < counts.size(); ++i)
            counts[i].setBounds (margin + 46 + 28 * (int) i, rowY, 28, rowHeight);
        hint.setBounds (margin + 46 + 28 * (int) counts.size() + 8, rowY, width - (46 + 28 * (int) counts.size() + 8), rowHeight);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
        int input = -1;
        if (c >= 'a' && c < 'a' + ABSwitchNode::maxInputs)
            input = (int) (c - 'a');
        else if (c >= '1' && c < '1' + ABSwitchNode::maxInputs)
            input = (int) (c - '1');
        if (input >= 0)
        {
            if (input < node.getNumInputs())
                node.select (input);
            return true;
        }
        if (key == juce::KeyPress::spaceKey)
        {
            node.select (node.getPrevious());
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
    static constexpr int baseWidth = 300, baseHeight = 152;

    void timerCallback() override
    {
        if (node.getNumInputs() != shown)
            showInputs();
    }

    void showInputs()
    {
        shown = node.getNumInputs();
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            buttons[i].setVisible ((int) i < shown);
            buttons[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                          | ((int) i + 1 < shown ? juce::Button::ConnectedOnRight : 0));
        }
        for (size_t i = 0; i < counts.size(); ++i)
            counts[i].setToggleState (ABSwitchNode::minInputs + (int) i == shown, juce::dontSendNotification);

        const auto last = ABSwitchNode::inputName (shown - 1);
        hint.setText (shown == 2 ? "Keys A, B or Space" : "Keys A-" + last + ", or Space", juce::dontSendNotification);
        layoutContent();
    }

    ABSwitchNode& node;
    int shown = 2;
    std::array<juce::TextButton, ABSwitchNode::maxInputs> buttons;
    std::array<juce::TextButton, ABSwitchNode::maxInputs - ABSwitchNode::minInputs + 1> counts;
    juce::Label inputsLabel, hint;

    InternalChoiceButtonsBinding binding { node.getSelectParameter(), { &buttons[0], &buttons[1], &buttons[2], &buttons[3] }, 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABSwitchEditor)
};
}

juce::AudioProcessorEditor* ABSwitchNode::createEditor()
{
    return new ABSwitchEditor (*this);
}
