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
#include "MeterDsp.h"
#include "MeterDisplay.h"
#include "../UI/CurveColours.h"

//==============================================================================
/**
    A number for a level display, steady enough to read. Bars and needles move every frame, but
    a number that does reads as a blur, so it's refreshed 4 times a second. A peak readout shows
    the highest reading of the last 1.5 s, so after a peak it drops straight back to the current
    level rather than counting down through every value on the way.
*/
class LevelReadout
{
public:
    static constexpr float noReading = -100.0f;
    enum class Kind { current, peak };

    LevelReadout() noexcept { reset(); }
    explicit LevelReadout (Kind newKind) noexcept : kind (newKind) { reset(); }

    /** Each refresh (see MeterBallistics). */
    void update (float db) noexcept
    {
        latest = db;
        periodPeak = juce::jmax (periodPeak, db);

        // The first reading after a reset shows at once, rather than a blank until the refresh
        if (shown <= noReading && db > noReading)
            shown = db;

        if (! refresh.tick())
            return;

        if (kind == Kind::peak)
        {
            periodPeaks[(size_t) periodIndex] = periodPeak;
            periodIndex = (periodIndex + 1) % (int) periodPeaks.size();
            shown = *std::max_element (periodPeaks.begin(), periodPeaks.end());
        }
        else
        {
            shown = latest;
        }
        periodPeak = noReading;
    }

    void reset() noexcept
    {
        periodPeaks.fill (noReading);
        periodIndex = 0;
        refresh.reset();
        latest = periodPeak = shown = noReading;
    }

    float get() const noexcept { return shown; }

private:
    MeterBallistics::Divider refresh { 4 };
    Kind kind = Kind::current;
    std::array<float, 6> periodPeaks {};   // 1.5 s of refreshes
    int periodIndex = 0;
    float latest = noReading, periodPeak = noReading, shown = noReading;
};

//==============================================================================
/**
    Horizontal level bars as the Meter draws them, from -60 to 0 dBFS: RMS solid, true peak
    faint, and a line at the held true peak. It keeps the ballistics: the owner calls update()
    with each refresh's readings, and draws a bar per channel. It also keeps readouts
    of the RMS and the true peak for numbers beside the bars (see LevelReadout).
*/
class LevelBars
{
public:
    static constexpr float noReading = -100.0f, minDb = -60.0f, maxDb = 0.0f;

    /** Readings in dB (noReading for none). Without audio, the bars fall away. */
    void update (const std::array<float, MeterDsp::maxChannels>& newRmsDb,
                 const std::array<float, MeterDsp::maxChannels>& newPeakDb,
                 bool hasAudio) noexcept
    {
        for (size_t ch = 0; ch < MeterDsp::maxChannels; ++ch)
        {
            rmsDb[ch] = hasAudio ? newRmsDb[ch] : juce::jmax (noReading, rmsDb[ch] - 3.0f * fallPerSecond / (float) MeterBallistics::refreshHz);
            peaks[ch].update (newPeakDb[ch]);
            holds[ch].update (newPeakDb[ch]);
            rmsReadouts[ch].update (rmsDb[ch]);
            peakReadouts[ch].update (hasAudio ? newPeakDb[ch] : noReading);
        }
    }

    void reset() noexcept
    {
        rmsDb.fill (noReading);
        for (auto& p : peaks)        p.reset();
        for (auto& h : holds)        h.reset();
        for (auto& r : rmsReadouts)  r.reset();
        for (auto& r : peakReadouts) r.reset();
    }

    float getRmsDb (size_t ch) const noexcept   { return rmsDb[ch]; }
    float getHoldDb (size_t ch) const noexcept  { return holds[ch].get(); }

    /** What drawBar() and the readouts show for the first numChannels channels, with bars of at
        most this width, for MeterView::addDrawn(). */
    void addTo (DrawnState& state, int numChannels, int barWidth) const
    {
        for (size_t ch = 0; ch < (size_t) juce::jlimit (0, MeterDsp::maxChannels, numChannels); ++ch)
        {
            for (const auto db : { rmsDb[ch], peaks[ch].get(), holds[ch].get() })
                state.add ((double) proportionOf (db) * barWidth, 0.5);   // half a pixel

            state.add (rmsReadouts[ch].get(), 0.05f);
            state.add (peakReadouts[ch].get(), 0.05f);
        }
    }

    /** For numbers: the RMS, and the highest true peak of the last 1.5 s, refreshed 4 times a second. */
    float getRmsReadoutDb (size_t ch) const noexcept   { return rmsReadouts[ch].get(); }
    float getPeakReadoutDb (size_t ch) const noexcept  { return peakReadouts[ch].get(); }

    static float proportionOf (float db) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db - minDb) / (maxDb - minDb));
    }

    void drawBar (juce::Graphics& g, size_t ch, juce::Rectangle<float> bar, float radius = 4.0f) const
    {
        juce::ColourGradient gradient (Curve::Colours::accent, bar.getTopLeft(), Curve::Colours::danger, bar.getTopRight(), false);
        gradient.addColour (proportionOf (-30.0f), juce::Colour (0xff2dd4bf));
        gradient.addColour (proportionOf (-14.0f), Curve::Colours::success);
        gradient.addColour (proportionOf (-6.0f), Curve::Colours::warning);
        gradient.addColour (proportionOf (-1.0f), Curve::Colours::danger);

        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (bar, radius);

        g.setGradientFill (gradient);
        g.setOpacity (0.09f);
        g.fillRoundedRectangle (bar, radius);

        const auto fillTo = [&] (float db, float opacity)
        {
            const auto width = proportionOf (db) * bar.getWidth();

            if (width < 0.5f)
                return;

            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (bar.withWidth (width).getSmallestIntegerContainer());
            g.setGradientFill (gradient);
            g.setOpacity (opacity);
            g.fillRoundedRectangle (bar, radius);
        };

        fillTo (peaks[ch].get(), 0.32f);
        fillTo (rmsDb[ch], 1.0f);

        if (getHoldDb (ch) > minDb)
        {
            g.setColour (Curve::Colours::text.withAlpha (0.9f));
            g.fillRect (bar.withX (bar.getX() + proportionOf (getHoldDb (ch)) * bar.getWidth() - 1.0f).withWidth (2.0f));
        }
    }

    static void drawScale (juce::Graphics& g, juce::Rectangle<float> area,
                           std::initializer_list<int> marks = { -60, -48, -36, -24, -18, -12, -6, 0 })
    {
        g.setFont (juce::FontOptions (10.0f));
        g.setColour (Curve::Colours::dimText);

        for (const auto db : marks)
        {
            const auto x = area.getX() + proportionOf ((float) db) * area.getWidth();
            // The first within the component's edge, not half cut off by it
            const auto label = juce::Rectangle<float> (x - 15.0f, area.getY(), 30.0f, area.getHeight());
            g.drawText (juce::String (db), label.withX (juce::jmax (0.0f, label.getX())),
                        label.getX() < 0.0f ? juce::Justification::centredLeft : juce::Justification::centred);
        }
    }

private:
    using Falling = MeterBallistics::FallingLevel;
    static constexpr float fallPerSecond = 26.0f;
    std::array<float, MeterDsp::maxChannels> rmsDb { noReading, noReading };
    std::array<Falling, MeterDsp::maxChannels> peaks { Falling (noReading, fallPerSecond), Falling (noReading, fallPerSecond) },
                                               holds { Falling (noReading, fallPerSecond, 2.0), Falling (noReading, fallPerSecond, 2.0) };
    std::array<LevelReadout, MeterDsp::maxChannels> rmsReadouts {}, peakReadouts { LevelReadout (LevelReadout::Kind::peak), LevelReadout (LevelReadout::Kind::peak) };
};
