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

#include <JuceHeader.h>
#include <deque>

//==============================================================================
/** MIDI that arrives while the audio interface is closed or opening, kept to be played once it's
    open, as opening it clears what's waiting to be played. That can take long, e.g. while macOS asks
    about the microphone, so there's a limit to how much is kept, and a note played too long ago isn't
    played late. Not thread-safe. */
class HeldMidi
{
public:
    static constexpr size_t mostMessages = 1024;
    static constexpr juce::uint32 longestNoteMs = 2000;

    void add (const juce::MidiMessage& message, juce::uint32 nowMs)
    {
        // The oldest goes first, so a note never loses its end but keeps its start
        if (held.size() >= mostMessages)
            held.pop_front();

        held.push_back ({ message, nowMs });
    }

    bool isEmpty() const    { return held.empty(); }

    /** Calls play with each message in the order it came, and keeps none. */
    template <typename Play>
    void release (juce::uint32 nowMs, Play&& play)
    {
        for (const auto& h : std::exchange (held, {}))
            if (! h.message.isNoteOn() || nowMs - h.arrivedMs <= longestNoteMs)
                play (h.message);
    }

private:
    struct Held { juce::MidiMessage message; juce::uint32 arrivedMs; };
    std::deque<Held> held;
};
