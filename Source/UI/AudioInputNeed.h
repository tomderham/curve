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

#include <atomic>
#include <cstdint>

/**
    Whether Curve opens the audio input chosen in Audio Settings: only while something is connected
    to an Audio Input node. macOS won't switch AirPods to another device while one process has both
    an input and an output running, and shows the microphone as in use.

    Opening or closing the input restarts the interface, a short gap in the sound, so it's closed
    only once it's been unused for a while, and not while a gap would do harm.
*/
class AudioInputNeed
{
public:
    /** How long the input stays open unused, so rewiring doesn't restart the interface each time. */
    static constexpr std::uint32_t closeDelayMs = 5000;

    struct State
    {
        bool isUsed = false;      // something is connected to an Audio Input node
        bool isAvailable = true;  // the input chosen can be opened
        bool isRecording = false; // a restart would end the recording: neither opened nor closed
        bool isPlaying = false;   // a loop or the transport: not closed under it
    };

    explicit AudioInputNeed (bool startOpen) : open (startOpen) {}

    bool isOpen() const noexcept  { return open; }

    /** For an input opened for another reason: from now on it's closed as any that's unused is. */
    void keepOpen() noexcept
    {
        open = true;
        isWaiting = false;
    }

    /** Call as connections change, and now and then. Returns true if isOpen() changed. With atOnce,
        an unused input is closed without waiting, as when a preset has just loaded. */
    bool update (const State& state, std::uint32_t nowMs, bool atOnce)
    {
        if (state.isUsed)
        {
            isWaiting = false;

            if (open || state.isRecording || ! state.isAvailable)
                return false;

            open = true;
            return true;
        }

        if (! open)
            return false;

        if (state.isRecording || state.isPlaying)
        {
            isWaiting = false; // the wait starts once it's over
            return false;
        }

        if (! atOnce)
        {
            if (! isWaiting)
            {
                isWaiting = true;
                unusedSinceMs = nowMs;
            }

            if (nowMs - unusedSinceMs < closeDelayMs)
                return false;
        }

        isWaiting = false;
        open = false;
        return true;
    }

    /** The Audio Input node's channels while the input is closed as it isn't used, so there's
        something to connect; 0 while it's open, or none is chosen. Set before the interface opens. */
    static inline std::atomic<int> channelsWhileClosed { 0 };

private:
    bool open;
    bool isWaiting = false;
    std::uint32_t unusedSinceMs = 0;
};
