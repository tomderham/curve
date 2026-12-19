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
#include "DrawnState.h"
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

    /** Each frame, at timerHz. */
    void update (float db, int timerHz) noexcept
    {
        latest = db;
        periodPeak = juce::jmax (periodPeak, db);

        // The first reading after a reset shows at once, rather than a blank until the refresh
        if (shown <= noReading && db > noReading)
            shown = db;

        if (++frames < juce::jmax (1, timerHz / refreshesPerSecond))
            return;

        frames = 0;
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
        periodIndex = frames = 0;
        latest = periodPeak = shown = noReading;
    }

    float get() const noexcept { return shown; }

private:
    static constexpr int refreshesPerSecond = 4;
    Kind kind = Kind::current;
    std::array<float, 6> periodPeaks {};   // 1.5 s of refreshes
    int periodIndex = 0, frames = 0;
    float latest = noReading, periodPeak = noReading, shown = noReading;
};

//==============================================================================
/**
    Horizontal level bars as the Meter draws them, from -60 to 0 dBFS: RMS solid, true peak
    faint, and a line at the held true peak. It keeps the ballistics: the owner calls update()
    with each frame's readings, at timerHz, and draws a bar per channel. It also keeps readouts
    of the RMS and the true peak for numbers beside the bars (see LevelReadout).
*/
class LevelBars
{
public:
    static constexpr float noReading = -100.0f, minDb = -60.0f, maxDb = 0.0f;

    /** Readings in dB (noReading for none). Without audio, the bars fall away. */
    void update (const std::array<float, MeterDsp::maxChannels>& newRmsDb,
                 const std::array<float, MeterDsp::maxChannels>& newPeakDb,
                 bool hasAudio, int timerHz) noexcept
    {
        const auto fallPerFrame = 26.0f / (float) timerHz;

        for (size_t ch = 0; ch < MeterDsp::maxChannels; ++ch)
        {
            rmsDb[ch] = hasAudio ? newRmsDb[ch] : juce::jmax (noReading, rmsDb[ch] - 3.0f * fallPerFrame);
            peakDb[ch] = newPeakDb[ch] >= peakDb[ch] ? newPeakDb[ch] : juce::jmax (noReading, peakDb[ch] - fallPerFrame);

            if (newPeakDb[ch] >= holdDb[ch])
            {
                holdDb[ch] = newPeakDb[ch];
                holdFrames[ch] = 2 * timerHz;
            }
            else if (holdFrames[ch] > 0)
            {
                --holdFrames[ch];
            }
            else
            {
                holdDb[ch] = juce::jmax (noReading, holdDb[ch] - fallPerFrame);
            }

            rmsReadouts[ch].update (rmsDb[ch], timerHz);
            peakReadouts[ch].update (hasAudio ? newPeakDb[ch] : noReading, timerHz);
        }
    }

    void reset() noexcept
    {
        rmsDb.fill (noReading);
        peakDb.fill (noReading);
        holdDb.fill (noReading);
        holdFrames.fill (0);
        for (auto& r : rmsReadouts)  r.reset();
        for (auto& r : peakReadouts) r.reset();
    }

    float getRmsDb (size_t ch) const noexcept   { return rmsDb[ch]; }
    float getHoldDb (size_t ch) const noexcept  { return holdDb[ch]; }

    /** What drawBar() and the readouts show for the first numChannels channels, for DrawnState. */
    void addTo (DrawnState& state, int numChannels) const
    {
        for (size_t ch = 0; ch < (size_t) juce::jlimit (0, MeterDsp::maxChannels, numChannels); ++ch)
        {
            for (const auto db : { rmsDb[ch], peakDb[ch], holdDb[ch] })
                state.add (juce::jmax (minDb - 1.0f, db), 0.05f);   // below the scale, all the same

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

        fillTo (peakDb[ch], 0.32f);
        fillTo (rmsDb[ch], 1.0f);

        if (holdDb[ch] > minDb)
        {
            g.setColour (Curve::Colours::text.withAlpha (0.9f));
            g.fillRect (bar.withX (bar.getX() + proportionOf (holdDb[ch]) * bar.getWidth() - 1.0f).withWidth (2.0f));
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
            g.drawText (juce::String (db), juce::Rectangle<float> (x - 15.0f, area.getY(), 30.0f, area.getHeight()), juce::Justification::centred);
        }
    }

private:
    std::array<float, MeterDsp::maxChannels> rmsDb { noReading, noReading }, peakDb { noReading, noReading }, holdDb { noReading, noReading };
    std::array<int, MeterDsp::maxChannels> holdFrames { 0, 0 };
    std::array<LevelReadout, MeterDsp::maxChannels> rmsReadouts {}, peakReadouts { LevelReadout (LevelReadout::Kind::peak), LevelReadout (LevelReadout::Kind::peak) };
};
