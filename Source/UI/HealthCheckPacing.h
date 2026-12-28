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

#include <cstdint>

//==============================================================================
/**
    When the interface and the loopback tap get a full check, which asks macOS about them and so
    holds up the message thread for some milliseconds.

    macOS says when devices come and go or change, which asks for one. Between those, every look
    (see AudioResilienceManager) only reads what Curve knows already, and makes the check when
    something looks wrong. In case macOS doesn't say, there's one now and then anyway, and one at
    every look for a while after Curve opens, the Mac wakes or a device changes, as some interfaces
    take their time to come back.

    Times are juce::Time::getMillisecondCounter()'s. Plain C++ so it can be tested without JUCE
    (tests/health-check-pacing).
*/
class HealthCheckPacing
{
public:
    static constexpr std::uint32_t longestWithoutMs = 30000, unsettledMs = 30000;

    /** Something may have changed: checks at the next look. */
    void request() noexcept                                { requested = true; }

    /** Devices may still be coming back: checks at every look for a while. */
    void unsettle (std::uint32_t nowMs) noexcept           { requested = unsettled = true; unsettledSinceMs = nowMs; }

    /** Whether this look should make a full check. */
    bool isDue (std::uint32_t nowMs, bool looksWrong) noexcept
    {
        if (unsettled && nowMs - unsettledSinceMs >= unsettledMs)
            unsettled = false;

        return looksWrong || requested || unsettled || nowMs - lastMs >= longestWithoutMs;
    }

    /** A full check has been made, not put off. */
    void checked (std::uint32_t nowMs) noexcept            { requested = false; lastMs = nowMs; }

private:
    bool requested = true, unsettled = false;
    std::uint32_t lastMs = 0, unsettledSinceMs = 0;
};
