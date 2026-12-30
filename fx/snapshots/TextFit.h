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
#include <map>
#include <set>
#include "ScalingEditor.h"

/**
    Finds text that's cut short in an effect's window: every value each visible slider's text box
    can show, each choice of a combo box, and labels' and buttons' text, laid out as they're drawn.
    Looks in the wide and narrow layouts, stretched each way if they can be, and in the live
    controls' one and two rows, with each pair of the effect's switches and choices in
    every combination. Text painted directly, e.g. on a graph, isn't seen.
*/
class TextFitCheck
{
public:
    TextFitCheck (juce::AudioProcessor& p, const juce::String& effectName) : processor (p), effect (effectName) {}

    /** The number of texts that don't fit, each printed once. */
    int run()
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());
        if (editor == nullptr)
            return 0;

        checkStates (*editor);

        processor.editorBeingDeleted (editor.get());
        editor = nullptr;

        std::printf ("%s: %d texts checked, %s\n", effect.toRawUTF8(), (int) seen.size(), worst.empty() ? "ok" : "CUT SHORT");
        for (const auto& [where, problem] : worst)
            std::printf ("    %s: \"%s\" needs %d px, has %d (%s)\n", where.toRawUTF8(), problem.text.toRawUTF8(),
                         problem.needed, problem.available, problem.state.toRawUTF8());
        return (int) worst.size();
    }

private:
    struct Problem
    {
        juce::String text, state;
        int needed = 0, available = 0;
    };

    /** Every state in every layout: the layouts inside, as a state has to be waited for. */
    void checkStates (juce::AudioProcessorEditor& editor)
    {
        const auto size = editor.getBounds();
        std::vector<juce::AudioProcessorParameter*> choices;
        for (auto* p : processor.getParameters())
            if (p->getNumSteps() >= 2 && p->getNumSteps() <= 24 && (p->isDiscrete() || p->isBoolean()))
                choices.push_back (p);

        settle();
        checkLayouts (editor, size, "as opened");

        for (size_t a = 0; a < choices.size(); ++a)
            forEachStep (*choices[a], [&] (const juce::String& first)
            {
                settle();
                checkLayouts (editor, size, first);
                for (size_t b = a + 1; b < choices.size(); ++b)
                    forEachStep (*choices[b], [&] (const juce::String& second)
                    {
                        settle();
                        checkLayouts (editor, size, first + ", " + second);
                    });
            });
    }

    void checkLayouts (juce::AudioProcessorEditor& editor, juce::Rectangle<int> size, const juce::String& state)
    {
        const auto checkAt = [&] (const char* name, int width, int height)
        {
            layout = name;
            editor.setSize (width, height);
            check (editor, state);
        };

        checkAt ("narrow", juce::jmax (180, size.getWidth() * 6 / 10), size.getHeight() * 14 / 10);

        if (auto* scaling = dynamic_cast<Curve::ScalingEditor*> (&editor))
        {
            if (scaling->canStretch())
            {
                checkAt ("longer", size.getWidth() * 2, size.getHeight());
                checkAt ("taller", size.getWidth(), size.getHeight() * 2);
            }

            if (scaling->getSupportedView (Curve::WindowView::live) == Curve::WindowView::live)
            {
                const auto view = scaling->getView();
                scaling->setView (Curve::WindowView::live);
                const auto live = scaling->getViewSize (Curve::WindowView::live);
                checkAt ("live", live.x, live.y);
                checkAt ("live, two rows", live.x, 4 * live.x);
                scaling->setView (view);
            }
        }

        checkAt ("wide", size.getWidth(), size.getHeight());
    }

    template <typename Callback>
    static void forEachStep (juce::AudioProcessorParameter& p, Callback&& callback)
    {
        const float original = p.getValue();
        const int steps = p.getNumSteps();
        for (int i = 0; i < steps; ++i)
        {
            const float value = (float) i / (float) (steps - 1);
            p.setValueNotifyingHost (value);
            callback (p.getName (64) + " " + p.getText (value, 64));
        }
        p.setValueNotifyingHost (original);
    }

    /** Lets the controls follow the parameters: the windows' timers do it, the slowest 10 times a
        second. Less, and a fast Mac never sees the controls that a mode shows. */
    static void settle()    { juce::MessageManager::getInstance()->runDispatchLoopUntil (110); }

    //==============================================================================
    void check (juce::Component& c, const juce::String& state)
    {
        for (auto* child : c.getChildren())
        {
            if (! child->isVisible() || child->getBounds().isEmpty())
                continue;

            if (auto* slider = dynamic_cast<juce::Slider*> (child))
                checkSlider (*slider, state);
            else if (auto* box = dynamic_cast<juce::ComboBox*> (child))
                checkComboBox (*box, state);
            else if (auto* label = dynamic_cast<juce::Label*> (child))
                checkLabel (*label, label->getText(), "Label \"" + label->getText() + "\"", state);
            else if (auto* button = dynamic_cast<juce::TextButton*> (child))
                checkTextButton (*button, state);
            else if (auto* toggle = dynamic_cast<juce::ToggleButton*> (child))
                checkToggle (*toggle, state);
            else
                check (*child, state);
        }
    }

    void checkSlider (juce::Slider& slider, const juce::String& state)
    {
        for (auto* child : slider.getChildren())
            if (auto* label = dynamic_cast<juce::Label*> (child); label != nullptr && label->isVisible() && ! label->getBounds().isEmpty())
            {
                const auto name = nameOf (slider);

                // Every value it can stop at, unless there are very many
                const double interval = slider.getInterval(), length = slider.getMaximum() - slider.getMinimum();
                const int count = interval > 0.0 ? (int) juce::jlimit (1.0, 1000.0, std::ceil (length / interval - 1e-6)) : 1000;
                for (int i = 0; i <= count; ++i)
                    checkLabel (*label, slider.getTextFromValue (slider.getNormalisableRange().snapToLegalValue (slider.proportionOfLengthToValue ((double) i / count))), name, state);
            }
    }

    void checkComboBox (juce::ComboBox& box, const juce::String& state)
    {
        for (auto* child : box.getChildren())
            if (auto* label = dynamic_cast<juce::Label*> (child))
                for (int i = 0; i < box.getNumItems(); ++i)
                    checkLabel (*label, box.getItemText (i), "Menu " + nameOf (box), state);
    }

    void checkLabel (juce::Label& label, const juce::String& text, const juce::String& where, const juce::String& state)
    {
        auto& look = label.getLookAndFeel();
        const auto font = look.getLabelFont (label);
        const auto area = look.getLabelBorderSize (label).subtractedFrom (label.getLocalBounds());
        checkText (text, font, area.getWidth(), area.getHeight(), juce::jmax (1, (int) ((float) area.getHeight() / font.getHeight())),
                   label.getMinimumHorizontalScale(), where, state);
    }

    // As LookAndFeel_V2::drawButtonText()
    void checkTextButton (juce::TextButton& button, const juce::String& state)
    {
        const auto font = button.getLookAndFeel().getTextButtonFont (button, button.getHeight());
        const int yIndent = juce::jmin (4, button.proportionOfHeight (0.3f));
        const int cornerSize = juce::jmin (button.getHeight(), button.getWidth()) / 2;
        const int fontHeight = juce::roundToInt (font.getHeight() * 0.6f);
        const int left = juce::jmin (fontHeight, 2 + cornerSize / (button.isConnectedOnLeft() ? 4 : 2));
        const int right = juce::jmin (fontHeight, 2 + cornerSize / (button.isConnectedOnRight() ? 4 : 2));
        checkText (button.getButtonText(), font, button.getWidth() - left - right, button.getHeight() - yIndent * 2, 2,
                   0.0f, "Button \"" + button.getButtonText() + "\"", state);
    }

    // As CurveLookAndFeel::drawToggleButton()
    void checkToggle (juce::ToggleButton& button, const juce::String& state)
    {
        checkText (button.getButtonText(), juce::FontOptions (13.5f), button.getWidth() - 33 - 2, button.getHeight(), 10,
                   0.0f, "Switch \"" + button.getButtonText() + "\"", state);
    }

    //==============================================================================
    void checkText (const juce::String& text, const juce::Font& font, int width, int height, int lines, float scale,
                    const juce::String& where, const juce::String& state)
    {
        if (text.trim().isEmpty()
             || ! seen.insert (where + "|" + text + "|" + juce::String (width) + "|" + juce::String (height) + "|" + juce::String (font.getHeight())).second)
            return;

        // Laid out as it's drawn: cut short, it has fewer of its own characters, and an ellipsis
        juce::GlyphArrangement glyphs;
        glyphs.addFittedText (font, text, 0.0f, 0.0f, (float) juce::jmax (0, width), (float) height, juce::Justification::centred, lines, scale);
        juce::String drawn;
        for (int i = 0; i < glyphs.getNumGlyphs(); ++i)
            if (! glyphs.getGlyph (i).isWhitespace())
                drawn << juce::String::charToString (glyphs.getGlyph (i).getCharacter());

        if (drawn == text.removeCharacters (" \t\r\n"))
            return;

        const int needed = juce::roundToInt (std::ceil (juce::GlyphArrangement::getStringWidth (font, text)));
        auto& problem = worst[where + ", " + layout];
        if (needed - width > problem.needed - problem.available)
            problem = { text, state, needed, width };
    }

    /** A control's name: the text of the label over or under it, if there's one. */
    static juce::String nameOf (const juce::Component& c)
    {
        juce::String nearest;
        int distance = 60;
        if (auto* parent = c.getParentComponent())
            for (auto* sibling : parent->getChildren())
                if (auto* label = dynamic_cast<juce::Label*> (sibling); label != nullptr && label->isVisible() && label->getText().isNotEmpty())
                {
                    const int away = std::abs (label->getBounds().getCentreX() - c.getBounds().getCentreX())
                                   + juce::jmin (std::abs (label->getBottom() - c.getY()), std::abs (label->getY() - c.getBottom()));
                    if (away < distance)
                    {
                        distance = away;
                        nearest = label->getText();
                    }
                }
        return nearest.isNotEmpty() ? nearest : c.getName().isNotEmpty() ? c.getName() : "at " + c.getBounds().toString();
    }

    juce::AudioProcessor& processor;
    const juce::String effect;
    juce::String layout;
    std::set<juce::String> seen;
    std::map<juce::String, Problem> worst;
};
