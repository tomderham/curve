/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

/** Tells when the audio keeps dropping out because the plug-ins take too long, and which takes the
    most, from the interface's own count of dropouts and the graphs' loads, read a few times a second.

    One dropout isn't worth a warning, nor are any while there's little to process: something else
    caused those, and no plug-in should be blamed for them.
*/
class OverloadWatch
{
public:
    struct Reading
    {
        int dropouts = -1;              // the interface's count so far, or -1 if it has none
        float load = 0.0f;              // what the slowest chain takes at its peaks, 1 being all the time there is
        std::uint64_t heaviest = 0;     // whatever tells the plug-in that takes the most from the others
        float heaviestLoad = 0.0f;
    };

    static constexpr int fewest = 3;
    static constexpr float highLoad = 0.75f;
    static constexpr std::uint32_t withinMs = 10000, loadCountsForMs = 2000, longestGapMs = 3000;

    void update (std::uint32_t nowMs, const Reading& r) noexcept
    {
        // The first reading, or the first in a while, or another interface's count: only where to count from
        const bool follows = started && nowMs - lastMs <= longestGapMs && r.dropouts >= lastDropouts && lastDropouts >= 0;
        const int fresh = follows ? r.dropouts - lastDropouts : 0;
        started = true;
        lastMs = nowMs;
        lastDropouts = r.dropouts;

        if (r.load >= highLoad)
        {
            wasHigh = true;
            highAtMs = nowMs;
        }
        else if (nowMs - highAtMs > loadCountsForMs)
        {
            wasHigh = false;
        }

        // The latest few, each with when it was
        if (wasHigh)
            for (int i = 0; i < std::min (fresh, fewest); ++i)
            {
                std::rotate (times.begin(), times.begin() + 1, times.end());
                times.back() = nowMs;
                known = std::min (known + 1, fewest);
            }

        const bool latestIsRecent = known > 0 && nowMs - times.back() <= withinMs;

        if (warning)
        {
            if (! latestIsRecent)
                reset();
        }
        else if (known == fewest && nowMs - times.front() <= withinMs)
        {
            // Kept as it was then, or the message would change all the time
            warning = true;
            heaviest = r.heaviest;
            heaviestLoad = r.heaviestLoad;
        }
    }

    /** Something's been done about it: starts over. */
    void reset() noexcept
    {
        warning = wasHigh = false;
        known = 0;
        heaviest = 0;
        heaviestLoad = 0.0f;
    }

    bool isWarning() const noexcept                 { return warning; }
    std::uint64_t getHeaviest() const noexcept      { return heaviest; }
    float getHeaviestLoad() const noexcept          { return heaviestLoad; }

private:
    std::array<std::uint32_t, fewest> times {};
    int known = 0, lastDropouts = -1;
    std::uint32_t lastMs = 0, highAtMs = 0;
    std::uint64_t heaviest = 0;
    float heaviestLoad = 0.0f;
    bool started = false, wasHigh = false, warning = false;
};
