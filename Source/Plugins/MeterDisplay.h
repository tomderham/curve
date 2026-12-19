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
#include "DrawnState.h"
#include "MeterBallistics.h"

//==============================================================================
/** Part of a meter: a component that repaints only when what it shows has visibly changed. */
class MeterView : public juce::Component
{
public:
    /** Whether the component can be seen: showing, and not in a window that's covered, minimized,
        on another Space or on a display that's asleep. */
    static bool canBeSeen (const juce::Component& component)
    {
        const auto* peer = component.getPeer();
        return peer != nullptr && component.isShowing() && ! peer->isOccluded();
    }

protected:
    /** Adds everything paint() draws that changes by itself: bars in pixels, with addPixels(). */
    virtual void addDrawn (DrawnState&) const = 0;

    /** A length or position in pixels. Moves of less than half a pixel don't show. */
    static void addPixels (DrawnState& state, float pixels)    { state.add (pixels, 0.5); }

    /** Each refresh, once the values are up to date. */
    void repaintIfChanged()
    {
        addDrawn (drawn);

        if (drawn.changed())
            repaint();
    }

private:
    DrawnState drawn;
};

//==============================================================================
/**
    A meter: the one timer, rate and rules that Curve's meters share. A meter says how to read its
    values (readMeter()), which of them it draws (addDrawn()), and draws them (paint()), moving
    them with MeterBallistics or LevelBars.

    While it can't be seen it does nothing, and seenChanged() can stop what's measured for it.
*/
class MeterDisplay : public MeterView,
                     private juce::Timer
{
public:
    MeterDisplay()    { startTimerHz (MeterBallistics::refreshHz); }

protected:
    /** Each refresh while it can be seen: reads the values, and moves what's shown. */
    virtual void readMeter() = 0;

    /** Each refresh, seen or not, before anything else: what must go on regardless. */
    virtual void followSettings() {}

    /** It can be seen from now on, or can't. Whatever built up unseen should be thrown away. */
    virtual void seenChanged (bool /*canNowBeSeen*/) {}

    bool isSeen() const noexcept    { return seen; }

private:
    void timerCallback() final
    {
        followSettings();

        if (const bool now = canBeSeen (*this); now != seen)
        {
            seen = now;
            seenChanged (now);
        }

        if (! seen)
            return;

        readMeter();
        repaintIfChanged();
    }

    bool seen = false;
};
