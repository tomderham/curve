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
    - an envelope in dB (echoes, a gain), dimmed up to a time (the input that starts it), or
    - levels, a waveform's cycles, or a spectrum, as lines named in a key, or
    - a tone's partials, as bars.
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

    /** Where the plot is, for a readout over it. */
    juce::Rectangle<int> getPlotArea() const { return well.reduced (6, 5); }

    /** A trace over the window's seconds, at evenly spaced times, against a range on a log scale;
        marks, if any, at the times (in seconds) of what moves it, such as notes played, each with
        its name, if given, above it in the caption's row. */
    void setTrace (std::vector<double> newValues, juce::Range<double> newRange, Scale newScale, juce::Colour newColour, juce::String newCaption,
                   std::vector<double> newMarks = {}, juce::StringArray newMarkNames = {})
    {
        markNames = std::move (newMarkNames);
        envelope.clear();
        levels.clear();
        cycle = spectrum = pitch = false;
        partials.clear();
        marks = std::move (newMarks);
        values = std::move (newValues);
        range = newRange;
        scale = std::move (newScale);
        colour = newColour;
        caption = std::move (newCaption);
        repaint();
    }

    /** Peaks (1 = 0 dBFS) over the window's seconds, in equal slices; dimmed before dimUntil seconds. */
    void setEnvelope (std::vector<float> newPeaks, double dimUntil, juce::Colour newColour, juce::String newCaption)
    {
        values.clear();
        levels.clear();
        cycle = spectrum = pitch = false;
        partials.clear();
        envelope = std::move (newPeaks);
        dimSeconds = dimUntil;
        colour = newColour;
        caption = std::move (newCaption);
        repaint();
    }

    /** A gain (1 = unity) over the window's seconds, in equal slices, on a linear scale or in dB
        (-48 to 0); one line, or more, each named in a key after the caption (a second line takes
        a lighter shade, a dim one gray, drawn under the others). */
    struct Level
    {
        std::vector<float> values;
        juce::String name;
        bool dim = false;
    };

    void setLevels (std::vector<Level> newLevels, juce::Colour newColour, juce::String newCaption, bool inDecibels = false)
    {
        values.clear();
        envelope.clear();
        cycle = spectrum = pitch = false;
        partials.clear();
        decibels = inDecibels;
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

    /** Pitches in semitones (0 = the note played) over the window's seconds, in equal slices, on a
        linear scale that holds all of them: lines as for setLevels, e.g. a shifted voice, with the
        note played dim under it; marks, if any, at times (in seconds) such as a footswitch pressed. */
    void setPitches (std::vector<Level> newLines, juce::Colour newColour, juce::String newCaption, std::vector<double> newMarks = {})
    {
        setLevels (std::move (newLines), newColour, std::move (newCaption));
        pitch = true;
        marks = std::move (newMarks);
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

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (well.reduced (1));
        auto area = drawFrame (g, well.toFloat().reduced (6.0f, 5.0f));
        const auto plot = area.withTrimmedLeft (34.0f).withTrimmedTop (5.0f).withTrimmedBottom (2.0f).withTrimmedRight (cycle ? 36.0f : 18.0f);
        if (! partials.empty())
            drawPartials (g, area, plot.withTrimmedBottom (9.0f));
        else if (spectrum)
            drawSpectrum (g, area, plot.withTrimmedBottom (9.0f));
        else if (pitch)
            drawPitches (g, area, plot);
        else if (cycle)
            drawCycle (g, area, plot);
        else if (! levels.empty())
            drawLevels (g, area, plot);
        else if (! envelope.empty())
            drawEnvelope (g, area, plot);
        else
            drawTrace (g, area, plot);
    }

private:
    /** The caption, the window's length, and what's left for the plot. */
    juce::Rectangle<float> drawFrame (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setFont (juce::FontOptions (9.0f));
        g.setColour (Colours::dimText.withAlpha (0.8f));
        g.drawText (caption, area.removeFromTop (11.0f), juce::Justification::centredLeft, false);
        if (! spectrum && partials.empty())
            g.drawText (cycle ? cycleLength : juce::String ((int) seconds) + " s", area.withTrimmedTop (area.getHeight() - 11.0f),
                        juce::Justification::centredRight, false);
        return area;
    }

    void drawSeconds (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        for (int second = 1; second < (int) seconds; ++second)
        {
            const float x = plot.getX() + plot.getWidth() * (float) (second / seconds);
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

        // The marks: a short dashed line down from the top, and a small notch
        for (auto at : marks)
        {
            const float x = (float) juce::roundToInt (plot.getX() + plot.getWidth() * (float) (at / seconds)) + 0.5f;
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
            const float x = plot.getX() + plot.getWidth() * (float) (marks[(size_t) i] / seconds);
            g.drawText (markNames[i], juce::Rectangle<float> (x - 3.0f, area.getY() - 11.0f, 100.0f, 11.0f),
                        juce::Justification::centredLeft, false);
        }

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
    }

    void drawLevels (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        float top = 1.0f;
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

        // In dB, lines at 0, -24 and -48; linear, at unity and 6 dB under, then the 0
        if (decibels)
        {
            for (float db : { 0.0f, -24.0f, floorDb })
                drawGridLine (g, area, plot, plot.getBottom() - plot.getHeight() * (db - floorDb) / -floorDb, juce::String ((int) db) + " dB");
        }
        else
        {
            for (float v : { 1.0f, 0.5f })
                drawGridLine (g, area, plot, yFor (v), juce::String (juce::roundToInt (20.0f * std::log10 (v))) + " dB");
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
        // From an octave below the lowest to an octave above the highest, within a little room
        float low = 0.0f, high = 0.0f;
        for (const auto& l : levels)
            for (auto v : l.values)
            {
                low = std::min (low, v);
                high = std::max (high, v);
            }
        low = std::floor (low / 12.0f) * 12.0f - 2.0f;
        high = std::ceil (high / 12.0f) * 12.0f + 2.0f;
        if (high - low < 16.0f)
        {
            low -= 2.0f;
            high += 2.0f;
        }
        const auto yFor = [&] (float st) { return plot.getBottom() - plot.getHeight() * (st - low) / (high - low); };

        // Lines at the octaves, as many as fit
        float lastY = 1.0e9f;
        for (float st = std::ceil (low / 12.0f) * 12.0f; st <= high; st += 12.0f)
        {
            const float y = yFor (st);
            if (lastY - y < 13.0f)
                continue;
            lastY = y;
            drawGridLine (g, area, plot, y, st == 0.0f ? juce::String ("0 st")
                                                       : (st > 0.0f ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs ((int) st)) + " st");
        }
        drawSeconds (g, plot);

        for (auto at : marks)
        {
            const float x = (float) juce::roundToInt (plot.getX() + plot.getWidth() * (float) (at / seconds)) + 0.5f;
            const float dashes[] = { 2.0f, 2.0f };
            g.setColour (Colours::dimText.withAlpha (0.45f));
            g.drawDashedLine ({ x, plot.getY(), x, plot.getBottom() }, dashes, 2, 1.0f);
        }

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

    /** The lines' names after the caption, each in its line's shade. */
    void drawKey (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const juce::FontOptions font (9.0f);
        float x = area.getX() + (caption.isEmpty() ? 0.0f : (float) juce::GlyphArrangement::getStringWidthInt (font, caption) + 10.0f);
        g.setFont (font);
        // In the order given, but for partials the dim one first, as its bar is
        std::vector<size_t> order (levels.size());
        std::iota (order.begin(), order.end(), (size_t) 0);
        for (auto k : partials.empty() ? order : dimFirst())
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

    void drawEnvelope (juce::Graphics& g, juce::Rectangle<float> area, juce::Rectangle<float> plot)
    {
        // Level in dB, 0 dBFS at the top, -60 at the bottom
        constexpr float floorDb = -60.0f;
        const auto yForDb = [&] (float db) { return plot.getBottom() - plot.getHeight() * (juce::jlimit (floorDb, 0.0f, db) - floorDb) / -floorDb; };
        for (float db : { 0.0f, -30.0f })
            drawGridLine (g, area, plot, yForDb (db), juce::String ((int) db) + " dB");
        drawSeconds (g, plot);

        juce::Path shape;
        shape.startNewSubPath (plot.getBottomLeft());
        for (size_t i = 0; i < envelope.size(); ++i)
        {
            const float x = plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) envelope.size();
            shape.lineTo (x, yForDb (20.0f * std::log10 (envelope[i] + 1.0e-9f)));
        }
        shape.lineTo (plot.getBottomRight());
        shape.closeSubPath();

        const float dimEnd = plot.getX() + plot.getWidth() * (float) (dimSeconds / seconds);
        {
            juce::Graphics::ScopedSaveState dim (g);
            g.reduceClipRegion (juce::Rectangle<float> (plot.getX(), plot.getY(), dimEnd - plot.getX(), plot.getHeight()).toNearestInt());
            g.setColour (Colours::dimText.withAlpha (0.6f));
            g.fillPath (shape);
        }
        g.reduceClipRegion (juce::Rectangle<float> (dimEnd, plot.getY(), plot.getRight() - dimEnd, plot.getHeight() + 1.0f).toNearestInt());
        g.setColour (colour.withAlpha (0.35f));
        g.fillPath (shape);
        g.setColour (colour.brighter (0.25f));
        g.strokePath (shape, juce::PathStrokeType (1.2f));
    }

    juce::Rectangle<int> panel, well;
    std::vector<double> values, marks;
    std::vector<float> envelope;
    std::vector<Level> levels;
    std::vector<Partial> partials;
    juce::StringArray markNames;
    double dimSeconds = 0.0;
    bool decibels = false, cycle = false, spectrum = false, pitch = false;
    juce::Range<float> spectrumRange { -24.0f, 12.0f };
    juce::Range<double> range;
    Scale scale;
    juce::Colour tint;   // transparent: the accent
    juce::Colour colour;
    juce::String caption, cycleLength;
    std::optional<int> cycleTopDb;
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
        stopThread (5000);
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
