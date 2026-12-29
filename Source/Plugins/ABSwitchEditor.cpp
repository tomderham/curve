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

// The A/B Switch's window: on and off in the title row, a large button for each input or output, A to D, and how
// many; the A to D (or 1 to 4) keys switch too, and Space goes back to
// the one before. Made small, it's one button that shows the choice and steps through them.

#include "ABSwitchNode.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"

namespace
{
// Quieter than the app's accent, as the window's often left on screen: ice blue on dark slate
const juce::Colour tileTop { 0xff2b3a47 }, tileBottom { 0xff1f2a34 }, tileEdge { 0xff456073 }, tileText { 0xffb4dcee };

/** A choice's button: its name, with its letter, which is its key, above; or its letter alone.
    Double-clicked or right-clicked, it can be renamed. */
class ChoiceButton final : public juce::TextButton
{
public:
    std::function<void()> onRename;

    void setNames (const juce::String& newLetter, const juce::String& newName)
    {
        if (newLetter == letter && newName == name)
            return;
        letter = newLetter;
        name = newName;
        setTitle (name.isNotEmpty() ? name : letter);
        repaint();
    }

    void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
    {
        getLookAndFeel().drawButtonBackground (g, *this, findColour (getToggleState() ? buttonOnColourId : buttonColourId), isHighlighted, isDown);

        const auto colour = findColour (getToggleState() ? textColourOnId : textColourOffId);
        const auto area = getLocalBounds().reduced (6, 4);
        g.setColour (colour);
        g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText (name.isNotEmpty() ? name : letter, area, juce::Justification::centred, 3, 0.8f);

        if (name.isNotEmpty())
        {
            g.setColour (colour.withMultipliedAlpha (0.65f));
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (letter, area, juce::Justification::centredTop);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            juce::TextButton::mouseDown (e);
        else if (onRename != nullptr)
            onRename();
    }

    void mouseDrag (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu()) juce::TextButton::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override     { if (! e.mods.isPopupMenu()) juce::TextButton::mouseUp (e); }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() && onRename != nullptr)
            onRename();
    }

private:
    juce::String letter, name;
};

/** The choice, large, with a dot for each: a click goes on to the next. */
class CycleButton final : public juce::Button
{
public:
    CycleButton() : juce::Button ("Next") {}

    /** Called for a right-click, which then doesn't press it. */
    std::function<void()> onMenu;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            juce::Button::mouseDown (e);
        else if (onMenu != nullptr)
            onMenu();
    }

    void mouseDrag (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu()) juce::Button::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override     { if (! e.mods.isPopupMenu()) juce::Button::mouseUp (e); }

    void show (int newChoice, int newCount, const juce::String& newName)
    {
        if (newChoice == choice && newCount == count && newName == name)
            return;
        choice = newChoice;
        count = newCount;
        name = newName;
        setTitle (name);
        repaint();
    }

    void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
    {
        auto area = getLocalBounds().toFloat().reduced (0.5f);
        const float brightness = isDown ? 0.85f : isHighlighted ? 1.15f : 1.0f;
        g.setGradientFill (juce::ColourGradient::vertical (tileTop.withMultipliedBrightness (brightness), area.getY(),
                                                           tileBottom.withMultipliedBrightness (brightness), area.getBottom()));
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (tileEdge.withMultipliedBrightness (brightness));
        g.drawRoundedRectangle (area, 6.0f, 1.0f);

        const auto dots = area.removeFromBottom (18.0f);
        g.setColour (tileText);
        // As large as fits: a letter fills it, a name goes on two lines if it has to
        const auto text = area.reduced (5.0f, 0.0f);
        const auto fontOf = [] (float height) { return juce::Font (juce::FontOptions (height).withStyle ("Bold")); };
        const float height = juce::jlimit (16.0f, 54.0f, 54.0f * text.getWidth() / juce::jmax (1.0f, juce::GlyphArrangement::getStringWidth (fontOf (54.0f), name)));
        g.setFont (fontOf (height));
        g.drawFittedText (name, text.toNearestInt(), juce::Justification::centred, height > 16.0f ? 1 : 3, 0.8f);

        constexpr float spacing = 14.0f;
        for (int i = 0; i < count; ++i)
        {
            const float x = dots.getCentreX() + ((float) i - 0.5f * (float) (count - 1)) * spacing;
            g.setColour (tileText.withAlpha (i == choice ? 1.0f : 0.3f));
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ x, dots.getY() + 5.0f }));
        }
    }

private:
    int choice = 0, count = 2;
    juce::String name { "A" };
};

class ABSwitchEditor final : public Curve::ScalingEditor,
                             private juce::Timer
{
public:
    explicit ABSwitchEditor (ABSwitchNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::inTitleRow),
          node (owner)
    {
        setCompactName ("A/B");
        setBaseSizes ({ baseWidth, baseHeight }, {}, { smallWidth, smallHeight });

        titleLabel.setText ("A/B Switch", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        // Space goes back to the last choice, rather than pressing it
        bypassSwitch.setWantsKeyboardFocus (false);
        bypassSwitch.setTooltip ("Turn switching on or off");
        bypassBinding.onParameterChanged = [this] { showBypass(); };

        for (size_t i = 0; i < buttons.size(); ++i)
        {
            auto& b = buttons[i];
            b.onRename = [this, i] { startRenaming ((int) i); };
            b.setColour (juce::TextButton::buttonOnColourId, tileEdge);
            b.setColour (juce::TextButton::textColourOnId, tileText.brighter (0.5f));
            b.setWantsKeyboardFocus (false);
            content.addChildComponent (b);
        }

        cycleButton.setTooltip ("Switch to the next one");
        cycleButton.setWantsKeyboardFocus (false);
        cycleButton.onClick = [this] { node.select ((node.getSelected() + 1) % node.getNumChoices()); };
        cycleButton.onMenu = [this] { showViewMenu(); };
        MidiLearnable::mark (cycleButton);
        content.addAndMakeVisible (cycleButton);
        binding.onParameterChanged = [this] { showCycle(); };

        modeLabel.setFont (juce::FontOptions (12.0f));
        modeLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (modeLabel);

        for (size_t i = 0; i < counts.size(); ++i)
        {
            auto& b = counts[i];
            const int count = ABSwitchNode::minChoices + (int) i;
            b.setButtonText (juce::String (count));
            b.setClickingTogglesState (true);
            b.setRadioGroupId (2);
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < counts.size() ? juce::Button::ConnectedOnRight : 0));
            b.setColour (juce::TextButton::buttonOnColourId, tileEdge);
            b.setColour (juce::TextButton::textColourOnId, tileText.brighter (0.5f));
            b.setWantsKeyboardFocus (false);
            b.onClick = [this, count, &b]
            {
                if (b.getToggleState())
                    node.setNumChoices (count);
                showChoices();
            };
            content.addAndMakeVisible (b);
        }

        matchButton.setColour (juce::TextButton::buttonOnColourId, tileEdge);
        matchButton.setColour (juce::TextButton::textColourOnId, tileText.brighter (0.5f));
        matchButton.setWantsKeyboardFocus (false);
        matchButton.onClick = [this]
        {
            if (node.getMatch() == ABSwitchNode::Match::off)
                node.startMatching();
            else
                node.stopMatching();
            showMatch();
        };
        content.addChildComponent (matchButton);

        nameEditor.setInputRestrictions (ABSwitchNode::maxNameLength);
        nameEditor.setJustification (juce::Justification::centred);
        // As it's typed, so a preset saved, or the window closed, before it's finished has it too
        nameEditor.onTextChange = [this]
        {
            if (renaming >= 0)
                node.setCustomName (renaming, nameEditor.getText());
        };
        nameEditor.onReturnKey = nameEditor.onFocusLost = [this] { finishRenaming (true); };
        nameEditor.onEscapeKey = [this] { finishRenaming (false); };
        content.addChildComponent (nameEditor);

        hint.setFont (juce::FontOptions (11.0f));
        hint.setJustificationType (juce::Justification::centredRight);
        hint.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (hint);

        setWantsKeyboardFocus (true);
        showChoices();
        showBypass();
        openAtBaseSize();
        startTimerHz (5);   // the buses can change elsewhere: a preset, Configure Audio I/O
    }

    ~ABSwitchEditor() override
    {
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        // Small: the one button, and no others
        cycleButton.setBounds ({});
        if (isReduced())
        {
            finishRenaming (true);
            for (auto* c : std::initializer_list<juce::Component*> { &titleLabel, &hint, &matchButton, &buttons[0], &buttons[1], &buttons[2], &buttons[3],
                                                                     &modeLabel, &counts[0], &counts[1], &counts[2] })
                c->setBounds ({});
            cycleButton.setBounds (content.getLocalBounds().reduced (8));
            return;
        }

        constexpr int margin = 12, width = baseWidth - 2 * margin;
        const int n = shown;
        titleLabel.setBounds (10, 10, baseWidth - 20, 20);
        matchButton.setBounds (baseWidth - 34 - 92, 9, 92, 22);     // left of the help button
        for (int i = 0; i < n; ++i)
        {
            const int x0 = margin + width * i / n, x1 = margin + width * (i + 1) / n;
            buttons[(size_t) i].setBounds (x0, 38, x1 - x0, 92);
        }

        if (renaming >= 0)
            nameEditor.setBounds (buttons[(size_t) renaming].getBounds().withSizeKeepingCentre (buttons[(size_t) renaming].getWidth() - 10, 26));

        constexpr int rowY = 144, rowHeight = 22, modeWidth = 58, countWidth = 28;
        modeLabel.setBounds (margin - 4, rowY, modeWidth, rowHeight);
        const int countsX = margin + modeWidth;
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

    /** Small, there's no room for the power button; the choice is dimmed while it's off. */
    juce::Rectangle<int> getBypassArea() const override
    {
        return isReduced() ? juce::Rectangle<int>() : getTitleRowBypassArea();
    }

    void visibilityChanged() override
    {
        if (isShowing())
            grabKeyboardFocus();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        ScalingEditor::mouseDown (e);
    }

private:
    static constexpr int baseWidth = 340, baseHeight = 178, smallWidth = 110, smallHeight = 104;

    void timerCallback() override
    {
        if (node.getNumChoices() != shown || node.getMode() != shownMode || getNames() != shownNames)
            showChoices();
        if (node.getMatch() != shownMatch)
            showMatch();
    }

    juce::StringArray getNames() const
    {
        juce::StringArray names;
        for (int k = 0; k < ABSwitchNode::maxChoices; ++k)
            names.add (node.getCustomName (k));
        return names;
    }

    void showMatch()
    {
        using Match = ABSwitchNode::Match;
        shownMatch = node.getMatch();
        matchButton.setVisible (node.getMode() == ABSwitchNode::Mode::inputs);
        matchButton.setToggleState (shownMatch != Match::off, juce::dontSendNotification);
        matchButton.setButtonText (shownMatch == Match::listening ? "Listening..." : shownMatch == Match::matched ? "Matched" : "Match Levels");

        juce::StringArray trims;
        for (int k = 0; k < node.getNumChoices(); ++k)
            trims.add (node.getDisplayName (k) + " " + juce::String (node.getTrimDb (k), 1) + " dB");

        matchButton.setTooltip (shownMatch == Match::listening ? "Play for a few seconds; click to cancel"
                                : shownMatch == Match::matched ? trims.joinIntoString (", ") + ". Click to undo"
                                                               : "Make the inputs equally loud");
    }

    void showCycle()
    {
        cycleButton.show (node.getSelected(), node.getNumChoices(), node.getDisplayName (node.getSelected()));
    }

    /** Types a choice's name over its button; empty, it has its letter again. */
    void startRenaming (int choice)
    {
        finishRenaming (true);
        renaming = choice;
        nameBefore = node.getCustomName (choice);
        nameEditor.setText (nameBefore, false);
        nameEditor.setTextToShowWhenEmpty (ABSwitchNode::choiceName (choice), Curve::Colours::dimText);
        nameEditor.setVisible (true);
        nameEditor.toFront (false);
        layoutContent();
        nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }

    void finishRenaming (bool keep)
    {
        if (renaming < 0)
            return;

        // First, as hiding the editor takes its focus, which comes back here
        const int choice = std::exchange (renaming, -1);
        const bool hadFocus = nameEditor.hasKeyboardFocus (true);
        nameEditor.setVisible (false);
        node.setCustomName (choice, keep ? nameEditor.getText() : nameBefore);
        showChoices();
        if (hadFocus)
            grabKeyboardFocus();
    }

    /** Bypassed, no choice applies: they're dimmed. */
    void showBypass()
    {
        for (auto& b : buttons)
            b.setAlpha (node.getBypassParam().isOn() ? 0.4f : 1.0f);
        cycleButton.setAlpha (node.getBypassParam().isOn() ? 0.4f : 1.0f);
    }

    void showChoices()
    {
        shown = node.getNumChoices();
        shownMode = node.getMode();
        shownNames = getNames();
        if (renaming >= shown)
            finishRenaming (false);
        const bool outputs = shownMode == ABSwitchNode::Mode::outputs;
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            const auto letter = ABSwitchNode::choiceName ((int) i), name = node.getDisplayName ((int) i);
            buttons[i].setNames (letter, node.getCustomName ((int) i));
            const auto pins = juce::String (2 * i + 1) + "-" + juce::String (2 * i + 2);
            const auto keys = " (key " + letter + " or " + juce::String (i + 1) + "). Double-click to rename";
            buttons[i].setTooltip (outputs ? "Send to " + name + ": output pins " + pins + keys
                                           : "Listen to " + name + ": input pins " + pins + keys);
        }
        modeLabel.setText (outputs ? "Outputs" : "Inputs", juce::dontSendNotification);
        modeLabel.setTooltip ("What it switches between; Configure Audio I/O can change it");
        for (size_t i = 0; i < counts.size(); ++i)
        {
            const auto count = juce::String (ABSwitchNode::minChoices + (int) i);
            counts[i].setTooltip ("Switch between " + count + (outputs ? " outputs" : " inputs"));
        }
        hint.setTooltip ("Press a letter or its number to switch, or Space to go back");

        for (size_t i = 0; i < buttons.size(); ++i)
        {
            buttons[i].setVisible ((int) i < shown);
            buttons[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                          | ((int) i + 1 < shown ? juce::Button::ConnectedOnRight : 0));
        }
        for (size_t i = 0; i < counts.size(); ++i)
            counts[i].setToggleState (ABSwitchNode::minChoices + (int) i == shown, juce::dontSendNotification);

        showCycle();
        showMatch();
        const auto last = ABSwitchNode::choiceName (shown - 1);
        hint.setText (shown <= 2 ? "Keys A, B or Space" : "Keys A-" + last + ", or Space", juce::dontSendNotification);
        layoutContent();
    }

    ABSwitchNode& node;
    int shown = 2;
    ABSwitchNode::Mode shownMode = ABSwitchNode::Mode::inputs;
    std::array<ChoiceButton, ABSwitchNode::maxChoices> buttons;
    std::array<juce::TextButton, ABSwitchNode::maxChoices - ABSwitchNode::minChoices + 1> counts;
    CycleButton cycleButton;
    juce::StringArray shownNames;
    juce::TextButton matchButton;
    ABSwitchNode::Match shownMatch = ABSwitchNode::Match::off;
    int renaming = -1;   // the choice whose name is being typed, if any
    juce::String nameBefore;   // its name until then, for Escape
    juce::TextEditor nameEditor;
    juce::Label titleLabel, modeLabel, hint;

    InternalChoiceButtonsBinding binding { node.getSelectParameter(), { &buttons[0], &buttons[1], &buttons[2], &buttons[3] }, 1 };
    InternalButtonBinding bypassBinding { node.getBypassParam(), bypassSwitch };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABSwitchEditor)
};
}

juce::AudioProcessorEditor* ABSwitchNode::createEditor()
{
    return new ABSwitchEditor (*this);
}
