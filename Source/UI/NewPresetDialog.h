#pragma once

#include <JuceHeader.h>
#include "CurveColours.h"
#include "../Plugins/PresetTemplate.h"

/** What New Preset asks: what the preset starts with, and, if there's something to lose, whether to
    save it first. */
class NewPresetDialog final : public juce::Component
{
public:
    enum class Action { cancel, create, saveFirst };

    /** Without a warning, there's nothing to save. */
    NewPresetDialog (Curve::PresetTemplate selected, bool hasParametricEQ, const juce::String& warning)
        : canLoseChanges (warning.isNotEmpty())
    {
        titleLabel.setText ("Start With", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        titleLabel.setColour (juce::Label::textColourId, juce::Colours::white);
        titleLabel.setBorderSize ({});
        addAndMakeVisible (titleLabel);

        for (auto* card : cards)
        {
            card->setToggleState (card->start == selected, juce::dontSendNotification);

            // Not one at a time by Tab: the arrow keys choose, and Return is the main button
            card->setWantsKeyboardFocus (false);
            addAndMakeVisible (card);
        }

        if (! hasParametricEQ)
        {
            systemSound.setEnabled (false);
            systemSound.setText ("Needs Apple's Parametric EQ (AUNBandEQ), which wasn't found on this Mac.");
        }

        warningLabel.setText (warning, juce::dontSendNotification);
        warningLabel.setFont (juce::FontOptions (12.0f));
        warningLabel.setColour (juce::Label::textColourId, Curve::Colours::warning);
        warningLabel.setJustificationType (juce::Justification::topLeft);
        warningLabel.setMinimumHorizontalScale (1.0f);
        warningLabel.setBorderSize ({});
        addChildComponent (warningLabel);
        warningLabel.setVisible (canLoseChanges);

        cancelButton.onClick = [this] { finish (Action::cancel); };
        createButton.onClick = [this] { finish (Action::create); };
        saveButton.onClick   = [this] { finish (Action::saveFirst); };

        createButton.setButtonText (canLoseChanges ? "Discard and Create" : "Create");

        // The one Return presses, which never discards anything
        auto& main = canLoseChanges ? saveButton : createButton;
        main.setColour (juce::TextButton::buttonColourId, Curve::Colours::accent);
        main.setColour (juce::TextButton::textColourOffId, juce::Colours::white);

        addAndMakeVisible (cancelButton);
        addAndMakeVisible (createButton);
        addChildComponent (saveButton);
        saveButton.setVisible (canLoseChanges);

        setWantsKeyboardFocus (true);
        setSize (500, 2 * marginY + 24 + 10 + (int) cards.size() * (cardHeight + cardGap)
                        + (canLoseChanges ? 4 + warningHeight : 0) + 8 + buttonHeight);
    }

    /** Called once, with the template chosen. The window closing by itself is a cancel, without a call. */
    std::function<void (Action, Curve::PresetTemplate)> onChosen;

    Curve::PresetTemplate getSelected() const
    {
        for (auto* card : cards)
            if (card->getToggleState())
                return card->start;

        return Curve::PresetTemplate::blank;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, marginY);
        titleLabel.setBounds (r.removeFromTop (24));
        r.removeFromTop (10);

        for (auto* card : cards)
        {
            card->setBounds (r.removeFromTop (cardHeight));
            r.removeFromTop (cardGap);
        }

        auto buttons = r.removeFromBottom (buttonHeight);

        if (canLoseChanges)
        {
            r.removeFromTop (4);
            warningLabel.setBounds (r.removeFromTop (warningHeight));
            saveButton.setBounds (buttons.removeFromRight (150));
            buttons.removeFromRight (8);
        }

        createButton.setBounds (buttons.removeFromRight (canLoseChanges ? 150 : 90));
        buttons.removeFromRight (8);
        cancelButton.setBounds (buttons.removeFromRight (80));
    }

    void parentHierarchyChanged() override  { if (isShowing()) grabKeyboardFocus(); }
    void visibilityChanged() override       { if (isShowing()) grabKeyboardFocus(); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::returnKey)
        {
            finish (canLoseChanges ? Action::saveFirst : Action::create);
            return true;
        }

        if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
        {
            step (key == juce::KeyPress::downKey ? 1 : -1);
            return true;
        }

        return false;
    }

private:
    //==============================================================================
    /** One template: a drawing of its nodes, its name and what it's for. A radio button. */
    struct Card final : public juce::ToggleButton
    {
        Card (Curve::PresetTemplate t, const juce::String& name, const juce::String& description)
            : juce::ToggleButton (name), start (t)
        {
            setRadioGroupId (1);
            setClickingTogglesState (true);
            setText (description);
        }

        void setText (const juce::String& description)
        {
            text = description;
            setDescription (description);   // for VoiceOver
        }

        void paintButton (juce::Graphics& g, bool highlighted, bool) override
        {
            const auto area = getLocalBounds().toFloat().reduced (1.0f);
            const bool on = getToggleState();

            if (! isEnabled())
                g.beginTransparencyLayer (0.45f);

            g.setColour (on ? Curve::Colours::accent.withAlpha (0.16f) : highlighted ? Curve::Colours::control : Curve::Colours::surface);
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (on ? Curve::Colours::accent : Curve::Colours::edge);
            g.drawRoundedRectangle (area, 6.0f, on ? 2.0f : 1.0f);

            auto r = getLocalBounds().reduced (12, 9);
            drawNodes (g, r.removeFromLeft (92).toFloat());
            r.removeFromLeft (14);

            g.setColour (Curve::Colours::text);
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText (getButtonText(), r.removeFromTop (20), juce::Justification::centredLeft);

            g.setColour (Curve::Colours::text.withAlpha (0.7f));
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText (text, r, juce::Justification::topLeft, 2, 1.0f);

            if (! isEnabled())
                g.endTransparencyLayer();
        }

        void drawNodes (juce::Graphics& g, juce::Rectangle<float> r) const
        {
            const auto node = [&g] (juce::Point<float> centre, juce::Colour colour)
            {
                const auto box = juce::Rectangle<float> (38.0f, 12.0f).withCentre (centre);
                g.setColour (Curve::Colours::control.brighter (0.15f));
                g.fillRoundedRectangle (box, 2.5f);
                g.setColour (colour);
                g.fillRoundedRectangle (box.withWidth (4.0f), 2.0f);
            };

            const auto x = r.getCentreX(), top = r.getY() + 7.0f, middle = r.getCentreY(), bottom = r.getBottom() - 7.0f;

            if (start == Curve::PresetTemplate::systemSoundEQ)
            {
                g.setColour (Curve::Colours::audioWire);

                for (const auto dx : { -5.0f, 5.0f })
                    g.drawLine (x + dx, top, x + dx, bottom, 1.2f);

                node ({ x, top }, Curve::Colours::nodeInterface);
                node ({ x, middle }, Curve::Colours::nodeExternal);
                node ({ x, bottom }, Curve::Colours::nodeInterface);
                return;
            }

            node ({ x - 24.0f, top }, Curve::Colours::nodeInterface);
            node ({ x + 24.0f, top }, Curve::Colours::nodeInterface);
            node ({ x, bottom }, start == Curve::PresetTemplate::withMaster ? Curve::Colours::nodeInternal : Curve::Colours::nodeInterface);
        }

        const Curve::PresetTemplate start;
        juce::String text;
    };

    void step (int delta)
    {
        for (int i = 0; i < (int) cards.size(); ++i)
        {
            if (! cards[(size_t) i]->getToggleState())
                continue;

            for (int next = i + delta; next >= 0 && next < (int) cards.size(); next += delta)
            {
                if (cards[(size_t) next]->isEnabled())
                {
                    cards[(size_t) next]->setToggleState (true, juce::sendNotification);
                    return;
                }
            }

            return;
        }
    }

    void finish (Action action)
    {
        if (auto callback = std::exchange (onChosen, nullptr))
            callback (action, getSelected());
    }

    static constexpr int marginY = 16, cardHeight = 74, cardGap = 8, warningHeight = 50, buttonHeight = 32;

    const bool canLoseChanges;
    juce::Label titleLabel, warningLabel;

    Card blank { Curve::PresetTemplate::blank, "Blank",
                 "Inputs and Audio Output, not connected. Add plug-ins and connect them yourself." };
    Card withMaster { Curve::PresetTemplate::withMaster, "Blank, with Master",
                      "Sends to the master, so it shares headphone or speaker correction with your other presets." };
    Card systemSound { Curve::PresetTemplate::systemSoundEQ, "System Sound with EQ",
                       "Interface Loopback through an EQ, to correct what your Mac plays for your headphones or room. Starts straight away." };
    const std::array<Card*, 3> cards { &blank, &withMaster, &systemSound };

    juce::TextButton cancelButton { "Cancel" }, createButton, saveButton { "Save As Preset..." };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NewPresetDialog)
};
