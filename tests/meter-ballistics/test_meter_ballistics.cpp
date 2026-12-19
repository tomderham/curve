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
#include "../../Source/Plugins/MeterBallistics.h"

#include <cstdio>

using namespace MeterBallistics;

static int failures = 0;

static void check (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-58s %9.3f (expected %.3f to %.3f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

int main()
{
    // Falls are per second, whatever the refresh rate
    FallingLevel level (-60.0f, 45.0f);
    check ("A peak shows at once", level.update (-6.0f), -6.0, -6.0);
    for (int i = 0; i < refreshHz; ++i)
        level.update (-100.0f);
    check ("A second later it has fallen 45 dB", level.get(), -51.1, -50.9);
    for (int i = 0; i < refreshHz; ++i)
        level.update (-100.0f);
    check ("It stops at its floor", level.get(), -60.0, -60.0);

    level.update (-10.0f);
    check ("It falls no further than the level now", level.update (-11.0f), -11.0, -11.0);

    // Held, then falls
    FallingLevel held (-60.0f, 30.0f, 2.0);
    held.update (0.0f);
    for (int i = 0; i < 2 * refreshHz; ++i)
        held.update (-60.0f);
    check ("Held for 2 s", held.get(), 0.0, 0.0);
    check ("then it falls", held.update (-60.0f), -30.0 / refreshHz - 0.01, -30.0 / refreshHz + 0.01);
    held.update (0.0f);
    held.update (-60.0f);
    check ("A new peak is held again", held.get(), 0.0, 0.0);
    held.reset();
    check ("Reset, it's at its floor", held.update (-60.0f), -60.0, -60.0);

    // Rates that don't divide the refresh rate
    for (const int times : { 4, 10, refreshHz })
    {
        Divider d (times);
        int count = 0;
        for (int i = 0; i < 60 * refreshHz; ++i)
            count += d.tick() ? 1 : 0;
        check ("Divider: times in a minute, for each a second", count / 60.0, times, times);
    }

    // Easing covers 63% in its time constant
    float value = 0.0f;
    for (int i = 0; i < ticksFor (1.0); ++i)
        value += easing (1.0) * (1.0f - value);
    check ("Eased over its time constant", value, 0.631, 0.633);

    std::printf (failures > 0 ? "%d meter ballistics checks failed\n" : "All meter ballistics tests passed\n", failures);
    return failures > 0 ? 1 : 0;
}
