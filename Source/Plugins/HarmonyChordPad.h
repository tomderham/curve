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
#include "HarmonyText.h"
#include "ScalingEditor.h"

namespace Harmony
{
/** Where a loop's chords are put in and changed by hand: every major and minor chord to click, what kind each
    is, how long and in what order; or all of them typed. */
class ChordPad final : public juce::Component
{
public:
    /** The chords as they've become, the one that's chosen (or how many there are, for adding more), and the
        one to hear, or -1. */
    std::function<void (Progression, int chosen, int hear)> onChange;

    ChordPad()
    {
        for (int i = 0; i < 24; ++i)
        {
            auto& b = chordButtons[(size_t) i];
            b.setTooltip ("Puts in this chord; those in blue are in the loop's key");
            b.onClick = [this, i] { pick (i % 12, i < 12 ? triad : minorTriad); };
            addAndMakeVisible (b);
        }
        for (size_t i = 0; i < types.size(); ++i)
        {
            auto& b = typeButtons[i];
            const int q = types[i];
            b.setButtonText (q == triad ? "major" : q == minorTriad ? "minor" : infoFor (q).suffix);
            b.setTooltip ("Changes what kind of chord it is");
            b.onClick = [this, q] { change ([q] (Chord& c) { c.quality = q; }, true); };
            addAndMakeVisible (b);
        }

        shorter.setButtonText ("-");
        shorter.setTooltip ("Makes the chord a beat shorter");
        shorter.onClick = [this] { setBeats (current().beats - 1.0); };
        longer.setButtonText ("+");
        longer.setTooltip ("Makes the chord a beat longer");
        longer.onClick = [this] { setBeats (current().beats + 1.0); };
        const char* const names[] { "Half Bar", "1 Bar", "2 Bars" };
        for (size_t i = 0; i < lengths.size(); ++i)
        {
            lengths[i].setButtonText (names[i]);
            lengths[i].setTooltip ("Sets how long the chord lasts");
            lengths[i].onClick = [this, i] { setBeats (beatsPerBar * (i == 0 ? 0.5 : (double) i)); };
        }
        bass.setTooltip ("The chord's lowest note, if it isn't its root");
        bass.onChange = [this]
        {
            const int note = bass.getSelectedId() - 2;
            change ([note] (Chord& c) { c.bass = note == c.root ? -1 : note; }, true);
        };

        const auto action = [] (PadButton& b, const char* name, const char* tip, std::function<void()> f)
        {
            b.setButtonText (name);
            b.setTooltip (tip);
            b.onClick = std::move (f);
        };
        action (earlier, "Move Left", "Swaps the chord with the one before", [this] { move (-1); });
        action (later, "Move Right", "Swaps the chord with the one after", [this] { move (1); });
        action (copy, "Duplicate", "Puts the same chord in again after it", [this]
        {
            auto next = chords;
            const int i = target();
            next.insert (next.begin() + i, next[(size_t) i]);
            tell (std::move (next), chosen < (int) chords.size() ? i + 1 : (int) chords.size() + 1, -1);
        });
        action (first, "Starts Here", "Turns the loop round to start with this chord", [this]
        {
            auto next = chords;
            std::rotate (next.begin(), next.begin() + target(), next.end());
            tell (std::move (next), 0, -1);
        });
        action (remove, "Remove", "Takes the chord out", [this]
        {
            auto next = chords;
            next.erase (next.begin() + target());
            const int size = (int) next.size();
            tell (std::move (next), chosen < (int) chords.size() ? juce::jmin (chosen, size) : size, -1);
        });
        action (clear, "Clear All", "Takes out every chord, to start afresh", [this] { tell ({}, 0, -1); });
        for (auto* b : std::initializer_list<juce::Component*> { &shorter, &longer, &lengths[0], &lengths[1], &lengths[2], &bass, &earlier, &later, &copy, &first, &remove, &clear })
            addAndMakeVisible (b);

        entry.setFont (juce::FontOptions (15.0f));
        entry.setJustification (juce::Justification::centredLeft);
        entry.setTextToShowWhenEmpty ("Am F C G  (a bar each)  or  Am F | C G/B  (with bar lines)", Curve::Colours::dimText);
        entry.setTooltip ("Type the chords and press Return");
        entry.onReturnKey = [this] { useTyped(); };
        entry.onFocusLost = [this] { useTyped(); };
        entry.onEscapeKey = [this] { showTyped(); };
        entry.onTextChange = [this] { if (entry.getText().trim() != wrong) { error.clear(); repaint(); } };       // it's told late, maybe after the error
        addAndMakeVisible (entry);
    }

    ~ChordPad() override
    {
        entry.onFocusLost = nullptr;        // it's too late to use what's typed
    }

    void show (const Progression& newChords, int newChosen, const Home& newHome, double newBeatsPerBar)
    {
        const bool isChanged = chords != newChords || home != newHome || ! juce::approximatelyEqual (beatsPerBar, newBeatsPerBar);
        chords = newChords;
        home = newHome;
        beatsPerBar = newBeatsPerBar;
        chosen = juce::jlimit (0, (int) chords.size(), newChosen);
        if (isChanged || entry.isEmpty()) showTyped();

        const bool has = ! chords.empty(), hasRoom = chords.size() < mostChords && beatsIn (chords) + beatsPerBar <= mostBeats;
        const auto c = current();
        for (int i = 0; i < 24; ++i)
        {
            auto& b = chordButtons[(size_t) i];
            const Chord x { i % 12, i < 12 ? (int) triad : (int) minorTriad };
            b.setButtonText (juce::String (nameOf (x, home)));
            b.isLit = has && within (x.notes(), home.scale());
            const bool isMinor = std::find (infoFor (c.quality).tones.begin(), infoFor (c.quality).tones.end(), 4) == infoFor (c.quality).tones.end()
                                 && std::find (infoFor (c.quality).tones.begin(), infoFor (c.quality).tones.end(), 3) != infoFor (c.quality).tones.end();
            b.setToggleState (has && c.root == x.root && isMinor == (i >= 12), juce::dontSendNotification);
            b.setEnabled (! isAdding() || hasRoom);
            b.repaint();
        }
        for (size_t i = 0; i < types.size(); ++i)
        {
            typeButtons[i].setToggleState (has && c.quality == types[i], juce::dontSendNotification);
            typeButtons[i].setEnabled (has);
        }

        lengths[0].setVisible (std::fmod (beatsPerBar, 2.0) <= 0.0);
        for (size_t i = 0; i < lengths.size(); ++i)
        {
            const double beats = beatsPerBar * (i == 0 ? 0.5 : (double) i);
            lengths[i].setToggleState (has && juce::approximatelyEqual (c.beats, beats), juce::dontSendNotification);
            lengths[i].setEnabled (has && canLast (beats));
        }
        shorter.setEnabled (has && canLast (c.beats - 1.0));
        longer.setEnabled (has && canLast (c.beats + 1.0));

        bass.clear (juce::dontSendNotification);
        bass.addItem ("Root", 1);
        for (int i = 1; i < 12; ++i) if (const int note = wrap (c.root + i); has) bass.addItem (juce::String (noteName (c, i, home)), note + 2);
        bass.setSelectedId (c.bass < 0 || c.bass == c.root ? 1 : c.bass + 2, juce::dontSendNotification);
        bass.setEnabled (has);

        const int at = target();
        earlier.setEnabled (at > 0);
        later.setEnabled (has && at + 1 < (int) chords.size());
        first.setEnabled (at > 0);
        copy.setEnabled (has && chords.size() < mostChords && beatsIn (chords) + c.beats <= mostBeats);
        remove.setEnabled (has);
        clear.setEnabled (has);
        repaint();
    }

    /** Puts in a chord that's been played, as one that's clicked, but it isn't heard again. */
    void put (const Chord& played, bool correctsLast)
    {
        if (isAdding() && (chords.empty() || ! correctsLast))
            pick (played.root, played.quality, played.bass, false);
        else
            change ([&played] (Chord& c) { c.root = played.root; c.quality = played.quality; c.bass = played.bass; }, false);
    }

    /** If something's been typed but not used yet, uses it. False if it isn't chords. */
    bool finish()       { return useTyped(); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12, 10);
        area.removeFromTop (24);
        area.removeFromLeft (labelWidth);
        const auto share = [] (juce::Rectangle<int> row, auto from, int count)
        {
            const float width = (float) (row.getWidth() + 4) / (float) count;
            for (int i = 0; i < count; ++i)
                (*from++).setBounds (row.withX (row.getX() + juce::roundToInt ((float) i * width)).withWidth (juce::roundToInt (width) - 4));
        };
        chordsRow = area.removeFromTop (34);
        share (chordsRow, chordButtons.begin(), 12);
        area.removeFromTop (4);
        share (area.removeFromTop (34), chordButtons.begin() + 12, 12);
        area.removeFromTop (14);
        typesRow = area.removeFromTop (28);
        share (typesRow, typeButtons.begin(), 10);
        area.removeFromTop (4);
        share (area.removeFromTop (28), typeButtons.begin() + 10, 10);
        area.removeFromTop (14);

        lengthRow = area.removeFromTop (28);
        auto row = lengthRow;
        shorter.setBounds (row.removeFromLeft (34));
        beatsArea = row.removeFromLeft (72);
        longer.setBounds (row.removeFromLeft (34));
        row.removeFromLeft (12);
        for (auto& b : lengths)
        {
            b.setBounds (row.removeFromLeft (74));
            row.removeFromLeft (4);
        }
        bass.setBounds (row.removeFromRight (92));
        bassLabel = row.removeFromRight (48);
        area.removeFromTop (14);

        placeRow = area.removeFromTop (28);
        PadButton* const actions[] { &earlier, &later, &copy, &first, &remove, &clear };
        const float width = (float) (placeRow.getWidth() + 4) / 6.0f;
        for (int i = 0; i < 6; ++i)
            actions[i]->setBounds (placeRow.withX (placeRow.getX() + juce::roundToInt ((float) i * width)).withWidth (juce::roundToInt (width) - 4));
        area.removeFromTop (18);
        entryRow = area.removeFromTop (30);
        entry.setBounds (entryRow);
        errorArea = area.removeFromTop (20);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        const int left = 12;
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (Curve::Colours::text);
        const auto name = chords.empty() ? juce::String() : juce::String (nameOf (current(), home));
        const auto help = chords.empty() ? juce::String ("Click the first chord, or play it by MIDI, then the next, and so on")
                          : isAdding()   ? "Click or play the next chord. The rest changes " + name + ", the last one"
                                         : "Changing " + name + ". Click + at the end of your loop to add more";
        g.drawText (help, getLocalBounds().reduced (left, 10).removeFromTop (18), juce::Justification::centredLeft);

        g.setColour (Curve::Colours::dimText);
        for (auto [row, text] : { std::pair (chordsRow, "Chord"), std::pair (typesRow, "Type"), std::pair (lengthRow, "Length"), std::pair (placeRow, "Place"), std::pair (entryRow, "Or type") })
            g.drawText (text, row.withX (left).withWidth (labelWidth), juce::Justification::centredLeft);
        g.drawText ("Bass", bassLabel.withTrimmedRight (8), juce::Justification::centredRight);
        if (! chords.empty())
        {
            const auto beats = juce::roundToInt (current().beats);
            g.setColour (Curve::Colours::text);
            g.drawText (juce::String (beats) + (beats == 1 ? " beat" : " beats"), beatsArea, juce::Justification::centred);
        }

        const double over = std::fmod (beatsIn (chords), beatsPerBar);
        if (error.isNotEmpty() || over > 0.0)
        {
            g.setColour (Curve::Colours::warning);
            g.drawText (error.isNotEmpty() ? error : "The last bar has " + juce::String (juce::roundToInt (over)) + " of its " + juce::String (juce::roundToInt (beatsPerBar)) + " beats", errorArea, juce::Justification::centredLeft);
        }
    }

private:
    /** A button like the chords above it. */
    class PadButton final : public juce::Button
    {
    public:
        PadButton() : juce::Button ({}) {}
        bool isLit = false;

        void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
        {
            const auto area = getLocalBounds().toFloat().reduced (0.5f);
            const bool isOn = getToggleState();
            const float alpha = isEnabled() ? 1.0f : 0.35f;
            g.setColour ((isOn ? Curve::Colours::accent.withAlpha (0.45f) : Curve::Colours::control.brighter (isDown ? 0.3f : isHighlighted ? 0.15f : 0.04f)).withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (area, 4.0f);
            if (isOn)
            {
                g.setColour (Curve::Colours::link.withMultipliedAlpha (alpha));
                g.drawRoundedRectangle (area, 4.0f, 1.0f);
            }
            g.setColour ((isLit && ! isOn ? Curve::Colours::link : Curve::Colours::text).withMultipliedAlpha (alpha));
            g.setFont (juce::FontOptions (13.0f).withStyle (isLit || isOn ? "Bold" : "Regular"));
            g.drawFittedText (getButtonText(), getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.7f);
        }
    };

    static constexpr int labelWidth = 62;
    static constexpr std::array<int, 20> types { triad, minorTriad, seven, major7, minor7, sus2, sus4, sixth, minor6,
                                                 addNine, nine, major9, minor9, thirteen, halfDiminished7, diminishedTriad, diminished7, augmented, sevenSus, fifth };

    bool isAdding() const       { return chosen >= (int) chords.size(); }
    int target() const          { return isAdding() ? (int) chords.size() - 1 : chosen; }       // the one that's changed
    Chord current() const       { return chords.empty() ? Chord { 0, triad, beatsPerBar } : chords[(size_t) target()]; }
    bool canLast (double beats) const
    {
        return beats >= 1.0 && (chords.empty() || beatsIn (chords) - current().beats + beats <= mostBeats);
    }

    void tell (Progression next, int newChosen, int hear)
    {
        error.clear();
        if (onChange != nullptr) onChange (std::move (next), newChosen, hear);
    }

    void pick (int root, int quality, int lowest = -1, bool hear = true)
    {
        auto next = chords;
        if (isAdding())
        {
            // As long as the last one, so a loop of half bars takes one click for each, but no longer than a bar
            const double beats = chords.empty() ? beatsPerBar : juce::jmin (beatsPerBar, chords.back().beats);
            if (chords.size() >= mostChords || beatsIn (chords) + beats > mostBeats) return;
            next.push_back ({ root, quality, beats, lowest });
            const int size = (int) next.size();
            tell (std::move (next), size, hear ? size - 1 : -1);
        }
        else change ([=] (Chord& c) { c.root = root; c.quality = quality; c.bass = lowest; }, hear);
    }

    void change (const std::function<void (Chord&)>& how, bool hear)
    {
        if (chords.empty()) return;
        auto next = chords;
        how (next[(size_t) target()]);
        tell (std::move (next), chosen, hear ? target() : -1);
    }

    void setBeats (double beats)
    {
        if (canLast (beats)) change ([beats] (Chord& c) { c.beats = beats; }, false);
    }

    void move (int by)
    {
        const int from = target(), to = from + by;
        if (from < 0 || to < 0 || to >= (int) chords.size()) return;
        auto next = chords;
        std::swap (next[(size_t) from], next[(size_t) to]);
        tell (std::move (next), to, -1);
    }

    void showTyped()
    {
        typed = juce::String (writeChords (chords, home, beatsPerBar)).trim();
        if (chords.empty()) typed.clear();
        entry.setText (typed, false);
        error.clear();
        repaint();
    }

    bool useTyped()
    {
        if (entry.getText().trim() == typed) return error.isEmpty();
        std::string problem;
        auto next = readChords (entry.getText().toStdString(), beatsPerBar, problem);
        if (next.empty())
        {
            error = problem;
            wrong = entry.getText().trim();
            repaint();
            return false;
        }
        typed = entry.getText().trim();
        const int size = (int) next.size();
        tell (std::move (next), size, -1);
        return true;
    }

    Progression chords;
    Home home;
    double beatsPerBar = 4.0;
    int chosen = 0;
    juce::String typed, error, wrong;

    std::array<PadButton, 24> chordButtons;
    std::array<PadButton, types.size()> typeButtons;
    std::array<PadButton, 3> lengths;
    PadButton shorter, longer, earlier, later, copy, first, remove, clear;
    juce::ComboBox bass;
    juce::TextEditor entry;
    juce::Rectangle<int> chordsRow, typesRow, lengthRow, placeRow, entryRow, beatsArea, bassLabel, errorArea;
};
}
