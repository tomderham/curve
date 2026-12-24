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
    Keeps the Interface Loopback (In) node from playing anything but what the tap is there for.

    Its audio goes back out of the interface it's tapped from, so if it ever held Curve's own
    output, or the interface's inputs, that could turn into a loud feedback loop.
*/
namespace TapGuard
{
    /** The first of the tap's buffers among those the aggregate device delivers, or -1 if they can't
        all be accounted for. The interface's own input streams come first, then the tap's, as one
        interleaved buffer or one for each channel. tapChannels is 0 if it isn't known. */
    template <typename ChannelsInBuffer>
    int firstTapBuffer (int numBuffers, int interfaceInputStreams, int tapChannels, ChannelsInBuffer&& channelsInBuffer)
    {
        if (interfaceInputStreams < 0 || numBuffers <= interfaceInputStreams)
            return -1;

        int channels = 0;
        for (int i = interfaceInputStreams; i < numBuffers; ++i)
            channels += channelsInBuffer (i);

        return channels > 0 && (tapChannels <= 0 || channels == tapChannels) ? interfaceInputStreams : -1;
    }

    //==============================================================================
    /**
        Notices when the interface stopped and started again under the tap, from the gap between the
        tap's callbacks: from the first callback after it, nothing's let through until the tap has
        been made again, as a tap that was only resumed isn't trusted to still leave Curve out.
    */
    class RestartGuard
    {
    public:
        // Well over the largest chunks a tap delivers, and under the shortest restart seen (470 ms)
        static constexpr std::uint32_t restartGapMs = 200;

        /** The tap's thread, for each callback: whether its audio can be used. */
        bool allows (std::uint32_t nowMs) noexcept
        {
            const auto last = lastCallbackMs.exchange (nowMs, std::memory_order_relaxed);

            if (started.exchange (true, std::memory_order_relaxed) && nowMs - last >= restartGapMs)
            {
                gapMs.store (nowMs - last, std::memory_order_relaxed);
                blocked.store (true, std::memory_order_release);
            }

            return ! blocked.load (std::memory_order_acquire);
        }

        /** Any thread. */
        bool isBlocked() const noexcept           { return blocked.load (std::memory_order_acquire); }
        std::uint32_t getGapMs() const noexcept   { return gapMs.load (std::memory_order_relaxed); }

        /** For a new tap, while no callback can run. */
        void reset() noexcept
        {
            started.store (false, std::memory_order_relaxed);
            blocked.store (false, std::memory_order_release);
        }

    private:
        std::atomic<std::uint32_t> lastCallbackMs { 0 }, gapMs { 0 };
        std::atomic<bool> started { false }, blocked { false };
    };

    //==============================================================================
    /** When to make the tap again after a restart: at once, but if it keeps happening, less and less
        often, as making it could itself be what restarts the interface. It's silent meanwhile. */
    class RebuildPacing
    {
    public:
        bool shouldRebuild (std::uint32_t nowMs) noexcept
        {
            const auto elapsed = nowMs - lastMs;

            if (count > 0 && elapsed >= settledMs)
                count = 0;

            if (count > 0 && elapsed < (std::min) (settledMs / 2, 2000u << (std::min) (count, 4)))
                return false;

            ++count;
            lastMs = nowMs;
            return true;
        }

    private:
        static constexpr std::uint32_t settledMs = 60000;
        std::uint32_t lastMs = 0;
        int count = 0;
    };
}
