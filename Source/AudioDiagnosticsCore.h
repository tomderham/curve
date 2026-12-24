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

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

/*  The parts of AudioDiagnostics that are the audio threads': what they measured, as small records of
    a fixed size, passed to the message thread, which writes them as text; and telling a late
    callback from a slow one.
*/
namespace Curve::Diagnostics
{
enum class Event : std::uint8_t
{
    overrun,        // a: time taken, b: the block's, both in us, c: the thread's CPU time, d: samples
    nearOverrun,    // a: time the last callback took, b: the block's, c: time between their starts, in us
    nodeTiming,     // after its overrun. a: the node's ID, b: time taken, c: when it started, in us
    lateCallback,   // a: time since the last callback started, b: the block's, c: time the last one took, in us
    fifoUnderrun,   // a: samples needed, b: samples there
    fifoDrop,       // a: samples buffered, b: the most allowed, c: samples dropped
    outputGuard     // a: 1 watching, 2 muted, 3 finished, b: the level, c: the one before, in 0.01 dB over -200 dBFS
};

struct Record
{
    Event event = Event::overrun;
    std::uint8_t graph = 0;         // nodeTiming: 0 for the preset's, 1 for the master's
    std::uint8_t thread = 0;        // nodeTiming: 0 for the audio thread, then the workers
    bool hasNodes = false;          // overrun: its nodeTimings follow
    std::uint32_t a = 0, b = 0, c = 0, d = 0;
    std::int64_t ticks = 0;         // when it happened
};

//==============================================================================
/** Records from any threads to one. Never waits: when it's full, records are counted as lost, and
    those already in it are kept. Each slot's sequence number says whose turn it is, so a record is
    only read once it's whole. */
template <std::size_t capacity>
class RecordQueue
{
public:
    static_assert ((capacity & (capacity - 1)) == 0, "a power of two");

    RecordQueue() noexcept
    {
        for (std::size_t i = 0; i < capacity; ++i)
            slots[i].sequence.store (i, std::memory_order_relaxed);
    }

    /** Any thread. False if it's full. */
    bool push (const Record& r) noexcept
    {
        auto position = writePosition.load (std::memory_order_relaxed);

        for (;;)
        {
            auto& slot = slots[position & (capacity - 1)];
            const auto difference = (std::int64_t) (slot.sequence.load (std::memory_order_acquire) - position);

            if (difference == 0)
            {
                if (writePosition.compare_exchange_weak (position, position + 1, std::memory_order_relaxed))
                {
                    slot.record = r;
                    slot.sequence.store (position + 1, std::memory_order_release);
                    return true;
                }
            }
            else if (difference < 0)
            {
                lost.fetch_add (1, std::memory_order_relaxed);
                return false;
            }
            else
            {
                position = writePosition.load (std::memory_order_relaxed);
            }
        }
    }

    /** One thread only. False if there's none. */
    bool pop (Record& r) noexcept
    {
        auto& slot = slots[readPosition & (capacity - 1)];

        if (slot.sequence.load (std::memory_order_acquire) != readPosition + 1)
            return false;

        r = slot.record;
        slot.sequence.store (readPosition + capacity, std::memory_order_release);
        ++readPosition;
        return true;
    }

    /** How many were lost since this was last called. */
    std::uint32_t takeNumLost() noexcept   { return lost.exchange (0, std::memory_order_relaxed); }

private:
    struct Slot
    {
        std::atomic<std::uint64_t> sequence { 0 };
        Record record;
    };

    std::array<Slot, capacity> slots;
    std::atomic<std::uint64_t> writePosition { 0 };
    std::atomic<std::uint32_t> lost { 0 };
    std::uint64_t readPosition = 0;     // the reading thread's
};

//==============================================================================
enum class Start
{
    onTime,
    afterNearOverrun,   // late, as the last callback took nearly all its block
    late                // late, though the last one finished with time to spare
};

/** Why a callback started when it did. After one that overran, the next is late because of it, which
    isn't counted again. One that only nearly did still makes the device miss a block, as macOS and
    the driver need some of the time too, so that's Curve's doing as well. Otherwise something else
    held it up. Callbacks never start exactly a block apart, so it takes most of a block to count. */
inline Start judgeStart (double usSinceLastStart, double blockUs, double lastDurationUs) noexcept
{
    const auto late = usSinceLastStart - blockUs;

    if (blockUs <= 0.0 || lastDurationUs > blockUs || late <= 0.75 * blockUs || late <= 300.0)
        return Start::onTime;

    return lastDurationUs > 0.8 * blockUs ? Start::afterNearOverrun : Start::late;
}
} // namespace Curve::Diagnostics
