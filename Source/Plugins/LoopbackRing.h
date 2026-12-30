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
#include <cstring>

#include "TapGuard.h"

//==============================================================================
/**
    What the loopback tap captures, and how it's doing, in memory shared between the process that
    captures (LoopbackTap) and Curve: one writer, and a reader for each Interface Loopback (In)
    node. All zeros is its starting state, as new shared memory is.

    The samples are passed on exactly as captured. Neither side waits for the other: a reader left
    far behind, as while the interface is closed, starts again from the newest.
*/
struct LoopbackRing
{
    static constexpr int maxChannels = 32;
    static constexpr int capacity = 32768; // frames, a power of two

    enum State { idle = 0, starting, running, failed };

    std::atomic<int> state;
    char message[512]; // how starting went. Written before state leaves starting

    std::atomic<std::uint32_t> generation; // counts the taps made. 0 before the first
    std::atomic<std::uint64_t> written;    // frames since the first tap: never goes back
    std::atomic<int> channels, chunk;      // of the latest delivery

    // The capture's health. Times are juce::Time::getMillisecondCounter()'s, the same in every process
    std::atomic<std::uint32_t> lastCallbackMs, lastDeliveryMs, unknownLayouts;
    std::atomic<bool> deviceRunning, tapValid, capturesAllOutputs;
    std::atomic<float> blockedPeak; // of what the guard held back
    TapGuard::RestartGuard guard;

    // For the diagnostics log, while it asks
    std::atomic<bool> measuring;
    std::atomic<float> peak;
    std::atomic<std::uint32_t> deliveries, emptyCallbacks, longestGapUs;

    // The apps the tap leaves out, a bundle ID a line, for the helper: Curve writes it
    static constexpr std::size_t leftOutSize = 16384;
    std::atomic<std::uint32_t> leftOutVersion; // odd while it's written
    std::atomic<char> leftOut[leftOutSize];

    float samples[maxChannels][capacity];

    /** One thread at a time. A list that's too long loses the apps that don't fit. */
    void writeLeftOut (const char* text) noexcept
    {
        auto length = std::strlen (text);

        if (length >= leftOutSize)
            for (length = leftOutSize - 1; length > 0 && text[length] != '\n';)
                --length;

        const auto version = leftOutVersion.load (std::memory_order_relaxed);
        leftOutVersion.store (version + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);

        for (std::size_t i = 0; i < length; ++i)
            leftOut[i].store (text[i], std::memory_order_relaxed);

        leftOut[length].store (0, std::memory_order_relaxed);
        leftOutVersion.store (version + 2, std::memory_order_release);
    }

    /** False if it was being written meanwhile. The helper is told again after each write. */
    bool readLeftOut (char (&text)[leftOutSize]) const noexcept
    {
        const auto version = leftOutVersion.load (std::memory_order_acquire);

        for (std::size_t i = 0; i < leftOutSize; ++i)
            if ((text[i] = leftOut[i].load (std::memory_order_relaxed)) == 0)
                break;

        text[leftOutSize - 1] = 0;
        std::atomic_thread_fence (std::memory_order_acquire);
        return (version & 1) == 0 && version == leftOutVersion.load (std::memory_order_relaxed);
    }

    /** Before a new tap starts, while nothing's writing: readers skip what's left of the last one. */
    void beginGeneration() noexcept
    {
        guard.reset();
        blockedPeak.store (0.0f, std::memory_order_relaxed);
        unknownLayouts.store (0, std::memory_order_relaxed);

        auto next = generation.load (std::memory_order_relaxed) + 1;
        generation.store (next == 0 ? 1 : next, std::memory_order_release);
    }

    /** The capture's thread. getChannel (ch) gives a channel's first sample, or nullptr for silence,
        and its samples are stride apart. */
    template <typename GetChannel>
    void write (GetChannel&& getChannel, int stride, int numChannels, int numFrames) noexcept
    {
        numChannels = std::min (numChannels, maxChannels);
        if (numChannels <= 0 || numFrames <= 0 || numFrames > capacity / 4)
            return;

        const auto position = written.load (std::memory_order_relaxed);
        const int start = (int) (position % capacity);
        const int first = std::min (numFrames, capacity - start);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* source = getChannel (ch);
            copy (samples[ch] + start, source, stride, first);
            copy (samples[ch], source != nullptr ? source + (std::ptrdiff_t) first * stride : nullptr, stride, numFrames - first);
        }

        channels.store (numChannels, std::memory_order_relaxed);
        chunk.store (numFrames, std::memory_order_relaxed);
        written.store (position + (std::uint64_t) numFrames, std::memory_order_release);
    }

    //==============================================================================
    /** One node's place in the ring. */
    class Reader
    {
    public:
        /** Takes what's been captured since the last call: push (channelPointers, numChannels,
            numFrames) is called for each unbroken stretch, in order. Returns false if this had to
            start again from the newest, so what the caller has is from before a gap. */
        template <typename Push>
        bool pull (const LoopbackRing& ring, Push&& push)
        {
            const auto current = ring.generation.load (std::memory_order_acquire);
            const auto end = ring.written.load (std::memory_order_acquire);

            // Half the ring is left between a reader and the writer, which carries on meanwhile
            if (current != generation || end < position || end - position > (std::uint64_t) capacity / 2)
            {
                generation = current;
                position = end;
                return false;
            }

            const int numChannels = std::min (maxChannels, ring.channels.load (std::memory_order_relaxed));

            while (position < end && numChannels > 0)
            {
                const int start = (int) (position % capacity);
                const int num = (int) std::min (end - position, (std::uint64_t) (capacity - start));
                const float* pointers[maxChannels];

                for (int ch = 0; ch < numChannels; ++ch)
                    pointers[ch] = ring.samples[ch] + start;

                push (pointers, numChannels, num);
                position += (std::uint64_t) num;
            }

            return true;
        }

        /** Starts from the newest at the next pull(). */
        void reset() noexcept { generation = 0; }

    private:
        std::uint32_t generation = 0;
        std::uint64_t position = 0;
    };

private:
    static void copy (float* dest, const float* source, int stride, int num) noexcept
    {
        if (num <= 0)
            return;

        if (source == nullptr)
            std::memset (dest, 0, (std::size_t) num * sizeof (float));
        else if (stride == 1)
            std::memcpy (dest, source, (std::size_t) num * sizeof (float));
        else
            for (int i = 0; i < num; ++i)
                dest[i] = source[(std::ptrdiff_t) i * stride];
    }
};

static_assert (std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free
               && std::atomic<bool>::is_always_lock_free && std::atomic<char>::is_always_lock_free, "Shared between processes, so these can't rely on a lock");
