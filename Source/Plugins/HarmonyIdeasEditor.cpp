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

#include "HarmonyIdeasNode.h"
#include "HarmonyChordPad.h"
#include "HarmonyText.h"
#include "HarmonyTheoryView.h"
#include "ScalingEditor.h"

using namespace Harmony;

namespace
{
juce::Colour colourOf (Kind kind)
{
    return kind == Kind::color ? juce::Colour (0xffc4b5fd) : kind == Kind::swap ? juce::Colour (0xff5eead4) : juce::Colour (0xfffdba74);
}

//==============================================================================
/** Chords side by side, as wide as they're long, in two rows if there are many. */
class ChordStrip final : public juce::Component,
                         public juce::SettableTooltipClient
{
public:
    std::function<void (int)> onClick, onHover;     // a chord's place, or for hovering, -1 as it leaves

    void setChords (std::vector<ShownChord> newChords, double newBeatsPerBar, bool shouldBeDim)
    {
        chords = std::move (newChords);
        Progression line;
        for (const auto& c : chords) line.push_back (c.chord);
        const auto onGuitar = guitarShapes->shapesFor (line);
        for (size_t i = 0; i < chords.size(); ++i) chords[i].guitar = onGuitar[i];
        beatsPerBar = newBeatsPerBar;
        dim = shouldBeDim;
        hovered = -1;
        layOut();
        repaint();
    }

    const std::vector<ShownChord>& getChords() const noexcept   { return chords; }

    /** Outlines a chord; with room for more, one place past the last is a + to add them. */
    void setChosen (int index, bool shouldHaveRoom)
    {
        chosen = index < 0 ? -1 : juce::jmin (index, (int) chords.size());
        hasRoom = shouldHaveRoom;
        layOut();
        repaint();
    }

    void setPlaying (int index)
    {
        if (std::exchange (playing, index) != index)
            repaint();
    }

    int indexAt (double beat) const
    {
        for (size_t i = 0; i < chords.size(); ++i)
            if ((beat -= chords[i].chord.beats) < 0.0)
                return (int) i;
        return -1;
    }

    void resized() override     { layOut(); }

    void paint (juce::Graphics& g) override
    {
        if (hasRoom)
        {
            const auto area = more.reduced (1.5f);
            const bool isHovered = hovered == (int) chords.size();
            g.setColour (Curve::Colours::control.brighter (isHovered ? 0.12f : 0.0f));
            g.fillRoundedRectangle (area, 4.0f);
            g.setColour (chosen == (int) chords.size() ? Curve::Colours::link : Curve::Colours::edge);
            g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, chosen == (int) chords.size() ? 1.8f : 1.0f);
            g.setColour (Curve::Colours::text);
            g.setFont (juce::FontOptions (18.0f));
            g.drawText ("+", area, juce::Justification::centred);
        }
        for (size_t i = 0; i < chords.size(); ++i)
        {
            const auto& c = chords[i];
            const auto area = cells[i].reduced (1.5f);
            const bool isPlaying = (int) i == playing, isHovered = (int) i == hovered;
            if (isPlaying || ! c.leadsThere || isHovered)
            {
                g.setColour (isPlaying ? Curve::Colours::accent.withAlpha (0.45f) : Curve::Colours::control.brighter (isHovered ? 0.12f : 0.0f));
                g.fillRoundedRectangle (area, 4.0f);
            }
            if (isPlaying || c.leadsThere)      // the end of your loop, only outlined
            {
                g.setColour (isPlaying ? Curve::Colours::link : Curve::Colours::edge);
                g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
            }
            if ((int) i == chosen)
            {
                g.setColour (Curve::Colours::link);
                g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.8f);
            }
            g.setColour ((c.chord.isNew ? Curve::Colours::link.brighter (isPlaying ? 0.4f : 0.0f) : dim ? Curve::Colours::dimText : Curve::Colours::text)
                             .withMultipliedAlpha (c.leadsThere && ! isPlaying ? 0.75f : 1.0f));
            g.setFont (juce::FontOptions (juce::jmin (juce::jlimit (16.0f, 24.0f, area.getHeight() * 0.36f), area.getHeight() * 0.62f)).withStyle ("Bold"));
            g.drawFittedText (juce::String (nameOf (c.chord, c.home)), area.reduced (2.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.45f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override     { hover (find (e.position)); }
    void mouseExit (const juce::MouseEvent&) override       { hover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (const int i = find (e.position); i >= 0 && ! e.mouseWasDraggedSinceMouseDown() && onClick != nullptr)
            onClick (i);
    }

private:
    int find (juce::Point<float> p) const
    {
        for (size_t i = 0; i < cells.size(); ++i)
            if (cells[i].contains (p)) return (int) i;
        return hasRoom && more.contains (p) ? (int) chords.size() : -1;
    }

    void hover (int i)
    {
        if (std::exchange (hovered, i) != i)
        {
            repaint();
            if (onHover != nullptr) onHover (i < (int) chords.size() ? i : -1);
        }
    }

    void layOut()
    {
        cells.assign (chords.size(), {});
        auto area = getLocalBounds().toFloat();
        more = hasRoom ? area.removeFromRight (40.0f) : juce::Rectangle<float>();
        double total = 0.0;
        for (const auto& c : chords) total += c.chord.beats;
        if (total <= 0.0)
            return;

        // Split where a chord starts, as near the middle as can be, on a bar line if there's one there
        size_t split = chords.size();
        if (chords.size() > 10)
        {
            double t = 0.0, best = total;
            for (size_t i = 0; i < chords.size(); ++i)
            {
                const double off = std::abs (t - 0.5 * total) + (std::fmod (t, beatsPerBar) > 0.0 ? 1.5 : 0.0);
                if (i > 0 && off < best) { best = off; split = i; }
                t += chords[i].chord.beats;
            }
        }

        const auto place = [this] (size_t from, size_t to, juce::Rectangle<float> row)
        {
            double beats = 0.0, t = 0.0;
            for (size_t i = from; i < to; ++i) beats += chords[i].chord.beats;
            for (size_t i = from; i < to; ++i)
            {
                const double next = t + chords[i].chord.beats;
                cells[i] = row.withX (row.getX() + (float) (t / beats) * row.getWidth()).withWidth ((float) ((next - t) / beats) * row.getWidth());
                t = next;
            }
        };
        place (0, split, split < chords.size() ? area.removeFromTop (0.5f * area.getHeight()) : area);
        place (split, chords.size(), area);
    }

    juce::SharedResourcePointer<GuitarShapes> guitarShapes;
    std::vector<ShownChord> chords;
    std::vector<juce::Rectangle<float>> cells;
    juce::Rectangle<float> more;
    double beatsPerBar = 4.0;
    int playing = -1, hovered = -1, chosen = -1;
    bool dim = false, hasRoom = false;
};

//==============================================================================
/** How a chord's played, on a keyboard, with its name and notes. */
class PianoView final : public juce::Component
{
public:
    void show (const ShownChord* c)
    {
        const bool has = c != nullptr && c->shape[0] > 0;
        if (has == hasChord && (! has || (shown.chord == c->chord && shown.shape == c->shape && shown.home == c->home)))
            return;
        hasChord = has;
        if (has) shown = *c;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        auto left = area.removeFromLeft (150.0f);
        if (hasChord)
        {
            g.setColour (Curve::Colours::text);
            g.setFont (juce::FontOptions (22.0f).withStyle ("Bold"));
            g.drawFittedText (juce::String (nameOf (shown.chord, shown.home)), left.removeFromTop (28.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);

            juce::StringArray notes;
            for (int i : infoFor (shown.chord.quality).tones) notes.add (juce::String (noteName (shown.chord, i, shown.home)));
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawFittedText (notes.joinIntoString ("  "), left.removeFromTop (18.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        }
        else
        {
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (12.5f));
            g.drawFittedText ("Point at a chord to see\nhow it's played", left.withTrimmedRight (12.0f).toNearestInt(), juce::Justification::centredLeft, 2);
        }

        constexpr int first = 33, last = 88;
        const auto isBlack = [] (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; };
        int whites = 0;
        for (int n = first; n <= last; ++n) whites += isBlack (n) ? 0 : 1;
        const float width = area.getWidth() / (float) whites;
        const int bass = hasChord ? Score::bassNear (shown.chord.low(), 40) : 0;
        const auto isHeld = [&] (int n) { return hasChord && (n == bass || std::find (shown.shape.begin(), shown.shape.end(), n) != shown.shape.end()); };

        for (bool black : { false, true })
        {
            int white = 0;
            for (int n = first; n <= last; ++n)
            {
                if (! isBlack (n)) ++white;
                if (isBlack (n) != black) continue;
                const auto key = black ? juce::Rectangle<float> (area.getX() + (float) white * width - 0.3f * width, area.getY(), 0.6f * width, 0.6f * area.getHeight())
                                       : juce::Rectangle<float> (area.getX() + (float) (white - 1) * width, area.getY(), width, area.getHeight()).reduced (0.5f, 0.0f);
                g.setColour (isHeld (n) ? (n == bass ? Curve::Colours::accent.darker (0.3f) : Curve::Colours::link) : black ? Curve::Colours::canvas : juce::Colour (0xffc9cad1));
                g.fillRoundedRectangle (key, 1.5f);
            }
        }
    }

private:
    ShownChord shown;
    bool hasChord = false;
};

//==============================================================================
/** How a chord's played on a guitar: the strings from the low E, which finger goes where, and the notes. */
class GuitarView final : public juce::Component
{
public:
    void show (const ShownChord* c)
    {
        const bool has = c != nullptr && c->guitar.isValid();
        if (has == hasChord && (! has || (shown.chord == c->chord && shown.guitar == c->guitar && shown.home == c->home)))
            return;
        hasChord = has;
        if (has) shown = *c;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        constexpr int rows = 4;
        const auto& shape = shown.guitar;
        const int highest = hasChord ? *std::max_element (shape.frets.begin(), shape.frets.end()) : 0;
        const int first = highest <= rows ? 1 : shape.position();
        const auto neck = getLocalBounds().toFloat().withTrimmedTop (11.0f).withTrimmedBottom (12.0f).withTrimmedLeft (22.0f).withTrimmedRight (8.0f);
        const float across = neck.getWidth() / 5.0f, down = neck.getHeight() / (float) rows;
        const auto stringAt = [&] (int s) { return neck.getX() + (float) s * across; };
        const auto fretAt = [&] (int fret) { return neck.getY() + ((float) (fret - first) + 0.5f) * down; };

        g.setColour (Curve::Colours::edge.brighter (0.25f));
        for (int s = 0; s < GuitarShape::numStrings; ++s) g.fillRect (stringAt (s) - 0.5f, neck.getY(), 1.0f, neck.getHeight());
        for (int f = 0; f <= rows; ++f) g.fillRect (neck.getX() - 0.5f, neck.getY() + (float) f * down - 0.5f, neck.getWidth() + 1.0f, 1.0f);
        if (first == 1)
        {
            g.setColour (Curve::Colours::dimText);      // the nut
            g.fillRect (neck.getX() - 0.5f, neck.getY() - 2.0f, neck.getWidth() + 1.0f, 3.0f);
        }
        if (! hasChord) return;

        const auto write = [&g] (const juce::String& text, float x, float y, float height, bool isBold)
        {
            g.setFont (juce::FontOptions (height).withStyle (isBold ? "Bold" : "Regular"));
            g.drawText (text, juce::Rectangle<float> (24.0f, 12.0f).withCentre ({ x, y }), juce::Justification::centred, false);
        };
        g.setColour (Curve::Colours::text);
        if (first > 1) write (juce::String (first), neck.getX() - 14.0f, fretAt (first), 11.0f, true);
        if (shape.barreFrom >= 0)
        {
            g.setColour (Curve::Colours::accent);
            g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (stringAt (shape.barreFrom) - 5.0f, fretAt (shape.position()) - 5.0f, stringAt (shape.barreTo) + 5.0f, fretAt (shape.position()) + 5.0f), 5.0f);
        }
        for (int s = 0; s < GuitarShape::numStrings; ++s)
        {
            const int fret = shape.frets[(size_t) s];
            const float x = stringAt (s);
            if (fret <= 0)
            {
                g.setColour (Curve::Colours::dimText);
                const auto mark = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ x, 4.5f });
                if (fret == 0) g.drawEllipse (mark, 1.0f);
                else
                {
                    g.drawLine ({ mark.getTopLeft(), mark.getBottomRight() }, 1.0f);
                    g.drawLine ({ mark.getTopRight(), mark.getBottomLeft() }, 1.0f);
                }
            }
            else
            {
                g.setColour (Curve::Colours::accent);
                g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ x, fretAt (fret) }));
                g.setColour (juce::Colours::white);
                write (juce::String (shape.fingers[(size_t) s]), x, fretAt (fret), 10.0f, true);
            }
            if (fret >= 0)
            {
                g.setColour (Curve::Colours::dimText);
                write (juce::String (noteName (shown.chord, GuitarShape::open[(size_t) s] + fret - shown.chord.root, shown.home)), x, neck.getBottom() + 7.0f, 9.5f, false);
            }
        }
    }

private:
    ShownChord shown;
    bool hasChord = false;
};

//==============================================================================
/** A round button that plays, or stops. */
class PlayButton final : public juce::Button
{
public:
    PlayButton() : juce::Button ("Play") {}

    void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
    {
        const auto area = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (getToggleState() ? Curve::Colours::accent : Curve::Colours::control.brighter (isDown ? 0.3f : isHighlighted ? 0.18f : 0.06f));
        g.fillEllipse (area);
        g.setColour (Curve::Colours::text);
        const auto middle = area.getCentre();
        const float r = 0.24f * area.getWidth();
        if (getToggleState())
            g.fillRect (juce::Rectangle<float> (1.7f * r, 1.7f * r).withCentre (middle));
        else
        {
            juce::Path p;
            p.addTriangle (middle.x - 0.75f * r, middle.y - r, middle.x - 0.75f * r, middle.y + r, middle.x + 1.15f * r, middle.y);
            g.fillPath (p);
        }
    }
};

//==============================================================================
/** One kind of idea: the one shown, and a way to the others. */
class IdeaCard final : public juce::Component
{
public:
    IdeaCard()
    {
        play.setTooltip ("Play or stop this idea");
        addAndMakeVisible (play);
        back.setButtonText ("<");
        back.setTooltip ("Show the idea before");
        addAndMakeVisible (back);
        more.setButtonText (">");
        more.setTooltip ("Show the next idea");
        addAndMakeVisible (more);
        theory.setButtonText ("Theory");
        theory.setTooltip ("Shows why this idea works, in pictures and words");
        addAndMakeVisible (theory);
        addAndMakeVisible (strip);
        section.setTooltip ("What the new section is for");
        addChildComponent (section);
    }

    void show (Kind newKind, const Idea* newIdea, int place, int total, double beatsPerBar, const juce::String& messageIfNone, HarmonyIdeasNode& node)
    {
        kind = newKind;
        hasIdea = newIdea != nullptr;
        message = messageIfNone;
        leadBeats = 0.0;
        leadChords = 0;
        std::vector<ShownChord> chords;
        if (hasIdea)
        {
            title = newIdea->title;
            why = newIdea->why;
            count = total > 1 ? juce::String (place + 1) + " of " + juce::String (total) : juce::String();
            const auto leadIn = node.leadInTo (*newIdea);
            if (! leadIn.empty())
                why << " Outlined: the end of your loop on the way there, played once.";
            leadBeats = beatsIn (leadIn);
            leadChords = (int) leadIn.size();
            const auto shapes = node.shapesFor (leadIn);
            for (size_t i = 0; i < leadIn.size(); ++i)
                chords.push_back ({ leadIn[i], i < shapes.size() ? shapes[i] : Shape {}, leadIn[i].isNew ? newIdea->home : node.getLoop().home, true });
            for (size_t i = 0; i < newIdea->prog.size(); ++i)
                chords.push_back ({ newIdea->prog[i], i < newIdea->shapes.size() ? newIdea->shapes[i] : Shape {}, newIdea->home, false });
        }
        strip.setChords (std::move (chords), beatsPerBar, false);
        play.setVisible (hasIdea);
        theory.setVisible (hasIdea);
        back.setVisible (hasIdea && total > 1);
        more.setVisible (hasIdea && total > 1);
        repaint();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8, 6);
        auto top = area.removeFromTop (22);
        play.setBounds (top.removeFromLeft (22));
        more.setBounds (top.removeFromRight (30));
        top.removeFromRight (countWidth);
        back.setBounds (top.removeFromRight (30));
        top.removeFromRight (8);
        theory.setBounds (top.removeFromRight (theoryWidth));
        top.removeFromRight (6);
        section.setBounds (top.removeFromRight (sectionWidth));
        area.removeFromTop (4);
        strip.setBounds (area.withTrimmedBottom (whyHeight));     // taller in a taller window
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (colourOf (kind));
        g.fillRoundedRectangle (getLocalBounds().toFloat().removeFromLeft (3.0f), 1.5f);

        auto area = getLocalBounds().reduced (8, 6);
        auto top = area.removeFromTop (22).withTrimmedRight (30);
        if (hasIdea) top.removeFromLeft (30);
        g.setFont (juce::FontOptions (14.0f).withStyle ("Bold"));
        g.drawText (kind == Kind::color ? "Color" : kind == Kind::swap ? "Swap" : "Go", top.removeFromLeft (44), juce::Justification::centredLeft);

        if (! hasIdea)
        {
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (message, top, juce::Justification::centredLeft);
            return;
        }

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (count, top.removeFromRight (countWidth), juce::Justification::centred);
        top.removeFromRight (30 + 8 + theoryWidth + 6 + (section.isVisible() ? sectionWidth + 6 : 0));
        g.setColour (Curve::Colours::text);
        g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText (title, top, juce::Justification::centredLeft, 1, 0.8f);

        area = area.withTop (strip.getBottom() + 4);
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText (why, area, juce::Justification::topLeft, 2, 0.85f);
    }

    PlayButton play;
    juce::TextButton back, more, theory;
    juce::ComboBox section;         // only Go has it
    ChordStrip strip;
    double leadBeats = 0.0;
    int leadChords = 0;

private:
    static constexpr int countWidth = 58, theoryWidth = 66, sectionWidth = 110, whyHeight = 37;
    Kind kind = Kind::color;
    bool hasIdea = false;
    juce::String title, why, count, message;
};

//==============================================================================
class HarmonyIdeasEditor final : public Curve::ScalingEditor,
                                 private juce::Timer
{
public:
    explicit HarmonyIdeasEditor (HarmonyIdeasNode& owner) : ScalingEditor (owner, 760, 672, Bypass::none), node (owner)
    {
        titleLabel.setText ("Harmony Ideas", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        loopLabel.setText ("Your Loop", juce::dontSendNotification);
        loopLabel.setFont (juce::FontOptions (14.0f).withStyle ("Bold"));
        content.addAndMakeVisible (loopLabel);
        status.setFont (juce::FontOptions (13.0f));
        status.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (status);

        edit.setTooltip ("Put in the loop's chords by hand, or put right those it's heard");
        edit.onClick = [this] { if (isEditing) finishEditing(); else startEditing (std::numeric_limits<int>::max()); };
        content.addAndMakeVisible (edit);

        listen.onClick = [this]
        {
            if (! finishEditing()) return;
            if (! node.wantsToListen())                        node.listen();
            else if (node.getHearing().soFar.isValid())       node.useWhatsHeard();
            else                                              node.stopListening();
        };
        content.addAndMakeVisible (listen);

        playLoop.setTooltip ("Play or stop your loop");
        playLoop.onClick = [this] { play (-1); };
        content.addChildComponent (playLoop);

        strip.setTooltip ("Click a chord to change it");
        strip.onClick = [this] (int i) { startEditing (i); };
        strip.onHover = [this] (int i) { hover (strip, i); };
        content.addAndMakeVisible (strip);

        pad.onChange = [this] (Progression chords, int chosen, int hear) { changeChords (std::move (chords), chosen, hear); };
        content.addChildComponent (pad);

        key.setTooltip ("The key the ideas are worked out in: change it if it's wrong");
        key.onClick = [this] { showKeyMenu(); };
        content.addChildComponent (key);
        length.setTooltip ("How many bars the loop is, for when it's been counted at half or double speed");
        length.onClick = [this] { showLengthMenu(); };
        content.addChildComponent (length);

        tempo.setSliderStyle (juce::Slider::LinearBar);
        tempo.setRange (HarmonyIdeasNode::minTempo, HarmonyIdeasNode::maxTempo, 0.1);
        tempo.setNumDecimalPlacesToDisplay (1);
        tempo.setTextValueSuffix (" BPM");
        tempo.setTooltip ("How fast the ideas are played");
        tempo.onValueChange = [this] { node.setTempo (tempo.getValue()); };
        content.addChildComponent (tempo);

        int id = 0;
        juce::String group;
        for (const auto& g : HarmonyIdeasNode::getGenres())
        {
            if (group != g.group) genre.addSectionHeading (group = g.group);
            genre.addItem (g.name, ++id);
        }
        genre.setTooltip ("The style the ideas and their rhythm are from");
        genreBinding = std::make_unique<InternalComboBoxBinding> (node.getGenreParameter(), genre);
        content.addAndMakeVisible (genre);
        near.addItemList (HarmonyIdeasNode::getNearNames(), 1);
        near.setTooltip ("How far the ideas go from what's usual in the genre");
        nearBinding = std::make_unique<InternalComboBoxBinding> (node.getNearParameter(), near);
        content.addAndMakeVisible (near);
        for (auto [label, text] : { std::pair (&genreLabel, "Genre"), std::pair (&nearLabel, "Ideas"), std::pair (&levelLabel, "Level"), std::pair (&playingLabel, "Chords") })
        {
            label->setText (text, juce::dontSendNotification);
            label->setFont (juce::FontOptions (13.0f));
            label->setColour (juce::Label::textColourId, Curve::Colours::dimText);
            content.addAndMakeVisible (*label);
        }

        hint.setFont (juce::FontOptions (15.0f));
        hint.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        hint.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (hint);

        for (int k = 0; k < 3; ++k)
        {
            auto& card = cards[(size_t) k];
            card.play.onClick = [this, k] { play (k); };
            card.back.onClick = [this, k] { showMore (k, -1); };
            card.more.onClick = [this, k] { showMore (k, 1); };
            card.theory.onClick = [this, k] { showTheory (openTheory == k ? -1 : k); };
            card.strip.onHover = [this, k] (int i) { hover (cards[(size_t) k].strip, i); };
            content.addChildComponent (card);
        }
        auto& section = cards[(size_t) Kind::go].section;
        section.addItemList (HarmonyIdeasNode::getSectionNames(), 1);
        section.setVisible (true);
        sectionBinding = std::make_unique<InternalComboBoxBinding> (node.getSectionParameter(), section);
        content.addChildComponent (theory);
        content.addAndMakeVisible (piano);
        content.addAndMakeVisible (guitar);

        loopFirst.setButtonText ("After My Loop");
        loopFirst.setTooltip ("Plays your loop before each idea");
        loopFirstBinding = std::make_unique<InternalButtonBinding> (node.getLoopFirstParameter(), loopFirst);
        loopFirstBinding->onParameterChanged = [this] { if (node.isPlaying() && playingCard >= 0) start (playingCard); };
        content.addAndMakeVisible (loopFirst);
        muteInput.setButtonText ("Mute Input");
        muteInput.setTooltip ("Silences what comes in while it plays");
        muteInputBinding = std::make_unique<InternalButtonBinding> (node.getMuteInputParameter(), muteInput);
        content.addAndMakeVisible (muteInput);
        drums.setButtonText ("Drums");
        drums.setTooltip ("Plays the genre's drums along with the chords");
        drumsBinding = std::make_unique<InternalButtonBinding> (node.getDrumsParameter(), drums);
        content.addAndMakeVisible (drums);
        bass.setButtonText ("Bass");
        bass.setTooltip ("Plays the genre's bass along with the chords");
        bassBinding = std::make_unique<InternalButtonBinding> (node.getBassParameter(), bass);
        content.addAndMakeVisible (bass);
        playing.addItemList (HarmonyIdeasNode::getPlayingNames(), 1);
        playing.setTooltip ("How the chords are played");
        playingBinding = std::make_unique<InternalComboBoxBinding> (node.getPlayingParameter(), playing);
        playingBinding->onParameterChanged = [this] { if (node.isPlaying() && playingCard != justOneChord) start (playingCard); };
        content.addAndMakeVisible (playing);
        level.setSliderStyle (juce::Slider::LinearHorizontal);
        level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        levelBinding = std::make_unique<InternalSliderBinding> (node.getLevelParameter(), level);
        level.setDoubleClickReturnValue (true, 0.0);
        level.setTooltip ("How loud it plays");
        content.addAndMakeVisible (level);

        node.setWindowVisible (true);
        node.update();
        refresh();
        startTimerHz (30);
        setStretch ({ 1.6f, 1.4f });
        openAtBaseSize();
    }

    ~HarmonyIdeasEditor() override
    {
        stopTimer();
        node.stopPlaying();
        node.setWindowVisible (false);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        titleLabel.setBounds (40, 10, content.getWidth() - 80, 20);     // clear of the help button
        auto area = content.getLocalBounds().reduced (12).withTrimmedTop (24);

        auto row = area.removeFromTop (24);
        listen.setBounds (row.removeFromRight (104));
        row.removeFromRight (6);
        edit.setBounds (row.removeFromRight (104));
        row.removeFromRight (6);
        playLoop.setBounds (row.removeFromLeft (22).withSizeKeepingCentre (22, 22));
        row.removeFromLeft (4);
        loopLabel.setBounds (row.removeFromLeft (84));
        status.setBounds (row);
        area.removeFromTop (6);
        strip.setBounds (area.removeFromTop (44));
        area.removeFromTop (6);

        row = area.removeFromTop (24);
        key.setBounds (row.removeFromLeft (124));
        row.removeFromLeft (6);
        length.setBounds (row.removeFromLeft (74));
        row.removeFromLeft (6);
        tempo.setBounds (row.removeFromLeft (92));
        near.setBounds (row.removeFromRight (112));
        nearLabel.setBounds (row.removeFromRight (46));
        row.removeFromRight (8);
        genre.setBounds (row.removeFromRight (156));
        genreLabel.setBounds (row.removeFromRight (50));
        area.removeFromTop (8);

        row = area.removeFromBottom (24);
        loopFirst.setBounds (row.removeFromLeft (126));
        muteInput.setBounds (row.removeFromLeft (104));
        playingLabel.setBounds (row.removeFromLeft (52));
        playing.setBounds (row.removeFromLeft (118));
        row.removeFromLeft (8);
        bass.setBounds (row.removeFromLeft (68));
        drums.setBounds (row.removeFromLeft (72));
        level.setBounds (row.removeFromRight (144));
        levelLabel.setBounds (row.removeFromRight (44));
        area.removeFromBottom (8);
        row = area.removeFromBottom (96);
        guitar.setBounds (row.removeFromRight (112));
        row.removeFromRight (10);
        piano.setBounds (row.withTrimmedTop (11).withTrimmedBottom (12));
        area.removeFromBottom (8);

        hint.setBounds (area);
        pad.setBounds (area);
        const int height = (area.getHeight() - 12) / 3;
        for (auto& card : cards)
        {
            card.setBounds (area.removeFromTop (height));
            area.removeFromTop (6);
        }
        if (openTheory >= 0)
        {
            cards[(size_t) openTheory].setBounds (hint.getBounds().withHeight (height));
            theory.setBounds (hint.getBounds().withTrimmedTop (height + 6));
        }
    }

private:
    void timerCallback() override
    {
        // While the window can't be seen, nothing's listened for
        const auto* peer = getPeer();
        const bool canBeSeen = peer == nullptr || ! peer->isOccluded();
        node.setWindowVisible (canBeSeen);
        if (! canBeSeen && ! node.isPlaying())
            return;

        node.update();
        while (const auto played = node.takePlayedChord())
            if (isEditing) pad.put (played->chord, played->correctsLast);
        if (node.getRevision() != shownRevision)
            refresh();
        showPlaying();
    }

    //==============================================================================
    void refresh()
    {
        shownRevision = node.getRevision();
        const bool has = node.hasLoop();
        if (node.wantsToListen()) isEditing = false;
        const auto& loop = node.getLoop();
        const auto& hearing = node.getHearing();

        {
            juce::String text;
            if (! has && node.wantsToListen())
            {
                using State = ChordListener::State;
                if (hearing.bypassed && hearing.isMidi)     text = "Bypassed";
                else if (hearing.isMidi)                    text = "Listening to MIDI...";
                else if (hearing.state == State::failed)         text = "The chord model isn't working: " + hearing.error;
                else if (hearing.state != State::listening) text = "Loading...";
                else if (hearing.bypassed)                  text = "Bypassed";
                else if (! hearing.hasAudio)                text = "Waiting for audio";
                else                                        text = "Listening...";
            }
            status.setText (text, juce::dontSendNotification);
        }

        const auto shown = has ? loop.chords : node.wantsToListen() ? hearing.soFar.chords : Progression {};
        const auto shapes = node.shapesFor (shown);
        std::vector<ShownChord> chords;
        for (size_t i = 0; i < shown.size(); ++i)
            chords.push_back ({ shown[i], i < shapes.size() ? shapes[i] : Shape {}, has ? loop.home : hearing.soFar.home, false });
        hoveredChord.reset();
        strip.setChords (std::move (chords), has ? loop.beatsPerBar : node.beatsPerBarNow(), ! has);
        strip.setChosen (isEditing ? chosenChord : -1, isEditing);

        edit.setButtonText (isEditing ? "Done" : has || node.wantsToListen() ? "Edit Chords" : "Enter Chords");
        edit.setToggleState (isEditing, juce::dontSendNotification);
        listen.setButtonText (node.wantsToListen() ? "Stop" : has ? "Listen Again" : "Listen");
        listen.setTooltip (node.wantsToListen() ? "Stop listening and go by the chords heard so far" : has ? "Forget this loop and listen for another" : "Start listening for a loop in what's playing");
        listen.setToggleState (node.wantsToListen(), juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &playLoop, &key, &length, &tempo }) c->setVisible (has);

        if (has)
        {
            key.setButtonText (juce::String (spell (loop.home.tonic, loop.home)) + " " + nameOf (loop.home.mode));
            const double bars = beatsIn (loop.chords) / loop.beatsPerBar;
            length.setButtonText (juce::String (bars, std::fmod (bars, 1.0) > 0.0 ? 1 : 0) + (juce::approximatelyEqual (bars, 1.0) ? " bar" : " bars"));
            tempo.setValue (loop.bpm, juce::dontSendNotification);
        }

        if (isEditing) pad.show (loop.chords, chosenChord, loop.home, has ? loop.beatsPerBar : node.beatsPerBarNow());
        pad.setVisible (isEditing);
        hint.setVisible (! has && ! isEditing);
        hint.setText ("Click Listen and play something that goes round, as audio or MIDI chords, about twice.\n"
                      "Or click Enter Chords and click, play or type them.\n\n"
                      "Once it has the loop, it suggests three ways on:\n"
                      "Color dresses the same chords, Swap changes one or two, and Go leads to a new section.", juce::dontSendNotification);

        if (std::exchange (shownIdeasFor, node.getIdeasNumber()) != node.getIdeasNumber())
            places = node.isOnlyGoNew() ? std::array<int, 3> { places[0], places[1], 0 } : std::array<int, 3> {};
        if (! has && openTheory >= 0) showTheory (-1);
        for (int k = 0; k < 3; ++k)
            refreshCard (k);
        drums.setVisible (node.hasDrums());
    }

    void refreshCard (int k)
    {
        auto& card = cards[(size_t) k];
        const auto& ideas = node.getIdeas()[(size_t) k];
        auto& place = places[(size_t) k];
        place = ideas.empty() ? 0 : (place + (int) ideas.size()) % (int) ideas.size();
        const auto message = node.isThinking() ? juce::String ("Working it out...") : node.getIdeasError().isNotEmpty() ? node.getIdeasError() : juce::String ("Nothing that suits this loop");
        card.show ((Kind) k, ideas.empty() ? nullptr : &ideas[(size_t) place], place, (int) ideas.size(), node.getLoop().beatsPerBar, message, node);
        card.setVisible (node.hasLoop() && ! isEditing && (openTheory < 0 || openTheory == k));
        card.theory.setToggleState (openTheory == k, juce::dontSendNotification);
        if (openTheory == k)
        {
            theory.setVisible (! ideas.empty());
            if (! ideas.empty()) theory.show (ideas[(size_t) place], node.getLoop().home);
        }
    }

    /** Opens the theory of a card's idea in place of the other cards, or with -1 brings them back. */
    void showTheory (int k)
    {
        openTheory = k;
        theory.setVisible (false);
        for (int c = 0; c < 3; ++c) refreshCard (c);
        layoutContent();
        showPlaying();
    }

    //==============================================================================
    void play (int k)
    {
        if (node.isPlaying() && playingCard == k)
            node.stopPlaying();
        else
            start (k);
        showPlaying();
    }

    void start (int k)
    {
        playingCard = k;
        if (k < 0)
            node.playLoop();
        else if (const auto& ideas = node.getIdeas()[(size_t) k]; ! ideas.empty())
            node.playIdea (ideas[(size_t) places[(size_t) k]]);
    }

    void showMore (int k, int step)
    {
        places[(size_t) k] += step;
        hoveredChord.reset();
        refreshCard (k);
        if (node.isPlaying() && playingCard == k)
            start (k);
    }

    void showPlaying()
    {
        const int span = playingCard == justOneChord ? -1 : node.getPlayingSpan();
        const bool isPlaying = node.isPlaying();
        playLoop.setToggleState (isPlaying && playingCard == -1, juce::dontSendNotification);
        for (int k = 0; k < 3; ++k)
            cards[(size_t) k].play.setToggleState (isPlaying && playingCard == k, juce::dontSendNotification);

        int inLoop = -1;
        std::array<int, 3> inCards { -1, -1, -1 };
        std::optional<ShownChord> sounding;
        if (span >= 0)
        {
            const auto& score = node.getScore();
            const auto& s = score.spans[(size_t) span];
            auto* const card = playingCard >= 0 ? &cards[(size_t) playingCard] : nullptr;
            sounding = ShownChord { s.chord, s.shape, card != nullptr && ! card->strip.getChords().empty() ? card->strip.getChords().back().home : node.getLoop().home, false };
            if (card != nullptr && node.isIdeaPart (s.part))
            {
                double start = 0.0;
                for (const auto& x : score.spans) if (x.part == s.part) { start = x.from; break; }
                inCards[(size_t) playingCard] = card->strip.indexAt (s.from - start + card->leadBeats);
            }
            else
            {
                double end = 0.0;
                for (const auto& x : score.spans) if (x.part == s.part) end = x.to;
                if (card != nullptr && s.from >= end - card->leadBeats)
                    inCards[(size_t) playingCard] = card->strip.indexAt (s.from - (end - card->leadBeats));
                else
                {
                    sounding->home = node.getLoop().home;
                    inLoop = strip.indexAt (std::fmod (s.from, beatsIn (node.getLoop().chords)));
                }
            }
        }
        if (sounding.has_value() && playingCard >= 0 && inCards[(size_t) playingCard] >= 0)
        {
            const auto& c = cards[(size_t) playingCard].strip.getChords()[(size_t) inCards[(size_t) playingCard]];
            sounding->home = c.home;
            sounding->guitar = c.guitar;
        }
        else if (sounding.has_value() && inLoop >= 0)
            sounding->guitar = strip.getChords()[(size_t) inLoop].guitar;
        strip.setPlaying (inLoop);
        for (size_t k = 0; k < 3; ++k) cards[k].strip.setPlaying (inCards[k]);
        if (openTheory >= 0)
        {
            const auto& card = cards[(size_t) openTheory];
            const int chord = inCards[(size_t) openTheory] >= 0 ? inCards[(size_t) openTheory] : hoveredCard == openTheory && hoveredChord.has_value() ? hoveredPlace : -1;
            theory.setNow (chord - card.leadChords);
        }
        // While they're put in, the one that's chosen
        if (isEditing && ! sounding.has_value() && ! hoveredChord.has_value() && ! strip.getChords().empty())
            sounding = strip.getChords()[(size_t) juce::jlimit (0, (int) strip.getChords().size() - 1, chosenChord)];
        const auto* const now = sounding.has_value() ? &*sounding : hoveredChord.has_value() ? &*hoveredChord : nullptr;
        piano.show (now);
        guitar.show (now);
    }

    void hover (const ChordStrip& from, int i)
    {
        if (i < 0) hoveredChord.reset(); else hoveredChord = from.getChords()[(size_t) i];
        hoveredPlace = i;
        hoveredCard = -1;
        for (int k = 0; k < 3; ++k) if (&cards[(size_t) k].strip == &from) hoveredCard = k;
        showPlaying();
    }

    //==============================================================================
    /** Opens the pad on a chord, or with the number there are, to add more. */
    void startEditing (int chosen)
    {
        // What's been heard is put right by hand rather than waited for
        if (node.wantsToListen())
        {
            if (node.getHearing().soFar.isValid()) node.useWhatsHeard();
            else                                   node.stopListening();
        }
        if (openTheory >= 0) showTheory (-1);
        isEditing = true;
        chosenChord = chosen;
        refresh();
    }

    /** False if what's typed isn't chords: then it stays open. */
    bool finishEditing()
    {
        if (isEditing)
        {
            if (! pad.finish()) return false;
            isEditing = false;
            refresh();
        }
        return true;
    }

    void changeChords (Progression chords, int chosen, int hear)
    {
        auto loop = node.getLoop();
        if (! node.hasLoop())
        {
            loop = {};
            loop.beatsPerBar = node.beatsPerBarNow();
            loop.sixEight = node.isSixEightNow();
            if (node.getHearing().soFar.bpm > 0.0)
                loop.bpm = juce::jlimit (HarmonyIdeasNode::minTempo, HarmonyIdeasNode::maxTempo, node.getHearing().soFar.bpm);
        }
        if (chords.empty()) loop.homeIsChosen = false;
        const auto heard = hear >= 0 && hear < (int) chords.size() ? std::optional<Chord> (chords[(size_t) hear]) : std::nullopt;
        loop.chords = std::move (chords);
        chosenChord = chosen;
        node.setLoop (std::move (loop));
        if (heard.has_value())
        {
            playingCard = justOneChord;
            node.playChord (*heard);
        }
        refresh();
    }

    void changeLoop (const std::function<void (HarmonyIdeasNode::Loop&)>& change)
    {
        auto loop = node.getLoop();
        change (loop);
        node.setLoop (std::move (loop));
        refresh();
    }

    void showKeyMenu()
    {
        const auto& loop = node.getLoop();
        juce::PopupMenu menu;
        menu.addItem ("Automatic", true, ! loop.homeIsChosen, [this] { node.setHomeAutomatic(); refresh(); });
        menu.addSeparator();
        for (auto mode : { Mode::major, Mode::minor, Mode::dorian, Mode::mixolydian, Mode::lydian, Mode::phrygian, Mode::harmonicMinor, Mode::blues })
        {
            juce::PopupMenu tonics;
            for (int i = 0; i < 12; ++i)
            {
                const Home home { i, mode };
                tonics.addItem (juce::String (spell (i, home)) + " " + nameOf (mode), true, home == loop.home, [this, home] { node.setHome (home); refresh(); });
            }
            const juce::String name (nameOf (mode));
            menu.addSubMenu (name.substring (0, 1).toUpperCase() + name.substring (1), tonics, true, nullptr, mode == loop.home.mode);
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (key).withDeletionCheck (*this));
    }

    void showLengthMenu()
    {
        const auto& loop = node.getLoop();
        const double bars = beatsIn (loop.chords) / loop.beatsPerBar;
        juce::PopupMenu menu;
        for (double times : { 0.5, 1.0, 2.0 })
        {
            const double bpm = loop.bpm * times;
            const bool possible = bpm >= HarmonyIdeasNode::minTempo && bpm <= HarmonyIdeasNode::maxTempo && beatsIn (loop.chords) * times <= mostBeats
                                  && std::all_of (loop.chords.begin(), loop.chords.end(), [times] (const Chord& c) { return std::fmod (c.beats * times, 1.0) <= 0.0 && c.beats * times >= 1.0; });
            const double count = bars * times;
            menu.addItem (juce::String (count, std::fmod (count, 1.0) > 0.0 ? 1 : 0) + (juce::approximatelyEqual (count, 1.0) ? " bar at " : " bars at ") + juce::String (bpm, 1) + " BPM", possible, juce::approximatelyEqual (times, 1.0), [this, times]
            {
                if (! juce::approximatelyEqual (times, 1.0))
                    changeLoop ([times] (auto& l) { for (auto& c : l.chords) c.beats *= times; l.bpm *= times; });
            });
        }
        if (juce::approximatelyEqual (loop.beatsPerBar, 3.0))
        {
            menu.addSeparator();
            for (bool sixEight : { false, true })
                menu.addItem (sixEight ? "Played in 6/8" : "Played in 3/4", true, loop.sixEight == sixEight, [this, sixEight] { node.setSixEight (sixEight); refresh(); });
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (length).withDeletionCheck (*this));
    }

    //==============================================================================
    HarmonyIdeasNode& node;
    int shownRevision = -1, shownIdeasFor = 0, playingCard = -1, openTheory = -1, hoveredCard = -1, hoveredPlace = -1;
    std::array<int, 3> places {};
    std::optional<ShownChord> hoveredChord;

    static constexpr int justOneChord = -2;     // that's playing, as it's put in
    bool isEditing = false;
    int chosenChord = 0;

    juce::Label titleLabel, loopLabel, status, hint, genreLabel, nearLabel, levelLabel, playingLabel;
    juce::TextButton edit, listen, key, length;
    PlayButton playLoop;
    ChordStrip strip;
    ChordPad pad;
    juce::Slider tempo, level;
    juce::ComboBox genre, near, playing;
    std::array<IdeaCard, 3> cards;
    TheoryPanel theory;
    PianoView piano;
    GuitarView guitar;
    juce::ToggleButton loopFirst, muteInput, drums, bass;
    std::unique_ptr<InternalComboBoxBinding> genreBinding, nearBinding, sectionBinding, playingBinding;
    std::unique_ptr<InternalButtonBinding> loopFirstBinding, muteInputBinding, drumsBinding, bassBinding;
    std::unique_ptr<InternalSliderBinding> levelBinding;
};
} // namespace

juce::AudioProcessorEditor* HarmonyIdeasNode::createEditor()    { return new HarmonyIdeasEditor (*this); }
