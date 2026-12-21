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

// The Tuner's window: a needle with a strobe around it, or an intonation check, over the note it
// reads, with the instrument's strings below and its mute footswitch beside.

#include "TunerNode.h"
#include "DrawnState.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"
#include "../UI/ZoomableEditor.h"

namespace
{
using Reading = TunerDsp::Reading;
namespace Palette = Curve::Colours;

constexpr int timerHz = 60;
const juce::Colour panelEdge { 0xff2c2c35 };
const juce::Colour grid { 0xff34353d };

juce::FontOptions fontOf (float height, bool bold = false)
{
    return bold ? juce::FontOptions (height).withStyle ("Bold") : juce::FontOptions (height);
}

float textWidth (const juce::FontOptions& font, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (juce::Font (font), text);
}

/** Green in tune and steady; otherwise from the text's colour to amber as it gets further off.
    Never red: out of tune isn't an error. */
juce::Colour tuneColour (const Reading& r)
{
    if (! r.isShown())
        return Palette::dimText;

    juce::Colour c;
    if (r.isInTune() || (r.state == Reading::State::held && std::abs (r.cents) <= TunerDsp::inTuneCents))
        c = Palette::success;
    else
        c = Palette::text.interpolatedWith (Palette::warning, juce::jlimit (0.0f, 1.0f, (float) (std::abs (r.cents) - 1.0) / 9.0f));

    return r.state == Reading::State::held ? c.withMultipliedAlpha (0.5f) : c;
}

/** The note's letter and its accidental, written with music's own signs. */
juce::String letterOf (int midi)
{
    return juce::String (TunerDsp::noteName (midi)).replace ("#", juce::String (juce::CharPointer_UTF8 ("\xe2\x99\xaf")));
}

juce::String centsText (const Reading& r)
{
    const int decimals = r.sigmaCents < 0.05 ? 2 : r.sigmaCents < 0.5 ? 1 : 0;
    const double shown = std::abs (r.cents) < 0.5 * std::pow (10.0, -decimals) ? 0.0 : r.cents;
    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    // A whole number as such: juce::String takes 0 decimal places to mean as many as it needs
    const auto magnitude = decimals > 0 ? juce::String (std::abs (shown), decimals) : juce::String (juce::roundToInt (std::abs (shown)));
    return (shown > 0.0 ? "+" : shown < 0.0 ? minus : juce::String()) + magnitude
         + juce::String (juce::CharPointer_UTF8 ("\xc2\xa2"));
}

/** Ordinal of a string counted from the highest, as players number them. */
juce::String stringOrdinal (int index, int count)
{
    return juce::String (count - index);
}

//==============================================================================
class PillButton final : public juce::Button
{
public:
    explicit PillButton (const juce::String& text) : Button (text)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    bool showsArrow = false;

    void paintButton (juce::Graphics& g, bool isHovered, bool isDown) override
    {
        const auto area = getLocalBounds().toFloat().reduced (0.5f);
        const auto radius = area.getHeight() / 2.0f;
        const auto on = getToggleState();

        g.setColour (on ? Palette::accent : (isHovered ? panelEdge.brighter (0.15f) : Palette::surface).withMultipliedBrightness (isDown ? 0.85f : 1.0f));
        g.fillRoundedRectangle (area, radius);
        if (! on)
        {
            g.setColour (panelEdge.brighter (0.1f));
            g.drawRoundedRectangle (area, radius, 1.0f);
        }

        auto text = getLocalBounds().reduced (8, 0);
        if (showsArrow)
        {
            const auto arrow = text.removeFromRight (8).toFloat().withSizeKeepingCentre (7.0f, 4.0f);
            juce::Path p;
            p.addTriangle (arrow.getX(), arrow.getY(), arrow.getRight(), arrow.getY(), arrow.getCentreX(), arrow.getBottom());
            g.setColour (Palette::dimText);
            g.fillPath (p);
            text.removeFromRight (2);
        }

        g.setColour (on ? juce::Colours::white : (isHovered ? Palette::text : Palette::dimText));
        g.setFont (fontOf (11.5f * (float) getHeight() / 24.0f, on));     // 24 high at its normal size
        g.drawFittedText (getButtonText(), text, juce::Justification::centred, 1, 0.8f);
    }
};

//==============================================================================
/** The reading: a needle with a strobe around it, or the intonation check, at whatever size it's given. */
class Display final : public juce::Component
{
public:
    void update (const TunerNode::Snapshot& s, bool checkingIntonation, const TunerDsp::IntonationCheck& check, double seconds)
    {
        snapshot = s;
        intonationMode = checkingIntonation;
        intonation = check;

        const auto& r = snapshot.reading;

        // The needle on a critically damped spring: quick while a note settles, heavier once it's
        // steady, so noise doesn't twitch it but a real change of a cent still shows in ~100 ms
        const double target = r.isShown() ? juce::jlimit (-60.0, 60.0, r.cents) : needle;
        const double omega = r.state == Reading::State::steady ? 14.0 : 30.0;
        const double steps = juce::jlimit (1.0, 8.0, std::ceil (seconds / 0.004));
        const double dt = seconds / steps;
        for (int n = 0; n < (int) steps; ++n)
        {
            const double acceleration = -omega * omega * (needle - target) - 2.0 * omega * needleSpeed;
            needleSpeed += acceleration * dt;
            needle += needleSpeed * dt;
        }

        // The pluck's furthest point, left on the arc, fading a second after the note settles
        if (r.state == Reading::State::settling && std::abs (r.peakCents) > 2.0)
        {
            pluckPeak = r.peakCents;
            pluckFade = 1.0;
        }
        else if (r.state != Reading::State::settling)
        {
            pluckFade = juce::jmax (0.0, pluckFade - seconds);
        }

        // Only when what it shows has changed: not 60 times a second with no note, the needle at rest
        drawn.add (intonationMode);
        drawn.add (intonation.step);
        drawn.add (intonation.openHz, 0.001);
        drawn.add (intonation.frettedHz, 0.001);
        drawn.add (intonation.offsetCents(), 0.01);
        drawn.add ((int) r.state);
        drawn.add (r.note);
        drawn.add (r.string);
        drawn.add (r.hz, 0.001);
        drawn.add (r.cents, 0.01);
        drawn.add (r.strobeTurns, 0.0005);
        drawn.add ((double) r.fundamentalLevel, 0.002);
        drawn.add (snapshot.measuring);
        drawn.add (snapshot.pinnedString);
        drawn.add ((int) snapshot.stringNotes.size());
        drawn.add (needle, 0.01);
        drawn.add (pluckPeak, 0.01);
        drawn.add (pluckFade, 0.002);

        if (drawn.changed())
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();

        // Tiny: the note on a tint of how far off it is. Short: the note and a bar
        if (area.getHeight() < 70.0f || area.getWidth() < 140.0f)
            return paintTiny (g, area);
        if (area.getHeight() < 120.0f || area.getWidth() < 260.0f)
            return paintStrip (g, area);

        if (intonationMode)
            paintIntonation (g, area);
        else
            paintNeedle (g, area);
    }

private:
    const Reading& reading() const { return snapshot.reading; }

    //==========================================================================
    /** The note's letter, its octave and, with an instrument, the string's number. */
    void drawNote (juce::Graphics& g, juce::Rectangle<float> area, float height, juce::Justification where = juce::Justification::centred)
    {
        const auto& r = reading();
        const auto colour = tuneColour (r);

        if (! r.isShown() || r.note < 0)
        {
            g.setColour (Palette::dimText.withAlpha (0.6f));
            g.setFont (fontOf (height * 0.8f, true));
            g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")), area, where);
            return;
        }

        const auto letter = letterOf (r.note);
        const auto octave = juce::String (TunerDsp::noteOctave (r.note));
        const auto big = fontOf (height, true), small = fontOf (height * 0.36f, true);
        const float letterWidth = textWidth (big, letter), octaveWidth = textWidth (small, octave);
        const float total = letterWidth + octaveWidth + height * 0.04f;

        float x = area.getCentreX() - total / 2.0f;
        if (where.testFlags (juce::Justification::left))
            x = area.getX();
        const float baseline = area.getCentreY() + height * 0.36f;

        g.setColour (colour);
        g.setFont (big);
        g.drawSingleLineText (letter, juce::roundToInt (x), juce::roundToInt (baseline));
        g.setColour (colour.withMultipliedAlpha (0.75f));
        g.setFont (small);
        g.drawSingleLineText (octave, juce::roundToInt (x + letterWidth + height * 0.04f), juce::roundToInt (baseline));

        // The string's number, from the highest, in a ring by the letter
        if (r.string >= 0 && r.string < (int) snapshot.stringNotes.size() && ! intonationMode)
        {
            const float d = height * 0.3f;
            const auto ring = juce::Rectangle<float> (x + letterWidth + height * 0.04f, baseline - height * 0.98f, d, d);
            g.setColour (snapshot.pinnedString == r.string ? Palette::accent : Palette::dimText.withAlpha (0.8f));
            g.drawEllipse (ring.reduced (0.5f), juce::jmax (1.0f, d * 0.07f));
            g.setFont (fontOf (d * 0.62f, true));
            g.drawText (stringOrdinal (r.string, (int) snapshot.stringNotes.size()), ring, juce::Justification::centred);
        }
    }

    void drawCents (juce::Graphics& g, juce::Rectangle<float> area, float height, juce::Justification where = juce::Justification::centred)
    {
        const auto& r = reading();
        if (! r.isShown())
            return;
        g.setColour (tuneColour (r));
        g.setFont (fontOf (height, true));
        g.drawFittedText (centsText (r), area.toNearestInt(), where, 1, 0.8f);
    }

    void drawHz (juce::Graphics& g, juce::Rectangle<float> area, float height)
    {
        const auto& r = reading();
        g.setColour (Palette::dimText.withAlpha (r.isShown() ? 1.0f : 0.6f));
        g.setFont (fontOf (height));
        const auto text = r.isShown() ? juce::String (r.hz, r.hz < 100.0 ? 3 : 2) + " Hz" : juce::String();
        g.drawFittedText (text, area.toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }

    //==========================================================================
    // The needle's scale: spread out near the middle, so a cent is easy to see
    static constexpr float maxAngle = 1.05f;   // 60 degrees each side
    static float angleFor (double cents)
    {
        const double c = juce::jlimit (-50.0, 50.0, cents);
        return maxAngle * (float) (std::asinh (c / 8.0) / std::asinh (50.0 / 8.0));
    }

    /** The needle finds the note and shows roughly how far off it is; the strobe around it, which
        stands still in tune and turns the way the string is off, a segment a second for each cent,
        is for the last cent. */
    void paintNeedle (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& r = reading();
        const auto colour = tuneColour (r);
        const float radius = juce::jmin (area.getWidth() * 0.42f, (area.getHeight() - 8.0f) / 1.22f);
        const auto pivot = juce::Point<float> (area.getCentreX(), area.getY() + radius * 1.2f + 4.0f);
        const auto at = [pivot] (float angle, float distance)
        {
            return pivot.translated (distance * std::sin (angle), -distance * std::cos (angle));
        };

        // The strobe: a ring of segments around the scale, from the first partial
        {
            const float inner = radius * 1.05f, outer = radius * 1.14f, mid = (inner + outer) * 0.5f;
            const float span = maxAngle + 0.12f;
            juce::Path track;
            track.addCentredArc (pivot.x, pivot.y, mid, mid, 0.0f, -span, span, true);
            g.setColour (Palette::surface);
            g.strokePath (track, juce::PathStrokeType (outer - inner, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Only near the note, where it's for: further off it would spin too fast to read, and
            // the needle shows it. Faded out from 8 to 15 cents
            const float level = r.isShown() ? r.fundamentalLevel : 0.0f;
            const float nearness = juce::jlimit (0.0f, 1.0f, (15.0f - (float) std::abs (r.cents)) / 7.0f);
            if (level > 0.0f && nearness > 0.0f && r.state != Reading::State::held)
            {
                juce::Graphics::ScopedSaveState state (g);
                g.reduceClipRegion ([&]
                {
                    juce::Path clip;
                    clip.addCentredArc (pivot.x, pivot.y, outer, outer, 0.0f, -span, span, true);
                    clip.addCentredArc (pivot.x, pivot.y, inner, inner, 0.0f, span, -span, false);
                    clip.closeSubPath();
                    return clip;
                }());

                const float period = 0.075f;    // Radians a segment and its gap take
                const float offset = (float) r.strobeTurns * period;
                g.setColour (colour.withAlpha (nearness * juce::jlimit (0.35f, 1.0f, 0.4f + 0.6f * std::sqrt (level))));
                for (float a = -span - period + offset; a < span; a += period)
                {
                    juce::Path segment;
                    segment.addCentredArc (pivot.x, pivot.y, outer, outer, 0.0f, a, a + period * 0.5f, true);
                    segment.addCentredArc (pivot.x, pivot.y, inner, inner, 0.0f, a + period * 0.5f, a, false);
                    segment.closeSubPath();
                    g.fillPath (segment);
                }
            }
        }

        // The arc, its in-tune zone, and its scale
        juce::Path arc;
        arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, -maxAngle, maxAngle, true);
        g.setColour (grid);
        g.strokePath (arc, juce::PathStrokeType (juce::jmax (2.0f, radius * 0.012f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path zone;
        zone.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (-TunerDsp::inTuneCents), angleFor (TunerDsp::inTuneCents), true);
        g.setColour (Palette::success.withAlpha (r.isInTune() ? 1.0f : 0.45f));
        g.strokePath (zone, juce::PathStrokeType (juce::jmax (4.0f, radius * 0.03f), juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        const float labelHeight = juce::jlimit (9.0f, 14.0f, radius * 0.07f);
        for (const int c : { -50, -30, -20, -10, -5, -2, -1, 0, 1, 2, 5, 10, 20, 30, 50 })
        {
            const bool major = c == 0 || std::abs (c) == 10 || std::abs (c) == 20 || std::abs (c) == 50;
            const float a = angleFor (c);
            const float inner = radius * (major ? 0.9f : 0.94f);
            g.setColour (c == 0 ? Palette::text.withAlpha (0.7f) : Palette::dimText.withAlpha (major ? 0.8f : 0.45f));
            g.drawLine ({ at (a, inner), at (a, radius * 0.985f) }, major ? 1.6f : 1.0f);

            if (major && c != 0)
            {
                const auto p = at (a, radius * 0.82f);
                g.setFont (fontOf (labelHeight));
                g.drawText (juce::String (std::abs (c)), juce::Rectangle<float> (labelHeight * 3.0f, labelHeight * 1.4f).withCentre (p),
                            juce::Justification::centred);
            }
        }

        // The pluck's furthest point, just inside the arc
        if (pluckFade > 0.0 && r.isShown())
        {
            const float a = angleFor (pluckPeak);
            juce::Path tick;
            tick.addTriangle (at (a, radius * 0.985f), at (a - 0.022f, radius * 0.93f), at (a + 0.022f, radius * 0.93f));
            g.setColour (Palette::warning.withAlpha ((float) (0.7 * pluckFade)));
            g.fillPath (tick);
        }

        // The needle
        if (r.isShown())
        {
            const float a = angleFor (needle);
            const auto tip = at (a, radius * 1.0f), tail = at (a, radius * 0.18f);
            g.setColour (colour.withAlpha (0.22f));
            g.drawLine ({ tail, tip }, juce::jmax (6.0f, radius * 0.035f));
            g.setColour (colour);
            g.drawLine ({ tail, tip }, juce::jmax (2.0f, radius * 0.011f));
        }

        // The note in the arc's middle, with the cents and Hz under it
        const float noteHeight = radius * 0.42f;
        const auto noteArea = juce::Rectangle<float> (area.getX(), pivot.y - radius * 0.78f, area.getWidth(), noteHeight);
        drawNote (g, noteArea, noteHeight);

        // Flat and sharp arrows either side of it, lit as it's flat or sharp; both green in tune
        if (r.isShown())
        {
            const float s = noteHeight * 0.2f, gap = noteHeight * 0.95f;
            const auto centre = noteArea.getCentre().translated (0.0f, noteHeight * 0.05f);
            const bool inTune = std::abs (r.cents) <= TunerDsp::inTuneCents;
            juce::Path flat, sharp;
            flat.addTriangle (centre.x - gap, centre.y, centre.x - gap - s, centre.y - s * 0.7f, centre.x - gap - s, centre.y + s * 0.7f);
            sharp.addTriangle (centre.x + gap, centre.y, centre.x + gap + s, centre.y - s * 0.7f, centre.x + gap + s, centre.y + s * 0.7f);
            const auto lit = [&] (bool on) { return on ? colour : Palette::dimText.withAlpha (0.25f); };
            g.setColour (lit (inTune || r.cents < 0.0));
            g.fillPath (flat);
            g.setColour (lit (inTune || r.cents > 0.0));
            g.fillPath (sharp);
        }

        const float centsHeight = juce::jmax (12.0f, radius * 0.14f);
        drawCents (g, { area.getX(), noteArea.getBottom() + radius * 0.02f, area.getWidth(), centsHeight * 1.2f }, centsHeight);
        drawHz (g, { area.getX(), pivot.y - radius * 0.17f, area.getWidth(), juce::jmax (11.0f, radius * 0.08f) * 1.3f },
                juce::jmax (11.0f, radius * 0.08f));
    }

    //==========================================================================
    void paintIntonation (juce::Graphics& g, juce::Rectangle<float> area)
    {
        area.reduce (10.0f, 4.0f);

        // What it hears now, small, so a wrong note shows
        auto top = area.removeFromTop (juce::jlimit (36.0f, 70.0f, area.getHeight() * 0.28f));
        const float noteHeight = top.getHeight() * 0.8f;
        drawNote (g, top.removeFromLeft (juce::jmin (top.getWidth() * 0.4f, noteHeight * 2.6f)), noteHeight, juce::Justification::left);
        drawCents (g, top.removeFromTop (top.getHeight() * 0.6f), juce::jmin (22.0f, noteHeight * 0.45f), juce::Justification::centredRight);
        drawHz (g, top.withTrimmedLeft (top.getWidth() * 0.4f), 11.0f);

        // The two notes, one row each
        area.removeFromTop (6.0f);
        const float rowHeight = juce::jlimit (24.0f, 34.0f, area.getHeight() * 0.2f);
        const auto row = [&] (const juce::String& title, double hz, bool waiting)
        {
            auto box = area.removeFromTop (rowHeight);
            area.removeFromTop (6.0f);
            g.setColour (waiting ? Palette::accent.withAlpha (0.18f) : Palette::surface);
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (waiting ? Palette::accent : panelEdge.brighter (0.1f));
            g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);

            box.reduce (10.0f, 0.0f);
            const auto value = box.removeFromRight (juce::jmin (110.0f, box.getWidth() * 0.4f));
            g.setColour (Palette::dimText);
            g.setFont (fontOf (12.5f));
            g.drawFittedText (title, box.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
            g.setColour (hz > 0.0 ? Palette::text : Palette::dimText.withAlpha (0.7f));
            g.setFont (fontOf (13.5f, hz > 0.0));
            g.drawFittedText (hz > 0.0 ? juce::String (hz, 2) + " Hz" : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")),
                              value.toNearestInt(), juce::Justification::centredRight, 1, 0.75f);
        };
        row ("1. The open string", intonation.openHz, intonation.step == 0);
        row ("2. Fretted at the 12th fret", intonation.frettedHz, intonation.step == 1);

        // What to do next, or how it came out
        area.removeFromTop (4.0f);
        if (intonation.step < 2)
        {
            g.setColour (Palette::dimText);
            g.setFont (fontOf (13.0f));
            g.drawFittedText (intonation.step == 0 ? "Pick an open string and let it ring."
                                                   : "Now fret the same string at the 12th fret and pick it. Or pick another open string to check that one instead.",
                              area.toNearestInt(), juce::Justification::centredTop, 3, 0.9f);
            return;
        }

        const double cents = intonation.offsetCents();
        const bool good = std::abs (cents) <= 2.0;
        Reading shown;
        shown.cents = cents;
        shown.sigmaCents = 0.1;
        g.setColour (good ? Palette::success : Palette::warning);
        g.setFont (fontOf (juce::jmin (24.0f, area.getHeight() * 0.35f), true));
        g.drawFittedText ("12th fret " + centsText (shown), area.removeFromTop (juce::jmin (30.0f, area.getHeight() * 0.45f)).toNearestInt(),
                          juce::Justification::centred, 1, 0.8f);
        g.setColour (Palette::text);
        g.setFont (fontOf (12.5f));
        g.drawFittedText (juce::String (good ? "The intonation is good on this string."
                                             : cents > 0.0 ? "Sharp: lengthen the string. Move its saddle back, away from the neck."
                                                           : "Flat: shorten the string. Move its saddle forward, toward the neck."),
                          area.toNearestInt(), juce::Justification::centredTop, 3, 0.9f);
    }

    //==========================================================================
    void paintStrip (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& r = reading();
        auto noteArea = area.removeFromLeft (juce::jmin (area.getWidth() * 0.38f, area.getHeight() * 1.6f));
        drawNote (g, noteArea.reduced (4.0f), juce::jmin (noteArea.getHeight() * 0.72f, noteArea.getWidth() * 0.6f));

        auto right = area.reduced (8.0f, area.getHeight() * 0.18f);
        const auto centsRow = right.removeFromTop (right.getHeight() * 0.5f);
        drawCents (g, centsRow, juce::jmin (centsRow.getHeight() * 0.8f, 26.0f));

        // A bar from -50 to +50 cents, filling from the middle; green in tune
        const auto bar = right.withSizeKeepingCentre (right.getWidth(), juce::jmin (right.getHeight() * 0.6f, 14.0f));
        g.setColour (Palette::surface);
        g.fillRoundedRectangle (bar, bar.getHeight() / 2.0f);
        g.setColour (Palette::success.withAlpha (0.5f));
        g.fillRect (bar.withSizeKeepingCentre (2.0f, bar.getHeight() + 6.0f));
        if (r.isShown())
        {
            const float x = bar.getCentreX() + bar.getWidth() * 0.5f * (float) (angleFor (needle) / maxAngle);
            const auto fill = juce::Rectangle<float>::leftTopRightBottom (juce::jmin (x, bar.getCentreX()), bar.getY(),
                                                                          juce::jmax (x, bar.getCentreX()), bar.getBottom());
            g.setColour (tuneColour (r));
            g.fillRoundedRectangle (fill.getWidth() < 3.0f ? fill.withSizeKeepingCentre (3.0f, fill.getHeight()) : fill, 3.0f);
        }
    }

    void paintTiny (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& r = reading();
        if (r.isShown())
        {
            g.setColour (tuneColour (r).withAlpha (0.3f));
            g.fillRoundedRectangle (area.reduced (2.0f), 6.0f);
        }
        drawNote (g, area, juce::jmin (area.getHeight() * 0.72f, area.getWidth() * 0.45f));
    }

    TunerNode::Snapshot snapshot;
    bool intonationMode = false;
    TunerDsp::IntonationCheck intonation;
    double needle = 0.0, needleSpeed = 0.0, pluckPeak = 0.0, pluckFade = 0.0;
    DrawnState drawn;
};

//==============================================================================
/** The instrument's strings, each with its last steady reading. Click one to measure against
    it alone, for a string too far out to be recognised; click it again to let go. */
class StringRow final : public juce::Component
{
public:
    std::function<void (int)> onClick;
    float scale = 1.0f;     // the window's, for its text and marks

    void update (const TunerNode::Snapshot& s)
    {
        snapshot = s;

        // Only when what it shows has changed
        drawn.add (snapshot.pinnedString);
        drawn.add ((int) snapshot.reading.state);
        drawn.add (snapshot.reading.string);
        drawn.add (snapshot.reading.cents, 0.01);

        for (const auto note : snapshot.stringNotes)
            drawn.add (note);

        for (const auto cents : snapshot.stringCents)
            drawn.add (cents, 0.01);   // NaN, for none, compares as itself

        if (drawn.changed())
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const int count = (int) snapshot.stringNotes.size();
        if (count == 0)
            return;

        const auto area = getLocalBounds().toFloat().reduced (8.0f, 4.0f);
        const float w = area.getWidth() / (float) count;
        for (int i = 0; i < count; ++i)
        {
            const auto chip = juce::Rectangle<float> (area.getX() + (float) i * w, area.getY(), w, area.getHeight()).reduced (3.0f, 0.0f);
            const bool pinned = snapshot.pinnedString == i;
            const bool current = snapshot.reading.isShown() && snapshot.reading.string == i;

            g.setColour (pinned ? Palette::accent.withAlpha (0.3f) : Palette::surface);
            g.fillRoundedRectangle (chip, 6.0f);
            g.setColour (current ? Palette::accent : panelEdge.brighter (0.1f));
            g.drawRoundedRectangle (chip.reduced (0.5f), 6.0f, current ? 1.6f : 1.0f);

            const int midi = snapshot.stringNotes[(size_t) i];
            auto inner = chip.reduced (4.0f, 3.0f);
            const auto dotRow = inner.removeFromBottom (juce::jmin (10.0f * scale, inner.getHeight() * 0.3f));
            g.setColour (current ? Palette::text : Palette::dimText);
            g.setFont (fontOf (juce::jmin (15.0f * scale, inner.getHeight() * 0.8f), current));
            g.drawFittedText (letterOf (midi) + juce::String (TunerDsp::noteOctave (midi)), inner.toNearestInt(), juce::Justification::centred, 1, 0.7f);

            // Its last steady reading: green in tune, amber not, an empty ring before one
            const double cents = i < (int) snapshot.stringCents.size() ? snapshot.stringCents[(size_t) i] : std::numeric_limits<double>::quiet_NaN();
            const auto dot = dotRow.withSizeKeepingCentre (7.0f * scale, 7.0f * scale);
            if (std::isfinite (cents))
            {
                g.setColour (std::abs (cents) <= TunerDsp::inTuneCents ? Palette::success : Palette::warning);
                g.fillEllipse (dot);
            }
            else
            {
                g.setColour (Palette::dimText.withAlpha (0.5f));
                g.drawEllipse (dot, 1.0f);
            }
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int count = (int) snapshot.stringNotes.size();
        if (count == 0 || onClick == nullptr)
            return;
        const auto area = getLocalBounds().toFloat().reduced (8.0f, 4.0f);
        if (area.getWidth() <= 0.0f || e.position.x < area.getX() || e.position.x >= area.getRight())
            return;    // in the margin, outside every string
        const int i = (int) ((e.position.x - area.getX()) / (area.getWidth() / (float) count));
        if (i >= 0 && i < count)
            onClick (i);
    }

    juce::String getTooltipFor (juce::Point<int> p) const
    {
        const int count = (int) snapshot.stringNotes.size();
        if (count == 0)
            return {};
        const auto area = getLocalBounds().toFloat().reduced (8.0f, 4.0f);
        if (area.getWidth() <= 0.0f)
            return {};
        const int i = juce::jlimit (0, count - 1, (int) (((float) p.x - area.getX()) / (area.getWidth() / (float) count)));
        return snapshot.pinnedString == i ? "Click again to detect the string automatically"
                                          : "Click a string to tune; if none is selected, the string is detected automatically";
    }

private:
    TunerNode::Snapshot snapshot;
    DrawnState drawn;
};

class StringRowWithTips final : public juce::Component, public juce::SettableTooltipClient
{
public:
    StringRowWithTips() { addAndMakeVisible (row); row.setInterceptsMouseClicks (false, false); }
    void resized() override { row.setBounds (getLocalBounds()); }
    void mouseMove (const juce::MouseEvent& e) override { setTooltip (row.getTooltipFor (e.getPosition())); }
    void mouseUp (const juce::MouseEvent& e) override { row.mouseUp (e); }
    StringRow row;
};
}

//==============================================================================
class TunerEditor final : public juce::AudioProcessorEditor,
                          public Curve::ZoomableEditor,
                          private juce::Timer
{
public:
    explicit TunerEditor (TunerNode& owner)
        : AudioProcessorEditor (owner), node (owner)
    {
        instrumentButton.showsArrow = true;
        instrumentButton.setTooltip ("Select an instrument");
        instrumentButton.onClick = [this] { showInstrumentMenu(); };
        headerBar.addAndMakeVisible (instrumentButton);

        referenceButton.showsArrow = true;
        referenceButton.setTooltip ("The pitch of A4 that the notes are tuned to");
        referenceButton.onClick = [this] { showReferenceMenu(); };
        headerBar.addAndMakeVisible (referenceButton);

        settingsButton.showsArrow = true;
        settingsButton.setTooltip ("Intonation check, temperament, capo and other options");
        settingsButton.onClick = [this] { showSettingsMenu(); };
        headerBar.addAndMakeVisible (settingsButton);

        muteSwitch.setLitWhenToggled (true, "Muted", "Live");
        muteSwitch.setLedColour (Palette::danger);
        muteSwitch.setTooltip ("Mutes the output while you tune, as a pedal tuner's footswitch does. Map it to a footswitch with MIDI Learn");
        addAndMakeVisible (muteSwitch);

        toneButton.setTooltip ("Plays the note you're tuning to, or the string you've picked, to tune by ear");
        addAndMakeVisible (toneButton);

        startOverButton.setTooltip ("Starts the check again, from the open string");
        startOverButton.onClick = [this] { intonation = {}; intonationCapture.reset(); waitForNewNote = false; };
        headerBar.addChildComponent (startOverButton);
        doneButton.setTooltip ("Back to the tuner");
        doneButton.onClick = [this] { setIntonationMode (false); };
        headerBar.addChildComponent (doneButton);
        intonationTitle.setText ("Intonation Check", juce::dontSendNotification);
        intonationTitle.setFont (fontOf (13.0f, true));
        intonationTitle.setColour (juce::Label::textColourId, Palette::text);
        headerBar.addChildComponent (intonationTitle);

        headerBar.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (headerBar);

        learnBanner.setColour (juce::Label::backgroundColourId, Palette::accent.withAlpha (0.9f));
        learnBanner.setColour (juce::Label::textColourId, juce::Colours::white);
        learnBanner.setJustificationType (juce::Justification::centred);
        learnBanner.setFont (fontOf (12.5f, true));
        learnBanner.setText ("Play a reference note and let it ring. Click here to cancel", juce::dontSendNotification);
        learnBanner.setInterceptsMouseClicks (true, false);
        learnBanner.addMouseListener (this, false);
        addChildComponent (learnBanner);

        strings.row.onClick = [this] (int i) { node.setPinnedString (node.getPinnedString() == i ? -1 : i); };
        addAndMakeVisible (display);
        addAndMakeVisible (strings);

        node.addMeasurer();

        // Setting the limits resizes the editor, which updates the saved size
        const auto size = node.getEditorSize();
        setResizable (true, false);
        setResizeLimits (TunerNode::minEditorWidth, TunerNode::minEditorHeight, TunerNode::maxEditorWidth, TunerNode::maxEditorHeight);
        setSize (size.width, size.height);

        updateLabels();
        layOut();

        lastTick = juce::Time::getMillisecondCounterHiRes();
        startTimerHz (timerHz);
    }

    ~TunerEditor() override
    {
        stopTimer();
        node.setChromaticOverride (false);

        // Its button is here, so the tone doesn't go on without it
        if (node.getToneParameter().isOn())
            node.getToneParameter().set (0.0f);
        if (hidden)
            node.showMeasurer();
        node.removeMeasurer();
        node.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Palette::canvas);

        // Muted: said along the top, in red, so it isn't left on by mistake
        if (node.getMuteParameter().isOn())
        {
            g.setColour (Palette::danger);
            g.fillRect (getLocalBounds().removeFromTop (3));
        }
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { 460, 340 }; }

    void resized() override
    {
        node.setEditorSize (getWidth(), getHeight());
        layOut();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.eventComponent == &learnBanner)
            stopLearning();
    }

private:
    void layOut()
    {
        auto area = getLocalBounds().withTrimmedTop (3);
        const bool hasOutput = node.getTotalNumOutputChannels() > 0;
        const bool full = area.getWidth() >= 300 && area.getHeight() >= 200;
        const bool withSwitch = hasOutput && area.getWidth() >= 420 && area.getHeight() >= 200;
        const bool withStrings = full && ! intonationMode && node.getInstrument() != TunerNode::chromatic && area.getHeight() >= 260;

        for (juce::Component* c : { (juce::Component*) &instrumentButton, (juce::Component*) &referenceButton })
            c->setVisible (full && ! intonationMode);
        settingsButton.setVisible (full);
        for (juce::Component* c : { (juce::Component*) &startOverButton, (juce::Component*) &doneButton, (juce::Component*) &intonationTitle })
            c->setVisible (full && intonationMode);
        muteSwitch.setVisible (withSwitch);
        toneButton.setVisible (withSwitch && ! intonationMode);
        strings.setVisible (withStrings);

        // The controls around the reading grow and shrink with the window, as the reading does, as
        // other effects' controls do: their sizes are for the window as it first opens
        const auto zoom = getZoomSize();
        const float scale = juce::jlimit (0.8f, 3.0f, juce::jmin ((float) area.getWidth() / (float) zoom.x,
                                                                  (float) area.getHeight() / (float) zoom.y));
        const auto px = [scale] (int size) { return juce::roundToInt ((float) size * scale); };

        // The top row is laid out at its normal size and scaled as a whole, as the effects' controls
        // are: a menu takes its scale from the button it opens from
        headerBar.setVisible (full);
        if (full)
        {
            const auto row = area.removeFromTop (px (34));
            headerBar.setTransform ({});
            headerBar.setBounds (0, 0, juce::roundToInt ((float) row.getWidth() / scale), 34);
            headerBar.setTransform (juce::AffineTransform::scale (scale).translated ((float) row.getX(), (float) row.getY()));

            auto header = headerBar.getLocalBounds().reduced (8, 5);
            settingsButton.setBounds (header.removeFromRight (34));
            header.removeFromRight (6);

            if (intonationMode)
            {
                doneButton.setBounds (header.removeFromRight (64));
                header.removeFromRight (6);
                startOverButton.setBounds (header.removeFromRight (90));
                intonationTitle.setBounds (header);
            }
            else
            {
                instrumentButton.setBounds (header.removeFromLeft (juce::jmin (200, header.getWidth() * 3 / 5)));
                header.removeFromLeft (6);
                referenceButton.setBounds (header.removeFromLeft (juce::jmin (112, header.getWidth())));
            }
        }

        if (withSwitch)
        {
            auto column = area.removeFromRight (px (96)).reduced (px (6), px (8));
            toneButton.setBounds (column.removeFromBottom (px (24)).reduced (px (4), 0));
            column.removeFromBottom (px (8));
            muteSwitch.setBounds (column.withSizeKeepingCentre (column.getWidth(), juce::jmin (column.getHeight(), px (170))));
        }

        strings.row.scale = scale;
        if (withStrings)
            strings.setBounds (area.removeFromBottom (px (juce::jlimit (40, 56, area.getHeight() / 7))).reduced (px (4), px (2)));

        display.setBounds (area.reduced (4));
        learnBanner.setFont (fontOf (12.5f * scale, true));
        learnBanner.setBounds (getLocalBounds().removeFromTop (px (30)).reduced (px (6), px (3)));
    }

    void setIntonationMode (bool on)
    {
        intonationMode = on;
        intonation = {};
        intonationCapture.reset();
        waitForNewNote = false;
        lastState = Reading::State::none;

        // The fretted note isn't one of the open strings, so it reads chromatically meanwhile
        node.setChromaticOverride (on);
        layOut();
    }

    void updateLabels()
    {
        instrumentButton.setButtonText (node.getInstrumentName()
                                        + (node.getTranspose() != 0 && node.getInstrument() != TunerNode::chromatic
                                               ? (node.getTranspose() > 0 ? ", capo " + juce::String (node.getTranspose())
                                                                          : ", down " + juce::String (-node.getTranspose()))
                                               : juce::String()));
        referenceButton.setButtonText ("A4 " + juce::String (node.getReferenceParameter().get(), 1) + " Hz");
        settingsButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x8b\xaf")));
    }

    //==========================================================================
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double seconds = juce::jlimit (0.0, 0.1, (now - lastTick) / 1000.0);
        lastTick = now;

        // While the window can't be seen, nothing is read for it; the tone goes on
        const auto* peer = getPeer();
        if (const bool canBeSeen = peer == nullptr || ! peer->isOccluded(); canBeSeen == hidden)
        {
            hidden = ! canBeSeen;
            if (hidden)
                node.hideMeasurer();
            else
                node.showMeasurer();
        }

        node.getSnapshot (snapshot);
        const auto& r = snapshot.reading;

        if (learning)
        {
            if (const double hz = learnCapture.feed (r, seconds, 0.5, 0.15); hz > 0.0)
            {
                node.learnReference (hz);
                stopLearning();
            }
        }

        if (intonationMode)
        {
            // After a note's taken, the next counts only once it's played afresh: a new pluck,
            // or the last note stopped
            const bool plucked = r.state == Reading::State::settling && lastState != Reading::State::settling;
            if (waitForNewNote && (plucked || ! r.isActive()))
            {
                waitForNewNote = false;
                intonationCapture.reset();
            }

            if (! waitForNewNote)
            {
                if (const double hz = intonationCapture.feed (r, seconds, 0.5, 0.3); hz > 0.0)
                {
                    intonation.take (hz);
                    intonationCapture.reset();
                    waitForNewNote = true;
                }
            }
        }
        lastState = r.state;

        display.update (snapshot, intonationMode, intonation, seconds);
        strings.row.update (snapshot);

        // Settings changed elsewhere, e.g. the reference from MIDI
        const auto reference = node.getReferenceParameter().get();
        const bool muted = node.getMuteParameter().isOn();
        if (! juce::exactlyEqual (reference, shownReference) || muted != shownMuted || node.getInstrument() != shownInstrument
            || node.getTranspose() != shownTranspose)
        {
            shownReference = reference;
            shownMuted = muted;
            shownInstrument = node.getInstrument();
            shownTranspose = node.getTranspose();
            updateLabels();
            layOut();
            repaint();
        }
    }

    void startLearning()
    {
        learning = true;
        learnCapture.reset();
        learnBanner.setVisible (true);
        learnBanner.toFront (false);
    }

    void stopLearning()
    {
        learning = false;
        learnBanner.setVisible (false);
    }

    //==========================================================================
    void showInstrumentMenu()
    {
        juce::PopupMenu menu;
        menu.addItem ("Chromatic", true, node.getInstrument() == TunerNode::chromatic, [this] { setInstrument (TunerNode::chromatic); });
        menu.addSeparator();

        juce::String group;
        juce::PopupMenu sub;
        const auto& list = TunerDsp::instruments();
        const auto flush = [&]
        {
            if (group.isNotEmpty())
                menu.addSubMenu (group, sub, true, nullptr, node.getInstrument() >= 0 && node.getInstrument() < TunerNode::customInstrument()
                                                                && group == list[(size_t) node.getInstrument()].group);
            sub = {};
        };
        for (size_t i = 0; i < list.size(); ++i)
        {
            if (group != list[i].group)
            {
                flush();
                group = list[i].group;
            }
            juce::String notes;
            for (const int m : list[i].strings)
                notes << TunerDsp::noteName (m) << " ";
            sub.addItem (juce::String (list[i].name) + "  (" + notes.trim() + ")", true, node.getInstrument() == (int) i,
                         [this, i] { setInstrument ((int) i); });
        }
        flush();

        menu.addSeparator();
        menu.addItem ("Custom Notes...", true, node.getInstrument() == TunerNode::customInstrument(), [this] { editCustomStrings(); });
        showMenu (menu, instrumentButton);
    }

    /** Shows a menu whose items do nothing if the window's gone by the time one is picked. */
    void showMenu (juce::PopupMenu& menu, juce::Component& target)
    {
        juce::Component::SafePointer<TunerEditor> safeThis (this);
        for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        {
            auto& item = it.getItem();
            if (item.action != nullptr)
                item.action = [safeThis, action = std::move (item.action)] { if (safeThis != nullptr) action(); };
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
    }

    void setInstrument (int index)
    {
        node.setInstrument (index);
        updateLabels();
        layOut();
    }

    void editCustomStrings()
    {
        auto* alert = new juce::AlertWindow ("Custom Notes",
                                             "The notes to tune to, lowest first, separated by spaces: an instrument's strings, or any "
                                             "other notes. A note can have cents after it, e.g. G3-2 for 2 cents flat of G3.",
                                             juce::AlertWindow::QuestionIcon);
        alert->addTextEditor ("strings", node.getCustomStrings(), "Notes:");
        alert->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        alert->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        juce::Component::SafePointer<TunerEditor> safeThis (this);
        alert->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, alert] (int result)
        {
            if (result != 1 || safeThis == nullptr)
                return;
            if (safeThis->node.setCustomStrings (alert->getTextEditorContents ("strings")))
                safeThis->setInstrument (TunerNode::customInstrument());
            else
                juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon, "Custom Notes",
                                                        "Those aren't notes Curve can read. Write each as a letter, an optional # or b, and an "
                                                        "octave, e.g. E2 F#3 Bb1, up to 12 of them.");
        }), true);

        // JUCE gives a dialog's buttons the focus first; the field takes it, and its text selected, so typing replaces it
        alert->getTextEditor ("strings")->grabKeyboardFocus();
    }

    void showReferenceMenu()
    {
        juce::PopupMenu menu;
        const float current = node.getReferenceParameter().get();
        for (const float hz : { 415.0f, 430.0f, 432.0f, 435.0f, 438.0f, 440.0f, 441.0f, 442.0f, 443.0f, 444.0f, 445.0f, 446.0f })
            menu.addItem ("A4 = " + juce::String (juce::roundToInt (hz)) + " Hz", true, std::abs (current - hz) < 0.05f, [this, hz] { setReference (hz); });
        menu.addSeparator();
        menu.addItem ("Learn from a Note", true, learning, [this] { learning ? stopLearning() : startLearning(); });
        menu.addItem ("Other...", [this] { enterReference(); });
        showMenu (menu, referenceButton);
    }

    void setReference (float hz)
    {
        auto& p = node.getReferenceParameter();
        p.beginChangeGesture();
        p.set (hz);
        p.endChangeGesture();
        updateLabels();
    }

    void enterReference()
    {
        auto* alert = new juce::AlertWindow ("Reference", "The pitch of A4, from 415 to 466 Hz:", juce::AlertWindow::QuestionIcon);
        alert->addTextEditor ("hz", juce::String (node.getReferenceParameter().get(), 1), "A4 (Hz):");
        alert->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        alert->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        juce::Component::SafePointer<TunerEditor> safeThis (this);
        alert->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, alert] (int result)
        {
            if (result == 1 && safeThis != nullptr)
            {
                const auto text = alert->getTextEditorContents ("hz").trim();
                const float hz = text.getFloatValue();
                if (text.containsOnly ("0123456789.") && hz >= TunerNode::minReference && hz <= TunerNode::maxReference)
                    safeThis->setReference (hz);
                else
                    juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon, "Reference",
                                                            "The reference must be a number of hertz from 415 to 466, e.g. 442.");
            }
        }), true);

        // As in editCustomStrings()
        alert->getTextEditor ("hz")->grabKeyboardFocus();
    }

    void showSettingsMenu()
    {
        juce::PopupMenu menu, temperaments, roots, capo, input;

        menu.addItem ("Check Intonation", true, intonationMode, [this] { setIntonationMode (! intonationMode); });
        menu.addSeparator();

        for (size_t i = 0; i < TunerDsp::temperaments().size(); ++i)
            temperaments.addItem (TunerDsp::temperaments()[i].name, true, node.getTemperament() == (int) i,
                                  [this, i] { node.setTemperament ((int) i); });
        menu.addSubMenu ("Temperament", temperaments);

        for (int pc = 0; pc < 12; ++pc)
            roots.addItem (letterOf (pc), true, node.getRoot() == pc, [this, pc] { node.setRoot (pc); });
        menu.addSubMenu ("Temperament's Key", roots, node.getTemperament() != 0);

        for (int s = -12; s <= 12; ++s)
            capo.addItem (s == 0 ? juce::String ("None") : (s > 0 ? "+" : "") + juce::String (s) + (std::abs (s) == 1 ? " semitone" : " semitones"),
                          true, node.getTranspose() == s, [this, s] { node.setTranspose (s); updateLabels(); });
        menu.addSubMenu ("Capo or Tune Down", capo, node.getInstrument() != TunerNode::chromatic);

        const int inputs = node.getTotalNumInputChannels();
        if (inputs > 1)
        {
            input.addItem ("All Channels, Summed", true, node.getChannel() == 0, [this] { node.setChannel (0); });
            for (int ch = 1; ch <= inputs; ++ch)
                input.addItem ("Channel " + juce::String (ch), true, node.getChannel() == ch, [this, ch] { node.setChannel (ch); });
            menu.addSubMenu ("Listen To", input);
        }

        menu.addSeparator();
        menu.addItem ("Clear String Marks", node.getInstrument() != TunerNode::chromatic, false, [this] { node.clearStringMarks(); });
        menu.addItem ("Show Window When Muted", node.getTotalNumOutputChannels() > 0, node.getShowsWhenMuted(),
                      [this] { node.setShowsWhenMuted (! node.getShowsWhenMuted()); });
        if (node.getInstrument() == TunerNode::customInstrument())
            menu.addItem ("Edit Custom Notes...", [this] { editCustomStrings(); });

        showMenu (menu, settingsButton);
    }

    //==========================================================================
    TunerNode& node;
    TunerNode::Snapshot snapshot;

    PillButton instrumentButton { "Chromatic" }, referenceButton { "A4 440.0 Hz" }, settingsButton { "" };
    PillButton toneButton { "Play Tone" }, startOverButton { "Start Over" }, doneButton { "Done" };
    juce::Label intonationTitle;
    juce::Component headerBar;   // the buttons along the top, scaled with the window, so their menus are too
    Curve::BypassSwitch muteSwitch;
    juce::Label learnBanner;
    Display display;
    StringRowWithTips strings;

    InternalButtonBinding muteBinding { node.getMuteParameter(), muteSwitch };
    InternalButtonBinding toneBinding { node.getToneParameter(), toneButton };

    TunerDsp::SteadyCapture learnCapture, intonationCapture;
    TunerDsp::IntonationCheck intonation;
    Reading::State lastState = Reading::State::none;
    bool intonationMode = false, learning = false, waitForNewNote = false, shownMuted = false;
    float shownReference = 0.0f;
    int shownInstrument = -2, shownTranspose = 0;
    double lastTick = 0.0;
    bool hidden = false;         // its window can't be seen, so the node reads nothing for it
};

juce::AudioProcessorEditor* TunerNode::createEditor()
{
    return new TunerEditor (*this);
}
