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

// The Meter's window: a row of buttons to choose a view, the view, and a row for comparing two
// inputs. Made small, it's only the view.

#include "MeterNode.h"
#include "../UI/CurveColours.h"
#include "../UI/ZoomableEditor.h"
#include "LevelBars.h"

namespace
{
namespace Palette
{
    const juce::Colour background = Curve::Colours::canvas;
    const juce::Colour panel      = Curve::Colours::surface;
    const juce::Colour panelEdge  { 0xff2c2c35 };
    const juce::Colour text       = Curve::Colours::text;
    const juce::Colour dimText    = Curve::Colours::dimText;
    const juce::Colour grid       { 0xff2e2e38 };
    const juce::Colour blue       { Curve::Colours::accent };
    const juce::Colour teal       { 0xff2dd4bf };
    const juce::Colour amber      = Curve::Colours::warning;
    const juce::Colour red        = Curve::Colours::danger;

    // The two inputs compared
    const juce::Colour inputs[]   = { teal, amber };
}

const char* const inputNames[] = { "A", "B" };

constexpr float noReading = -100.0f;

juce::String formatDb (float db, bool showPlus = false)
{
    if (db <= noReading)
        return "--";

    if (std::abs (db) < 0.05f)      // rather than -0.0
        return "0.0";

    return (showPlus && db > 0.0f ? "+" : "") + juce::String (db, 1);
}

juce::FontOptions fontOf (float height, bool bold = false)
{
    return bold ? juce::FontOptions (height).withStyle ("Bold") : juce::FontOptions (height);
}

float toDb (float linear)
{
    return juce::Decibels::gainToDecibels (linear, noReading);
}

// One frame of what the views draw of an input
struct InputReadings
{
    std::array<float, MeterDsp::maxChannels> rmsDb { noReading, noReading };
    std::array<float, MeterDsp::maxChannels> peakDb { noReading, noReading };
    std::array<float, MeterDsp::maxChannels> vuDb { noReading, noReading };
    std::array<float, MeterDsp::maxChannels> crestDb { noReading, noReading };
    float overallCrestDb = noReading;
    float correlation = 0.0f, balanceDb = 0.0f;
    float momentary = noReading, shortTerm = noReading, integrated = noReading;
    float range = noReading, peakToLoudness = noReading, maxTruePeakDb = noReading;

    /** Both channels as one: their mean power, and the higher peak. */
    float getOverallRmsDb (int numChannels) const
    {
        if (numChannels == 1)
            return rmsDb[0];

        const auto power = [] (float db) { return db <= noReading ? 0.0f : std::pow (10.0f, db / 10.0f); };
        const auto mean = (power (rmsDb[0]) + power (rmsDb[1])) / 2.0f;
        return mean > 0.0f ? juce::jmax (noReading, 10.0f * std::log10 (mean)) : noReading;
    }
};

// One frame of what the views draw
struct Readings
{
    bool hasAudio = false;
    int numChannels = 2;
    int numInputs = 1;                  // 2 when comparing
    float vuReferenceDb = -18.0f;
    float offsetDb = noReading;         // how much louder B is than A
    float matchDb = 0.0f;               // what B's curves are raised by, to match A
    std::array<InputReadings, MeterNode::maxInputs> inputs;
};

//==============================================================================
// Used for the mode selector, Clip and Reset
class PillButton final : public juce::Button
{
public:
    explicit PillButton (const juce::String& text, juce::Colour onColourIn = Palette::blue)
        : Button (text), onColour (onColourIn)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool isHovered, bool isDown) override
    {
        const auto area = getLocalBounds().toFloat().reduced (0.5f);
        const auto radius = area.getHeight() / 2.0f;
        const auto on = getToggleState();
        const bool isOutlined = outlined && ! on;

        g.setColour (on ? onColour : (isHovered ? Palette::panelEdge : Palette::panel).withMultipliedBrightness (isDown ? 0.85f : 1.0f));
        g.fillRoundedRectangle (area, radius);

        if (! on)
        {
            g.setColour (isOutlined ? onColour : Palette::panelEdge);
            g.drawRoundedRectangle (area, radius, 1.0f);
        }

        g.setColour (on ? juce::Colours::white : isOutlined ? onColour : (isHovered ? Palette::text : Palette::dimText));
        g.setFont (fontOf (11.5f, on));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }

    /** Outlined in its colour while it's off: for Clip, when it has been lit. */
    void setOutlined (bool shouldBeOutlined)
    {
        if (std::exchange (outlined, shouldBeOutlined) != shouldBeOutlined)
            repaint();
    }

private:
    juce::Colour onColour;
    bool outlined = false;
};

//==============================================================================
// A bar from the middle, to a dot at a value from -1 to +1, with its name, its ends' names, and its
// number at the right. Of two inputs, it has a dot and a number each, and no bar.
namespace CentredTrack
{
struct Value
{
    float position = 0.0f;      // -1 to +1
    juce::String text;
    juce::Colour colour;
};

void draw (juce::Graphics& g, juce::Rectangle<float> strip, const juce::String& name, float nameWidth,
           const juce::String& lowEnd, const juce::String& highEnd, const Value* values, int numValues, float valueWidth = 40.0f)
{
    g.setFont (fontOf (10.5f));
    g.setColour (Palette::dimText);
    g.drawText (name, strip.removeFromLeft (nameWidth), juce::Justification::centredLeft);

    g.setFont (fontOf (12.0f, true));

    for (int i = numValues; --i >= 0;)
    {
        g.setColour (numValues > 1 ? values[i].colour : Palette::text);
        g.drawText (values[i].text, strip.removeFromRight (valueWidth), juce::Justification::centredRight);
    }

    if (strip.getWidth() < 80.0f)     // only the numbers, where there's no room for more
        return;

    auto track = strip.reduced (22.0f, 0.0f);   // room for the dot at either end, clear of its label
    track = track.withSizeKeepingCentre (track.getWidth(), 5.0f);

    const auto centreX = track.getCentreX();

    g.setColour (Palette::panel);
    g.fillRoundedRectangle (track, 2.5f);

    for (int i = 0; i < numValues; ++i)
    {
        const auto dotX = centreX + juce::jlimit (-1.0f, 1.0f, values[i].position) * track.getWidth() / 2.0f;

        if (numValues == 1)
        {
            g.setColour (values[i].colour.withAlpha (0.55f));
            g.fillRect (track.withLeft (juce::jmin (centreX, dotX)).withRight (juce::jmax (centreX, dotX)));

            g.setColour (Palette::dimText);
            g.fillRect (track.withX (centreX - 0.5f).withWidth (1.0f));
        }

        g.setColour (values[i].colour);
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ dotX, track.getCentreY() }));
    }

    g.setFont (fontOf (10.0f));
    g.setColour (Palette::dimText);
    g.drawText (lowEnd, track.withX (track.getX() - 17.0f).withWidth (10.0f).withSizeKeepingCentre (14.0f, 12.0f), juce::Justification::centred);
    g.drawText (highEnd, track.withX (track.getRight() + 7.0f).withWidth (10.0f).withSizeKeepingCentre (14.0f, 12.0f), juce::Justification::centred);
}
}

//==============================================================================
// Horizontal L/R bars of RMS and true peak, with their crest factor, and stereo correlation beneath.
// Comparing, each input is a row: both its channels' bars, and its numbers for the two together.
class LevelsView final : public MeterView
{
public:
    LevelsView()
    {
        setInterceptsMouseClicks (false, false);
    }

    void update (const Readings& r)
    {
        numChannels = r.numChannels;
        numInputs = r.numInputs;

        for (size_t k = 0; k < (size_t) numInputs; ++k)
        {
            const auto& in = r.inputs[k];
            correlation[k] += easing * ((r.hasAudio ? in.correlation : 0.0f) - correlation[k]);
            bars[k].update (in.rmsDb, in.peakDb, r.hasAudio);
            overallRms[k].update (r.hasAudio ? in.getOverallRmsDb (numChannels) : noReading);

            for (size_t ch = 0; ch < MeterDsp::maxChannels; ++ch)
                crests[k][ch].update (r.hasAudio ? in.crestDb[ch] : noReading);

            overallCrests[k].update (r.hasAudio ? in.overallCrestDb : noReading);
        }

        repaintIfChanged();
    }

    /** Before it's shown again, so it doesn't start from what it showed last. */
    void reset()
    {
        for (auto& b : bars)
            b.reset();

        for (auto* readouts : { &crests[0], &crests[1], &overallCrests, &overallRms })
            for (auto& c : *readouts)
                c.reset();

        correlation.fill (0.0f);
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();

        if (numChannels == 2)
            drawCorrelation (g, area.removeFromBottom (20.0f));

        auto scale = area.removeFromBottom (15.0f);

        const bool comparing = numInputs > 1;
        const auto numRows = comparing ? numInputs : numChannels;
        const auto gap = comparing ? 8.0f : 4.0f;
        const auto rowHeight = (area.getHeight() - gap * (float) (numRows - 1)) / (float) numRows;
        const auto columnWidth = juce::jmax (66.0f, area.getWidth() * 0.16f);
        const auto valueHeight = juce::jlimit (18.0f, 40.0f, juce::jmin (rowHeight * 0.56f, columnWidth * 0.34f));

        // The crest factor gives way first, in a small window
        const bool showsCrest = area.getWidth() >= 330.0f;
        const auto labelWidth = 16.0f;
        const auto barsLeft = area.getX() + labelWidth;
        const auto barsRight = area.getRight() - (showsCrest ? 3.0f : 2.0f) * columnWidth;

        for (int i = 0; i < numRows; ++i)
        {
            auto row = area.removeFromTop (rowHeight);
            area.removeFromTop (gap);

            const auto k = (size_t) (comparing ? i : 0), ch = (size_t) (comparing ? 0 : i);

            g.setColour (comparing ? Palette::inputs[k] : Palette::dimText);
            g.setFont (fontOf (12.0f, true));
            g.drawText (comparing ? inputNames[k] : numChannels == 1 ? "M" : (ch == 0 ? "L" : "R"),
                        row.withWidth (labelWidth - 4.0f), juce::Justification::centredLeft);

            if (showsCrest)
                drawValue (g, row.removeFromRight (columnWidth), (comparing ? overallCrests[k] : crests[k][ch]).get(), "dB crest", valueHeight);

            auto peakColumn = row.removeFromRight (columnWidth);
            auto rmsColumn = row.removeFromRight (columnWidth);
            row = row.withLeft (barsLeft);

            if (comparing && numChannels == 2)
            {
                const auto barHeight = (row.getHeight() - 3.0f) / 2.0f;
                bars[k].drawBar (g, 0, row.removeFromTop (barHeight), 3.0f);
                bars[k].drawBar (g, 1, row.removeFromBottom (barHeight), 3.0f);
            }
            else
            {
                bars[k].drawBar (g, ch, row);
            }

            const auto peak = comparing ? juce::jmax (bars[k].getPeakReadoutDb (0), numChannels == 2 ? bars[k].getPeakReadoutDb (1) : noReading)
                                        : bars[k].getPeakReadoutDb (ch);

            drawValue (g, rmsColumn, comparing ? overallRms[k].get() : bars[k].getRmsReadoutDb (ch), "dB RMS", valueHeight);
            drawValue (g, peakColumn, peak, "dBTP", valueHeight);
        }

        LevelBars::drawScale (g, scale.withLeft (barsLeft).withRight (barsRight));
    }

private:
    static void drawValue (juce::Graphics& g, juce::Rectangle<float> column, float db, const juce::String& unit, float valueHeight)
    {
        const auto unitHeight = 12.0f;
        const auto block = column.withSizeKeepingCentre (column.getWidth(), valueHeight + unitHeight);

        g.setColour (Palette::text);
        g.setFont (fontOf (valueHeight, true));
        g.drawText (formatDb (db), block.withHeight (valueHeight), juce::Justification::centredRight);

        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.5f));
        g.drawText (unit, block.withTrimmedTop (valueHeight), juce::Justification::centredRight);
    }

    void drawCorrelation (juce::Graphics& g, juce::Rectangle<float> strip)
    {
        std::array<CentredTrack::Value, MeterNode::maxInputs> values;

        for (size_t k = 0; k < (size_t) numInputs; ++k)
            values[k] = { correlation[k], juce::String (correlation[k], 2),
                          numInputs > 1 ? Palette::inputs[k] : correlation[k] < 0.0f ? Palette::amber : Palette::teal };

        CentredTrack::draw (g, strip, "Stereo Correlation", 98.0f, "-1", "+1", values.data(), numInputs);
    }

    void addDrawn (DrawnState& state) const override
    {
        state.add (numChannels);
        state.add (numInputs);

        for (size_t k = 0; k < (size_t) numInputs; ++k)
        {
            state.add (correlation[k], 0.005);    // it has two decimals
            bars[k].addTo (state, numChannels, juce::roundToInt ((float) getWidth() * getApproximateScaleFactorForComponent (this)));
            state.add (overallRms[k].get(), 0.05);
            state.add (overallCrests[k].get(), 0.05);

            for (const auto& c : crests[k])
                state.add (c.get(), 0.05);
        }
    }

    using Readouts = std::array<LevelReadout, 2>;

    const float easing = MeterBallistics::easing (0.116);
    int numChannels = 2, numInputs = 1;
    std::array<LevelBars, MeterNode::maxInputs> bars;
    std::array<Readouts, MeterNode::maxInputs> crests {};     // of each input's channels
    Readouts overallCrests {}, overallRms {};                  // of each input
    std::array<float, MeterNode::maxInputs> correlation {};
};

//==============================================================================
// A pair of traditional needle VU meters. The scale is linear in voltage, as on the
// real thing, so 0 VU sits about 70% of the way across. Comparing, there's one for each input,
// of the mean of its channels.
class VuDialsView final : public MeterView
{
public:
    VuDialsView()
    {
        setInterceptsMouseClicks (false, false);
    }

    void update (const Readings& r)
    {
        comparing = r.numInputs > 1;
        numDials = comparing ? r.numInputs : r.numChannels;

        for (size_t ch = 0; ch < vu.size(); ++ch)
        {
            const auto db = ! comparing ? r.inputs[0].vuDb[ch]
                          : r.numChannels == 1 ? r.inputs[ch].vuDb[0]
                          : toDb ((juce::Decibels::decibelsToGain (r.inputs[ch].vuDb[0], noReading)
                                   + juce::Decibels::decibelsToGain (r.inputs[ch].vuDb[1], noReading)) / 2.0f);
            const auto hasValue = r.hasAudio && db > noReading;

            vu[ch] = hasValue ? db - r.vuReferenceDb : noReading;
            needle[ch] = hasValue ? positionOf (vu[ch]) : needle[ch] * (1.0f - rest);
            vuReadouts[ch].update (vu[ch]);
        }

        repaintIfChanged();
    }

    /** Before it's shown again, so it doesn't start from what it showed last. */
    void reset()
    {
        vu.fill (noReading);
        needle.fill (0.0f);
        for (auto& r : vuReadouts)
            r.reset();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        const auto gap = 8.0f;
        const auto readoutHeight = 22.0f;
        const auto dialWidth = (area.getWidth() - gap * (float) (numDials - 1)) / (float) numDials;

        // Real meters are wider than they are tall
        const auto faceHeight = juce::jmin (area.getHeight() - readoutHeight, dialWidth * 0.64f);

        area = area.withSizeKeepingCentre (area.getWidth(), faceHeight + readoutHeight);

        for (int ch = 0; ch < numDials; ++ch)
        {
            auto column = area.removeFromLeft (dialWidth);
            area.removeFromLeft (gap);

            drawDial (g, column.removeFromTop (faceHeight), (size_t) ch);
            drawReadout (g, column, (size_t) ch);
        }
    }

private:
    static constexpr float maxVu = 3.0f;
    static constexpr float sweepRadians = 0.84f;    // either side of centre

    static float positionOf (float vuValue) noexcept
    {
        return std::pow (10.0f, (vuValue - maxVu) / 20.0f);
    }

    static float angleOf (float position) noexcept
    {
        // Rests just below the bottom of the scale, and pins just above the top
        return (juce::jlimit (-0.02f, 1.04f, position) * 2.0f - 1.0f) * sweepRadians;
    }

    static juce::Point<float> pointOn (juce::Point<float> pivot, float radius, float angle) noexcept
    {
        return pivot + juce::Point<float> (std::sin (angle), -std::cos (angle)) * radius;
    }

    void drawDial (juce::Graphics& g, juce::Rectangle<float> face, size_t ch)
    {
        const auto ink = juce::Colour (0xff29241c);
        const auto scaleRed = juce::Colour (0xffb3261e);

        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff8efd8), face.getTopLeft(),
                                                 juce::Colour (0xffe3d0a4), face.getBottomLeft(), false));
        g.fillRoundedRectangle (face, 6.0f);

        // On a large face, its marks and needle grow with it
        const auto unit = juce::jmax (1.0f, juce::jmin (face.getWidth() / 181.0f, face.getHeight() / 116.0f));

        // The pivot sits at the bottom edge of the face, as on a real meter
        const auto radius = juce::jmin ((face.getWidth() - 40.0f * unit) / (2.0f * std::sin (sweepRadians)),
                                        face.getHeight() - 27.0f * unit);
        const juce::Point<float> pivot { face.getCentreX(), face.getBottom() + 2.0f * unit };

        const auto zero = angleOf (positionOf (0.0f));

        juce::Path blackArc, redArc;
        blackArc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleOf (positionOf (-20.0f)), zero, true);
        redArc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, zero, angleOf (1.0f), true);

        g.setColour (ink);
        g.strokePath (blackArc, juce::PathStrokeType (1.5f * unit));
        g.setColour (scaleRed);
        g.strokePath (redArc, juce::PathStrokeType (4.0f * unit));

        g.setFont (fontOf (10.0f * unit, true));

        for (const auto tick : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
        {
            const auto angle = angleOf (positionOf ((float) tick));
            const auto isLabelled = tick == -20 || tick == -10 || tick == -7 || tick == -5 || tick == -3 || tick == 0 || tick == 3;
            const auto colour = tick > 0 ? scaleRed : ink;

            g.setColour (colour);
            g.drawLine ({ pointOn (pivot, radius, angle), pointOn (pivot, radius + (isLabelled ? 7.0f : 4.0f) * unit, angle) }, 1.25f * unit);

            if (isLabelled)
                g.drawText ((tick > 0 ? "+" : "") + juce::String (tick),
                            juce::Rectangle<float> (26.0f * unit, 12.0f * unit).withCentre (pointOn (pivot, radius + 14.0f * unit, angle)),
                            juce::Justification::centred);
        }

        g.setColour (ink.withAlpha (0.8f));
        g.setFont (fontOf (11.0f * unit, true));
        g.drawText ("VU", juce::Rectangle<float> (40.0f * unit, 14.0f * unit).withCentre (pivot.translated (0.0f, -radius * 0.38f)), juce::Justification::centred);

        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (face, 6.0f);
        g.reduceClipRegion (clip);

        // The needle: tapered to its tip, with a shadow on the face, and the cap it turns under
        const auto angle = angleOf (needle[ch]);
        const auto tip = pointOn (pivot, radius + 5.0f * unit, angle);
        const auto across = juce::Point<float> (std::cos (angle), std::sin (angle)) * unit;

        juce::Path pointer;
        pointer.startNewSubPath (pivot - across * 2.0f);
        pointer.lineTo (tip - across * 0.6f);
        pointer.lineTo (tip + across * 0.6f);
        pointer.lineTo (pivot + across * 2.0f);
        pointer.closeSubPath();

        g.setColour (juce::Colours::black.withAlpha (0.16f));
        g.fillPath (pointer, juce::AffineTransform::translation (2.0f * unit, 2.0f * unit));
        g.setColour (ink);
        g.fillPath (pointer);
        g.fillEllipse (juce::Rectangle<float> (20.0f * unit, 20.0f * unit).withCentre (pivot));
    }

    void drawReadout (juce::Graphics& g, juce::Rectangle<float> row, size_t ch)
    {
        row.removeFromTop (3.0f);

        g.setColour (comparing ? Palette::inputs[ch] : Palette::dimText);
        g.setFont (fontOf (12.0f, true));
        g.drawText (comparing ? inputNames[ch] : numDials == 1 ? "M" : (ch == 0 ? "L" : "R"), row, juce::Justification::centredLeft);

        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.5f));
        g.drawText ("VU", row.removeFromRight (16.0f), juce::Justification::centredRight);

        row.removeFromRight (4.0f);

        g.setColour (Palette::text);
        g.setFont (fontOf (16.0f, true));
        const auto shown = vuReadouts[ch].get();
        g.drawText (shown > -60.0f ? formatDb (shown, true) : "--", row, juce::Justification::centredRight);
    }

    int numDials = 2;
    bool comparing = false;
    std::array<float, MeterDsp::maxChannels> vu { noReading, noReading }, needle { 0.0f, 0.0f };
    std::array<LevelReadout, MeterDsp::maxChannels> vuReadouts {};
    const float rest = MeterBallistics::easing (0.205);    // how fast the needles fall back without sound

    void addDrawn (DrawnState& state) const override
    {
        state.add (numDials);
        state.add (comparing);

        // A needle's tip travels at most about the window's width
        for (size_t ch = 0; ch < MeterDsp::maxChannels; ++ch)
        {
            addPixels (state, needle[ch] * (float) getWidth() * getApproximateScaleFactorForComponent (this));
            state.add (vuReadouts[ch].get(), 0.05);
        }
    }
};

//==============================================================================
// Loudness readouts, above a rolling minute of history. Comparing, a table of both inputs' and the
// difference between them, and a line for each.
class LoudnessView final : public MeterView
{
public:
    LoudnessView()
    {
        setInterceptsMouseClicks (false, false);
        clearHistory();
    }

    void update (const Readings& r)
    {
        readings = r;

        for (size_t k = 0; k < momentaryReadouts.size(); ++k)
        {
            momentaryReadouts[k].update (r.hasAudio ? r.inputs[k].momentary : noReading);
            shortTermReadouts[k].update (r.hasAudio ? r.inputs[k].shortTerm : noReading);
        }

        if (r.hasAudio && historyRate.tick())
        {
            const auto i = (size_t) historyIndex;
            const auto isReading = [&]
            {
                return std::any_of (histories.begin(), histories.end(),
                                    [&] (const auto& h) { return h.momentary[i] > noReading || h.shortTerm[i] > noReading; }) ? 1 : 0;
            };

            historyReadings -= isReading();

            for (size_t k = 0; k < histories.size(); ++k)
            {
                histories[k].momentary[i] = r.inputs[k].momentary;
                histories[k].shortTerm[i] = r.inputs[k].shortTerm;
            }

            historyReadings += isReading();
            historyIndex = (historyIndex + 1) % historySize;
        }

        repaintIfChanged();
    }

    void clearHistory()
    {
        for (auto& h : histories)
        {
            h.momentary.fill (noReading);
            h.shortTerm.fill (noReading);
        }

        historyReadings = 0;

        for (auto* readouts : { &momentaryReadouts, &shortTermReadouts })
            for (auto& r : *readouts)
                r.reset();

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();

        if (readings.numInputs > 1)
        {
            drawTable (g, area.removeFromTop (juce::jlimit (62.0f, 100.0f, area.getHeight() * 0.42f)));
            area.removeFromTop (6.0f);
            drawHistory (g, area);
            return;
        }

        const auto showsMore = area.getHeight() >= 130.0f;      // not in a small window
        auto tiles = area.removeFromTop (juce::jlimit (54.0f, 84.0f, area.getHeight() * 0.36f));
        area.removeFromTop (6.0f);

        const auto gap = 6.0f;
        const auto tileWidth = (tiles.getWidth() - 2.0f * gap) / 3.0f;

        const auto& in = readings.inputs[0];
        drawTile (g, tiles.removeFromLeft (tileWidth), "Momentary", momentaryReadouts[0].get(), Palette::text);
        tiles.removeFromLeft (gap);
        drawTile (g, tiles.removeFromLeft (tileWidth), "Short-Term", shortTermReadouts[0].get(), Palette::text);
        tiles.removeFromLeft (gap);
        drawTile (g, tiles, "Integrated", in.integrated, Palette::teal);

        if (showsMore)
        {
            auto row = area.removeFromTop (18.0f);
            area.removeFromTop (6.0f);

            drawSmall (g, row.removeFromLeft (tileWidth), "Range", in.range, "LU");
            row.removeFromLeft (gap);
            drawSmall (g, row.removeFromLeft (tileWidth), "Peak to Loudness", in.peakToLoudness, "LU");
            row.removeFromLeft (gap);
            drawSmall (g, row, "Max Peak", in.maxTruePeakDb, "dBTP");
        }

        drawHistory (g, area);
    }

private:
    static constexpr int historyPerSecond = 10;
    static constexpr int historySize = 60 * historyPerSecond;
    MeterBallistics::Divider historyRate { historyPerSecond };
    static constexpr float minLufs = -60.0f, maxLufs = 0.0f;

    struct History { std::array<float, historySize> momentary {}, shortTerm {}; };

    void addDrawn (DrawnState& state) const override
    {
        state.add (readings.numInputs);

        for (size_t k = 0; k < (size_t) readings.numInputs; ++k)
        {
            const auto& in = readings.inputs[k];

            for (const auto value : { momentaryReadouts[k].get(), shortTermReadouts[k].get(), in.integrated, in.range, in.peakToLoudness, in.maxTruePeakDb })
                state.add (value, 0.05);
        }

        state.add (readings.numInputs > 1 ? readings.matchDb : 0.0f, 0.05);
        state.add (historyReadings > 0 ? historyIndex : -1);    // it scrolls only while it has readings
    }

    void drawTile (juce::Graphics& g, juce::Rectangle<float> tile, const juce::String& title, float lufs, juce::Colour colour)
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (tile, 8.0f);

        auto inner = tile.reduced (10.0f, 6.0f);

        g.setColour (Palette::dimText);
        g.setFont (fontOf (11.0f));
        g.drawText (title, inner.removeFromTop (14.0f), juce::Justification::centredLeft);

        const auto hasValue = lufs > noReading;

        g.setColour (hasValue ? colour : Palette::dimText);
        g.setFont (fontOf (juce::jlimit (20.0f, 36.0f, juce::jmin (inner.getHeight(), inner.getWidth() * 0.3f)), true));
        g.drawText (hasValue ? formatDb (lufs) : "--", inner, juce::Justification::centredLeft);

        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.5f));
        g.drawText ("LUFS", inner, juce::Justification::bottomRight);
    }

    static void drawSmall (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, float value, const juce::String& unit)
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (area, 6.0f);
        area = area.reduced (8.0f, 0.0f);

        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.5f));
        g.drawText (title, area, juce::Justification::centredLeft);

        const auto hasValue = value > noReading;
        g.setColour (hasValue ? Palette::text : Palette::dimText);
        g.setFont (fontOf (11.5f, true));
        g.drawText (hasValue ? formatDb (value) + (area.getWidth() > 135.0f ? " " + unit : juce::String()) : "--", area, juce::Justification::centredRight);
    }

    // A, B, and B minus A
    void drawTable (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (area, 8.0f);
        area = area.reduced (10.0f, 4.0f);

        const auto rowHeight = area.getHeight() / 4.0f;
        const auto labelWidth = 34.0f;
        const auto numColumns = area.getWidth() < 330.0f ? 3 : 6;     // in a small window, only the loudness
        const auto columnWidth = (area.getWidth() - labelWidth) / (float) numColumns;
        const auto& a = readings.inputs[0];
        const auto& b = readings.inputs[1];

        struct Column { const char* title; float values[2]; };
        const Column columns[] { { "Momentary",  { momentaryReadouts[0].get(), momentaryReadouts[1].get() } },
                                 { "Short-Term", { shortTermReadouts[0].get(), shortTermReadouts[1].get() } },
                                 { "Integrated", { a.integrated, b.integrated } },
                                 { "Range",      { a.range, b.range } },
                                 { "Peak/Loud.", { a.peakToLoudness, b.peakToLoudness } },
                                 { "Max Peak",   { a.maxTruePeakDb, b.maxTruePeakDb } } };

        const auto numberFont = fontOf (juce::jlimit (12.0f, 18.0f, rowHeight * 0.84f), true);

        for (int row = 1; row < 4; ++row)
        {
            g.setColour (row < 3 ? Palette::inputs[row - 1] : Palette::dimText);
            g.setFont (fontOf (11.5f, true));
            g.drawText (row < 3 ? inputNames[row - 1] : "B - A", area.withHeight (rowHeight).translated (0.0f, (float) row * rowHeight).withWidth (labelWidth),
                        juce::Justification::centredLeft);
        }

        for (int i = 0; i < numColumns; ++i)
        {
            const auto& c = columns[i];
            auto column = area.withX (area.getX() + labelWidth + (float) i * columnWidth).withWidth (columnWidth);

            g.setColour (Palette::dimText);
            g.setFont (fontOf (10.5f));
            g.drawText (c.title, column.removeFromTop (rowHeight), juce::Justification::centredRight);

            g.setFont (numberFont);

            for (const auto value : c.values)
            {
                g.setColour (value > noReading ? Palette::text : Palette::dimText);
                g.drawText (formatDb (value), column.removeFromTop (rowHeight), juce::Justification::centredRight);
            }

            const auto both = c.values[0] > noReading && c.values[1] > noReading;
            g.setColour (Palette::dimText);
            g.drawText (both ? formatDb (c.values[1] - c.values[0], true) : "--", column.removeFromTop (rowHeight), juce::Justification::centredRight);
        }
    }

    float yFor (float lufs, juce::Rectangle<float> plot) const noexcept
    {
        return plot.getY() + (maxLufs - juce::jlimit (minLufs, maxLufs, lufs)) / (maxLufs - minLufs) * plot.getHeight();
    }

    void drawHistory (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (area, 8.0f);

        const auto plot = area.reduced (10.0f, 6.0f);

        g.setFont (fontOf (10.5f));

        auto lastLabel = plot.getY() - 100.0f;

        for (const auto lufs : { -14.0f, -23.0f, -40.0f })
        {
            const auto y = yFor (lufs, plot);

            g.setColour (Palette::grid);
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());

            if (y - lastLabel < 12.0f)
                continue;

            lastLabel = y;
            g.setColour (Palette::dimText);
            g.drawText (juce::String ((int) lufs), plot.withY (y - 13.0f).withHeight (12.0f), juce::Justification::topLeft);
        }

        const auto buildPath = [&] (const std::array<float, historySize>& history, bool closed, float offset = 0.0f)
        {
            juce::Path path;
            auto started = false;
            auto lastX = plot.getX();

            for (int i = 0; i < historySize; ++i)
            {
                const auto stored = history[(size_t) ((historyIndex + i) % historySize)];
                const auto lufs = stored > noReading ? stored + offset : stored;

                if (lufs <= minLufs)
                    continue;

                const auto x = plot.getX() + (float) i / (float) (historySize - 1) * plot.getWidth();

                if (! started)
                {
                    started = true;
                    path.startNewSubPath (x, closed ? plot.getBottom() : yFor (lufs, plot));
                }

                path.lineTo (x, yFor (lufs, plot));
                lastX = x;
            }

            if (started && closed)
            {
                path.lineTo (lastX, plot.getBottom());
                path.closeSubPath();
            }

            return path;
        };

        const auto comparing = readings.numInputs > 1;

        g.setGradientFill (juce::ColourGradient (Palette::teal.withAlpha (comparing ? 0.18f : 0.32f), plot.getTopLeft(),
                                                 Palette::teal.withAlpha (0.02f), plot.getBottomLeft(), false));
        g.fillPath (buildPath (histories[0].shortTerm, true));

        if (! comparing)
        {
            g.setColour (Palette::blue.withAlpha (0.55f));
            g.strokePath (buildPath (histories[0].momentary, false), juce::PathStrokeType (1.0f));
        }

        for (int k = readings.numInputs; --k >= 0;)
        {
            g.setColour (Palette::inputs[k]);
            g.strokePath (buildPath (histories[(size_t) k].shortTerm, false, k > 0 ? readings.matchDb : 0.0f),
                          juce::PathStrokeType (1.75f, juce::PathStrokeType::curved));
        }

        g.setColour (Palette::dimText);
        g.drawText ("Last minute", plot.withHeight (14.0f), juce::Justification::topRight);
    }

    Readings readings;
    std::array<LevelReadout, MeterNode::maxInputs> momentaryReadouts, shortTermReadouts;   // refreshed 4 times a second
    std::array<History, MeterNode::maxInputs> histories;
    int historyIndex = 0;
    int historyReadings = 0;   // entries with a reading in either history
};

//==============================================================================
// The samples of each input, read and analysed once a refresh for the view that's showing.
// Works on the message thread, from the node's FIFOs.
class SpectrumSource
{
public:
    explicit SpectrumSource (MeterNode& nodeIn) : node (nodeIn) {}

    /** Before a view's shown again, so it doesn't start from what was showing last, or was left to read. */
    void reset()
    {
        for (size_t k = 0; k < analysers.size(); ++k)
        {
            analysers[k].read (node.getSpectrumFifo ((int) k));
            analysers[k].reset();
        }

        clearAverages();
        isNew = false;
    }

    void clearAverages()
    {
        for (auto& a : averages)
            a.reset();
    }

    void update (bool hasAudio)
    {
        comparing = node.isComparing();
        isNew = false;

        for (size_t k = 0; k < (size_t) getNumInputs(); ++k)
        {
            const bool got = analysers[k].read (node.getSpectrumFifo ((int) k));
            analysers[k].update (got, hasAudio);
            isNew = isNew || (got && hasAudio);
        }

        // Compared only where both have something, over about -70 dBFS
        if (comparing && isNew && hasSound (0) && hasSound (1))
        {
            for (size_t k = 0; k < averages.size(); ++k)
            {
                averages[k].setSeconds (node.getAverageSeconds());
                averages[k].add (analysers[k].getPower(), analysers[k].binHz());
            }
        }
    }

    bool hasSound (size_t input) const
    {
        const auto& power = analysers[input].getPower();
        return std::accumulate (power.begin(), power.end(), 0.0) > 1.0e-7;
    }

    int getNumInputs() const noexcept                                       { return comparing ? 2 : 1; }
    bool hasNewSamples() const noexcept                                     { return isNew; }
    const SpectrumDsp::Analyser& getAnalyser (int input) const noexcept     { return analysers[(size_t) input]; }
    const SpectrumDsp::AverageSpectrum& getAverage (int input) const noexcept { return averages[(size_t) input]; }

    // The frequencies the views show, on a log scale
    static constexpr float minFrequency = 20.0f;

    float maxFrequency() const
    {
        const auto rate = node.getCurrentSampleRate();
        return juce::jmin (20000.0f, (float) (rate > 0.0 ? rate : 48000.0) / 2.0f);
    }

    /** From 0 at the lowest to 1 at the highest, and back. */
    float proportionOf (float frequency) const      { return std::log (frequency / minFrequency) / std::log (maxFrequency() / minFrequency); }
    double frequencyAt (float proportion) const     { return minFrequency * std::pow ((double) maxFrequency() / minFrequency, (double) proportion); }

    static juce::String nameOf (float frequency)
    {
        return frequency >= 1000.0f ? juce::String ((int) (frequency / 1000.0f)) + "k" : juce::String ((int) frequency);
    }

private:
    MeterNode& node;
    std::array<SpectrumDsp::Analyser, MeterNode::maxInputs> analysers;
    std::array<SpectrumDsp::AverageSpectrum, MeterNode::maxInputs> averages;
    bool comparing = false, isNew = false;
};

//==============================================================================
// Log-frequency spectrum, of both channels' combined power or of each one overlaid. Comparing, both
// inputs' combined, over the difference between their averages.
class SpectrumView final : public MeterView
{
public:
    explicit SpectrumView (const SpectrumSource& sourceIn) : source (sourceIn)
    {
        setInterceptsMouseClicks (false, false);
    }

    void setSplit (bool shouldSplit)
    {
        split = shouldSplit;
        repaint();
    }

    void update (const Readings& r)
    {
        comparing = source.getNumInputs() > 1;
        isStereo = r.numChannels > 1;
        matchDb = comparing ? r.matchDb : 0.0f;
        repaintIfChanged();
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();

        g.setColour (Palette::panel);
        g.fillRoundedRectangle (area, 8.0f);

        auto plot = area.withTrimmedLeft (30.0f).withTrimmedRight (10.0f).withTrimmedTop (8.0f).withTrimmedBottom (20.0f);

        if (comparing)
        {
            const auto difference = plot.removeFromBottom (plot.getHeight() * 0.36f);
            plot.removeFromBottom (6.0f);
            drawFrequencies (g, plot, false);
            drawLevels (g, plot);
            drawFrequencies (g, difference, true);
            drawDifference (g, difference);
        }
        else
        {
            drawFrequencies (g, plot, true);
            drawLevels (g, plot);
        }

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (plot.getSmallestIntegerContainer());
        const juce::PathStrokeType stroke (1.5f, juce::PathStrokeType::curved);

        if (comparing)
        {
            for (int k = 2; --k >= 0;)
            {
                g.setColour (Palette::inputs[k]);
                g.strokePath (buildCurve (k, Curve::combined, plot, k > 0 ? matchDb : 0.0f), stroke);
            }

            drawLegend (g, plot, inputNames[0], Palette::inputs[0], inputNames[1], Palette::inputs[1]);
            return;
        }

        if (split && isStereo)
        {
            g.setColour (leftColour);
            g.strokePath (buildCurve (0, Curve::left, plot), stroke);

            g.setColour (rightColour);
            g.strokePath (buildCurve (0, Curve::right, plot), stroke);

            drawLegend (g, plot, "L", leftColour, "R", rightColour);
            return;
        }

        auto curve = buildCurve (0, Curve::combined, plot);
        const auto line = curve;

        curve.lineTo (plot.getRight(), plot.getBottom());
        curve.lineTo (plot.getX(), plot.getBottom());
        curve.closeSubPath();

        juce::ColourGradient fill (Palette::teal.withAlpha (0.55f), plot.getTopLeft(),
                                   Palette::blue.withAlpha (0.04f), plot.getBottomLeft(), false);
        fill.addColour (0.55, Palette::blue.withAlpha (0.34f));

        g.setGradientFill (fill);
        g.fillPath (curve);

        g.setColour (Palette::text.withAlpha (0.28f));
        g.strokePath (buildCurve (0, {}, plot), juce::PathStrokeType (1.0f));

        g.setColour (Palette::teal);
        g.strokePath (line, stroke);
    }

private:
    using Curve = SpectrumDsp::Analyser::Curve;
    static constexpr float plotMinDb = -90.0f, plotMaxDb = 0.0f;
    static constexpr float differenceRangeDb = 12.0f;

    const juce::Colour leftColour = Palette::teal, rightColour = Palette::amber;

    void addDrawn (DrawnState& state) const override
    {
        state.add (comparing);
        state.add (matchDb, 0.05);

        for (int k = 0; k < source.getNumInputs(); ++k)
        {
            const auto& analyser = source.getAnalyser (k);

            for (const auto c : { Curve::left, Curve::right, Curve::combined })
                for (const auto db : analyser.curve (c))
                    state.add (juce::jmax (plotMinDb - 1.0f, db), 0.05);    // below the plot, all the same

            for (const auto db : analyser.held())
                state.add (juce::jmax (plotMinDb - 1.0f, db), 0.05);
        }

        // The averages change only as the curves do, or when they're started again
        state.add (source.getAverage (0).isEmpty());
    }

    float xFor (float frequency, juce::Rectangle<float> plot) const
    {
        return plot.getX() + plot.getWidth() * source.proportionOf (frequency);
    }

    static float yFor (float db, juce::Rectangle<float> plot)
    {
        return plot.getY() + (plotMaxDb - db) / (plotMaxDb - plotMinDb) * plot.getHeight();
    }

    // One curve, or with none the held peak of the combined
    juce::Path buildCurve (int input, std::optional<Curve> which, juce::Rectangle<float> plot, float offsetDb = 0.0f) const
    {
        const auto& analyser = source.getAnalyser (input);
        const auto step = 2.0f;
        const auto hzAt = [&] (float px) { return source.frequencyAt (px / plot.getWidth()); };

        juce::Path path;

        for (float x = 0.0f; x <= plot.getWidth(); x += step)
        {
            const auto from = hzAt (x), to = hzAt (x + step);
            const auto db = which.has_value() ? analyser.levelBetween (from, to, *which) : analyser.heldBetween (from, to);
            const auto y = yFor (juce::jlimit (plotMinDb - 4.0f, plotMaxDb, db + offsetDb), plot);

            if (x == 0.0f)
                path.startNewSubPath (plot.getX(), y);
            else
                path.lineTo (plot.getX() + x, y);
        }

        return path;
    }

    // B's average over A's, a sixth of an octave wide, where both have something to compare
    void drawDifference (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const auto yOf = [&] (float db) { return plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, db / differenceRangeDb) * plot.getHeight() / 2.0f; };

        g.setFont (fontOf (10.0f));

        for (const auto db : { differenceRangeDb, 0.0f, -differenceRangeDb })
        {
            g.setColour (Palette::grid);
            g.drawHorizontalLine ((int) yOf (db), plot.getX(), plot.getRight());
            g.setColour (Palette::dimText);
            const auto text = (db > 0.0f ? "+" : "") + juce::String ((int) db);
            g.drawText (text, juce::Rectangle<float> (0.0f, yOf (db) - 6.0f, plot.getX() - 6.0f, 12.0f), juce::Justification::centredRight);
        }

        const auto& a = source.getAverage (0);
        const auto& b = source.getAverage (1);

        if (! a.isEmpty() && ! b.isEmpty())
        {
            juce::Path path;
            bool started = false;

            for (float x = 0.0f; x <= plot.getWidth(); x += 2.0f)
            {
                const auto hz = source.frequencyAt (x / plot.getWidth());
                const auto levelA = a.levelAround (hz, 1.0 / 6.0), levelB = b.levelAround (hz, 1.0 / 6.0);

                if (juce::jmax (levelA, levelB) < -90.0f)
                {
                    started = false;
                    continue;
                }

                const juce::Point<float> point { plot.getX() + x, yOf (levelB - levelA + matchDb) };

                if (std::exchange (started, true))
                    path.lineTo (point);
                else
                    path.startNewSubPath (point);
            }

            g.setColour (Palette::text);
            g.strokePath (path, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        }

        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.5f));
        g.drawText ("B - A (dB)", plot.reduced (6.0f, 2.0f).removeFromTop (12.0f), juce::Justification::centredRight);
    }

    static void drawLegend (juce::Graphics& g, juce::Rectangle<float> plot, const juce::String& first, juce::Colour firstColour,
                            const juce::String& second, juce::Colour secondColour)
    {
        auto legend = plot.reduced (6.0f, 3.0f).removeFromTop (14.0f);
        g.setFont (fontOf (12.0f, true));
        g.setColour (secondColour);
        g.drawText (second, legend.removeFromRight (12.0f), juce::Justification::centred);
        g.setColour (firstColour);
        g.drawText (first, legend.removeFromRight (14.0f), juce::Justification::centred);
    }

    static void drawLevels (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        g.setFont (fontOf (10.5f));
        const auto labelEvery = plot.getHeight() < 90.0f ? 30 : 15;

        for (auto db = (int) plotMinDb; db <= (int) plotMaxDb; db += 15)
        {
            const auto y = yFor ((float) db, plot);

            g.setColour (Palette::grid);
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());

            if (db > (int) plotMinDb && db % labelEvery == 0)
            {
                g.setColour (Palette::dimText);
                g.drawText (juce::String (db), juce::Rectangle<float> (0.0f, y - 7.0f, plot.getX() - 6.0f, 14.0f), juce::Justification::centredRight);
            }
        }
    }

    void drawFrequencies (juce::Graphics& g, juce::Rectangle<float> plot, bool labelled) const
    {
        g.setFont (fontOf (10.5f));

        for (const auto frequency : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            if (frequency > source.maxFrequency())
                continue;

            const auto x = xFor (frequency, plot);

            g.setColour (Palette::grid);
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());

            if (! labelled)
                continue;

            g.setColour (Palette::dimText);
            g.drawText (SpectrumSource::nameOf (frequency), juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 4.0f, 40.0f, 14.0f), juce::Justification::centred);
        }
    }

    const SpectrumSource& source;
    bool split = false, comparing = false, isStereo = true;
    float matchDb = 0.0f;
};

//==============================================================================
// The spectrum over the last 20 seconds, level as colour: comparing, A's above B's
class SpectrogramView final : public MeterView
{
public:
    explicit SpectrogramView (const SpectrumSource& sourceIn) : source (sourceIn)
    {
        setInterceptsMouseClicks (false, false);
        reset();
    }

    void reset()
    {
        for (auto& image : images)
            image.clear (image.getBounds(), colourFor (minDb));

        column = 0;
        silentColumns = numColumns;
    }

    void update (const Readings& r)
    {
        numInputs = source.getNumInputs();

        // A column a refresh, whether or not a large buffer had anything new for this one, so that
        // time goes by evenly; none once it's all silence
        if (r.hasAudio)
        {
            const auto isSilent = ! source.hasSound (0) && (numInputs < 2 || ! source.hasSound (1));
            silentColumns = isSilent ? juce::jmin (numColumns, silentColumns + 1) : 0;

            if (silentColumns < numColumns)
            {
                for (int k = 0; k < numInputs; ++k)
                    writeColumn (k, k > 0 ? r.matchDb : 0.0f);

                column = (column + 1) % numColumns;
            }
        }

        repaintIfChanged();
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();

        g.setColour (Palette::panel);
        g.fillRoundedRectangle (area, 8.0f);

        auto plots = area.withTrimmedLeft (30.0f).withTrimmedRight (10.0f).withTrimmedTop (8.0f).withTrimmedBottom (18.0f);
        const auto times = juce::Rectangle<float> (plots.getX(), plots.getBottom() + 3.0f, plots.getWidth(), 13.0f);
        const auto gap = 5.0f;
        const auto height = (plots.getHeight() - gap * (float) (numInputs - 1)) / (float) numInputs;

        for (int k = 0; k < numInputs; ++k)
        {
            const auto plot = plots.removeFromTop (height);
            plots.removeFromTop (gap);
            drawImage (g, k, plot);

            g.setFont (fontOf (10.0f));

            auto lastLabel = plot.getBottom() + 100.0f;

            for (const auto frequency : { 50.0f, 200.0f, 1000.0f, 5000.0f })
            {
                const auto y = plot.getBottom() - source.proportionOf (frequency) * plot.getHeight();
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());

                if (lastLabel - y < 11.0f)
                    continue;

                lastLabel = y;
                g.setColour (Palette::dimText);
                g.drawText (SpectrumSource::nameOf (frequency), juce::Rectangle<float> (0.0f, y - 6.0f, plot.getX() - 5.0f, 12.0f), juce::Justification::centredRight);
            }

            if (numInputs > 1)
            {
                const auto badge = juce::Rectangle<float> (16.0f, 15.0f).withPosition (plot.getX() + 4.0f, plot.getY() + 4.0f);
                g.setColour (Palette::background.withAlpha (0.75f));
                g.fillRoundedRectangle (badge, 3.0f);
                g.setColour (Palette::inputs[k]);
                g.setFont (fontOf (11.5f, true));
                g.drawText (inputNames[k], badge, juce::Justification::centred);
            }
        }

        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.0f));

        for (int seconds = 0; seconds <= numSeconds; seconds += 5)
        {
            const auto x = times.getRight() - (float) seconds / (float) numSeconds * times.getWidth();
            const auto justification = seconds == 0 ? juce::Justification::centredRight : seconds == numSeconds ? juce::Justification::centredLeft : juce::Justification::centred;
            const auto left = seconds == 0 ? x - 40.0f : seconds == numSeconds ? x : x - 20.0f;
            g.drawText (seconds == 0 ? "Now" : "-" + juce::String (seconds) + " s", juce::Rectangle<float> (left, times.getY(), 40.0f, times.getHeight()), justification);
        }
    }

private:
    static constexpr int numSeconds = 20, numColumns = numSeconds * MeterBallistics::refreshHz, numRows = 200;
    static constexpr float minDb = -90.0f, maxDb = -10.0f;

    static juce::Colour colourFor (float db)
    {
        static const auto gradient = []
        {
            juce::ColourGradient c;
            c.addColour (0.0,  juce::Colour (0xff0c0c12));
            c.addColour (0.25, juce::Colour (0xff1c2a63));
            c.addColour (0.5,  juce::Colour (0xff1f8a93));
            c.addColour (0.75, juce::Colour (0xffe8b04a));
            c.addColour (1.0,  juce::Colour (0xfffff6dc));
            return c;
        }();

        return gradient.getColourAtPosition (juce::jlimit (0.0, 1.0, (double) ((db - minDb) / (maxDb - minDb))));
    }

    void writeColumn (int input, float offsetDb)
    {
        const auto& analyser = source.getAnalyser (input);
        juce::Image::BitmapData pixels (images[(size_t) input], column, 0, 1, numRows, juce::Image::BitmapData::writeOnly);

        for (int row = 0; row < numRows; ++row)
        {
            const auto from = source.frequencyAt ((float) (numRows - 1 - row) / (float) numRows);
            const auto to = source.frequencyAt ((float) (numRows - row) / (float) numRows);
            pixels.setPixelColour (0, row, colourFor (analyser.latestBetween (from, to) + offsetDb));
        }
    }

    // The image is written round and round, so it's drawn in two parts: the oldest from the column
    // that's written next
    void drawImage (juce::Graphics& g, int input, juce::Rectangle<float> plot) const
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (plot.toNearestInt());
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);

        const auto& image = images[(size_t) input];
        const auto perColumn = plot.getWidth() / (float) numColumns, perRow = plot.getHeight() / (float) numRows;

        for (const auto start : { -column, numColumns - column })
            g.drawImageTransformed (image, juce::AffineTransform::translation ((float) start, 0.0f).scaled (perColumn, perRow).translated (plot.getPosition()));
    }

    void addDrawn (DrawnState& state) const override
    {
        state.add (numInputs);
        state.add (column);
        state.add (source.maxFrequency(), 1.0);
    }

    const SpectrumSource& source;
    std::array<juce::Image, MeterNode::maxInputs> images { juce::Image (juce::Image::RGB, numColumns, numRows, true, juce::SoftwareImageType()),
                                                           juce::Image (juce::Image::RGB, numColumns, numRows, true, juce::SoftwareImageType()) };
    int numInputs = 1, column = 0, silentColumns = numColumns;
};

//==============================================================================
// The stereo image: a vectorscope, correlation by frequency, and correlation and balance overall
class StereoView final : public MeterView
{
public:
    explicit StereoView (const SpectrumSource& sourceIn) : source (sourceIn)
    {
        setInterceptsMouseClicks (false, false);
    }

    void reset()
    {
        for (auto& in : inputs)
            in.reset();
    }

    void update (const Readings& r)
    {
        isStereo = r.numChannels > 1;
        numInputs = source.getNumInputs();

        for (int k = 0; isStereo && k < numInputs; ++k)
        {
            auto& in = inputs[(size_t) k];
            const auto& reading = r.inputs[(size_t) k];
            in.correlation += easing * ((r.hasAudio ? reading.correlation : 0.0f) - in.correlation);
            in.balanceDb += easing * ((r.hasAudio ? reading.balanceDb : 0.0f) - in.balanceDb);

            if (source.hasNewSamples())
                in.field.update (source.getAnalyser (k));
            else if (! r.hasAudio)
                in.field.reset();

            in.scope.update (source.getAnalyser (k), source.hasNewSamples());
        }

        repaintIfChanged();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();

        if (! isStereo)
        {
            g.setColour (Palette::panel);
            g.fillRoundedRectangle (area, 8.0f);
            g.setColour (Palette::dimText);
            g.setFont (fontOf (12.0f));
            g.drawText ("The input is mono", area, juce::Justification::centred);
            return;
        }

        const auto gap = 6.0f;
        const auto side = juce::jmin (area.getHeight(), area.getWidth() * (numInputs == 1 ? 0.4f : area.getWidth() < 330.0f ? 0.24f : 0.3f));

        for (int k = 0; k < numInputs; ++k)
        {
            drawScope (g, area.removeFromLeft (side).withSizeKeepingCentre (side, side), k);
            area.removeFromLeft (gap);
        }

        area.removeFromLeft (2.0f);
        drawBalance (g, area.removeFromBottom (18.0f));
        drawCorrelation (g, area.removeFromBottom (18.0f));
        area.removeFromBottom (4.0f);
        drawBands (g, area);
    }

private:
    /** Where the last samples were, left against right, fading over a few refreshes. */
    class Scope
    {
    public:
        void reset()
        {
            std::fill (light.begin(), light.end(), 0.0f);
            isDark = true;
            peak = 0.0f;
            ++version;
        }

        void update (const SpectrumDsp::Analyser& analyser, bool isNew)
        {
            if (isNew || ! isDark)
            {
                auto brightest = 0.0f;

                for (auto& l : light)
                    brightest = juce::jmax (brightest, l *= 0.62f);

                isDark = brightest < 0.02f;
                ++version;
            }

            if (! isNew)
                return;

            const auto count = juce::jlimit (1, analyser.getFftSize(), (int) (analyser.getSampleRate() / MeterBallistics::refreshHz));
            left.resize ((size_t) count);
            right.resize ((size_t) count);
            analyser.copyLatest (0, left.data(), count);
            analyser.copyLatest (1, right.data(), count);

            // As large as fits, following the peak down slowly, so that a quiet sound's shape shows too
            auto highest = 0.0f;

            for (size_t i = 0; i < left.size(); ++i)
            {
                left[i]  = std::isfinite (left[i])  ? left[i]  : 0.0f;
                right[i] = std::isfinite (right[i]) ? right[i] : 0.0f;
                highest = juce::jmax (highest, std::abs (left[i]), std::abs (right[i]));
            }

            peak = juce::jmax (highest, peak * 0.97f);

            if (highest < 1.0e-4f)      // -80 dBFS
                return;

            const auto scale = 0.94f / peak;
            const auto amount = 700.0f / (float) count;

            for (size_t i = 0; i < left.size(); ++i)
            {
                // Mono upright, and the left channel alone along the diagonal to the left
                const auto x = (right[i] - left[i]) * 0.5f * scale, y = (left[i] + right[i]) * 0.5f * scale;
                const auto column = juce::jlimit (0, size - 1, juce::roundToInt ((x + 1.0f) * 0.5f * (float) (size - 1)));
                const auto row = juce::jlimit (0, size - 1, juce::roundToInt ((1.0f - y) * 0.5f * (float) (size - 1)));
                light[(size_t) (row * size + column)] += amount;
            }

            isDark = false;
        }

        void draw (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
        {
            if (drawnVersion != version || drawnColour != colour)
            {
                drawnVersion = version;
                drawnColour = colour;
                juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);

                for (int row = 0; row < size; ++row)
                    for (int column = 0; column < size; ++column)
                    {
                        const auto l = light[(size_t) (row * size + column)];
                        const auto alpha = 1.0f - std::exp (-1.6f * l);
                        pixels.setPixelColour (column, row, colour.brighter (alpha * 0.7f).withAlpha (alpha));
                    }
            }

            if (isDark)
                return;

            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.setOpacity (1.0f);
            g.drawImage (image, area);
        }

        int getVersion() const noexcept { return version; }

    private:
        static constexpr int size = 160;
        std::vector<float> light = std::vector<float> ((size_t) (size * size), 0.0f), left, right;
        juce::Image image { juce::Image::ARGB, size, size, true, juce::SoftwareImageType() };
        float peak = 0.0f;
        bool isDark = true;
        int version = 0, drawnVersion = -1;
        juce::Colour drawnColour;
    };

    struct Input
    {
        Scope scope;
        SpectrumDsp::StereoField field;
        float correlation = 0.0f, balanceDb = 0.0f;

        void reset()
        {
            scope.reset();
            field.reset();
            correlation = balanceDb = 0.0f;
        }
    };

    void drawScope (juce::Graphics& g, juce::Rectangle<float> area, int k)
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (area, 8.0f);

        const auto square = area.reduced (6.0f);
        const auto centre = square.getCentre();

        juce::Path diamond;
        diamond.addQuadrilateral (centre.x, square.getY(), square.getRight(), centre.y, centre.x, square.getBottom(), square.getX(), centre.y);
        g.setColour (Palette::grid);
        g.strokePath (diamond, juce::PathStrokeType (1.0f));
        g.drawVerticalLine ((int) centre.x, square.getY(), square.getBottom());
        g.drawLine ({ square.getRelativePoint (0.25f, 0.25f), square.getRelativePoint (0.75f, 0.75f) }, 1.0f);
        g.drawLine ({ square.getRelativePoint (0.75f, 0.25f), square.getRelativePoint (0.25f, 0.75f) }, 1.0f);

        inputs[(size_t) k].scope.draw (g, square, Palette::inputs[k]);

        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.5f, true));
        g.drawText ("L", juce::Rectangle<float> (14.0f, 12.0f).withCentre (square.getRelativePoint (0.16f, 0.2f)), juce::Justification::centred);
        g.drawText ("R", juce::Rectangle<float> (14.0f, 12.0f).withCentre (square.getRelativePoint (0.84f, 0.2f)), juce::Justification::centred);

        if (numInputs > 1)
        {
            g.setColour (Palette::inputs[k]);
            g.setFont (fontOf (12.0f, true));
            g.drawText (inputNames[k], area.reduced (7.0f, 5.0f), juce::Justification::bottomLeft);
        }
    }

    // Correlation in each band: bars up for in phase, down for out of phase; or a line for each input
    void drawBands (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (area, 8.0f);

        const auto plot = area.withTrimmedLeft (24.0f).withTrimmedRight (10.0f).withTrimmedTop (17.0f).withTrimmedBottom (16.0f);
        const auto yOf = [&] (float value) { return plot.getCentreY() - value * plot.getHeight() / 2.0f; };
        const auto xOf = [&] (double hz) { return plot.getX() + plot.getWidth() * source.proportionOf ((float) hz); };

        g.setFont (fontOf (10.5f));
        g.setColour (Palette::dimText);
        g.drawText (area.getWidth() < 140.0f ? "Correlation" : "Correlation by Frequency", area.reduced (10.0f, 3.0f).removeFromTop (12.0f), juce::Justification::centredLeft);

        g.setFont (fontOf (10.0f));

        for (const auto value : { 1, 0, -1 })
        {
            g.setColour (value == 0 ? Palette::dimText.withAlpha (0.6f) : Palette::grid);
            g.drawHorizontalLine ((int) yOf ((float) value), plot.getX(), plot.getRight());
            g.setColour (Palette::dimText);
            g.drawText ((value > 0 ? "+" : "") + juce::String (value), juce::Rectangle<float> (area.getX(), yOf ((float) value) - 6.0f, 19.0f, 12.0f), juce::Justification::centredRight);
        }

        for (const auto frequency : { 100.0f, 1000.0f, 10000.0f })
        {
            const auto x = xOf (frequency);
            g.setColour (Palette::grid);
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            g.setColour (Palette::dimText);
            g.drawText (SpectrumSource::nameOf (frequency), juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 2.0f, 40.0f, 12.0f), juce::Justification::centred);
        }

        using Field = SpectrumDsp::StereoField;

        for (int k = numInputs; --k >= 0;)
        {
            const auto& field = inputs[(size_t) k].field;
            juce::Path line;
            bool started = false;

            for (int band = 0; band < Field::numBands; ++band)
            {
                const auto hz = Field::bandHz (band);

                if (hz > source.maxFrequency() || ! field.hasSound (band))
                {
                    started = false;
                    continue;
                }

                const auto value = field.getCorrelation (band);

                if (numInputs > 1)
                {
                    const juce::Point<float> point { xOf (hz), yOf (value) };

                    if (std::exchange (started, true))
                        line.lineTo (point);
                    else
                        line.startNewSubPath (point);

                    continue;
                }

                const auto left = juce::jmax (plot.getX(), xOf (hz * std::exp2 (-1.0 / 6.0)) + 0.5f), right = juce::jmin (plot.getRight(), xOf (hz * std::exp2 (1.0 / 6.0)) - 0.5f);
                g.setColour ((value < 0.0f ? Palette::amber : Palette::teal).withAlpha (0.8f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (left, juce::jmin (yOf (value), yOf (0.0f) - 0.5f), right, juce::jmax (yOf (value), yOf (0.0f) + 0.5f)));
            }

            if (numInputs > 1)
            {
                g.setColour (Palette::inputs[k]);
                g.strokePath (line, juce::PathStrokeType (1.75f));
            }
        }
    }

    void drawCorrelation (juce::Graphics& g, juce::Rectangle<float> strip)
    {
        std::array<CentredTrack::Value, MeterNode::maxInputs> values;

        for (size_t k = 0; k < (size_t) numInputs; ++k)
        {
            const auto value = inputs[k].correlation;
            values[k] = { value, juce::String (value, 2), numInputs > 1 ? Palette::inputs[k] : value < 0.0f ? Palette::amber : Palette::teal };
        }

        const bool isNarrow = strip.getWidth() < 130.0f;
        CentredTrack::draw (g, strip, isNarrow ? "Corr." : "Correlation", isNarrow ? 28.0f : 56.0f, "-1", "+1", values.data(), numInputs, numInputs > 1 ? 32.0f : 40.0f);
    }

    void drawBalance (juce::Graphics& g, juce::Rectangle<float> strip)
    {
        std::array<CentredTrack::Value, MeterNode::maxInputs> values;

        for (size_t k = 0; k < (size_t) numInputs; ++k)
        {
            const auto db = inputs[k].balanceDb;
            values[k] = { db / 12.0f, std::abs (db) < 0.05f ? "0.0" : (db < 0.0f ? "L " : "R ") + juce::String (std::abs (db), 1),
                          numInputs > 1 ? Palette::inputs[k] : Palette::blue };
        }

        const bool isNarrow = strip.getWidth() < 130.0f;
        CentredTrack::draw (g, strip, isNarrow ? "Bal." : "Balance", isNarrow ? 28.0f : 56.0f, "L", "R", values.data(), numInputs, numInputs > 1 ? 38.0f : 40.0f);
    }

    void addDrawn (DrawnState& state) const override
    {
        state.add (isStereo);
        state.add (numInputs);

        for (size_t k = 0; k < (size_t) numInputs; ++k)
        {
            const auto& in = inputs[k];
            state.add (in.scope.getVersion());
            state.add (in.correlation, 0.005);
            state.add (in.balanceDb, 0.05);

            for (int band = 0; band < SpectrumDsp::StereoField::numBands; ++band)
            {
                state.add (in.field.hasSound (band));
                state.add (in.field.getCorrelation (band), 0.01);
            }
        }
    }

    const SpectrumSource& source;
    const float easing = MeterBallistics::easing (0.2);
    std::array<Input, MeterNode::maxInputs> inputs;
    bool isStereo = true;
    int numInputs = 1;
};

//==============================================================================
class MeterEditor final : public juce::AudioProcessorEditor,
                          public Curve::ZoomableEditor,
                          private juce::Timer
{
public:
    explicit MeterEditor (MeterNode& owner)
        : AudioProcessorEditor (owner),
          meterNode (owner)
    {
        content.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (content);

        const auto addMode = [this] (PillButton& button, MeterNode::Mode mode)
        {
            button.setClickingTogglesState (true);
            button.setRadioGroupId (1);
            button.onClick = [this, &button, mode]
            {
                if (button.getToggleState())
                    showMode (mode);
            };
            content.addAndMakeVisible (button);
        };

        addMode (levelsButton, MeterNode::Mode::levels);
        addMode (vuButton, MeterNode::Mode::vu);
        addMode (loudnessButton, MeterNode::Mode::loudness);
        addMode (spectrumButton, MeterNode::Mode::spectrum);
        addMode (stereoButton, MeterNode::Mode::stereo);

        levelsButton.setTooltip ("RMS, true peak, crest factor and stereo correlation");
        vuButton.setTooltip ("VU needle meters");
        loudnessButton.setTooltip ("Loudness, in LUFS, and how much it varies");
        spectrumButton.setTooltip ("Frequency spectrum, or a spectrogram");
        stereoButton.setTooltip ("Stereo image, and correlation by frequency");
        clipButton.setTooltip ("Lights above 0 dBFS; stays outlined until clicked");

        clipButton.onClick = [this]
        {
            for (int k = 0; k < MeterNode::maxInputs; ++k)
                meterNode.getDsp (k).clearOvers();

            clipTicks = 0;
            showClip();
        };
        lastOverCount = getOverCount();
        content.addAndMakeVisible (clipButton);

        vuReferenceButton.setTooltip ("Level that reads 0 VU");
        vuReferenceButton.onClick = [this] { showVuReferenceMenu(); };
        content.addChildComponent (vuReferenceButton);

        styleButton.setTooltip ("What the spectrum shows");
        styleButton.onClick = [this] { showStyleMenu(); };
        content.addChildComponent (styleButton);

        compareButton.setTooltip ("Add a second input, B, to compare with the first");
        compareButton.setClickingTogglesState (true);
        compareButton.onClick = [this]
        {
            meterNode.setComparing (compareButton.getToggleState());
            showComparing();
        };
        content.addChildComponent (compareButton);

        matchButton.setTooltip ("Draw B's curves as if it were as loud as A");
        matchButton.setClickingTogglesState (true);
        matchButton.onClick = [this] { meterNode.setMatchLevels (matchButton.getToggleState()); };
        content.addChildComponent (matchButton);

        averageButton.setTooltip ("How long the comparison averages over");
        averageButton.onClick = [this] { showAverageMenu(); };
        content.addChildComponent (averageButton);

        resetButton.setTooltip ("Restart the loudness and the averages");
        resetButton.onClick = [this]
        {
            meterNode.resetComparison();
            loudnessView.clearHistory();
            source.clearAverages();
        };
        content.addChildComponent (resetButton);

        offsetLabel.setFont (fontOf (11.5f));
        offsetLabel.setColour (juce::Label::textColourId, Palette::dimText);
        offsetLabel.setInterceptsMouseClicks (false, false);
        offsetLabel.setMinimumHorizontalScale (0.8f);
        content.addChildComponent (offsetLabel);

        for (auto* view : getViews())
            content.addChildComponent (view);

        followNodeSettings();

        meterNode.addMeasurer();
        lastBlocksProcessed = meterNode.getDsp().getBlocksProcessed();

        // Setting the limits resizes the editor, which updates the saved size
        const auto size = meterNode.getEditorSize();

        setResizable (true, false);
        setResizeLimits (240, 120, 1800, 1100);
        setSize (size.x, size.y);

        buttonFor (meterNode.getMode()).setToggleState (true, juce::dontSendNotification);
        showMode (meterNode.getMode());

        startTimerHz (MeterBallistics::refreshHz);
    }

    ~MeterEditor() override
    {
        stopTimer();
        meterNode.setSpectrumWanted (false);
        meterNode.removeMeasurer();
        meterNode.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Palette::background);
    }

    // Over the views, so that it costs no space when audio is flowing
    void paintOverChildren (juce::Graphics& g) override
    {
        if (hasAudio)
            return;

        g.addTransform (juce::AffineTransform::scale (scale));
        const auto badge = getContentBounds().toFloat().withSizeKeepingCentre (84.0f, 24.0f);

        g.setColour (Palette::background.withAlpha (0.88f));
        g.fillRoundedRectangle (badge, 12.0f);
        g.setColour (Palette::amber);
        g.setFont (fontOf (12.0f, true));
        g.drawText ("No audio", badge, juce::Justification::centred);
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { baseWidth, baseHeight }; }

    void resized() override
    {
        // A little smaller than it opens, everything's a little smaller. Below that, only the view
        // chosen and the clip light: the choice of view, and its options, are back as soon as
        // there's room for them
        const auto fit = juce::jmin ((float) getWidth() / (float) baseWidth, (float) getHeight() / (float) baseHeight);
        isCompact = fit < smallestScale;

        // Larger than it opens, everything grows with the window, text and buttons included, up to a
        // size that's easily read; past that, the views have more room instead
        scale = isCompact ? 1.0f : juce::jlimit (smallestScale, 2.5f, fit);
        content.setTransform (juce::AffineTransform::scale (scale));
        content.setBounds (0, 0, (int) ((float) getWidth() / scale), (int) ((float) getHeight() / scale));

        for (auto* button : { &levelsButton, &vuButton, &loudnessButton, &spectrumButton, &stereoButton })
            button->setVisible (! isCompact);

        updateOptionButtons();

        auto header = content.getLocalBounds().reduced (10, 0).withTrimmedTop (isCompact ? 8 : 10).removeFromTop (isCompact ? 20 : 24);

        const auto place = [] (juce::Rectangle<int>& row, juce::Component& component, int width)
        {
            component.setBounds (row.removeFromLeft (width));
            row.removeFromLeft (5);
        };

        clipButton.setBounds (header.removeFromRight (42));
        header.removeFromRight (5);

        place (header, levelsButton, 54);
        place (header, vuButton, 34);
        place (header, loudnessButton, 68);
        place (header, spectrumButton, 68);
        place (header, stereoButton, 52);

        const auto option = header.removeFromRight (78);
        vuReferenceButton.setBounds (option);
        styleButton.setBounds (option);

        auto footer = content.getLocalBounds().reduced (10, 0).withTrimmedBottom (8).removeFromBottom (20);
        place (footer, compareButton, 66);
        place (footer, matchButton, 84);
        place (footer, averageButton, 62);
        resetButton.setBounds (footer.removeFromRight (46));
        footer.removeFromRight (5);
        offsetLabel.setBounds (footer);

        for (auto* view : getViews())
            view->setBounds (getContentBounds());

        meterNode.setEditorSize ({ getWidth(), getHeight() });
    }

private:
    static constexpr int baseWidth = 450, baseHeight = 230;
    static constexpr float smallestScale = 0.86f;   // as large as it opened before it could compare, 390 x 200, or less

    juce::Rectangle<int> getContentBounds() const
    {
        return content.getLocalBounds().reduced (10, 0).withTrimmedTop (isCompact ? 32 : 42).withTrimmedBottom (isCompact ? 8 : 34);
    }

    std::array<juce::Component*, 6> getViews()
    {
        return { &levelsView, &vuView, &loudnessView, &spectrumView, &spectrogramView, &stereoView };
    }

    juce::Component content;    // everything, scaled to the window
    float scale = 1.0f;
    bool isCompact = false;

    // Clip: lit for a few seconds after the last over, then outlined until it's clicked. Of either input
    static constexpr double clipSeconds = 5.0;
    std::uint32_t lastOverCount = 0;
    int clipTicks = 0;

    std::uint32_t getOverCount() const    { return meterNode.getDsp (0).getOverCount() + meterNode.getDsp (1).getOverCount(); }

    void showClip()
    {
        bool hasOver = false;

        for (int k = 0; k < MeterNode::maxInputs; ++k)
            hasOver = hasOver || meterNode.getDsp (k).hasOver (0) || meterNode.getDsp (k).hasOver (1);

        clipButton.setToggleState (clipTicks > 0, juce::dontSendNotification);
        clipButton.setOutlined (hasOver);
    }

    // Each view's own options, only while the views can be chosen
    void updateOptionButtons()
    {
        const auto mode = meterNode.getMode();
        const bool comparing = meterNode.isComparing();
        const bool averages = mode == MeterNode::Mode::spectrum || mode == MeterNode::Mode::loudness;

        vuReferenceButton.setVisible (! isCompact && mode == MeterNode::Mode::vu);
        styleButton.setVisible (! isCompact && mode == MeterNode::Mode::spectrum);

        compareButton.setVisible (! isCompact);
        matchButton.setVisible (! isCompact && comparing && averages);
        averageButton.setVisible (! isCompact && comparing && averages);
        offsetLabel.setVisible (! isCompact && comparing);
        resetButton.setVisible (! isCompact && (comparing || mode == MeterNode::Mode::loudness));
    }

    PillButton& buttonFor (MeterNode::Mode mode)
    {
        switch (mode)
        {
            case MeterNode::Mode::vu:       return vuButton;
            case MeterNode::Mode::loudness: return loudnessButton;
            case MeterNode::Mode::spectrum: return spectrumButton;
            case MeterNode::Mode::stereo:   return stereoButton;
            case MeterNode::Mode::levels:   break;
        }

        return levelsButton;
    }

    /** A menu under a button, one item of it ticked. */
    void showMenu (PillButton& button, const juce::StringArray& names, int ticked, std::function<void (int)> onChoice)
    {
        juce::PopupMenu menu;

        for (int i = 0; i < names.size(); ++i)
            menu.addItem (names[i], true, i == ticked,
                          [safeThis = juce::Component::SafePointer<juce::Component> (this), onChoice, i]
                          {
                              // The editor may have gone while the menu was open, e.g. on a preset change
                              if (safeThis != nullptr)
                                  onChoice (i);
                          });

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button).withDeletionCheck (*this));
    }

    void showVuReferenceMenu()
    {
        juce::StringArray names;
        int ticked = -1;

        for (const auto reference : MeterNode::vuReferences)
        {
            if (reference == meterNode.getVuReferenceDb())
                ticked = names.size();
            names.add (juce::String (reference) + " dBFS");
        }

        showMenu (vuReferenceButton, names, ticked, [this] (int i)
        {
            meterNode.setVuReferenceDb (MeterNode::vuReferences[i]);
            followNodeSettings();
        });
    }

    // Comparing, or in mono, there are no left and right to choose
    void showStyleMenu()
    {
        const bool canSplit = meterNode.getMainBusNumInputChannels() > 1 && ! meterNode.isComparing();
        std::vector<MeterNode::SpectrumStyle> styles { MeterNode::SpectrumStyle::combined };

        if (canSplit)
            styles.push_back (MeterNode::SpectrumStyle::split);

        styles.push_back (MeterNode::SpectrumStyle::spectrogram);

        juce::StringArray names;
        int ticked = 0;

        for (const auto style : styles)
        {
            if (style == meterNode.getSpectrumStyle())
                ticked = names.size();
            names.add (nameOf (style));
        }

        showMenu (styleButton, names, ticked, [this, styles] (int i)
        {
            meterNode.setSpectrumStyle (styles[(size_t) i]);
            followNodeSettings();
        });
    }

    static juce::String nameOf (MeterNode::SpectrumStyle style)
    {
        switch (style)
        {
            case MeterNode::SpectrumStyle::split:       return "L/R";
            case MeterNode::SpectrumStyle::spectrogram: return "Spectrogram";
            case MeterNode::SpectrumStyle::combined:    break;
        }

        return "Curve";
    }

    static juce::String nameOfAverage (int seconds)
    {
        return seconds < 60 ? juce::String (seconds) + " s" : juce::String (seconds / 60) + " min";
    }

    void showAverageMenu()
    {
        juce::StringArray names;
        int ticked = -1;

        for (const auto seconds : MeterNode::averageSeconds)
        {
            if (seconds == meterNode.getAverageSeconds())
                ticked = names.size();
            names.add ("Average over " + nameOfAverage (seconds));
        }

        showMenu (averageButton, names, ticked, [this] (int i)
        {
            meterNode.setAverageSeconds (MeterNode::averageSeconds[i]);
            followNodeSettings();
        });
    }

    void showMode (MeterNode::Mode mode)
    {
        if (mode != meterNode.getMode())
        {
            if (mode == MeterNode::Mode::levels)    levelsView.reset();
            if (mode == MeterNode::Mode::vu)        vuView.reset();
            if (needsSamples (mode))                resetSampleViews();
        }

        meterNode.setMode (mode);
        showViews();
    }

    static bool needsSamples (MeterNode::Mode mode)    { return mode == MeterNode::Mode::spectrum || mode == MeterNode::Mode::stereo; }

    void resetSampleViews()
    {
        source.reset();
        spectrogramView.reset();
        stereoView.reset();
    }

    void showViews()
    {
        const auto mode = meterNode.getMode();
        const bool isSpectrogram = shownStyle == MeterNode::SpectrumStyle::spectrogram;

        levelsView.setVisible (mode == MeterNode::Mode::levels);
        vuView.setVisible (mode == MeterNode::Mode::vu);
        loudnessView.setVisible (mode == MeterNode::Mode::loudness);
        spectrumView.setVisible (mode == MeterNode::Mode::spectrum && ! isSpectrogram);
        spectrogramView.setVisible (mode == MeterNode::Mode::spectrum && isSpectrogram);
        stereoView.setVisible (mode == MeterNode::Mode::stereo);
        updateOptionButtons();

        meterNode.setSpectrumWanted (needsSamples (mode) && ! hidden);
    }

    void showComparing()
    {
        shownComparing = meterNode.isComparing();
        compareButton.setToggleState (shownComparing, juce::dontSendNotification);
        compareButton.setTooltip (shownComparing ? "Remove the second input, B, and its connections"
                                                 : "Add a second input, B, to compare with the first");
        levelsView.reset();
        vuView.reset();
        loudnessView.clearHistory();
        resetSampleViews();
        updateOptionButtons();
    }

    Readings takeReadings()
    {
        Readings r;
        r.hasAudio = hasAudio;
        r.numChannels = juce::jlimit (1, MeterDsp::maxChannels, meterNode.getMainBusNumInputChannels());
        r.numInputs = meterNode.isComparing() ? 2 : 1;
        r.vuReferenceDb = (float) meterNode.getVuReferenceDb();

        const auto toReading = [] (float value) { return value <= MeterDsp::noLoudness ? noReading : value; };

        if (r.numInputs > 1)
            r.offsetDb = toReading (meterNode.getLoudnessOffset());

        if (r.offsetDb > noReading && meterNode.getMatchLevels())
            r.matchDb = -r.offsetDb;

        for (int k = 0; k < r.numInputs; ++k)
        {
            auto& dsp = meterNode.getDsp (k);
            auto& in = r.inputs[(size_t) k];

            for (int ch = 0; ch < r.numChannels; ++ch)
            {
                const auto i = (size_t) ch;
                in.peakDb[i] = toDb (dsp.consumeTruePeak (ch));

                if (hasAudio)
                {
                    in.rmsDb[i] = toDb (dsp.getRms (ch));
                    in.vuDb[i] = toDb (dsp.getVu (ch));
                    in.crestDb[i] = toReading (dsp.getCrestDb (ch));
                }
            }

            in.overallCrestDb = toReading (dsp.getOverallCrestDb());
            in.correlation = dsp.getCorrelation();

            // Which side's louder, down to where there's nothing worth saying
            if (r.numChannels > 1 && juce::jmax (in.rmsDb[0], in.rmsDb[1]) > -80.0f)
                in.balanceDb = juce::jmax (-80.0f, in.rmsDb[1]) - juce::jmax (-80.0f, in.rmsDb[0]);

            in.momentary = toReading (dsp.getMomentaryLufs());
            in.shortTerm = toReading (dsp.getShortTermLufs());
            in.integrated = toReading (dsp.getIntegratedLufs());
            in.range = toReading (dsp.getLoudnessRange());
            in.maxTruePeakDb = toDb (dsp.getMaxTruePeak());

            if (in.integrated > noReading && in.maxTruePeakDb > noReading)
                in.peakToLoudness = in.maxTruePeakDb - in.integrated;
        }

        return r;
    }

    void updateHasAudio()
    {
        const auto blocks = meterNode.getDsp().getBlocksProcessed();

        framesWithoutAudio = blocks != lastBlocksProcessed ? 0 : framesWithoutAudio + 1;
        lastBlocksProcessed = blocks;

        const auto nowHasAudio = framesWithoutAudio < MeterBallistics::ticksFor (0.5);

        if (hasAudio != nowHasAudio)
        {
            hasAudio = nowHasAudio;
            repaint();
        }
    }

    // A scene switch sets the node's settings in place, with its window open: shown as it has them.
    // Configure Audio I/O can add and remove B too
    void followNodeSettings()
    {
        if (const auto style = meterNode.getSpectrumStyle(); style != shownStyle)
        {
            shownStyle = style;
            styleButton.setButtonText (nameOf (style));
            spectrumView.setSplit (style == MeterNode::SpectrumStyle::split);
            spectrogramView.reset();
            showViews();
        }

        if (const auto mode = meterNode.getMode(); ! buttonFor (mode).getToggleState())
        {
            buttonFor (mode).setToggleState (true, juce::dontSendNotification);
            showMode (mode);
        }

        if (meterNode.isComparing() != shownComparing)
            showComparing();

        matchButton.setToggleState (meterNode.getMatchLevels(), juce::dontSendNotification);
        averageButton.setButtonText ("Avg " + nameOfAverage (meterNode.getAverageSeconds()));
        vuReferenceButton.setButtonText ("0 VU = " + juce::String (meterNode.getVuReferenceDb()));
    }

    // How much louder B is, 4 times a second, so that it can be read
    void showOffset (const Readings& r)
    {
        offsetReadout.update (r.offsetDb);
        juce::String text;

        if (r.numInputs > 1 && hasAudio)
        {
            const auto db = offsetReadout.get();

            if (db <= noReading)
                text = "Play sound into A and B";
            else if (std::abs (db) < 0.05f)
                text = "Equally loud";
            else
                text = "B is " + juce::String (std::abs (db), 1) + " dB " + (db > 0.0f ? "louder" : "quieter");
        }

        offsetLabel.setText (text, juce::dontSendNotification);
    }

    void timerCallback() override
    {
        followNodeSettings();
        updateHasAudio();

        const auto mode = meterNode.getMode();

        // While the window can't be seen, the samples aren't analysed. The rest is measured on,
        // so loudness, integrated from when the window opened, misses nothing
        if (const bool seen = MeterView::canBeSeen (*this); seen == hidden)
        {
            hidden = ! seen;
            meterNode.setSpectrumWanted (needsSamples (mode) && ! hidden);
        }

        const auto readings = takeReadings();

        if (needsSamples (mode) && ! hidden)
            source.update (hasAudio);

        switch (mode)
        {
            case MeterNode::Mode::levels:   levelsView.update (readings); break;
            case MeterNode::Mode::vu:       vuView.update (readings); break;
            case MeterNode::Mode::loudness: loudnessView.update (readings); break;
            case MeterNode::Mode::stereo:   if (! hidden) stereoView.update (readings); break;
            case MeterNode::Mode::spectrum:
                if (! hidden && shownStyle == MeterNode::SpectrumStyle::spectrogram)
                    spectrogramView.update (readings);
                else if (! hidden)
                    spectrumView.update (readings);
                break;
        }

        showOffset (readings);

        if (const auto count = getOverCount(); std::exchange (lastOverCount, count) != count)
            clipTicks = MeterBallistics::ticksFor (clipSeconds);
        else if (clipTicks > 0)
            --clipTicks;

        showClip();
    }

    MeterNode& meterNode;
    bool hidden = false;    // its window can't be seen, so the samples aren't analysed

    PillButton levelsButton { "Levels" }, vuButton { "VU" }, loudnessButton { "Loudness" }, spectrumButton { "Spectrum" }, stereoButton { "Stereo" };
    PillButton vuReferenceButton { "0 VU" }, styleButton { "Curve" }, clipButton { "Clip", Palette::red };
    PillButton compareButton { "Compare" }, matchButton { "Match Levels" }, averageButton { "Avg" }, resetButton { "Reset" };
    juce::Label offsetLabel;
    LevelReadout offsetReadout;

    SpectrumSource source { meterNode };
    LevelsView levelsView;
    VuDialsView vuView;
    LoudnessView loudnessView;
    SpectrumView spectrumView { source };
    SpectrogramView spectrogramView { source };
    StereoView stereoView { source };

    MeterNode::SpectrumStyle shownStyle = MeterNode::SpectrumStyle::combined;
    bool shownComparing = false;

    bool hasAudio = false;
    int framesWithoutAudio = MeterBallistics::refreshHz;
    std::uint32_t lastBlocksProcessed = 0;
};
}

juce::AudioProcessorEditor* MeterNode::createEditor()
{
    return new MeterEditor (*this);
}
