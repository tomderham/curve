/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   SPDX-License-Identifier: MIT

   This file doesn't depend on JUCE, so unlike the rest of Curve (AGPLv3) it
   is licensed under the MIT license:

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to
   deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
   sell copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
   IN THE SOFTWARE.
==============================================================================
*/

#pragma once

#include "HarmonyLoop.h"

#include <bitset>
#include <deque>
#include <optional>

/**
    Tells which chords are played on a keyboard, from its keys, for Harmony Ideas: one at a time as they're
    put in, or as they went by, for finding the loop in them (see HarmonyLoop.h).
*/
namespace Harmony
{
using Keys = std::bitset<128>;      // MIDI notes

/** The keys at some moment. */
struct KeysHeld
{
    double time = 0.0;              // seconds
    Keys down, ringing;             // ringing: with those the pedal holds
};

/** What chord the notes make, told by the lowest where they could be more than one; none if they make none. */
inline std::optional<Chord> chordFrom (const Keys& keys)
{
    Notes played = 0;
    int lowest = -1;
    for (int n = 0; n < (int) keys.size(); ++n)
        if (keys[(size_t) n])
        {
            played |= bit (n);
            if (lowest < 0) lowest = wrap (n);
        }
    const int numPlayed = count (played);
    if (numPlayed < 2) return {};

    double least = numPlayed == 2 ? 1.0 : 1.25;
    std::optional<Chord> found;
    for (int q = 0; q < numQualities; ++q)
    {
        if (numPlayed == 2 && q != triad && q != minorTriad && q != fifth) continue;
        const auto& info = infoFor (q);
        for (int root = 0; root < 12; ++root)
        {
            if ((bit (root) & played) == 0) continue;
            double cost = root == lowest ? 0.0 : 0.5;
            Notes tones = 0;
            for (int i : info.tones)
            {
                tones |= bit (root + i);
                if ((bit (root + i) & played) != 0) continue;

                // A fifth is often left out, though not under a sixth, which would be another chord turned round, and so are the notes between a seventh and what's on top of it. Three
                // notes of a diminished chord are taken for all four
                const bool isRich = info.tones.size() > 4 && info.tones.back() >= 10;
                cost += i == 7 ? (q == sixth || q == minor6 || q == sixNine || q == minorSixNine ? 0.8 : 0.3) : isRich && (i == 2 || i == 5) ? 0.35 : q == diminished7 && i == 9 ? 0.25 : 1.5;
            }
            // Something in passing, or a bass note that isn't the chord's
            for (int i = 0; i < 12; ++i)
                if ((bit (i) & played & ~tones) != 0) cost += i == wrap (root + 7) ? 0.2 : i == lowest ? 0.6 : 1.0;

            if (cost < least - 1.0e-9)
            {
                least = cost;
                found = Chord { root, q };
                if (root != lowest) found->bass = lowest;
            }
        }
    }
    return found;
}

//==============================================================================
/** Follows the keys. For one thread at a time. */
class PlayedChords
{
public:
    /** A chord that's been put in; one that corrects the last, e.g. as its seventh is added, takes its place. */
    struct Played { Chord chord; bool correctsLast; };

    void reset()                            { *this = {}; }

    /** Forgets the chords, but not which keys are held. */
    void forget()
    {
        heard.clear();
        waiting.clear();
        current.reset();
        hasSettled = false;
    }

    /** The keys as they change, in order. */
    void add (const KeysHeld& held)
    {
        advanceTo (held.time);
        if (held.down == now.down && held.ringing == now.ringing) return;

        // A key pressed as others are let go, or held by the pedal, belongs to the next chord
        pressed |= held.down & ~now.down;
        now = held;
        hasSettled = isPutIn = false;
    }

    /** Up to now, with nothing else having changed. */
    void advanceTo (double time)
    {
        clock = std::max (clock, time);
        const auto keys = sounding();
        const double since = clock - now.time;

        // Keys aren't pressed, or let go, all at once
        const bool isLettingGo = keys.any() && (keys & ~settledKeys).none();
        if (! hasSettled && since >= (isLettingGo ? (countOf (keys) > 2 ? 0.25 : 1.0e9) : 0.08))
        {
            hasSettled = true;
            settledKeys = keys;
            settle (keys.none() ? std::nullopt : chordFrom (keys), keys.none());
        }
        if (! isPutIn && since >= 0.2)
        {
            isPutIn = true;
            putIn (keys);
        }
    }

    bool hasChords() const                  { return std::any_of (heard.begin(), heard.end(), [] (const Heard& h) { return h.root >= 0; }); }
    double getTime() const noexcept         { return clock; }

    /** The chords since forget(), up to now, or to where the last was let go. */
    std::vector<Heard> getHeard() const
    {
        auto all = heard;
        if (! all.empty()) all.back().end = std::max (all.back().start, clock);
        if (! all.empty() && all.back().root < 0) all.pop_back();
        return all;
    }

    /** The next chord that's been put in. */
    std::optional<Played> take()
    {
        if (waiting.empty()) return {};
        const auto next = waiting.front();
        waiting.pop_front();
        return next;
    }

private:
    static int countOf (const Keys& keys)
    {
        Notes n = 0;
        for (size_t i = 0; i < keys.size(); ++i) if (keys[i]) n |= bit ((int) i);
        return count (n);
    }

    /** The keys that are down, if they're a chord by themselves, or else what the pedal holds too. */
    Keys sounding() const                   { return countOf (now.down) > 2 ? now.down : now.ringing; }

    void settle (const std::optional<Chord>& chord, bool isSilent)
    {
        if (! chord.has_value() && ! isSilent) return;      // what it can't name is the last one going on
        if (chord == current && ! heard.empty()) return;
        if (isSilent && heard.empty()) return;
        current = chord;
        if (! heard.empty()) heard.back().end = now.time;
        heard.push_back (chord.has_value() ? Heard { now.time, now.time, chord->root, chord->quality, chord->low() } : Heard { now.time, now.time, -1, triad, -1 });
        while (heard.size() > 1 && heard.front().end < now.time - 100.0) heard.erase (heard.begin());
    }

    void putIn (const Keys& keys)
    {
        if (keys.none()) { lastPutIn.reset(); pressed.reset(); return; }
        const auto chord = chordFrom (keys);
        if (! chord.has_value()) return;

        // One more note on top of the same ones, or some let go
        const bool isSame = lastPutIn.any() && (pressed.none() || ((lastPutIn & ~keys).none() && pressed.count() == 1));
        if (isSame && keys == lastPutIn) { pressed.reset(); return; }
        if (isSame && pressed.none() && countOf (keys) < 3) return;     // being let go
        if (! isSame || *chord != lastChord) waiting.push_back ({ *chord, isSame });
        if (waiting.size() > 16) waiting.pop_front();
        lastPutIn = keys;
        lastChord = *chord;
        pressed.reset();
    }

    KeysHeld now;
    Keys settledKeys, lastPutIn, pressed;
    bool hasSettled = true, isPutIn = true;
    double clock = 0.0;
    std::optional<Chord> current;
    Chord lastChord;
    std::vector<Heard> heard;
    std::deque<Played> waiting;
};
}
