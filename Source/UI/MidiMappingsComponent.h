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
#include "../Plugins/PluginGraph.h"
#include "../Midi/MidiControlEngine.h"

//==============================================================================
/** The MIDI Mappings window, from the editor menu's MIDI Mappings...: the loaded preset's mappings,
    then the master's under a heading of their own, if it has any, with each one's mode, the values
    a knob or pedal sends from the bottom of its travel to the top (typed, or learned by moving it),
    the range it covers (in the parameter's own units, e.g. dB), and invert.

    Editing a mapping assigns it again, which marks the preset changed and updates the MIDI engine,
    as MIDI Learn does. It follows the loaded preset, and mappings made with MIDI Learn while it's
    open appear straight away.
*/
class MidiMappingsComponent final : public juce::Component,
                                    private juce::Timer,
                                    private MidiControlEngine::Listener
{
public:
    MidiMappingsComponent (PluginGraph& g, PluginGraph& master, MidiControlEngine* e) : graph (g), masterGraph (master), engine (e)
    {
        if (engine != nullptr)
            engine->addListener (this);

        for (auto* header : { &controlHeader, &targetHeader, &modeHeader, &inputHeader, &minHeader, &maxHeader, &invertHeader })
        {
            header->setFont (juce::FontOptions (12.0f).withStyle ("Bold"));
            header->setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.6f));
            addAndMakeVisible (header);
        }

        controlHeader.setText ("Control", juce::dontSendNotification);
        targetHeader.setText ("Controls", juce::dontSendNotification);
        modeHeader.setText ("Mode", juce::dontSendNotification);
        inputHeader.setText ("Input", juce::dontSendNotification);
        minHeader.setText ("From", juce::dontSendNotification);
        maxHeader.setText ("To", juce::dontSendNotification);
        invertHeader.setText ("Invert", juce::dontSendNotification);

        emptyLabel.setText ("There are no MIDI mappings. To make one, click the menu icon at the top left of the editor and select MIDI Learn.",
                            juce::dontSendNotification);
        emptyLabel.setJustificationType (juce::Justification::centred);
        emptyLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.6f));
        addChildComponent (emptyLabel);

        footer.setText ("A knob or fader moves its parameter between From and To. For toggles and buttons, they're "
                        "the off and on values. Type a value in the parameter's units, or a percentage such as 25%. "
                        "Input is the values the control sends from the bottom of its travel to the top: for a pedal "
                        "that can't reach 0 or 127, click Learn and move it all the way. Mappings are saved with the preset, or for the master's plug-ins with the master preset.",
                        juce::dontSendNotification);
        footer.setFont (juce::FontOptions (12.0f));
        footer.setJustificationType (juce::Justification::topLeft);
        footer.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.6f));
        addAndMakeVisible (footer);

        viewport.setViewedComponent (&rowsHolder, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        rebuild();
        setSize (880, 380);
        startTimer (250);
    }

    ~MidiMappingsComponent() override
    {
        if (engine != nullptr)
            engine->removeListener (this);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        footer.setBounds (r.removeFromBottom (66));
        r.removeFromBottom (8);

        layOutColumns (r.removeFromTop (20), controlHeader, targetHeader, modeHeader, inputHeader, nullptr,
                       minHeader, maxHeader, invertHeader, nullptr);
        r.removeFromTop (4);

        viewport.setBounds (r);
        emptyLabel.setBounds (r);

        const int width = viewport.getMaximumVisibleWidth();
        int y = 0;

        for (auto& rowToLayOut : rows)
        {
            auto& row = *rowToLayOut;

            if (row.heading != nullptr)
            {
                row.heading->setBounds (0, y, width, rowHeight);
                y += rowHeight;
            }

            layOutColumns ({ 0, y, width, rowHeight }, row.control, row.target, row.mode,
                           row.inputRange, &row.learnInput, row.minValue, row.maxValue, row.invert, &row.remove);
            y += rowHeight;
        }

        rowsHolder.setSize (width, y);
    }

private:
    static constexpr int rowHeight = 30;
    static constexpr int rangeId = 1, toggleId = 2, followId = 3;

    struct Row
    {
        explicit Row (PluginGraph& g) : graph (g) {}

        PluginGraph& graph;     // the preset's, or the master's
        MidiMapping mapping;
        std::unique_ptr<juce::Label> heading;   // above the first of the preset's and of the master's
        juce::Label control, target, inputRange, minValue, maxValue;
        juce::ComboBox mode;
        juce::TextButton learnInput { "Learn" };
        juce::ToggleButton invert;
        juce::TextButton remove { juce::String::fromUTF8 ("\xc3\x97") };
    };

    PluginGraph& graph;
    PluginGraph& masterGraph;
    MidiControlEngine* engine;
    juce::Label controlHeader, targetHeader, modeHeader, inputHeader, minHeader, maxHeader, invertHeader, emptyLabel, footer;
    juce::Viewport viewport;
    juce::Component rowsHolder;
    std::vector<std::unique_ptr<Row>> rows;
    juce::String shownMappings;
    std::pair<juce::uint32, juce::uint32> shownGenerations;     // the loaded preset and master preset the rows are for

    // The row whose control's input range is being learned, and the lowest and highest values it
    // has sent since Learn was clicked (-1 before any)
    Row* learning = nullptr;
    int lowestSeen = -1, highestSeen = -1;

    // Less than this is taken for a control that wasn't moved through its travel
    static constexpr int shortestLearnedRange = 8;

    static void layOutColumns (juce::Rectangle<int> r, juce::Component& control, juce::Component& target, juce::Component& mode,
                               juce::Component& input, juce::Component* learnInput,
                               juce::Component& minValue, juce::Component& maxValue, juce::Component& invert, juce::Component* remove)
    {
        r = r.reduced (0, 3);
        auto removeArea = r.removeFromRight (28);
        if (remove != nullptr)
            remove->setBounds (removeArea);

        control.setBounds (r.removeFromLeft (130));
        invert.setBounds (r.removeFromRight (56));
        maxValue.setBounds (r.removeFromRight (96).reduced (2, 0));
        minValue.setBounds (r.removeFromRight (96).reduced (2, 0));
        auto inputArea = r.removeFromRight (120).reduced (2, 0);
        if (learnInput != nullptr)
            learnInput->setBounds (inputArea.removeFromRight (52));
        input.setBounds (inputArea);
        mode.setBounds (r.removeFromRight (100).reduced (2, 0));
        target.setBounds (r);
    }

    // Everything the rows show: also each node's name, and whether its parameter is found, which
    // it isn't until a plug-in that loads asynchronously (AUv3) has loaded
    juce::String describeMappings() const
    {
        juce::String text;

        for (const auto* g : { &graph, &masterGraph })
        {
            text << g->getMidiMappings().toXml()->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader())
                 << g->getFile().getFullPathName();

            for (const auto& m : g->getMidiMappings().getMappings())
                if (m.target.isNodeTarget())
                    text << "\n" << g->getNodeDisplayName (m.target.nodeID) << (findParameter (*g, m) != nullptr ? "+" : "-");

            text << "\n";
        }

        return text;
    }

    std::pair<juce::uint32, juce::uint32> getGenerations() const
    {
        return { graph.getGraphGeneration(), masterGraph.getGraphGeneration() };
    }

    static juce::String getPresetName (const PluginGraph& g)
    {
        return g.getFile() == juce::File() ? juce::String ("Untitled") : g.getFile().getFileNameWithoutExtension();
    }

    static juce::String describeTarget (const PluginGraph& g, const MidiMappingTarget& target)
    {
        return target.isNodeTarget() ? g.getNodeDisplayName (target.nodeID) + juce::String::fromUTF8 (" \xe2\x80\xba ") + g.describeMidiMappingTarget (target)
                                     : g.describeMidiMappingTarget (target);
    }

    // What else the same control does, in the preset and the master
    juce::StringArray describeOthers (const PluginGraph& own, const MidiMapping& mapping) const
    {
        juce::StringArray others;

        for (const auto* g : { &graph, &masterGraph })
            for (const auto& m : g->getMidiMappings().getMappings())
                if (m.trigger == mapping.trigger && (g != &own || m.target != mapping.target))
                    others.add (describeTarget (*g, m.target) + (g->isMaster() ? " (master)" : ""));

        return others;
    }

    // Follows the loaded preset, and mappings made or removed elsewhere, but never rebuilds under
    // a value being typed
    void timerCallback() override
    {
        // Catches up when its window is shown again
        if (! isShowing())
        {
            stopLearningInput (false);
            return;
        }

        // Another preset's now: what was being learned was for the last one's
        if (getGenerations() != shownGenerations)
            stopLearningInput (false);

        const auto current = describeMappings();
        if (current == shownMappings && getGenerations() == shownGenerations)
            return;

        if (learning != nullptr)
            return;

        for (auto& row : rows)
            if (row->minValue.isBeingEdited() || row->maxValue.isBeingEdited() || row->inputRange.isBeingEdited())
                return;

        rebuild();
    }

    // Names the preset whose mappings these are. Also when first put in its window, after the first rebuild
    void parentHierarchyChanged() override  { updateWindowTitle(); }

    void updateWindowTitle()
    {
        if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
            window->setName ("MIDI Mappings: " + getPresetName (graph));
    }

    static juce::AudioProcessorParameter* findParameter (const PluginGraph& g, const MidiMapping& m)
    {
        if (m.target.kind != MidiMappingTarget::Kind::parameter)
            return nullptr;

        auto* node = g.graph.getNodeForId (m.target.nodeID);
        auto* processor = node != nullptr ? node->getProcessor() : nullptr;
        return processor != nullptr ? m.target.findParameter (*processor) : nullptr;
    }

    static juce::String describeValue (juce::AudioProcessorParameter& param, float normalised)
    {
        auto text = param.getText (normalised, 64).trim();
        const auto label = param.getLabel().trim();

        // Unless the text has it already, e.g. "100% width"
        if (label.isNotEmpty() && ! text.endsWithIgnoreCase (label)
            && ! juce::StringArray::fromTokens (text, " ", {}).contains (label, true)
            && ! (label == "%" && text.contains ("%")))
            text << " " << label;

        return text;
    }

    // A percentage is of the parameter's range, for plug-ins that can't read their values back from
    // text. Not for a parameter in %, such as a 0-200% width, which reads its own
    static float parseValue (juce::AudioProcessorParameter& param, const juce::String& text)
    {
        const auto trimmed = text.trim();

        if (trimmed.endsWithChar ('%') && ! param.getLabel().contains ("%"))
            return juce::jlimit (0.0f, 1.0f, trimmed.dropLastCharacters (1).trim().getFloatValue() / 100.0f);

        return juce::jlimit (0.0f, 1.0f, param.getValueForText (trimmed));
    }

    void rebuild()
    {
        shownMappings = describeMappings();
        shownGenerations = getGenerations();
        learning = nullptr;
        rows.clear();

        const bool hasHeadings = ! masterGraph.getMidiMappings().isEmpty();

        for (auto* g : { &graph, &masterGraph })
        {
            bool isFirst = true;

            for (const auto& m : g->getMidiMappings().getMappings())
            {
                if (! m.target.isNodeTarget() && ! m.target.isHostTarget())
                    continue;

                addRow (*g, m);

                if (std::exchange (isFirst, false) && hasHeadings)
                    addHeading (*rows.back());
            }
        }

        updateWindowTitle();
        emptyLabel.setVisible (rows.empty());
        resized();
    }

    void addHeading (Row& r)
    {
        r.heading = std::make_unique<juce::Label>();
        r.heading->setText ((r.graph.isMaster() ? "Master: " : "Preset: ") + getPresetName (r.graph), juce::dontSendNotification);
        r.heading->setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        r.heading->setColour (juce::Label::textColourId, Curve::Colours::accent);
        rowsHolder.addAndMakeVisible (*r.heading);
    }

    void addRow (PluginGraph& g, const MidiMapping& m)
    {
        auto row = std::make_unique<Row> (g);
        auto* r = row.get();
        r->mapping = m;

        r->control.setText (m.trigger.describe(), juce::dontSendNotification);

        // Marked, as moving it changes something else too, perhaps in the master
        if (const auto others = describeOthers (g, m); ! others.isEmpty())
        {
            r->control.setText (m.trigger.describe() + " *", juce::dontSendNotification);
            r->control.setTooltip ("* Also controls " + others.joinIntoString (", "));
        }

        const auto target = describeTarget (g, m.target);
        r->target.setText (target, juce::dontSendNotification);
        r->target.setTooltip (target);

        const bool isParameter = hasRange (g, m);

        // Bypass has no range: a press toggles it, or it follows the button
        if (isParameter)
            r->mode.addItem ("Range", rangeId);
        r->mode.addItem ("Toggle", toggleId);
        r->mode.addItem ("Follow", followId);
        r->mode.setTooltip (m.target.kind == MidiMappingTarget::Kind::tapTempo
                              ? "Toggle: for momentary buttons. Follow: for latching buttons"
                              : "Range: knob or fader. Toggle: each press switches From and To. Follow: To while on, From while off");
        r->mode.setSelectedId (m.mode == MidiMapping::Mode::absolute ? rangeId
                             : m.mode == MidiMapping::Mode::toggle   ? toggleId : followId,
                               juce::dontSendNotification);
        r->mode.onChange = [this, r]
        {
            auto updated = r->mapping;
            const auto id = r->mode.getSelectedId();
            updated.mode = id == rangeId ? MidiMapping::Mode::absolute
                         : id == toggleId ? MidiMapping::Mode::toggle : MidiMapping::Mode::follow;
            updated.modeGuessed = false;
            assign (*r, updated);
        };

        for (auto* valueLabel : { &r->minValue, &r->maxValue })
        {
            const bool isMin = valueLabel == &r->minValue;
            valueLabel->setEditable (isParameter);
            valueLabel->setColour (juce::Label::outlineColourId, juce::Colours::white.withAlpha (isParameter ? 0.2f : 0.0f));
            valueLabel->setText (isParameter ? describeRangeValue (g, m, isMin ? m.minValue : m.maxValue)
                                             : juce::String::fromUTF8 ("\xe2\x80\x94"),
                                 juce::dontSendNotification);

            valueLabel->onTextChange = [this, r, isMin]
            {
                if (! hasRange (r->graph, r->mapping))
                    return;

                auto updated = r->mapping;
                const auto value = parseRangeValue (r->graph, r->mapping, (isMin ? r->minValue : r->maxValue).getText());
                (isMin ? updated.minValue : updated.maxValue) = value;
                assign (*r, updated);

                // As the parameter shows it, e.g. snapped to its steps
                (isMin ? r->minValue : r->maxValue).setText (describeRangeValue (r->graph, r->mapping, value), juce::dontSendNotification);
            };
        }

        r->inputRange.setEditable (true);
        r->inputRange.setJustificationType (juce::Justification::centred);
        r->inputRange.setTooltip ("Lowest and highest values the control sends. Type them, or click Learn");
        showInputRange (*r);
        r->inputRange.onTextChange = [this, r]
        {
            if (const auto range = parseInputRange (r->inputRange.getText()); range.has_value() && hasInputRange (*r))
            {
                auto updated = r->mapping;
                updated.inputLow = range->first;
                updated.inputHigh = range->second;
                assign (*r, updated);
            }

            showInputRange (*r);
        };

        r->learnInput.setTooltip ("Click, move the control through its full travel, then click Done");
        r->learnInput.onClick = [this, r]
        {
            if (learning == r)
            {
                stopLearningInput (true);
                return;
            }

            stopLearningInput (false);
            learning = r;
            lowestSeen = highestSeen = -1;
            r->learnInput.setButtonText ("Done");
            r->inputRange.setText ("Move it", juce::dontSendNotification);
        };

        r->invert.setToggleState (m.invert, juce::dontSendNotification);
        r->invert.setTooltip ("Reverse the control");
        r->invert.onClick = [this, r]
        {
            auto updated = r->mapping;
            updated.invert = r->invert.getToggleState();
            assign (*r, updated);
        };

        r->remove.setTooltip ("Remove this mapping");
        r->remove.onClick = [this, r]
        {
            // Another row's learning ends as with Done, as the list isn't rebuilt during it
            stopLearningInput (learning != r);

            // Rebuilds from the timer, which deletes this row
            r->graph.removeMidiMappingFor (r->mapping.target);
        };

        updateEnablement (*r, isParameter);

        for (juce::Component* c : { (juce::Component*) &r->control, (juce::Component*) &r->target, (juce::Component*) &r->mode,
                                    (juce::Component*) &r->inputRange, (juce::Component*) &r->learnInput, (juce::Component*) &r->minValue, (juce::Component*) &r->maxValue,
                                    (juce::Component*) &r->invert, (juce::Component*) &r->remove })
            rowsHolder.addAndMakeVisible (c);

        rows.push_back (std::move (row));
    }

    // Invert has no effect on a toggle, or on a bypass toggled by each press
    void updateEnablement (Row& r, bool isParameter)
    {
        r.invert.setEnabled (r.mapping.mode != MidiMapping::Mode::toggle && r.mapping.target.kind != MidiMappingTarget::Kind::tapTempo);
        r.minValue.setEnabled (isParameter);
        r.maxValue.setEnabled (isParameter);

        const bool hasInput = hasInputRange (r);

        if (! hasInput && learning == &r)
            stopLearningInput (false);

        r.inputRange.setEditable (hasInput);
        r.inputRange.setEnabled (hasInput);
        r.inputRange.setColour (juce::Label::outlineColourId, juce::Colours::white.withAlpha (hasInput ? 0.2f : 0.0f));
        r.learnInput.setEnabled (hasInput && engine != nullptr);

        if (learning != &r)
            showInputRange (r);
    }

    // Only a CC sweeping a range has values in between; a note or program change is on or off
    bool hasInputRange (const Row& r) const
    {
        const auto& m = r.mapping;
        return m.trigger.type == MidiTrigger::Type::controller && m.mode == MidiMapping::Mode::absolute && hasRange (r.graph, m);
    }

    void showInputRange (Row& r)
    {
        r.inputRange.setText (hasInputRange (r) ? juce::String (r.mapping.inputLow) + juce::String::fromUTF8 ("\xe2\x80\x93") + juce::String (r.mapping.inputHigh)
                                                        : juce::String::fromUTF8 ("\xe2\x80\x94"),
                              juce::dontSendNotification);
    }

    // Two numbers, in either order, e.g. "5-120" or "5 120"
    static std::optional<std::pair<int, int>> parseInputRange (const juce::String& text)
    {
        std::vector<int> numbers;
        bool inNumber = false;

        for (auto c : text)
        {
            if (juce::CharacterFunctions::isDigit (c))
            {
                if (! inNumber)
                    numbers.push_back (0);

                numbers.back() = juce::jmin (1000, numbers.back() * 10 + (int) (c - '0'));
                inNumber = true;
            }
            else
            {
                inNumber = false;
            }
        }

        if (numbers.size() != 2)
            return std::nullopt;

        const auto a = juce::jlimit (0, 127, numbers[0]), b = juce::jlimit (0, 127, numbers[1]);

        if (a == b)
            return std::nullopt;

        return std::make_pair (juce::jmin (a, b), juce::jmax (a, b));
    }

    void mappedMessageReceived (const juce::MidiMessage& message) override
    {
        if (learning == nullptr || ! message.isController() || ! learning->mapping.trigger.matches (message))
            return;

        const auto value = message.getControllerValue();
        lowestSeen = lowestSeen < 0 ? value : juce::jmin (lowestSeen, value);
        highestSeen = juce::jmax (highestSeen, value);
        learning->inputRange.setText (juce::String (lowestSeen) + juce::String::fromUTF8 ("\xe2\x80\x93") + juce::String (highestSeen),
                                      juce::dontSendNotification);
    }

    // Keeps what was learned if the control moved far enough, otherwise leaves the range as it was
    void stopLearningInput (bool keep)
    {
        auto* r = std::exchange (learning, nullptr);

        if (r == nullptr)
            return;

        r->learnInput.setButtonText ("Learn");

        if (keep && lowestSeen >= 0 && highestSeen - lowestSeen >= shortestLearnedRange)
        {
            auto updated = r->mapping;
            updated.inputLow = lowestSeen;
            updated.inputHigh = highestSeen;
            assign (*r, updated);
        }

        showInputRange (*r);
    }

    void assign (Row& r, const MidiMapping& updated)
    {
        // Another preset was loaded meanwhile: this row's mapping isn't one of its, and the timer
        // shows the ones it has
        if (getGenerations() != shownGenerations)
            return;

        // Removed meanwhile, here or with its plug-in: not made again
        if (r.graph.getMidiMappings().findFor (r.mapping.target) == nullptr)
            return;

        // Only absorb this change if nothing else changed since the last rebuild, such as a
        // mapping learned while a value was being typed, so the timer still rebuilds for that
        const bool wasCurrent = describeMappings() == shownMappings;

        r.mapping = updated;
        r.graph.assignMidiMapping (updated);

        if (wasCurrent)
            shownMappings = describeMappings(); // already showing it
        updateEnablement (r, hasRange (r.graph, updated));
    }

    // A parameter's range, or the tempo's, which a knob sweeps between From and To
    static bool hasRange (const PluginGraph& g, const MidiMapping& m)
    {
        return findParameter (g, m) != nullptr || m.target.kind == MidiMappingTarget::Kind::tempo;
    }

    static double toTempo (float normalised)
    {
        return MidiMappingTarget::minMappedTempo + (MidiMappingTarget::maxMappedTempo - MidiMappingTarget::minMappedTempo) * normalised;
    }

    juce::String describeRangeValue (const PluginGraph& g, const MidiMapping& m, float normalised) const
    {
        if (m.target.kind == MidiMappingTarget::Kind::tempo)
            return juce::String (toTempo (normalised), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM";

        if (auto* p = findParameter (g, m))
            return describeValue (*p, normalised);

        return {};
    }

    float parseRangeValue (const PluginGraph& g, const MidiMapping& m, const juce::String& text) const
    {
        if (m.target.kind == MidiMappingTarget::Kind::tempo)
        {
            // A percentage is of the range a knob sweeps, as for a parameter
            const auto trimmed = text.trim();

            if (trimmed.endsWithChar ('%'))
                return juce::jlimit (0.0f, 1.0f, trimmed.dropLastCharacters (1).trim().getFloatValue() / 100.0f);

            return (float) juce::jlimit (0.0, 1.0, (trimmed.getDoubleValue() - MidiMappingTarget::minMappedTempo)
                                                       / (MidiMappingTarget::maxMappedTempo - MidiMappingTarget::minMappedTempo));
        }

        if (auto* p = findParameter (g, m))
            return parseValue (*p, text);

        return 0.0f;
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiMappingsComponent)
};

//==============================================================================
class MidiMappingsWindow final : public juce::DocumentWindow
{
public:
    MidiMappingsWindow (PluginGraph& graph, PluginGraph& masterGraph, MidiControlEngine* engine)
        : DocumentWindow ("MIDI Mappings",
                          juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                          DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new MidiMappingsComponent (graph, masterGraph, engine), true);
        setResizable (true, false);
        setResizeLimits (740, 260, 2000, 2000);
        centreWithSize (getWidth(), getHeight());
    }

    void closeButtonPressed() override { setVisible (false); }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiMappingsWindow)
};
