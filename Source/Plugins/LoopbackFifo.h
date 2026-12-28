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
#include <cmath>
#include <cstdint>

//==============================================================================
/**
    How the Interface Loopback (In) node reads its FIFO: what to drop, what to read,
    and when to start playing again after running dry.

    The tap writes in its own chunks and Curve reads in its own blocks. The levels
    follow whichever is larger, so a tap that delivers bigger chunks than Curve's
    block (e.g. after the block size changed, or a driver that ignores the requested
    size) neither overflows the cushion nor runs dry between chunks. With equal sizes
    the levels are 2 blocks to start, up to 4 blocks buffered.

    Each callback Curve misses (e.g. an overload) leaves one more block in the FIFO for
    good, since both sides run on the same clock. minCushion keeps room for several of
    those at small block sizes, so they don't each cause a drop: the loopback runs up to
    that much later until the next drop, which brings it back down.
*/
namespace LoopbackFifo
{
    struct Levels
    {
        int prime;      // frames needed before playing (again)
        int maxCushion; // more than this is dropped...
        int dropTo;     // ...down to this
    };

    inline Levels levels (int blockSize, int tapChunk, int capacity, int minCushion = 0)
    {
        const int chunk = std::max (blockSize, tapChunk);
        const int limit = std::max (2 * blockSize, capacity - 1024);
        const int prime = std::min (chunk + blockSize, limit);
        const int maxCushion = std::min (std::max (2 * (chunk + blockSize), minCushion), limit);
        return { prime, maxCushion, prime };
    }

    struct Plan
    {
        int drop = 0;          // frames to discard first
        int read = 0;          // frames to read after that
        bool primed = false;   // primed state after this block
        bool underrun = false; // read fewer than needed
    };

    inline Plan plan (int ready, bool primed, int needed, int tapChunk, int capacity, int minCushion = 0)
    {
        const auto lv = levels (needed, tapChunk, capacity, minCushion);
        Plan p;

        if (ready > lv.maxCushion)
        {
            p.drop = ready - lv.dropTo;
            ready -= p.drop;
        }

        p.primed = primed || ready >= lv.prime;
        if (! p.primed)
            return p;

        p.read = std::min (ready, needed);
        p.underrun = p.read < needed;
        if (p.underrun)
            p.primed = false;

        return p;
    }

    //==============================================================================
    /** How many blocks Curve missed between the starts of two callbacks, e.g. as the last one took
        too long. Callbacks never start exactly a block apart, so it takes most of one to count. */
    inline int missedBlocks (double secondsBetweenStarts, double blockSeconds)
    {
        if (blockSeconds <= 0.0 || secondsBetweenStarts < 1.75 * blockSeconds)
            return 0;

        return (int) std::min (1.0e6, std::round (secondsBetweenStarts / blockSeconds) - 1.0);
    }

    /** Whether drops and underruns, over this long, are the tap's trouble: more than a few times a
        second, and not down to blocks Curve missed. Each of those leaves a block in the FIFO, and
        it takes two or more to make a drop, so as many misses as troubles account for them all:
        making the tap again wouldn't help, and would leave a gap. */
    inline bool isTapTrouble (std::uint32_t troubles, std::uint32_t missed, std::uint32_t milliseconds)
    {
        return troubles >= 10 && (std::uint64_t) troubles * 1000 > (std::uint64_t) milliseconds * 4 && missed < troubles;
    }

    //==============================================================================
    /**
        Smooths a drop: the stream that was playing carries on from where the drop
        started, fading out, while the stream after the drop fades in. Equal power,
        since the two are unrelated stretches of audio. It can span several blocks.

        The faded-out stream is read from ring buffer frames the FIFO has already
        released. That's safe while the fade is far shorter than the ring buffer: the
        writer only reaches them after wrapping all the way round.
    */
    struct Crossfade
    {
        int from = 0;   // ring position the faded-out stream continues from
        int length = 0; // frames
        int done = 0;

        bool isActive() const { return done < length; }
        void start (int fromPosition, int numFrames) { from = fromPosition; length = numFrames; done = 0; }
        void stop() { length = done = 0; }

        // Blends the faded-out stream into one channel of the block just read; the same
        // for every channel, then advance() once
        void apply (float* out, const float* ringChannel, int capacity, int numFrames) const
        {
            const int n = std::min (numFrames, length - done);
            constexpr double halfPi = 1.57079632679489661923;

            for (int i = 0; i < n; ++i)
            {
                const double progress = (done + i + 0.5) / length;
                const float oldSample = ringChannel[(from + done + i) % capacity];
                out[i] = (float) (oldSample * std::cos (halfPi * progress) + out[i] * std::sin (halfPi * progress));
            }
        }

        void advance (int numFrames) { done = std::min (length, done + numFrames); }
    };

    /**
        How many of the FIFO's channels can be used. It has room for the most a tap can have, but
        memory is only taken up once it's written to, so only the channels a node gives out are:
        cleared as the node is prepared, never first touched on the audio thread, where macOS
        would have to find the memory during a block.
    */
    class PreparedChannels
    {
    public:
        /** Any thread: the audio thread uses channels below this only. */
        int get() const noexcept { return prepared.load (std::memory_order_acquire); }

        /** Not the audio thread: clear (channel) is called for each one not prepared before. Those
            that were stay so, and aren't touched, as the audio thread may be using them. */
        template <typename Clear>
        void prepare (int numChannels, Clear&& clear)
        {
            for (int ch = get(); ch < numChannels; ++ch)
            {
                clear (ch);
                prepared.store (ch + 1, std::memory_order_release);
            }
        }

    private:
        std::atomic<int> prepared { 0 };
    };
}
