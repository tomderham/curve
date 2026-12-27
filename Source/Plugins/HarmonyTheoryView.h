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
#include "HarmonyExplain.h"
#include "HarmonyFingering.h"
#include "HarmonyPlayer.h"
#include "ScalingEditor.h"

namespace Harmony
{
/** A chord as it's shown: its name, how it's played, and what key it's named in. */
struct ShownChord
{
    Chord chord;
    Shape shape {};
    Home home;
    bool leadsThere = false;        // how the loop ends on the way to the idea, rather than in it
    GuitarShape guitar {};
};

//==============================================================================
/** A picture of an idea's chords: round the circle of fifths, note by note, or on a map of the notes they share. */
class TheoryPicture final : public juce::Component
{
public:
    enum class View { circle, notes, map };

    void show (std::vector<ShownChord> newChords, const Home& newHome, const Home& loopHome)
    {
        chords = std::move (newChords);
        home = newHome;
        old = loopHome;
        now = -1;
        placeTriangles();
        repaint();
    }

    void setView (View v)       { if (std::exchange (view, v) != v) repaint(); }
    void setNow (int index)     { if (std::exchange (now, index) != index) repaint(); }

    void paint (juce::Graphics& g) override
    {
        if (chords.empty()) return;
        if (view == View::circle)       paintCircle (g);
        else if (view == View::notes)   paintNotes (g);
        else                            paintMap (g);
    }

private:
    using P = juce::Point<float>;
    struct Triangle { std::array<P, 3> at; std::vector<int> chords; P middle() const { return (at[0] + at[1] + at[2]) / 3.0f; } };

    std::vector<ShownChord> chords;
    std::vector<Triangle> triangles;
    Home home, old;
    View view = View::circle;
    int now = -1;

    static juce::Colour lit()   { return Curve::Colours::link; }
    static bool isMajor (const Chord& c)    { const auto f = c.family(); return f == Family::major || f == Family::dominant || f == Family::altered; }

    static void text (juce::Graphics& g, const juce::String& t, P at, float size, bool bold = false)
    {
        g.setFont (bold ? juce::FontOptions (size).withStyle ("Bold") : juce::FontOptions (size));
        g.drawText (t, juce::Rectangle<float> (60.0f, size + 4.0f).withCentre (at), juce::Justification::centred, false);
    }

    /** The places of the chords on a root, counted from 1, repeats of a chord left out. */
    std::vector<int> roots() const
    {
        std::vector<int> out;
        for (const auto& c : chords) if (out.empty() || out.back() != c.chord.root) out.push_back (c.chord.root);
        return out;
    }

    void paintCircle (juce::Graphics& g)
    {
        const auto area = getLocalBounds().toFloat();
        const auto middle = area.getCentre();
        const float outer = 0.5f * juce::jmin (area.getWidth(), area.getHeight()) - 1.0f, r = 0.75f * outer, dot = 0.125f * outer;
        constexpr float turn = juce::MathConstants<float>::twoPi / 12.0f;
        const auto at = [&] (int root, float radius) { return middle.getPointOnCircumference (radius, (float) wrap (root * 7) * turn); };

        // The notes of the key, and of the loop's if it's another
        const auto band = [&] (int majorKey, float from, float to)
        {
            juce::Path p;
            const float start = ((float) wrap (majorKey * 7) - 1.5f) * turn;
            p.addPieSegment (juce::Rectangle<float> (2.0f * to, 2.0f * to).withCentre (middle), start, start + 7.0f * turn, from / to);
            return p;
        };
        g.setColour (lit().withAlpha (0.16f));
        g.fillPath (band (home.majorKey(), r - 1.35f * dot, r + 1.35f * dot));
        if (old.majorKey() != home.majorKey())
        {
            g.setColour (Curve::Colours::dimText.withAlpha (0.7f));
            g.strokePath (band (old.majorKey(), r - 1.6f * dot, r + 1.6f * dot), juce::PathStrokeType (1.0f));
        }

        // From root to root, and round to the first
        const auto order = roots();
        std::set<std::pair<int, int>> drawn;
        for (size_t i = 0; i < order.size() && order.size() > 1; ++i)
        {
            const int a = order[i], b = order[(i + 1) % order.size()];
            if (a == b || ! drawn.insert ({ a, b }).second) continue;
            const P from = at (a, r - 1.25f * dot), to = at (b, r - 1.45f * dot), across = to - from;
            const P bend = middle + ((from + to) * 0.5f - middle) * 0.6f + P (across.y, -across.x) * 0.08f;
            juce::Path p;
            p.startNewSubPath (from);
            p.quadraticTo (bend, to);
            const bool isNow = now >= 0 && now < (int) chords.size() && chords[(size_t) now].chord.root == a && chords[((size_t) now + 1) % chords.size()].chord.root == b;
            g.setColour (isNow ? Curve::Colours::text : lit().withAlpha (0.75f));
            juce::PathStrokeType stroke (isNow ? 2.2f : 1.4f);
            if (i + 1 == order.size())
            {
                juce::Path dashed;
                const float dashes[] { 4.0f, 4.0f };
                stroke.createDashedStroke (dashed, p, dashes, 2);
                g.fillPath (dashed);
            }
            else g.strokePath (p, stroke);
            const auto way = (to - bend) / juce::jmax (1.0f, to.getDistanceFrom (bend));
            juce::Path head;
            const P side (-way.y, way.x);
            head.addTriangle (to + way * 3.0f, to - way * 4.0f + side * 3.5f, to - way * 4.0f - side * 3.5f);
            g.fillPath (head);
        }

        for (int root = 0; root < 12; ++root)
        {
            const bool isUsed = std::find (order.begin(), order.end(), root) != order.end();
            const bool isNow = now >= 0 && now < (int) chords.size() && chords[(size_t) now].chord.root == root;
            const auto c = at (root, r);
            const auto spot = juce::Rectangle<float> (2.0f * dot, 2.0f * dot).withCentre (c).reduced (isUsed ? 0.0f : 2.5f);
            g.setColour (isNow ? Curve::Colours::accent : Curve::Colours::control);
            g.fillEllipse (spot);
            g.setColour (isNow ? Curve::Colours::text : isUsed ? lit() : Curve::Colours::edge);
            g.drawEllipse (spot, isUsed ? 1.6f : 1.0f);
            g.setColour (isUsed ? Curve::Colours::text : Curve::Colours::dimText);
            text (g, juce::String (spell (root, home)), c, isUsed ? 12.5f : 11.0f, isUsed);
            if (! isUsed) continue;
            juce::StringArray places;
            for (size_t i = 0; i < order.size(); ++i) if (order[i] == root) places.add (juce::String ((int) i + 1));
            g.setColour (Curve::Colours::dimText);
            text (g, places.joinIntoString (","), at (root, r + 1.65f * dot), 11.0f);
        }
    }

    void paintNotes (juce::Graphics& g)
    {
        double beats = 0.0;
        for (const auto& c : chords) beats += c.chord.beats;
        if (beats <= 0.0 || chords.front().shape[0] <= 0) return;

        std::vector<int> bass;
        int low = 200, high = 0, last = 40;
        for (int round = 0; round < 2; ++round)         // the bass as it settles once it goes round
        {
            bass.clear();
            for (const auto& c : chords) { bass.push_back (last = Score::bassNear (c.chord.low(), last)); low = juce::jmin (low, c.shape[0]); high = juce::jmax (high, c.shape[3]); }
        }
        const int bassLow = *std::min_element (bass.begin(), bass.end()), bassHigh = *std::max_element (bass.begin(), bass.end());

        auto area = getLocalBounds().toFloat().withTrimmedTop (18.0f).withTrimmedBottom (4.0f);
        const float each = area.getWidth() / (float) beats;
        const float gap = 10.0f, step = (area.getHeight() - gap) / (float) (high - low + bassHigh - bassLow + 3);
        const auto y = [&] (int note, bool isBass) { return area.getY() + ((float) (isBass ? high - low + 1 + bassHigh - note : high - note) + 0.5f) * step + (isBass ? gap : 0.0f); };
        const float thick = juce::jlimit (3.0f, 6.0f, 0.8f * step);

        float x = area.getX();
        for (size_t i = 0; i < chords.size(); ++i)
        {
            const auto& c = chords[i];
            const auto& to = chords[(i + 1) % chords.size()];
            const float width = each * (float) c.chord.beats, right = x + width - juce::jmin (13.0f, 0.3f * width), end = x + width;
            if ((int) i == now)
            {
                g.setColour (Curve::Colours::accent.withAlpha (0.25f));
                g.fillRoundedRectangle (x - 1.0f, 0.0f, width - 1.0f, (float) getHeight(), 4.0f);
            }
            g.setColour (c.chord.isNew ? lit() : Curve::Colours::text);
            g.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));
            g.drawFittedText (width < 40.0f ? juce::String ((int) i + 1) : juce::String (nameOf (c.chord, c.home)), juce::Rectangle<float> (x, 0.0f, width - 2.0f, 16.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.5f);

            const auto goes = Explainer::paired (c.shape, to.shape);
            const auto line = [&] (int note, int next, bool isBass)
            {
                const int by = std::abs (next - note);
                const auto colour = by == 0 ? juce::Colour (0xff5eead4) : by == 1 ? juce::Colour (0xfffdba74) : Curve::Colours::dimText;
                g.setColour (colour);
                g.fillRoundedRectangle (x, y (note, isBass) - 0.5f * thick, right - x, thick, 0.5f * thick);
                if (i + 1 < chords.size()) g.drawLine (right, y (note, isBass), end, y (next, isBass), by <= 1 ? 1.6f : 1.0f);
            };
            for (size_t v = 0; v < 4; ++v) line (c.shape[v], goes[v], false);
            line (bass[i], bass[(i + 1) % bass.size()], true);
            x = end;
        }
    }

    /** The map: fifths across, thirds on the slopes, so each major or minor chord's a triangle, put as near as can be to the one before. */
    static P onMap (int a, int b)       { return { (float) a + 0.5f * (float) b, -0.87f * (float) b }; }

    void placeTriangles()
    {
        triangles.clear();
        P last;
        for (size_t i = 0; i < chords.size(); ++i)
        {
            const auto& c = chords[i].chord;
            const bool major = isMajor (c), minor = c.family() == Family::minor;
            if (! major && ! minor) continue;
            Triangle best;
            float least = 1.0e9f;
            for (int b = -5; b <= 5; ++b) for (int a = -9; a <= 9; ++a)
            {
                if (wrap (7 * a + 4 * b) != c.root) continue;
                Triangle t { major ? std::array<P, 3> { onMap (a, b), onMap (a + 1, b), onMap (a, b + 1) } : std::array<P, 3> { onMap (a, b), onMap (a + 1, b), onMap (a + 1, b - 1) }, {} };
                if (const float d = t.middle().getDistanceFrom (last); d < least - 1.0e-4f) { least = d; best = t; }
            }
            last = best.middle();
            const auto there = std::find_if (triangles.begin(), triangles.end(), [&best] (const Triangle& t) { return t.at == best.at; });
            (there != triangles.end() ? *there : triangles.emplace_back (best)).chords.push_back ((int) i);
        }
    }

    void paintMap (juce::Graphics& g)
    {
        if (triangles.empty())
        {
            g.setColour (Curve::Colours::dimText);
            text (g, "-", getLocalBounds().toFloat().getCentre(), 13.0f);
            return;
        }
        auto used = juce::Rectangle<float> (triangles.front().at[0], triangles.front().at[1]);
        for (const auto& t : triangles) for (auto p : t.at) used = used.getUnion (juce::Rectangle<float> (p, p + P (0.001f, 0.001f)));
        const auto area = getLocalBounds().toFloat();
        const float scale = juce::jmin (62.0f, (area.getWidth() - 40.0f) / juce::jmax (0.1f, used.getWidth()), (area.getHeight() - 34.0f) / juce::jmax (0.1f, used.getHeight()));
        const auto at = [&] (P p) { return area.getCentre() + (p - used.getCentre()) * scale; };
        const auto isIn = [&] (P p) { return area.reduced (13.0f).contains (p); };

        for (const auto& t : triangles)
        {
            juce::Path p;
            p.addTriangle (at (t.at[0]), at (t.at[1]), at (t.at[2]));
            const bool isNow = std::find (t.chords.begin(), t.chords.end(), now) != t.chords.end();
            g.setColour (isNow ? Curve::Colours::accent.withAlpha (0.8f) : lit().withAlpha (0.22f));
            g.fillPath (p);
        }
        for (int b = -9; b <= 9; ++b) for (int a = -18; a <= 18; ++a)
        {
            const auto p = at (onMap (a, b));
            if (! isIn (p)) continue;
            g.setColour (Curve::Colours::edge.withAlpha (0.45f));
            for (auto [across, up] : { std::pair (1, 0), std::pair (0, 1), std::pair (-1, 1) })
                if (const auto q = at (onMap (a + across, b + up)); isIn (q)) g.drawLine ({ p, q }, 1.0f);
        }
        const float dot = juce::jlimit (7.0f, 11.0f, 0.2f * scale);
        for (int b = -9; b <= 9; ++b) for (int a = -18; a <= 18; ++a)
        {
            const auto p = at (onMap (a, b));
            if (! isIn (p)) continue;
            g.setColour (Curve::Colours::control);
            g.fillEllipse (juce::Rectangle<float> (2.0f * dot, 2.0f * dot).withCentre (p));
            g.setColour (Curve::Colours::text.withAlpha (0.85f));
            text (g, juce::String (spell (wrap (7 * a + 4 * b), home)), p, dot + 1.0f);
        }
        for (const auto& t : triangles)
        {
            juce::StringArray places;
            for (int i : t.chords) places.add (juce::String (i + 1));
            g.setColour (Curve::Colours::text);
            text (g, places.joinIntoString (","), at (t.middle()), juce::jlimit (9.0f, 14.0f, 0.24f * scale), true);
        }
    }
};

//==============================================================================
/** The theory behind the idea that's shown: a picture, what the chord that's sounding does, and what there is to learn. */
class TheoryPanel final : public juce::Component
{
public:
    TheoryPanel()
    {
        using View = TheoryPicture::View;
        int k = 0;
        for (auto [name, tip, v] : { std::tuple ("Circle of Fifths", "Shows the chords' roots in order, with the key shaded", View::circle),
                                     std::tuple ("Each Note", "Shows how each note moves: green stays, orange moves a semitone", View::notes),
                                     std::tuple ("Shared Notes", "Shows each chord as a triangle: those that touch share notes", View::map) })
        {
            auto& tab = tabs[(size_t) k++];
            tab.setButtonText (name);
            tab.setTooltip (tip);
            tab.onClick = [this, which = v] { chosen = which; setView (which); };
            addAndMakeVisible (tab);
        }
        addAndMakeVisible (picture);
        words.setMultiLine (true);
        words.setReadOnly (true);
        words.setCaretVisible (false);
        words.setScrollbarsShown (true);
        words.setPopupMenuEnabled (false);
        words.setBorder ({});
        words.setIndents (0, 0);
        for (int id : { juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId, juce::TextEditor::shadowColourId })
            words.setColour (id, juce::Colours::transparentBlack);
        addAndMakeVisible (words);
    }

    void show (const Idea& idea, const Home& loopHome)
    {
        home = idea.home;
        chords.clear();
        for (size_t i = 0; i < idea.prog.size(); ++i)
            chords.push_back ({ idea.prog[i], i < idea.shapes.size() ? idea.shapes[i] : Shape {}, idea.home, false });
        explained = Explainer::explain (idea.prog, idea.home);
        picture.show (chords, idea.home, loopHome);
        now = -1;

        const auto family = juce::String (idea.family);
        const bool isFar = family.startsWith ("nro") || family.startsWith ("hexa") || family.startsWith ("cmed") || family.startsWith ("coltrane");
        setView (chosen.value_or (isFar ? TheoryPicture::View::map : idea.kind == Kind::color ? TheoryPicture::View::notes : TheoryPicture::View::circle));

        words.clear();
        for (const auto& l : Explainer::lessons (idea, loopHome))
        {
            if (! words.isEmpty()) put ("\n\n", 6.0f, false, Curve::Colours::text);
            put (juce::String (l.heading) + "\n", 14.0f, true, Curve::Colours::text);
            put (juce::String (l.text) + "\n", 13.0f, false, Curve::Colours::text.withAlpha (0.9f));
            put (juce::String (l.deeper), 13.0f, false, Curve::Colours::dimText);
        }
        words.moveCaretToTop (false);
        repaint();
    }

    /** The chord that's sounding or pointed at, or -1. */
    void setNow (int index)
    {
        if (index < 0 || index >= (int) chords.size() || std::exchange (now, index) == index) return;
        picture.setNow (now);
        repaint (box);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (10, 8);
        auto left = area.removeFromLeft (juce::roundToInt (0.48f * (float) area.getWidth()));
        area.removeFromLeft (14);
        auto row = left.removeFromTop (22);
        const int width = (row.getWidth() - 8) / 3;
        for (auto& tab : tabs)
        {
            tab.setBounds (row.removeFromLeft (width));
            row.removeFromLeft (4);
        }
        left.removeFromTop (8);
        picture.setBounds (left);
        box = area.removeFromTop (78);
        area.removeFromTop (8);
        words.setBounds (area);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (Curve::Colours::control);
        g.fillRoundedRectangle (box.toFloat(), 4.0f);

        auto area = box.reduced (8, 5);
        if (now < 0 || now >= (int) chords.size())
        {
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawFittedText ("Play the idea, or point at a chord above, to see what each chord does", area, juce::Justification::centredLeft, 2);
            return;
        }
        const auto& c = chords[(size_t) now];
        const auto& e = explained[(size_t) now];
        const auto& next = chords[((size_t) now + 1) % chords.size()];

        auto top = area.removeFromTop (18);
        g.setColour (Curve::Colours::text);
        g.setFont (juce::FontOptions (15.0f).withStyle ("Bold"));
        const juce::String name (nameOf (c.chord, home));
        g.drawText (name, top, juce::Justification::centredLeft);
        top.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (juce::Font (juce::FontOptions (15.0f).withStyle ("Bold")), name)) + 10);
        const juce::String numeral (e.numeral);
        g.setColour (Curve::Colours::link);
        g.drawText (numeral, top, juce::Justification::centredLeft);
        top.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (juce::Font (juce::FontOptions (15.0f).withStyle ("Bold")), numeral)) + 12);
        juce::StringArray notes;
        for (int i : infoFor (c.chord.quality).tones) notes.add (juce::String (noteName (c.chord, i, home)) + " " + juce::String (Explainer::placeIn (c.chord, i)));
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (notes.joinIntoString (", "), top, juce::Justification::centredLeft, 1, 0.6f);

        g.setColour (Curve::Colours::text.withAlpha (0.9f));
        g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText (juce::String (e.role), area.removeFromTop (26), juce::Justification::centredLeft, 2, 0.8f);
        if (c.shape[0] > 0 && next.chord.root + 12 * next.chord.quality != c.chord.root + 12 * c.chord.quality)
        {
            g.setColour (Curve::Colours::dimText);
            g.drawFittedText ("To " + juce::String (nameOf (next.chord, home)) + ": " + juce::String (Explainer::moves (c.chord, c.shape, next.chord, next.shape, home)), area, juce::Justification::centredLeft, 2, 0.75f);
        }
    }

private:
    void setView (TheoryPicture::View v)
    {
        picture.setView (v);
        for (size_t i = 0; i < 3; ++i) tabs[i].setToggleState ((int) i == (int) v, juce::dontSendNotification);
    }

    void put (const juce::String& text, float size, bool bold, juce::Colour colour)
    {
        words.setFont (bold ? juce::FontOptions (size).withStyle ("Bold") : juce::FontOptions (size));
        words.setColour (juce::TextEditor::textColourId, colour);
        words.insertTextAtCaret (text);
    }

    std::array<juce::TextButton, 3> tabs;
    TheoryPicture picture;
    juce::TextEditor words;
    juce::Rectangle<int> box;
    std::vector<ShownChord> chords;
    std::vector<Explained> explained;
    std::optional<TheoryPicture::View> chosen;
    Home home;
    int now = -1;
};
}
