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

#include <algorithm>
#include <cmath>

//==============================================================================
/**
    How Curve's meters move, the same at any refresh rate: the rate they all share, and falls,
    holds and easing given in dB a second and seconds rather than per tick. No JUCE dependency, so
    tests/meter-ballistics can check it.

    They refresh 15 times a second. While sound plays a meter redraws at nearly every refresh, and
    macOS's work to update its window costs far more than drawing it, so no faster than it needs to
    look smooth. Peaks between refreshes aren't missed: what a meter reads is the highest since it
    last read.
*/
namespace MeterBallistics
{
    constexpr int refreshHz = 15;

    /** How many refreshes a time lasts. */
    constexpr int ticksFor (double seconds) noexcept
    {
        return (int) (seconds * refreshHz + 0.5);
    }

    /** How much of the way to its target a value eased with this time constant goes in a refresh. */
    inline float easing (double seconds) noexcept
    {
        return (float) (1.0 - std::exp (-1.0 / (seconds * refreshHz)));
    }

    /** True at so many of the refreshes a second, evenly spread, whether or not they divide. */
    class Divider
    {
    public:
        explicit constexpr Divider (int timesPerSecond) noexcept : times (timesPerSecond) {}

        bool tick() noexcept
        {
            count += times;

            if (count < refreshHz)
                return false;

            count -= refreshHz;
            return true;
        }

        void reset() noexcept { count = 0; }

    private:
        int times, count = 0;
    };

    /** A level that rises at once, holds there if asked to, then falls at a steady rate. */
    class FallingLevel
    {
    public:
        FallingLevel() noexcept : FallingLevel (0.0f, 0.0f) {}      // to be assigned

        FallingLevel (float floorToFallTo, float fallPerSecond, double holdSeconds = 0.0) noexcept
            : floor (floorToFallTo), fallPerTick (fallPerSecond / (float) refreshHz), holdTicks (ticksFor (holdSeconds)), level (floorToFallTo) {}

        /** Each refresh; returns the level to show. */
        float update (float newLevel) noexcept
        {
            if (newLevel >= level)
            {
                level = newLevel;
                held = holdTicks;
            }
            else if (held > 0)
            {
                --held;
            }
            else
            {
                level = std::max ({ floor, newLevel, level - fallPerTick });
            }

            return level;
        }

        float get() const noexcept      { return level; }
        void reset() noexcept           { level = floor; held = 0; }

    private:
        float floor, fallPerTick;
        int holdTicks, held = 0;
        float level;
    };
}
