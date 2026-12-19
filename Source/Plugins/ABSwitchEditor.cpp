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

// The A/B Switch's window: a large button for each input or output, A to D, whether it switches
// inputs or outputs, and how many; the A to D (or 1 to 4) keys switch too, and Space goes back to
// the one before.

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
            b.setButtonText (ABSwitchNode::choiceName ((int) i));
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setWantsKeyboardFocus (false);
            content.addChildComponent (b);
        }

        for (size_t i = 0; i < modes.size(); ++i)
        {
            auto& b = modes[i];
            const auto mode = i == 0 ? ABSwitchNode::Mode::inputs : ABSwitchNode::Mode::outputs;
            b.setButtonText (i == 0 ? "Inputs" : "Outputs");
            b.setClickingTogglesState (true);
            b.setRadioGroupId (3);
            b.setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setTooltip (i == 0 ? "Switch between inputs: play one of them, to compare what's fed the same sound"
                                 : "Switch between outputs: send the input to one of them, the others silent, so effects after them ring out");
            b.setWantsKeyboardFocus (false);
            b.onClick = [this, mode, &b]
            {
                if (b.getToggleState())
                    node.setMode (mode);
                showChoices();
            };
            content.addAndMakeVisible (b);
        }

        for (size_t i = 0; i < counts.size(); ++i)
        {
            auto& b = counts[i];
            const int count = ABSwitchNode::minChoices + (int) i;
            b.setButtonText (juce::String (count));
            b.setClickingTogglesState (true);
            b.setRadioGroupId (2);
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < counts.size() ? juce::Button::ConnectedOnRight : 0));
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setWantsKeyboardFocus (false);
            b.onClick = [this, count, &b]
            {
                if (b.getToggleState())
                    node.setNumChoices (count);
                showChoices();
            };
            content.addAndMakeVisible (b);
        }

        hint.setFont (juce::FontOptions (11.0f));
        hint.setJustificationType (juce::Justification::centredRight);
        hint.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (hint);

        setWantsKeyboardFocus (true);
        showChoices();
        openAtBaseSize();
        startTimerHz (5);   // the buses can change elsewhere: a preset, Configure Audio I/O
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

        constexpr int rowY = 118, rowHeight = 22, modeWidth = 56, countWidth = 28;
        for (size_t i = 0; i < modes.size(); ++i)
            modes[i].setBounds (margin + modeWidth * (int) i, rowY, modeWidth, rowHeight);
        const int countsX = margin + modeWidth * (int) modes.size() + 6;
        for (size_t i = 0; i < counts.size(); ++i)
            counts[i].setBounds (countsX + countWidth * (int) i, rowY, countWidth, rowHeight);
        const int hintX = countsX + countWidth * (int) counts.size() + 6;
        hint.setBounds (hintX, rowY, margin + width - hintX, rowHeight);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
        int input = -1;
        if (c >= 'a' && c < 'a' + ABSwitchNode::maxChoices)
            input = (int) (c - 'a');
        else if (c >= '1' && c < '1' + ABSwitchNode::maxChoices)
            input = (int) (c - '1');
        if (input >= 0)
        {
            if (input < node.getNumChoices())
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
    static constexpr int baseWidth = 340, baseHeight = 152;

    void timerCallback() override
    {
        if (node.getNumChoices() != shown || node.getMode() != shownMode)
            showChoices();
    }

    void showChoices()
    {
        shown = node.getNumChoices();
        shownMode = node.getMode();
        const bool outputs = shownMode == ABSwitchNode::Mode::outputs;
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            const auto name = ABSwitchNode::choiceName ((int) i);
            const auto pins = juce::String (2 * i + 1) + "-" + juce::String (2 * i + 2);
            const auto keys = " (key " + name + " or " + juce::String (i + 1) + ")";
            buttons[i].setTooltip (outputs ? "Send to " + name + ": output pins " + pins + keys
                                           : "Listen to " + name + ": what's connected to input pins " + pins + keys);
        }
        modes[0].setToggleState (! outputs, juce::dontSendNotification);
        modes[1].setToggleState (outputs, juce::dontSendNotification);
        for (size_t i = 0; i < counts.size(); ++i)
        {
            const auto count = juce::String (ABSwitchNode::minChoices + (int) i);
            counts[i].setTooltip (outputs ? "Route to " + count + " outputs; a new one starts unconnected, and a removed one's connections go"
                                          : "Compare " + count + " inputs; a new one starts unconnected, and a removed one's connections go");
        }
        hint.setTooltip (outputs ? "A to D, or 1 to 4, choose an output; Space goes back to the one before"
                                 : "A to D, or 1 to 4, choose an input; Space goes back to the one before");

        for (size_t i = 0; i < buttons.size(); ++i)
        {
            buttons[i].setVisible ((int) i < shown);
            buttons[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                          | ((int) i + 1 < shown ? juce::Button::ConnectedOnRight : 0));
        }
        for (size_t i = 0; i < counts.size(); ++i)
            counts[i].setToggleState (ABSwitchNode::minChoices + (int) i == shown, juce::dontSendNotification);

        const auto last = ABSwitchNode::choiceName (shown - 1);
        hint.setText (shown <= 2 ? "Keys A, B or Space" : "Keys A-" + last + ", or Space", juce::dontSendNotification);
        layoutContent();
    }

    ABSwitchNode& node;
    int shown = 2;
    ABSwitchNode::Mode shownMode = ABSwitchNode::Mode::inputs;
    std::array<juce::TextButton, ABSwitchNode::maxChoices> buttons;
    std::array<juce::TextButton, 2> modes;
    std::array<juce::TextButton, ABSwitchNode::maxChoices - ABSwitchNode::minChoices + 1> counts;
    juce::Label hint;

    InternalChoiceButtonsBinding binding { node.getSelectParameter(), { &buttons[0], &buttons[1], &buttons[2], &buttons[3] }, 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABSwitchEditor)
};
}

juce::AudioProcessorEditor* ABSwitchNode::createEditor()
{
    return new ABSwitchEditor (*this);
}
