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
#include <atomic>
#include <cstdint>

//==============================================================================
/**
    Tells when the interface is open but macOS has stopped asking Curve for audio, so that it can be
    restarted.

    With the plug-ins close to taking all the time there is, macOS can get into skipping every block
    as an overload, for as long as it's left alone. It then counts a dropout for each block, but
    never calls Curve, which so can't catch up. Without dropouts it's given longer, as some
    interfaces take seconds to start.

    A callback that has begun and not ended is a plug-in that hangs, which restarting wouldn't help,
    and waiting for it would stop the message thread too.

    Plain C++ so it can be tested without JUCE (tests/audio-stall-watch).
*/
class AudioStallWatch
{
public:
    // The audio thread's: at the start and end of each callback
    inline static std::atomic<std::uint32_t> begun { 0 }, ended { 0 };

    // When the interface was last restarted, in juce::Time::getMillisecondCounter()'s, or 0: said
    // in the status bar for a while
    inline static std::atomic<std::uint32_t> lastRestartedMs { 0 };

    struct Reading
    {
        bool shouldRun = false;         // the interface is open, and nothing is about to change that
        std::uint32_t begun = 0, ended = 0;
        int dropouts = -1;              // the interface's count so far, or -1 if it has none
    };

    static constexpr std::uint32_t readEveryMs = 1000, longestGapMs = 3000;
    static constexpr std::uint32_t firstWaitMs = 1800, firstQuietWaitMs = 9800, calmMs = 60000;
    static constexpr int fewestDropouts = 20, mostTries = 5;

    /** Call each readEveryMs. Returns true if the interface should be restarted now. */
    bool update (std::uint32_t nowMs, const Reading& r) noexcept
    {
        // Not the first reading in a while, as when the message thread was busy
        const bool follows = started && nowMs - lastMs <= longestGapMs;
        const bool moved = r.begun != lastBegun;
        started = true;
        lastMs = nowMs;
        lastBegun = r.begun;

        // Running for a while since, so the next stall is a new one
        if (moved && tries > 0 && nowMs - restartedMs >= calmMs)
            tries = 0;

        if (! follows || moved || ! r.shouldRun || r.begun != r.ended || r.dropouts < dropoutsBefore)
        {
            sinceMs = nowMs;
            dropoutsBefore = r.dropouts;
            return false;
        }

        const bool isSkipped = r.dropouts - dropoutsBefore >= fewestDropouts;
        const auto wait = (isSkipped ? firstWaitMs : firstQuietWaitMs) << tries;

        if (tries >= mostTries || nowMs - sinceMs < wait)
            return false;

        ++tries;
        restartedMs = sinceMs = nowMs;
        dropoutsBefore = r.dropouts;
        return true;
    }

private:
    bool started = false;
    std::uint32_t lastMs = 0, lastBegun = 0, sinceMs = 0, restartedMs = 0;
    int dropoutsBefore = -1, tries = 0;
};
