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

#include <cmath>
#include <limits>
#include <utility>
#include <vector>

//==============================================================================
/**
    Whether what a display draws has changed since it last drew, so it repaints only then: a meter
    with nothing to show, or one whose bars have fallen away, doesn't redraw 30 times a second.
    Each frame, add() each value it draws, then ask changed(). Values are rounded to a step finer
    than anything that shows, so ballistics easing towards a value forever stop repainting.
*/
class DrawnState
{
public:
    void add (double value, double step) noexcept
    {
        now.push_back (std::isfinite (value) ? (long long) std::llround (value / step)
                                             : std::numeric_limits<long long>::min());
    }

    void add (bool value) noexcept    { now.push_back (value ? 1 : 0); }
    void add (int value) noexcept     { now.push_back (value); }
    void add (long long value) noexcept { now.push_back (value); }   // e.g. a string's hash

    /** Whether this frame's values differ from the last frame's; starts the next frame. */
    bool changed()
    {
        const bool differs = now != last;
        std::swap (now, last);
        now.clear();
        return differs;
    }

private:
    std::vector<long long> now, last;
};
