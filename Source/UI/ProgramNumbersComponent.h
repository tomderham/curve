/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "CurveColours.h"
#include "PresetSlots.h"
#include "../Plugins/PluginGraph.h"

//==============================================================================
/** Which MIDI program change selects each preset, from Preferences > MIDI, or which key, from
    Preferences > Keyboard: each preset's own, or from its place in the list. Program numbers are as
    controllers number them, from 1. Keys are also set from a preset's right-click menu in the menu
    bar panel; here they can be set without it, e.g. with the legacy menu.
*/
class ProgramNumbersComponent final : public juce::Component,
                                      private juce::ListBoxModel
{
public:
    explicit ProgramNumbersComponent (PresetSlots::Kind k = PresetSlots::Kind::program)
        : kind (k)
    {
        note.setText (kind == PresetSlots::Kind::key
                        ? "While the menu bar panel or Curve's menu is open, these keys select presets: "
                          "down the list as it's shown, unless one is given its own key."
                        : "Program changes select presets in alphabetical order, unless one is given its own number. "
                          "Numbers are as most controllers show them, from 1; MIDI sends one less.",
                      juce::dontSendNotification);
        note.setFont (juce::FontOptions (12.5f));
        note.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        note.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (note);

        list.setModel (this);
        list.setRowHeight (32);
        list.setOutlineThickness (0);
        addAndMakeVisible (list);

        refresh();
        setSize (460, 480);
    }

    ~ProgramNumbersComponent() override
    {
        list.setModel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 14);
        note.setBounds (r.removeFromTop (40));
        r.removeFromTop (8);
        list.setBounds (r);
    }

private:
    // A preset and its number
    struct Row final : public juce::Component
    {
        explicit Row (ProgramNumbersComponent& o) : owner (o)
        {
            name.setFont (juce::FontOptions (13.5f));
            name.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (name);

            number.onChange = [this]
            {
                if (updating || number.getSelectedId() == 0)
                    return;

                const auto id = number.getSelectedId();
                PresetSlots::assign (owner.kind, file, id == automaticId ? -1 : id - firstId);

                // The others' automatic numbers may have moved, after this one's turn has
                juce::Component::SafePointer<ProgramNumbersComponent> safeOwner (&owner);
                juce::MessageManager::callAsync ([safeOwner] { if (safeOwner != nullptr) safeOwner->refresh(); });
            };
            addAndMakeVisible (number);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 3);
            number.setBounds (r.removeFromRight (190));
            r.removeFromRight (8);
            name.setBounds (r);
        }

        void show (const juce::File& f, int slot, bool isAssigned, const std::map<int, juce::String>& programUsers)
        {
            const juce::ScopedValueSetter<bool> svs (updating, true);
            file = f;
            name.setText (f.getFileNameWithoutExtension(), juce::dontSendNotification);

            number.clear (juce::dontSendNotification);
            number.addItem ("Automatic" + (slot >= 0 && ! isAssigned ? ": " + owner.describe (slot) : juce::String()), automaticId);
            number.addSeparator();

            for (int p = 0; p < PresetSlots::getNumSlots (owner.kind); ++p)
            {
                // Keys in banks of ten: 1 to 0, then with Option, then with Shift
                if (owner.kind == PresetSlots::Kind::key && p > 0 && p % 10 == 0)
                    number.addSeparator();

                juce::String text = owner.describe (p);

                // Whose it is now, as giving it to this one takes it from them
                if (auto user = programUsers.find (p); user != programUsers.end() && user->second != name.getText())
                    text << "    " << user->second;

                number.addItem (text, firstId + p);
            }

            number.setSelectedId (isAssigned ? firstId + slot : automaticId, juce::dontSendNotification);
        }

        static constexpr int automaticId = 1, firstId = 2;

        ProgramNumbersComponent& owner;
        juce::File file;
        juce::Label name;
        juce::ComboBox number;
        bool updating = false;
    };

    juce::String describe (int slot) const
    {
        return kind == PresetSlots::Kind::key ? PresetSlots::describeKey (slot) : PresetSlots::describeProgram (slot);
    }

    void refresh()
    {
        presets = PluginGraph::getPresetFiles();

        if (kind == PresetSlots::Kind::key)
        {
            // As the menu bar panel lists them, each scene group's scenes together, which the
            // automatic keys follow
            juce::StringArray groups;
            std::map<juce::String, int> groupSizes;

            for (const auto& file : presets)
            {
                groups.add (PluginGraph::readSceneGroup (file));

                if (groups.strings.getLast().isNotEmpty())
                    ++groupSizes[groups.strings.getLast()];
            }

            juce::StringArray shownGroups;
            std::vector<std::string> groupNames;

            for (const auto& g : groups)
            {
                shownGroups.add (g.isNotEmpty() && groupSizes[g] > 1 ? g : juce::String());
                groupNames.push_back (shownGroups.strings.getLast().toStdString());
            }

            const auto keys = PresetSlots::resolveKeys (presets, shownGroups);
            juce::Array<juce::File> shown;
            slots.clear();

            for (const auto i : PresetSlotsCore::groupedOrder (groupNames))
            {
                shown.add (presets[(int) i]);
                slots.push_back (keys[i]);
            }

            presets = shown;
        }
        else
        {
            slots = PresetSlots::resolve (kind, presets);
        }

        assigned = PresetSlots::load (kind);

        users.clear();

        for (size_t i = 0; i < slots.size(); ++i)
            if (slots[i] >= 0)
                users[slots[i]] = presets[(int) i].getFileNameWithoutExtension();

        list.updateContent();

        for (int i = 0; i < presets.size(); ++i)
            if (auto* row = dynamic_cast<Row*> (list.getComponentForRowNumber (i)))
                showRow (*row, i);
    }

    void showRow (Row& row, int index)
    {
        const auto slot = slots[(size_t) index];
        const auto file = presets[index];
        const auto isAssigned = slot >= 0 && assigned.count (slot) > 0
                             && juce::String (assigned.at (slot)) == file.getFileNameWithoutExtension();
        row.show (file, slot, isAssigned, users);
    }

    int getNumRows() override   { return presets.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}

    juce::Component* refreshComponentForRow (int index, bool, juce::Component* existing) override
    {
        if (! juce::isPositiveAndBelow (index, presets.size()))
        {
            delete existing;
            return nullptr;
        }

        auto* row = dynamic_cast<Row*> (existing);

        if (row == nullptr)
        {
            delete existing;
            row = new Row (*this);
        }

        showRow (*row, index);
        return row;
    }

    const PresetSlots::Kind kind;
    juce::Label note;
    juce::ListBox list;
    juce::Array<juce::File> presets;
    std::vector<int> slots;
    std::map<int, std::string> assigned;
    std::map<int, juce::String> users;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProgramNumbersComponent)
};
