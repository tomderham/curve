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
#include "IRLoaderNode.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"

inline juce::String describeChannels (int n)
{
    switch (n)
    {
        case 1:  return "Mono";
        case 2:  return "Stereo";
        case 3:  return "Stereo (first 2 of 3 channels)";
        case 4:  return "True stereo";
        default: return "True stereo (first 4 of " + juce::String (n) + " channels)";
    }
}

inline juce::String describeSeconds (double s)
{
    return s < 1.0 ? juce::String (juce::roundToInt (s * 1000.0)) + " ms" : juce::String (s, 2) + " s";
}

//==============================================================================
/** A space's IR: its level over time, in dB, with the part Length leaves off shaded and the fade drawn. A
    cabinet's, too short for that to say much: its frequency response, with Length, Low Cut and High Cut. */
class IRPicture final : public juce::Component
{
public:
    explicit IRPicture (juce::Colour colour) : accent (colour) {}

    std::function<void()> onClick;

    /** What it says with nothing to show. */
    juce::String emptyText { "Drop an IR file here, or click to open one" };

    void setInfo (const IRLoaderNode::Info& newInfo, const juce::File& newFile)
    {
        info = newInfo;
        file = newFile;
        repaint();
    }

    void setLength (float share)
    {
        if (! juce::exactlyEqual (share, length))
        {
            length = share;
            repaint();
        }
    }

    /** What Low Cut and High Cut do in each of the response's bands, in dB. */
    void setCuts (std::vector<float> newCutsDb)
    {
        if (newCutsDb != cutsDb)
        {
            cutsDb = std::move (newCutsDb);
            if (! info.responseDb.empty())
                repaint();
        }
    }

    void setDragHighlight (bool on)
    {
        if (on != dragging)
        {
            dragging = on;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        Curve::Faceplate::drawWell (g, r);

        using Status = IRLoaderNode::Info::Status;
        if (info.status == Status::loaded && ! info.responseDb.empty())
        {
            drawResponse (g, r.reduced (8.0f, 4.0f).withTrimmedTop (15.0f).withTrimmedBottom (11.0f));
            drawDescription (g, r);
        }
        else if (info.status == Status::loaded && ! info.envelopeDb.empty())
        {
            const auto plot = r.reduced (8.0f, 4.0f).withTrimmedTop (15.0f).withTrimmedBottom (11.0f);
            const float floorDb = -72.0f;
            const auto points = info.envelopeDb.size();

            juce::Path p;
            p.startNewSubPath (plot.getX(), plot.getBottom());
            for (size_t i = 0; i < points; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) points;
                const float y = juce::jmap (juce::jlimit (floorDb, 0.0f, info.envelopeDb[i]), floorDb, 0.0f, plot.getBottom(), plot.getY());
                p.lineTo (x, y);
            }
            p.lineTo (plot.getRight(), plot.getBottom());
            p.closeSubPath();

            // The kept part in the accent, fading over its last fifth; what's left off dim
            const float keptX = plot.getX() + plot.getWidth() * length;
            const float fadeX = length < 1.0f ? plot.getX() + plot.getWidth() * length * 0.8f : keptX;
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (plot.withRight (keptX).getSmallestIntegerContainer());
                if (keptX > fadeX + 1.0f)
                    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.75f), fadeX, 0.0f, accent.withAlpha (0.15f), keptX, 0.0f, false));
                else
                    g.setColour (accent.withAlpha (0.75f));
                g.fillPath (p);
            }
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (plot.withLeft (keptX).getSmallestIntegerContainer());
                g.setColour (Curve::Colours::dimText.withAlpha (0.25f));
                g.fillPath (p);
            }

            // The time, in quarters of the whole
            g.setFont (juce::FontOptions (9.0f));
            for (int quarter = 0; quarter < 4; ++quarter)
            {
                const float x = plot.getX() + plot.getWidth() * 0.25f * (float) quarter;
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                if (quarter > 0)
                    g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
                g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
                g.drawText (quarter == 0 ? juce::String ("0") : describeSeconds (0.25 * quarter * info.seconds),
                            juce::Rectangle<float> (x - 24.0f, plot.getBottom() + 1.0f, 48.0f, 11.0f).withX (quarter == 0 ? plot.getX() : x - 24.0f),
                            quarter == 0 ? juce::Justification::centredLeft : juce::Justification::centred);
            }

            if (length < 1.0f)
            {
                g.setColour (Curve::Colours::text.withAlpha (0.6f));
                g.drawVerticalLine (juce::roundToInt (keptX), plot.getY(), plot.getBottom());
            }

            drawDescription (g, r);
        }
        else
        {
            juce::String text;
            switch (info.status)
            {
                case Status::none:       text = emptyText; break;
                case Status::loading:    text = "Loading..."; break;
                case Status::missing:    text = "File not found: " + file.getFullPathName(); break;
                case Status::unreadable: text = "Can't read this file as audio"; break;
                case Status::loaded:     text = "The file is silent"; break;
            }
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText (text, getLocalBounds().reduced (10), juce::Justification::centred, 2);
        }

        if (dragging)
        {
            g.setColour (accent);
            g.drawRoundedRectangle (r.reduced (1.0f), 4.0f, 2.0f);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick != nullptr)
            onClick();
    }

private:
    /** Its channels, length and sample rate, along the top. */
    void drawDescription (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
        auto text = describeChannels (info.numChannels) + dot + describeSeconds (info.seconds) + dot
                  + juce::String (info.fileSampleRate / 1000.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
        if (info.cut)
            text << dot << "first " << juce::roundToInt (IRLoaderNode::maxSeconds) << " s";
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (text, r.reduced (8.0f, 4.0f).removeFromTop (13.0f), juce::Justification::centredLeft, true);
    }

    void drawResponse (juce::Graphics& g, juce::Rectangle<float> area) const
    {
        const auto plot = area.withTrimmedLeft (32.0f);
        constexpr float topDb = 3.0f, floorDb = -36.0f;
        const auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (-90.0f, topDb, db), floorDb, topDb, plot.getBottom(), plot.getY()); };   // out of view below the floor
        const auto count = info.responseDb.size();

        g.setFont (juce::FontOptions (9.0f));
        for (int db : { 0, -12, -24 })
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawHorizontalLine (juce::roundToInt (yFor ((float) db)), plot.getX(), plot.getRight());
            g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
            g.drawText (juce::String (db) + " dB", juce::Rectangle<float> (area.getX(), yFor ((float) db) - 6.0f, 28.0f, 12.0f),
                        juce::Justification::centredRight, false);
        }
        for (double hz : { 100.0, 1000.0, 10000.0 })
        {
            const float x = plot.getX() + plot.getWidth() * (float) (std::log (hz / IRLoaderNode::responseLowHz)
                                                                     / std::log (IRLoaderNode::responseHighHz / IRLoaderNode::responseLowHz));
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
            g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + " kHz" : juce::String ((int) hz) + " Hz",
                        juce::Rectangle<float> (x - 24.0f, plot.getBottom() + 1.0f, 48.0f, 11.0f), juce::Justification::centred, false);
        }

        juce::Path line;
        bool drawing = false;
        for (size_t i = 0; i < count; ++i)
        {
            if (info.responseDb[i] <= -120.0f)   // past what the file's rate holds
                break;
            const juce::Point<float> p { plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) count,
                                         yFor (info.responseDb[i] + (i < cutsDb.size() ? cutsDb[i] : 0.0f)) };
            if (drawing)
                line.lineTo (p);
            else
                line.startNewSubPath (p);
            drawing = true;
        }
        const juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (plot.withTrimmedTop (-1.0f).getSmallestIntegerContainer());
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent.brighter (0.25f));
        g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const juce::Colour accent;
    IRLoaderNode::Info info;
    std::vector<float> cutsDb;
    juce::File file;
    float length = 1.0f;
    bool dragging = false;
};
