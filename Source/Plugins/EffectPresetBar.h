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
#include "EffectPresets.h"
#include "EffectHelp.h"
#include "../UI/CurveColours.h"

namespace Curve
{

//==============================================================================
/**
    The bar along the top of an effect's window, either side of its title: its presets on the left,
    with buttons to step through them, and a help button on the right. See ScalingEditor.

    It lets clicks through between its buttons, to the title under it.
*/
class EffectPresetBar final : public juce::Component,
                              private juce::ChangeListener,
                              private juce::Timer
{
public:
    /** Either may be missing: presets for an effect without them, the help for no guide. */
    EffectPresetBar (EffectPresets* effectPresets, juce::String effectName)
        : presets (effectPresets), name (std::move (effectName))
    {
        setInterceptsMouseClicks (false, true);

        if (presets != nullptr)
        {
            for (auto* b : { &previous, &next })
            {
                b->setColour (juce::TextButton::buttonColourId, Colours::control);
                addAndMakeVisible (*b);
            }
            previous.setTooltip ("The previous preset");
            next.setTooltip ("The next preset");
            previous.onClick = [this] { step (-1); };
            next.onClick = [this] { step (1); };

            menu.setColour (juce::TextButton::buttonColourId, Colours::control);
            menu.setColour (juce::TextButton::textColourOffId, Colours::text);
            menu.setTooltip ("Load or save a preset");
            menu.onClick = [this] { showMenu(); };
            addAndMakeVisible (menu);

            presets->addChangeListener (this);
            update();
            startTimerHz (4);
        }

        if (EffectHelp::handler() != nullptr)
        {
            help.setTooltip ("Open the guide for " + name);
            help.onClick = [anchor = EffectHelp::anchorFor (name)]
            {
                if (auto& h = EffectHelp::handler())
                    h (anchor);
            };
            addAndMakeVisible (help);
        }
    }

    ~EffectPresetBar() override
    {
        if (presets != nullptr)
            presets->removeChangeListener (this);
    }

    /** Narrow: the preset menu as a button alone, without the name, and no stepping. */
    void setNarrow (bool shouldBeNarrow)
    {
        if (narrow != shouldBeNarrow)
        {
            narrow = shouldBeNarrow;
            update();
            resized();
        }
    }

    void resized() override
    {
        auto area = getLocalBounds();

        help.setBounds (area.removeFromRight (area.getHeight()).reduced (1));

        if (presets == nullptr)
            return;

        previous.setVisible (! narrow);
        next.setVisible (! narrow);

        if (narrow)
        {
            menu.setBounds (area.removeFromLeft (28));
            return;
        }

        previous.setBounds (area.removeFromLeft (18));
        area.removeFromLeft (2);
        next.setBounds (area.removeFromLeft (18));
        area.removeFromLeft (4);
        // As wide as there's room for before the title, centred over the window as the effects
        // draw it (13 pt, bold), up to a width that suits any preset's name
        const auto titleWidth = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (13.0f).withStyle ("Bold"), name);
        const int roomBeforeTitle = getWidth() / 2 - titleWidth / 2 - 12 - area.getX();
        menu.setBounds (area.removeFromLeft (juce::jlimit (90, 200, roomBeforeTitle)));
    }

private:
    //==============================================================================
    /** The help button: a "?" in a circle. */
    struct HelpButton final : public juce::Button
    {
        HelpButton() : juce::Button ("Help") {}

        void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.5f);
            const auto circle = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight()));
            g.setColour (Colours::control.brighter (isDown ? 0.3f : isHighlighted ? 0.18f : 0.0f));
            g.fillEllipse (circle);
            g.setColour (Colours::edge);
            g.drawEllipse (circle, 1.0f);
            g.setColour (isHighlighted ? Colours::text : Colours::dimText);
            g.setFont (juce::FontOptions (circle.getHeight() * 0.68f).withStyle ("Bold"));
            g.drawText ("?", circle.translated (0.0f, 0.5f), juce::Justification::centred, false);
        }
    };

    //==============================================================================
    /** The preset menu's button: the preset's name on the left, the menu's arrow on the right. */
    struct PresetButton final : public juce::Button
    {
        PresetButton() : juce::Button ("Presets") {}

        void setPreset (const juce::String& presetName, bool arrowOnly)
        {
            if (presetName != text || arrowOnly != onlyArrow)
            {
                text = presetName;
                onlyArrow = arrowOnly;
                repaint();
            }
        }

        void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
        {
            auto& lf = getLookAndFeel();
            lf.drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), isHighlighted, isDown);

            auto area = getLocalBounds().reduced (8, 0);
            const auto arrow = onlyArrow ? area : area.removeFromRight (10);
            g.setColour (findColour (juce::TextButton::textColourOffId));

            juce::Path triangle;
            const auto centre = arrow.toFloat().getCentre();
            triangle.addTriangle (centre.x - 3.5f, centre.y - 2.0f, centre.x + 3.5f, centre.y - 2.0f, centre.x, centre.y + 2.5f);
            g.fillPath (triangle);

            if (! onlyArrow)
            {
                area.removeFromRight (4);
                g.setFont (lf.getTextButtonFont (dummy, getHeight()));
                g.drawText (text, area, juce::Justification::centredLeft, true);
            }
        }

    private:
        juce::String text;
        bool onlyArrow = false;
        juce::TextButton dummy;     // for the look's button font
    };

    //==============================================================================
    void changeListenerCallback (juce::ChangeBroadcaster*) override { update(); }

    // A control moved by MIDI, on the audio thread, only sets it (see EffectPresets)
    void timerCallback() override
    {
        if (presets->isModified() != shownModified)
            update();
    }

    void update()
    {
        if (presets == nullptr)
            return;

        shownModified = presets->isModified();
        auto current = presets->getCurrentName();
        if (current.isEmpty())
            current = "Presets";
        else if (shownModified)
            current << " *";

        menu.setPreset (current, narrow);
        // The whole name, which a narrow window cuts short
        menu.setTooltip ((presets->getCurrentName().isEmpty() ? juce::String ("Presets") : current)
                         + ": load or save a preset");
    }

    /** Every preset, factory then user, as (isUser, name). */
    std::vector<std::pair<bool, juce::String>> allPresets() const
    {
        std::vector<std::pair<bool, juce::String>> all;
        for (int i = 0; i < presets->getNumFactory(); ++i)
            all.emplace_back (false, presets->getFactoryName (i));
        for (const auto& n : presets->getUserNames())
            all.emplace_back (true, n);
        return all;
    }

    void step (int direction)
    {
        const auto all = allPresets();
        if (all.empty())
            return;

        const auto currentName = presets->getCurrentName();
        const bool currentIsUser = presets->isCurrentUserPreset();
        int index = -1;
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].first == currentIsUser && all[i].second == currentName)
                index = (int) i;

        // From none loaded: forward to the first, back to the last
        const int count = (int) all.size();
        int target = index < 0 ? (direction > 0 ? 0 : count - 1) : (index + direction + count) % count;

        // Past any that can't be read
        for (int tried = 0; tried < count && ! load (all[(size_t) target]); ++tried)
            target = (target + direction + count) % count;
    }

    bool load (const std::pair<bool, juce::String>& preset)
    {
        if (preset.first)
            return presets->loadUser (preset.second);

        for (int i = 0; i < presets->getNumFactory(); ++i)
        {
            if (presets->getFactoryName (i) == preset.second)
            {
                presets->loadFactory (i);
                return true;
            }
        }

        return false;
    }

    void loadUser (const juce::String& preset)
    {
        if (! presets->loadUser (preset))
            juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Cannot Load Preset",
                                                         "\"" + preset + "\" couldn't be read as a preset for " + name + ".");
    }

    void showMenu()
    {
        const auto currentName = presets->getCurrentName();
        const bool currentIsUser = presets->isCurrentUserPreset();

        juce::PopupMenu m;
        m.addSectionHeader ("Factory Presets");
        for (int i = 0; i < presets->getNumFactory(); ++i)
        {
            const auto n = presets->getFactoryName (i);
            m.addItem (n, true, ! currentIsUser && n == currentName, [safe = SafePointer (this), i]
            {
                if (safe != nullptr)
                    safe->presets->loadFactory (i);
            });
        }

        m.addSectionHeader ("User Presets");
        const auto userNames = presets->getUserNames();
        if (userNames.isEmpty())
            m.addItem ("None saved yet", false, false, nullptr);
        for (const auto& n : userNames)
            m.addItem (n, true, currentIsUser && n == currentName, [safe = SafePointer (this), n]
            {
                if (safe != nullptr)
                    safe->loadUser (n);
            });

        m.addSeparator();
        m.addItem ("Save", currentIsUser && presets->isModified(), false, [safe = SafePointer (this), currentName]
        {
            if (safe != nullptr)
                safe->presets->saveUser (currentName);
        });
        m.addItem ("Save As...", [safe = SafePointer (this)] { if (safe != nullptr) safe->saveAs(); });
        m.addItem ("Rename...", currentIsUser, false, [safe = SafePointer (this), currentName]
        {
            if (safe != nullptr)
                safe->rename (currentName);
        });
        m.addItem ("Delete", currentIsUser, false, [safe = SafePointer (this), currentName]
        {
            if (safe != nullptr)
                safe->confirmDelete (currentName);
        });
        m.addSeparator();
        m.addItem ("Show User Presets in Finder", [safe = SafePointer (this)]
        {
            if (safe != nullptr)
            {
                const auto folder = safe->presets->getUserFolder();
                folder.createDirectory();
                folder.startAsProcess();
            }
        });

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menu));
    }

    //==============================================================================
    /** Asks for a name, then calls back with it, trimmed, unless cancelled. */
    void askForName (const juce::String& title, const juce::String& message, const juce::String& initial,
                     const juce::String& confirm, std::function<void (const juce::String&)> onName)
    {
        auto* window = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor ("name", initial);
        window->addButton (confirm, 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        // The window is deleted only after this callback, so it can still be read here
        window->enterModalState (true, juce::ModalCallbackFunction::create ([window, callback = std::move (onName)] (int result)
        {
            const auto text = window->getTextEditorContents ("name").trim();
            if (result == 1 && text.isNotEmpty())
                callback (text);
        }), true);
    }

    void saveAs()
    {
        const auto initial = presets->isCurrentUserPreset() ? presets->getCurrentName() : juce::String();

        askForName ("Save Preset", "A name for these " + name + " settings:", initial, "Save",
                    [safe = SafePointer (this)] (const juce::String& newName)
        {
            if (safe == nullptr)
                return;

            if (! safe->presets->getUserFile (newName).existsAsFile())
            {
                safe->save (newName);
                return;
            }

            const auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Replace \"" + newName + "\"?",
                                                                                "You already have a preset of that name.", "Replace", "Cancel", safe.getComponent());
            juce::AlertWindow::showAsync (options, [safe, newName] (int result)
            {
                if (safe != nullptr && result == 1)
                    safe->save (newName);
            });
        });
    }

    void save (const juce::String& newName)
    {
        if (! Curve::EffectPresets::isUsableName (newName))
        {
            showProblem ("The preset couldn't be saved", "Choose a name with more in it than dots and symbols a file name can't have.");
            return;
        }

        if (! presets->saveUser (newName))
            showProblem ("The preset couldn't be saved", "Check that you can write to " + presets->getUserFolder().getFullPathName() + ".");
    }

    void rename (const juce::String& from)
    {
        askForName ("Rename Preset", "A new name for \"" + from + "\":", from, "Rename",
                    [safe = SafePointer (this), from] (const juce::String& to)
        {
            if (safe != nullptr && to != from && ! Curve::EffectPresets::isUsableName (to))
                safe->showProblem ("The preset couldn't be renamed", "Choose a name with more in it than dots and symbols a file name can't have.");
            else if (safe != nullptr && to != from && ! safe->presets->renameUser (from, to))
                safe->showProblem ("The preset couldn't be renamed", "You may already have one called \"" + to + "\".");
        });
    }

    void confirmDelete (const juce::String& presetName)
    {
        const auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::WarningIcon, "Delete \"" + presetName + "\"?",
                                                                            "It goes to the Trash.", "Delete", "Cancel", this);
        juce::AlertWindow::showAsync (options, [safe = SafePointer (this), presetName] (int result)
        {
            if (safe != nullptr && result == 1)
                safe->presets->deleteUser (presetName);
        });
    }

    void showProblem (const juce::String& title, const juce::String& message)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon, title, message, "OK", this), nullptr);
    }

    EffectPresets* const presets;
    const juce::String name;
    juce::TextButton previous { juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xb9")) }, next { juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xba")) };
    PresetButton menu;
    HelpButton help;
    bool narrow = false;
    bool shownModified = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EffectPresetBar)
};

}
