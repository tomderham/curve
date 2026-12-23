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

#include <numeric>
#include <optional>

#include "Faceplate.h"

namespace Curve::Faceplate
{
/**
    The modeled hardware's part of an effect window: a panel behind its controls, with a window
    onto the circuit that shows, over the first seconds after it starts, something that sets the
    sound, worked out by the effect's own code at the controls as set:
    - a trace on a log scale (a delay's sweep in ms, a filter's corner in Hz), or
    - a tail, as one shape in dB, the left's up and the right's down, over a time of its own, or
    - echoes, as bars in dB, the left's up and the right's down, over a time of their own, or
    - levels, a waveform's cycles, or a spectrum, as lines named in a key, or
    - a tone's partials, or voices at their pitches, as bars, or
    - copies of a sound, as dots placed by their timing and tuning.
    Drawn when the controls change; it doesn't move. The editor puts any live readout over
    getPlotArea().
*/
class GraphPanel final : public juce::Component
{
public:
    static constexpr double seconds = 4.0;

    /** Round values for a log scale's grid lines, with the text for each. */
    struct Scale
    {
        std::vector<double> ticks;
        std::function<juce::String (double)> format;

        static Scale milliseconds()
        {
            return { { 0.0002, 0.0003, 0.0005, 0.001, 0.0015, 0.002, 0.003, 0.004, 0.005, 0.006, 0.008, 0.010, 0.015, 0.020,
                       0.030, 0.050, 0.075, 0.100, 0.150, 0.200, 0.300, 0.500 },
                     [] (double s) { const double ms = 1000.0 * s; return juce::String (ms, ms < 1.0 ? 1 : 0) + " ms"; } };
        }

        static Scale hertz()
        {
            return { { 20.0, 30.0, 50.0, 100.0, 200.0, 300.0, 500.0, 1000.0, 2000.0, 3000.0, 5000.0, 10000.0, 20000.0 },
                     [] (double hz) { return hz >= 1000.0 ? juce::String (hz / 1000.0, 0) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; } };
        }
    };

    GraphPanel()
    {
        setInterceptsMouseClicks (false, false);
        setBufferedToImage (true);
    }

    void setAreas (juce::Rectangle<int> newPanel, juce::Rectangle<int> newWell)
    {
        panel = newPanel;
        well = newWell;
        repaint();
    }

    /** Thin lines on the panel, between groups of controls. */
    void setDividers (std::vector<juce::Rectangle<int>> newDividers)
    {
        dividers = std::move (newDividers);
        repaint();
    }

    /** Where the plot is, for a readout over it. */
    juce::Rectangle<int> getPlotArea() const { return well.reduced (6, 5); }

    /** A trace over the window's seconds, at evenly spaced times, against a range on a log scale,
        named in a key, if it has a name; marks, if any, at the times (in seconds) of what moves it, such as notes played, each with
        its name, if given, above it in the caption's row. A slow sweep can have a longer time of its
        own (see secondsForSweep()). */
    void setTrace (std::vector<double> newValues, juce::Range<double> newRange, Scale newScale, juce::Colour newColour, juce::String newCaption,
                   std::vector<double> newMarks = {}, juce::StringArray newMarkNames = {}, juce::String newName = {},
                   double newLength = seconds)
    {
        // The name alone as a level, for the key
        setLevels ({ { {}, std::move (newName) } }, newColour, std::move (newCaption));
        markNames = std::move (newMarkNames);
        marks = std::move (newMarks);
        values = std::move (newValues);
        range = newRange;
        scale = std::move (newScale);
        plotSeconds = newLength;
    }

    /** The time a sweep is drawn over: the window's seconds, or one whole cycle, in whole seconds, if
        that's longer. */
    static double secondsForSweep (double hz)
    {
        return hz > 0.0 ? juce::jlimit (seconds, 60.0, std::ceil (1.0 / hz)) : seconds;
    }

    /** Echoes of a sound played at 0, over their own number of seconds: a bar for each, at its time,
        its level (1 = 0 dBFS) up from the middle for the left and down for the right, shaded by how
        bright it is (0 to 1); with the sound itself, dim. */
    struct Echo
    {
        double at = 0.0;
        float left = 0.0f, right = 0.0f, bright = 1.0f;
    };

    struct Echoes
    {
        double seconds = 1.0;
        float played = 0.0f;
        std::vector<Echo> repeats;
        bool shown = true;
    };

    void setEchoes (Echoes newEchoes, juce::String playedName, juce::String name, juce::Colour newColour)
    {
        // The names alone as levels, for the key
        setLevels ({ { {}, std::move (playedName), true }, { {}, std::move (name) } }, newColour, {}, true);
        echoes = std::move (newEchoes);
    }

    /** A sound played at 0 and what rings on after it, over its own number of seconds, in equal slices:
        levels (1 = the sound's own at full), the left's up from the middle and the right's down, as one
        shape, shaded by how bright it is (0 to 1); with the sound itself, dim. */
    struct Tail
    {
        double seconds = 1.0;
        float played = 0.0f;
        std::vector<float> left, right, bright;
    };

    void setTail (Tail newTail, juce::String playedName, juce::String name, juce::Colour newColour)
    {
        setLevels ({ { {}, std::move (playedName), true }, { {}, std::move (name) } }, newColour, {}, true);
        tail = std::move (newTail);
    }

    /** A gain (1 = unity) over the window's seconds, in equal slices, on a linear scale or in dB
        (-48 to 0); one line, or more, each named in a key after the caption (a second line takes
        a lighter shade, a dim one gray, drawn under the others). The linear scale reaches the
        highest level, or leastTop if that's higher: one that holds every setting's keeps the
        scale still as the controls move. */
    struct Level
    {
        std::vector<float> values;
        juce::String name;
        bool dim = false;
    };

    void setLevels (std::vector<Level> newLevels, juce::Colour newColour, juce::String newCaption, bool inDecibels = false,
                    float leastTop = 1.0f)
    {
        values.clear();
        plotSeconds = seconds;
        copies.clear();
        voices.clear();
        cycle = spectrum = pitch = false;
        partials.clear();
        echoes.shown = false;
        tail = {};
        decibels = inDecibels;
        lowestTop = leastTop;
        levels = std::move (newLevels);
        colour = newColour;
        caption = std::move (newCaption);
        repaint();
    }

    /** A waveform over a few cycles, in place of the seconds, its length (such as "45 ms") at the
        right: lines as for setLevels, on a linear scale either side of 0 that fits the largest. Or
        up to fixedTopDb (dBFS), with lines at levels under it, so that a line keeps its size as
        another changes; 6 dB more at a time for one that doesn't fit. */
    void setCycle (std::vector<Level> newLevels, juce::Colour newColour, juce::String newCaption, juce::String newLength,
                   std::optional<int> fixedTopDb = {})
    {
        setLevels (std::move (newLevels), newColour, std::move (newCaption));
        cycle = true;
        cycleTopDb = fixedTopDb;
        cycleLength = std::move (newLength);
    }

    /** Levels in dB over frequency, from spectrumLowHz to spectrumHighHz on a log scale, each line
        evenly spaced across it: lines as for setLevels, from floorDb to topDb; marks, if any, at
        frequencies that matter, such as where a filter is tuned. */
    static constexpr double spectrumLowHz = 50.0, spectrumHighHz = 20000.0;

    void setSpectrum (std::vector<Level> newLevels, juce::Colour newColour, juce::String newCaption,
                      float newFloorDb, float newTopDb, std::vector<double> newMarks = {})
    {
        setLevels (std::move (newLevels), newColour, std::move (newCaption), true);
        spectrum = true;
        spectrumRange = { newFloorDb, newTopDb };
        marks = std::move (newMarks);
    }

    /** Partials, such as a tone and the harmonics made from it, as bars at their frequencies, from
        partialsLowHz to spectrumHighHz on a log scale, up from floorDb to topDb; the dim ones named
        by one key, the others by another. One under floorDb isn't drawn. */
    struct Partial
    {
        double hz = 0.0;
        float db = 0.0f;
        bool dim = false;
    };

    static constexpr double partialsLowHz = 500.0;

    void setPartials (std::vector<Partial> newPartials, juce::String dimName, juce::String name, juce::Colour newColour,
                      juce::String newCaption, float newFloorDb, float newTopDb)
    {
        // The names alone as levels, for the key
        setLevels ({ { {}, std::move (name) }, { {}, std::move (dimName), true } }, newColour, std::move (newCaption), true);
        spectrumRange = { newFloorDb, newTopDb };
        partials = std::move (newPartials);
    }

    /** A pitch's name at the left of its height in the plot, in place of a key: in the lines' shade,
        or dim for the note played. */
    struct PitchLabel
    {
        float semitones = 0.0f;
        juce::String text;
        bool dim = false;
    };

    /** Pitches in semitones (0 = the note played), in equal slices, on a linear scale that holds all
        of them: lines as for setLevels, but unnamed, e.g. a shifted voice, with the note played dim
        under it, and a label for each pitch that matters; marks, if any, at times (in seconds) such
        as a footswitch pressed, each with its name above it. Over the window's seconds, shown if
        overTime. */
    void setPitches (std::vector<Level> newLines, std::vector<PitchLabel> newLabels, juce::Colour newColour, bool overTime = false,
                     std::vector<double> newMarks = {}, juce::StringArray newMarkNames = {})
    {
        setLevels (std::move (newLines), newColour, {});
        pitch = true;
        pitchOverTime = overTime;
        pitchLabels = std::move (newLabels);
        marks = std::move (newMarks);
        markNames = std::move (newMarkNames);
    }

    /** Copies of a sound against the sound itself: a dot for each, across by how late it is (left of 0,
        early), up by how sharp, and the louder the larger (gain 1 = the sound's own level). `name` is
        which of the names each goes by: the first is the sound's own, dim. */
    struct Copy
    {
        double ms = 0.0, cents = 0.0;
        float gain = 1.0f;
        int name = 0;
    };

    void setCopies (std::vector<Copy> newCopies, const juce::StringArray& names, juce::Colour newColour, juce::Range<double> newMs, int newCents)
    {
        // The names alone as levels, for the key: the dim one last, so the others get the lines' shades
        std::vector<Level> key;
        for (int i = 1; i < names.size(); ++i)
            key.push_back ({ {}, names[i] });
        key.push_back ({ {}, names[0], true });
        setLevels (std::move (key), newColour, {});
        copies = std::move (newCopies);
        copiesMs = newMs;
        copiesCents = newCents;
    }

    /** Voices at their pitches, in semitones from the note played: a bar for each, as high as its level
        (0 to 1), with its name beside it, on a scale across from low to high, with ticks named under it. */
    struct Voice
    {
        float semitones = 0.0f, level = 0.0f;
        juce::String name;
        bool dim = false;
    };

    struct VoiceTick
    {
        float semitones = 0.0f;
        juce::String text;
    };

    void setVoices (std::vector<Voice> newVoices, juce::Colour newColour, juce::Range<float> newSemitones, std::vector<VoiceTick> newTicks)
    {
        setLevels ({}, newColour, {});
        voices = std::move (newVoices);
        voicesRange = newSemitones;
        voiceTicks = std::move (newTicks);
    }

    /** Just the panel, with an empty window, until the picture is worked out. */
    void setColour (juce::Colour newColour)
    {
        colour = newColour;
        repaint();
    }

    /** What tints the panel, where the accent's own tint doesn't suit it. */
    void setPanelTint (juce::Colour newTint)
    {
        tint = newTint;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (panel.isEmpty())
            return;

        drawPanel (g, panel.toFloat(), panelColour (tint.isTransparent() ? colour : tint));
        drawWell (g, well.toFloat());
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        for (const auto& d : dividers)
            g.fillRect (d);

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (well.reduced (1));
        auto area = drawFrame (g, well.toFloat().reduced (6.0f, 5.0f));
        const auto plot = area.withTrimmedLeft (34.0f).withTrimmedTop (5.0f).withTrimmedBottom (2.0f).withTrimmedRight (cycle ? 36.0f : 18.0f);
        if (echoes.shown)
            drawEchoes (g, area.withTrimmedLeft (16.0f).withTrimmedRight (4.0f).withTrimmedTop (3.0f).withTrimmedBottom (11.0f), area);
        else if (! tail.left.empty())
            drawTail (g, area.withTrimmedLeft (16.0f).withTrimmedRight (4.0f).withTrimmedTop (3.0f).withTrimmedBottom (11.0f), area);
        else if (! copies.empty())
            drawCopies (g, area, area.withTrimmedLeft (50.0f).withTrimmedRight (8.0f).withTrimmedBottom (11.0f));
        else if (! voices.empty())
            drawVoices (g, area.reduced (8.0f, 0.0f).withTrimmedTop (3.0f).withTrimmedBottom (12.0f));
        else if (! partials.empty())
            drawPartials (g, area, plot.withTrimmedBottom (9.0f));
        else if (spectrum)
            drawSpectrum (g, area, plot.withTrimmedBottom (9.0f));
        else if (pitch)
            drawPitches (g, area, plot.withTrimmedLeft (pitchGutter - 34.0f));
        else if (cycle)
            drawCycle (g, area, plot);
        else if (! values.empty())
            drawTrace (g, area, plot);
        else if (! levels.empty())
            drawLevels (g, area, plot);
    }

private:
    /** The caption, the window's length, and what's left for the plot. */
    juce::Rectangle<float> drawFrame (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setFont (juce::FontOptions (9.0f));
        g.setColour (Colours::dimText.withAlpha (0.8f));
        g.drawText (caption, area.removeFromTop (11.0f), juce::Justification::centredLeft, false);
        if (! spectrum && ! (pitch && ! pitchOverTime) && partials.empty() && copies.empty() && ! echoes.shown && tail.left.empty() && ! (levels.empty() && values.empty()))
            g.drawText (cycle ? cycleLength : juce::String (juce::roundToInt (plotSeconds)) + " s", area.withTrimmedTop (area.getHeight() - 11.0f),
                        juce::Justification::centredRight, false);
        return area;
    }

    void drawSeconds (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        for (int second = 1; second < juce::roundToInt (plotSeconds); ++second)
        {
            const float x = plot.getX() + plot.getWidth() * (float) (second / plotSeconds);
            g.drawVerticalLine (juce::roundToInt (x), plot.getBottom() - 3.0f, plot.getBottom());
        }
    }

    void drawGridLine (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot, float y, const juce::String& text)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (Colours::dimText.withAlpha (0.8f));
        g.drawText (text, juce::Rectangle<float> (area.getX(), y - 6.0f, 32.0f, 12.0f), juce::Justification::centredRight, false);
    }

    /** The marks: a short dashed line down from the top, a small notch, and its name, if it has one. */
    void drawMarks (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        for (auto at : marks)
        {
            const float x = (float) juce::roundToInt (plot.getX() + plot.getWidth() * (float) (at / plotSeconds)) + 0.5f;
            const float dashes[] = { 2.0f, 2.0f };
            g.setColour (Colours::dimText.withAlpha (0.45f));
            g.drawDashedLine ({ x, plot.getY(), x, plot.getBottom() }, dashes, 2, 1.0f);
            juce::Path notch;
            notch.addTriangle (x - 3.0f, plot.getY() - 3.0f, x + 3.0f, plot.getY() - 3.0f, x, plot.getY() + 1.0f);
            g.fillPath (notch);
        }
        g.setColour (Colours::dimText.withAlpha (0.8f));
        for (int i = 0; i < juce::jmin (markNames.size(), (int) marks.size()); ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) (marks[(size_t) i] / plotSeconds);
            g.drawText (markNames[i], juce::Rectangle<float> (x - 3.0f, area.getY() - 11.0f, 100.0f, 11.0f),
                        juce::Justification::centredLeft, false);
        }
    }

    void drawTrace (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        if (values.size() < 2 || range.getStart() <= 0.0)
            return;

        // Larger values up, on a log scale, with a little room above and below
        const double low = range.getStart() / 1.15, high = range.getEnd() * 1.15;
        const auto yFor = [&] (double v)
        {
            const double t = std::log (std::max (v, 1e-12) / low) / std::log (high / low);
            return plot.getBottom() - (float) t * plot.getHeight();
        };

        // Grid lines at round values, as many as fit
        float lastY = 1.0e9f;
        for (auto v : scale.ticks)
        {
            if (v < low || v > high)
                continue;
            const float y = yFor (v);
            if (lastY - y < 13.0f)
                continue;
            lastY = y;
            drawGridLine (g, area, plot, y, scale.format (v));
        }
        drawSeconds (g, plot);

        drawMarks (g, area, plot);

        juce::Path trace;
        for (size_t i = 0; i < values.size(); ++i)
        {
            const juce::Point<float> p { plot.getX() + plot.getWidth() * (float) i / (float) (values.size() - 1), yFor (values[i]) };
            if (i == 0)
                trace.startNewSubPath (p);
            else
                trace.lineTo (p);
        }
        g.setColour (colour.withAlpha (0.25f));
        g.strokePath (trace, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colour.brighter (0.25f));
        g.strokePath (trace, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        drawKey (g, area);
    }

    void drawLevels (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        float top = lowestTop;
        for (const auto& l : levels)
            for (auto v : l.values)
                top = std::max (top, v);
        top *= 1.05f;
        constexpr float floorDb = -48.0f;
        const auto yFor = [&] (float v)
        {
            if (decibels)
                return plot.getBottom() - plot.getHeight() * (juce::jlimit (floorDb, 0.0f, 20.0f * std::log10 (v + 1.0e-9f)) - floorDb) / -floorDb;
            return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, v / top);
        };

        // In dB, lines at 0, -24 and -48; linear, at unity, 6 dB over if the scale reaches it and 6 dB
        // under, then the 0
        if (decibels)
        {
            for (float db : { 0.0f, -24.0f, floorDb })
                drawGridLine (g, area, plot, plot.getBottom() - plot.getHeight() * (db - floorDb) / -floorDb, juce::String ((int) db) + " dB");
        }
        else
        {
            // 6 dB under only where its label clears the 0's, as it doesn't with swings far over unity
            for (float v : { 2.0f, 1.0f, 0.5f })
                if (v > 1.0f ? v <= top : v == 1.0f || plot.getBottom() - yFor (v) >= 10.0f)
                    drawGridLine (g, area, plot, yFor (v), (v > 1.0f ? "+" : "") + juce::String (juce::roundToInt (20.0f * std::log10 (v))) + " dB");
            drawGridLine (g, area, plot, plot.getBottom(), "off");
        }
        drawSeconds (g, plot);

        for (auto k : dimFirst())
        {
            const auto& l = levels[k];
            if (l.values.empty())
                continue;
            juce::Path line;
            for (size_t i = 0; i < l.values.size(); ++i)
            {
                const juce::Point<float> p { plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) l.values.size(), yFor (l.values[i]) };
                if (i == 0)
                    line.startNewSubPath (p);
                else
                    line.lineTo (p);
            }
            const auto shade = shadeFor (k);
            g.setColour (shade.withAlpha (0.25f));
            g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (shade);
            g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        drawKey (g, area);
    }

    void drawPitches (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        // The whole octaves that hold every line, or half of one, or a semitone for a fine shift, with
        // a little room
        float low = 0.0f, high = 0.0f;
        for (const auto& l : levels)
            for (auto v : l.values)
            {
                low = std::min (low, v);
                high = std::max (high, v);
            }
        const float farthest = std::max (high, -low), step = farthest <= 1.0f ? 1.0f : farthest <= 6.0f ? 6.0f : 12.0f;
        low = std::floor (low / step) * step;
        high = std::ceil (high / step) * step;
        const float room = std::max (step, high - low) / (high > low ? 10.0f : 2.0f);
        low -= room;
        high += room;
        const auto yFor = [&] (float st) { return plot.getBottom() - plot.getHeight() * (st - low) / (high - low); };

        // The labels, from the top down, each clear of the one above and all of them within the plot
        constexpr float labelHeight = 10.0f;
        auto labels = pitchLabels;
        std::stable_sort (labels.begin(), labels.end(), [] (const auto& a, const auto& b) { return a.semitones > b.semitones; });
        std::vector<float> at;
        for (const auto& l : labels)
            at.push_back (at.empty() ? yFor (l.semitones) : std::max (yFor (l.semitones), at.back() + labelHeight));
        float limit = area.getBottom() - 0.5f * labelHeight;
        for (size_t i = at.size(); i-- > 0;)
        {
            at[i] = std::min (at[i], limit);
            limit = at[i] - labelHeight;
        }
        for (size_t i = 0; i < labels.size(); ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawHorizontalLine (juce::roundToInt (yFor (labels[i].semitones)), plot.getX(), plot.getRight());
            g.setColour (labels[i].dim ? Colours::dimText.withAlpha (0.8f) : shadeFor (0));
            g.drawText (labels[i].text, juce::Rectangle<float> (area.getX(), at[i] - 6.0f, pitchGutter - 4.0f, 12.0f),
                        juce::Justification::centredRight, false);
        }
        if (pitchOverTime)
            drawSeconds (g, plot);
        drawMarks (g, area, plot);

        for (auto k : dimFirst())
        {
            const auto& l = levels[k];
            if (l.values.empty())
                continue;
            juce::Path line;
            for (size_t i = 0; i < l.values.size(); ++i)
            {
                const juce::Point<float> p { plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) l.values.size(), yFor (l.values[i]) };
                if (i == 0)
                    line.startNewSubPath (p);
                else
                    line.lineTo (p);
            }
            const auto shade = shadeFor (k);
            g.setColour (shade.withAlpha (0.25f));
            g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (shade);
            g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void drawCopies (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        // Room for a dot at the ends
        const auto inner = plot.reduced (4.0f, 3.0f);
        const auto xFor = [&] (double ms) { return inner.getX() + inner.getWidth() * (float) ((ms - copiesMs.getStart()) / copiesMs.getLength()); };
        const auto yFor = [&] (double cents)
        {
            return inner.getCentreY() - 0.5f * inner.getHeight() * (float) juce::jlimit (-1.0, 1.0, cents / copiesCents);
        };

        g.setFont (juce::FontOptions (9.0f));
        for (int side : { 1, 0, -1 })
        {
            const float y = yFor (side * copiesCents);
            g.setColour (juce::Colours::white.withAlpha (side == 0 ? 0.12f : 0.06f));
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (Colours::dimText.withAlpha (0.8f));
            g.drawText (side == 0 ? juce::String ("0") : (side > 0 ? "+" : "-") + juce::String (copiesCents) + " cents",
                        juce::Rectangle<float> (area.getX(), y - 6.0f, plot.getX() - area.getX() - 4.0f, 12.0f), juce::Justification::centredRight, false);
        }
        for (int ms = (int) copiesMs.getStart(); ms <= (int) copiesMs.getEnd(); ms += 10)
        {
            const float x = xFor (ms);
            g.setColour (juce::Colours::white.withAlpha (ms == 0 ? 0.18f : 0.06f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Colours::dimText.withAlpha (0.8f));
            g.drawText (ms == 0 ? juce::String ("0") : juce::String (ms) + " ms", juce::Rectangle<float> (40.0f, 11.0f).withCentre ({ x, plot.getBottom() + 5.5f })
                            .constrainedWithin (area.withTrimmedTop (-20.0f)),
                        juce::Justification::centred, false);
        }

        for (const auto& c : copies)
        {
            const float radius = 3.2f * std::sqrt (juce::jlimit (0.0f, 4.0f, c.gain));
            if (radius < 0.3f)
                continue;
            const auto dot = juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre ({ xFor (c.ms), yFor (c.cents) });
            const auto shade = shadeFor (c.name == 0 ? levels.size() - 1 : (size_t) (c.name - 1));
            g.setColour (shade.withMultipliedAlpha (0.25f));
            g.fillEllipse (dot.expanded (1.5f));
            g.setColour (shade.withMultipliedAlpha (0.85f));
            g.fillEllipse (dot);
        }
        drawKey (g, area);
    }

    void drawVoices (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        const auto xFor = [&] (float st) { return plot.getX() + plot.getWidth() * (st - voicesRange.getStart()) / voicesRange.getLength(); };
        const juce::FontOptions font (9.0f);
        g.setFont (font);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine (juce::roundToInt (plot.getBottom()), plot.getX(), plot.getRight());
        for (const auto& t : voiceTicks)
        {
            const float x = xFor (t.semitones);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Colours::dimText.withAlpha (0.8f));
            g.drawText (t.text, juce::Rectangle<float> (60.0f, 11.0f).withCentre ({ x, plot.getBottom() + 6.5f }), juce::Justification::centred, false);
        }

        // The name of each voice is beside its bar: to the left for the lower of two, so close ones keep clear
        auto shown = voices;
        std::stable_sort (shown.begin(), shown.end(), [] (const auto& a, const auto& b) { return a.semitones < b.semitones; });
        for (bool dimOnes : { true, false })
            for (size_t i = 0; i < shown.size(); ++i)
            {
                const auto& v = shown[i];
                if (v.dim != dimOnes)
                    continue;
                const auto shade = v.dim ? Colours::dimText.withAlpha (0.75f) : colour.brighter (0.25f);
                const float x = xFor (v.semitones), height = plot.getHeight() * juce::jlimit (0.0f, 1.0f, v.level);
                if (height >= 0.5f)
                {
                    const auto bar = juce::Rectangle<float> (6.0f, height).withPosition (x - 3.0f, plot.getBottom() - height);
                    g.setColour (shade.withMultipliedAlpha (0.25f));
                    g.fillRoundedRectangle (bar.expanded (1.5f, 0.0f), 1.5f);
                    g.setColour (shade);
                    g.fillRoundedRectangle (bar, 1.5f);
                }

                const float w = (float) juce::GlyphArrangement::getStringWidthInt (font, v.name) + 2.0f, gap = 7.0f;
                bool left = shown.size() == 2 && i == 0;
                if (left && x - gap - w < plot.getX() - 6.0f)
                    left = false;
                else if (! left && x + gap + w > plot.getRight() + 6.0f)
                    left = true;
                g.setColour (height >= 0.5f ? shade : Colours::dimText.withAlpha (0.45f));
                g.drawText (v.name, juce::Rectangle<float> (left ? x - gap - w : x + gap, plot.getBottom() - 13.0f, w, 11.0f),
                            left ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
            }
    }

    /** The lines' names after the caption, each in its line's shade. */
    void drawKey (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const juce::FontOptions font (9.0f);
        float x = area.getX() + (caption.isEmpty() ? 0.0f : (float) juce::GlyphArrangement::getStringWidthInt (font, caption) + 10.0f);
        g.setFont (font);
        // In the order given, but for partials and copies the dim one first, as it is in the plot
        std::vector<size_t> order (levels.size());
        std::iota (order.begin(), order.end(), (size_t) 0);
        for (auto k : partials.empty() && copies.empty() ? order : dimFirst())
        {
            if (levels[k].name.isEmpty())
                continue;
            const float y = area.getY() - 11.0f;
            g.setColour (shadeFor (k));
            g.fillRect (x, y + 5.0f, 8.0f, 1.6f);
            const float w = (float) juce::GlyphArrangement::getStringWidthInt (font, levels[k].name) + 4.0f;
            g.drawText (levels[k].name, juce::Rectangle<float> (x + 11.0f, y, w, 11.0f), juce::Justification::centredLeft, false);
            x += 20.0f + w;
        }
    }

    void drawCycle (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        float top = 1.0e-6f;
        for (const auto& l : levels)
            for (auto v : l.values)
                top = std::max (top, std::abs (v));
        int topDb = cycleTopDb.value_or (0);
        if (cycleTopDb.has_value())
        {
            while (top > juce::Decibels::decibelsToGain ((float) topDb) * 1.08f)
                topDb += 6;
            top = juce::Decibels::decibelsToGain ((float) topDb);
        }
        top *= 1.1f;
        const auto yFor = [&] (float v) { return plot.getCentreY() - 0.5f * plot.getHeight() * v / top; };
        if (cycleTopDb.has_value())
        {
            // The same levels either side of silence
            for (int db : { topDb, topDb - 6 })
                for (float side : { 1.0f, -1.0f })
                    drawGridLine (g, area, plot, yFor (side * juce::Decibels::decibelsToGain ((float) db)), juce::String (db) + " dB");
            drawGridLine (g, area, plot, plot.getCentreY(), {});
        }
        else
        {
            drawGridLine (g, area, plot, plot.getCentreY(), "0");
        }

        for (auto k : dimFirst())
        {
            const auto& l = levels[k];
            if (l.values.size() < 2)
                continue;
            juce::Path line;
            for (size_t i = 0; i < l.values.size(); ++i)
            {
                const juce::Point<float> p { plot.getX() + plot.getWidth() * (float) i / (float) (l.values.size() - 1), yFor (l.values[i]) };
                if (i == 0)
                    line.startNewSubPath (p);
                else
                    line.lineTo (p);
            }
            const auto shade = shadeFor (k);
            g.setColour (shade.withAlpha (0.25f));
            g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (shade);
            g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        drawKey (g, area);
    }

    void drawSpectrum (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        const float floorDb = spectrumRange.getStart(), topDb = spectrumRange.getEnd();
        const auto yFor = [&] (float db) { return plot.getBottom() - plot.getHeight() * (juce::jlimit (floorDb, topDb, db) - floorDb) / (topDb - floorDb); };
        const auto xFor = [&] (double hz)
        {
            return plot.getX() + plot.getWidth() * (float) (std::log (hz / spectrumLowHz) / std::log (spectrumHighHz / spectrumLowHz));
        };

        // dB lines through 0, every 12 dB, or 24 over a wide range; the frequencies along the bottom
        const float step = topDb - floorDb > 36.0f ? 24.0f : 12.0f;
        for (float db = std::ceil (floorDb / step) * step; db <= topDb; db += step)
            drawGridLine (g, area, plot, yFor (db), (db > 0.0f ? "+" : "") + juce::String ((int) db) + " dB");
        g.setFont (juce::FontOptions (9.0f));
        for (double hz : { 100.0, 1000.0, 10000.0 })
        {
            const float x = xFor (hz);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Colours::dimText.withAlpha (0.8f));
            g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + " kHz" : juce::String ((int) hz) + " Hz",
                        juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 1.0f, 40.0f, 10.0f), juce::Justification::centred, false);
        }

        for (auto hz : marks)
        {
            const float x = (float) juce::roundToInt (xFor (hz)) + 0.5f;
            const float dashes[] = { 2.0f, 2.0f };
            g.setColour (Colours::dimText.withAlpha (0.45f));
            g.drawDashedLine ({ x, plot.getY(), x, plot.getBottom() }, dashes, 2, 1.0f);
        }

        for (auto k : dimFirst())
        {
            const auto& l = levels[k];
            if (l.values.size() < 2)
                continue;
            // Bands with nothing in them (past what the picture's rate holds) are left out
            juce::Path line;
            bool drawing = false;
            for (size_t i = 0; i < l.values.size(); ++i)
            {
                if (l.values[i] <= -100.0f)   // PreviewSpectrum::emptyDb
                {
                    drawing = false;
                    continue;
                }
                const juce::Point<float> p { plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) l.values.size(), yFor (l.values[i]) };
                if (! drawing)
                    line.startNewSubPath (p);
                else
                    line.lineTo (p);
                drawing = true;
            }
            const auto shade = shadeFor (k);
            g.setColour (shade.withAlpha (0.25f));
            g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (shade);
            g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        drawKey (g, area);
    }

    /** The lines' order of drawing: the dim ones first, under the others. */
    void drawPartials (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        const float floorDb = spectrumRange.getStart(), topDb = spectrumRange.getEnd();
        const auto yFor = [&] (float db) { return plot.getBottom() - plot.getHeight() * (juce::jlimit (floorDb, topDb, db) - floorDb) / (topDb - floorDb); };
        const auto xFor = [&] (double hz)
        {
            return plot.getX() + plot.getWidth() * (float) (std::log (hz / partialsLowHz) / std::log (spectrumHighHz / partialsLowHz));
        };

        for (float db = std::ceil (floorDb / 24.0f) * 24.0f; db <= topDb; db += 24.0f)
            drawGridLine (g, area, plot, yFor (db), juce::String ((int) db) + " dB");
        g.setFont (juce::FontOptions (9.0f));
        g.setColour (Colours::dimText.withAlpha (0.8f));
        for (int khz : { 1, 2, 5, 10, 20 })
            g.drawText (juce::String (khz) + " kHz", juce::Rectangle<float> (xFor (1000.0 * khz) - 20.0f, plot.getBottom() + 1.0f, 40.0f, 10.0f),
                        juce::Justification::centred, false);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine (juce::roundToInt (plot.getBottom()), plot.getX(), plot.getRight());

        for (const auto& p : partials)
        {
            if (p.db <= floorDb)
                continue;
            const auto bar = juce::Rectangle<float> (5.0f, plot.getBottom() - yFor (p.db)).withPosition (xFor (p.hz) - 2.5f, yFor (p.db));
            const auto shade = shadeFor (p.dim ? 1 : 0);
            g.setColour (shade.withAlpha (0.25f));
            g.fillRect (bar.expanded (1.5f, 0.0f));
            g.setColour (shade);
            g.fillRect (bar);
        }
        drawKey (g, area);
    }

    std::vector<size_t> dimFirst() const
    {
        std::vector<size_t> order;
        for (size_t k = 0; k < levels.size(); ++k)
            if (levels[k].dim)
                order.push_back (k);
        for (size_t k = 0; k < levels.size(); ++k)
            if (! levels[k].dim)
                order.push_back (k);
        return order;
    }

    juce::Colour shadeFor (size_t line) const
    {
        if (line < levels.size() && levels[line].dim)
            return Colours::dimText.withAlpha (0.75f);
        return line == 0 ? colour.brighter (0.25f) : colour.brighter (1.2f).withMultipliedSaturation (0.5f);
    }

    /** For sound on both sides of a line, the left up and the right down: the line, the sides' names, and
        the time since it was played, in quarters of the whole. */
    void drawSides (juce::Graphics& g, juce::Rectangle<float> plot, juce::Rectangle<float> area, double length)
    {
        const float middle = plot.getCentreY(), half = 0.5f * plot.getHeight();
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine (juce::roundToInt (middle), plot.getX(), plot.getRight());

        // The sides
        g.setColour (Colours::dimText.withAlpha (0.8f));
        for (int side = 0; side < 2; ++side)
            g.drawText (side == 0 ? "L" : "R", juce::Rectangle<float> (area.getX(), (side == 0 ? plot.getY() : middle), 14.0f, half),
                        juce::Justification::centred, false);

        // The time since the sound was played, in quarters of the whole
        const auto xFor = [&] (double at) { return plot.getX() + plot.getWidth() * (float) (at / length); };
        for (int quarter = 0; quarter < 4; ++quarter)
        {
            const double at = 0.25 * quarter * length;
            const float x = xFor (at);
            const auto text = quarter == 0 ? juce::String ("0")
                            : at < 1.0     ? juce::String (juce::roundToInt (1000.0 * at)) + " ms"
                                           : (std::abs (at - std::round (at)) < 0.01 ? juce::String (juce::roundToInt (at)) : juce::String (at, 1)) + " s";
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            if (quarter > 0)
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Colours::dimText.withAlpha (0.8f));
            g.drawText (text, juce::Rectangle<float> (x - 24.0f, plot.getBottom(), 48.0f, 11.0f), juce::Justification::centred, false);
        }
    }

    void drawTail (juce::Graphics& g, juce::Rectangle<float> plot, juce::Rectangle<float> area)
    {
        drawSides (g, plot, area, tail.seconds);

        // Each side in dB, down to 60 under the sound played
        const float middle = plot.getCentreY(), half = 0.5f * plot.getHeight();
        const auto heightFor = [&] (float level)
        {
            return half * (juce::jlimit (-60.0f, 0.0f, 20.0f * std::log10 (level + 1.0e-9f)) + 60.0f) / 60.0f;
        };
        const auto count = tail.left.size();
        const auto xFor = [&] (size_t i) { return plot.getX() + plot.getWidth() * (float) i / (float) count; };

        juce::Path shape;
        shape.startNewSubPath (plot.getX(), middle);
        for (size_t i = 0; i < count; ++i)
            shape.lineTo (xFor (i), middle - heightFor (tail.left[i]));
        for (size_t i = count; i-- > 0;)
            shape.lineTo (xFor (i), middle + heightFor (tail.right[i]));
        shape.closeSubPath();

        // Darker the duller it is
        const auto dull = colour.interpolatedWith (juce::Colours::black, 0.6f), bright = colour.brighter (0.6f);
        juce::ColourGradient shade (dull, plot.getX(), 0.0f, bright, plot.getRight(), 0.0f, false);
        shade.clearColours();
        constexpr int stops = 32;
        for (int k = 0; k <= stops; ++k)
        {
            // Over a few slices, so the noise it's worked out from doesn't show as stripes
            const auto i = std::min (count - 1, (size_t) k * count / stops), reach = count / 16;
            const auto from = i - std::min (i, reach), to = std::min (count, i + reach + 1);
            const float sum = std::accumulate (tail.bright.begin() + (std::ptrdiff_t) from, tail.bright.begin() + (std::ptrdiff_t) to, 0.0f);
            shade.addColour ((double) k / stops, dull.interpolatedWith (bright, sum / (float) (to - from)));
        }
        g.setGradientFill (shade);
        g.fillPath (shape);

        const float played = heightFor (tail.played);
        if (played >= 0.5f)
        {
            g.setColour (shadeFor (0));
            g.fillRoundedRectangle (plot.getX(), middle - played, 5.0f, 2.0f * played, 1.5f);
        }
        drawKey (g, area);
    }

    void drawEchoes (juce::Graphics& g, juce::Rectangle<float> plot, juce::Rectangle<float> area)
    {
        // Each side in dB, from -60 dBFS in the middle to -6 at its edge; with no figures, as only how
        // the bars compare matters
        constexpr float floorDb = -60.0f, topDb = -6.0f;
        const float middle = plot.getCentreY(), half = 0.5f * plot.getHeight();
        const auto heightFor = [&] (float peak)
        {
            return half * (juce::jlimit (floorDb, topDb, 20.0f * std::log10 (peak + 1.0e-9f)) - floorDb) / (topDb - floorDb);
        };
        drawSides (g, plot, area, echoes.seconds);
        const auto xFor = [&] (double at) { return plot.getX() + plot.getWidth() * (float) (at / echoes.seconds); };

        // The sound played, then its repeats, darker the duller they are
        constexpr float width = 5.0f;
        const auto drawBar = [&] (double at, float left, float right, juce::Colour shade)
        {
            const float up = heightFor (left), down = heightFor (right);
            if (up + down < 1.0f)
                return;
            g.setColour (shade);
            g.fillRoundedRectangle (xFor (at), middle - up, width, up + down, 1.5f);
        };
        drawBar (0.0, echoes.played, echoes.played, shadeFor (0));
        const auto dull = colour.interpolatedWith (juce::Colours::black, 0.6f), bright = colour.brighter (0.6f);
        for (const auto& e : echoes.repeats)
            drawBar (e.at, e.left, e.right, dull.interpolatedWith (bright, e.bright));

        drawKey (g, area);
    }

    juce::Rectangle<int> panel, well;
    std::vector<juce::Rectangle<int>> dividers;
    Tail tail;
    Echoes echoes { 1.0, 0.0f, {}, false };
    std::vector<double> values, marks;
    std::vector<Level> levels;
    std::vector<Partial> partials;
    std::vector<Copy> copies;
    juce::Range<double> copiesMs { 0.0, 50.0 };
    int copiesCents = 20;
    std::vector<Voice> voices;
    std::vector<VoiceTick> voiceTicks;
    juce::Range<float> voicesRange { -12.0f, 12.0f };
    double plotSeconds = seconds;   // the time across the plot
    juce::StringArray markNames;
    float lowestTop = 1.0f;
    bool decibels = false, cycle = false, spectrum = false, pitch = false, pitchOverTime = false;
    std::vector<PitchLabel> pitchLabels;
    static constexpr float pitchGutter = 58.0f;   // the room at the left for them
    juce::Range<float> spectrumRange { -24.0f, 12.0f };
    juce::Range<double> range;
    Scale scale;
    juce::Colour tint;   // transparent: the accent
    juce::Colour colour;
    juce::String caption, cycleLength;
    std::optional<int> cycleTopDb;
};
/**
    A live value over a plot, such as "Current delay: 3.21 ms", at the right of its bounds. The
    words and the unit keep their places as the number between them changes.
*/
class LiveReadout final : public juce::Component,
                          public juce::SettableTooltipClient
{
public:
    /** widestNumber, such as "00.00", sets the room the number has. */
    LiveReadout (juce::String captionText, const juce::String& widestNumber, juce::String unitText)
        : captionWords (std::move (captionText)), unitWords (std::move (unitText)), numberWidth (widthOf (widestNumber))
    {
        for (auto* label : { &caption, &number, &unit })
        {
            label->setFont (font());
            label->setJustificationType (juce::Justification::centredRight);
            label->setColour (juce::Label::textColourId, Colours::dimText);
            label->setBorderSize ({});
            label->setMinimumHorizontalScale (1.0f);
            label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*label);
        }
    }

    /** The number as it is now; empty hides the words and the unit with it. */
    void setNumber (const juce::String& text)
    {
        const bool shown = text.isNotEmpty();
        number.setText (text, juce::dontSendNotification);
        caption.setText (shown ? captionWords : juce::String(), juce::dontSendNotification);
        unit.setText (shown ? unitWords : juce::String(), juce::dontSendNotification);
    }

    /** Other words before the number, or none. */
    void setCaption (const juce::String& text)
    {
        if (captionWords == text)
            return;
        captionWords = text;
        resized();
        setNumber (number.getText());
    }

    /** The width of the words, the number at its widest, and the unit. */
    int getIdealWidth() const { return captionWidth() + numberWidth + unitWidth(); }

    void resized() override
    {
        auto area = getLocalBounds();
        unit.setBounds (area.removeFromRight (unitWidth()));
        number.setBounds (area.removeFromRight (numberWidth));
        caption.setBounds (area.removeFromRight (captionWidth()));
    }

private:
    static juce::FontOptions font() { return juce::FontOptions (10.0f); }
    static int widthOf (const juce::String& text) { return juce::GlyphArrangement::getStringWidthInt (font(), text) + 2; }
    int captionWidth() const { return captionWords.isEmpty() ? 0 : widthOf (captionWords); }
    int unitWidth() const { return widthOf (unitWords) + 2; }

    juce::String captionWords, unitWords;
    int numberWidth;
    juce::Label caption, number, unit;
};

/**
    Works out an editor's picture on a thread of its own, so the window doesn't wait for it: each
    request runs there (the newest only, if they come faster than they finish), and what it
    returns runs on the message thread, unless the worker has gone by then. Give the work copies
    of what it needs, never the editor or the node's live state.
*/
class PreviewWorker final : private juce::Thread
{
public:
    using Work = std::function<std::function<void()>()>;

    PreviewWorker() : juce::Thread ("Curve effect picture")
    {
        startThread (juce::Thread::Priority::low);
    }

    ~PreviewWorker() override
    {
        *alive = false;
        signalThreadShouldExit();
        wake.signal();
        stopThread (-1);     // never killed, which would leave what it holds; long work asks whether to stop
    }

    void request (Work work)
    {
        {
            const juce::ScopedLock sl (lock);
            pending = std::move (work);
        }
        wake.signal();
    }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            wake.wait (-1);
            Work work;
            {
                const juce::ScopedLock sl (lock);
                work = std::move (pending);
                pending = nullptr;
            }
            if (work == nullptr || threadShouldExit())
                continue;
            auto result = work();
            juce::MessageManager::callAsync ([flag = alive, apply = std::move (result)]
            {
                if (*flag && apply != nullptr)
                    apply();
            });
        }
    }

    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    juce::WaitableEvent wake;
    juce::CriticalSection lock;
    Work pending;
};
} // namespace Curve::Faceplate
