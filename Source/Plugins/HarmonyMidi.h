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
    put in, and the loop in them.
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

                // A fifth is often left out, though not under a sixth, which would be another chord turned round, and so are the notes between a
                // seventh and what's on top of it
                const bool isRich = info.tones.size() > 4 && info.tones.back() >= 10;
                cost += i == 7 ? (q == sixth || q == minor6 || q == sixNine || q == minorSixNine ? 0.8 : 0.3) : isRich && (i == 2 || i == 5) ? 0.35 : 1.5;
            }
            // Something in passing, or a bass note that isn't the chord's
            for (int i = 0; i < 12; ++i)
                if ((bit (i) & played & ~tones) != 0) cost += i == wrap (root + 7) && q != diminishedTriad && q != augmented ? 0.2 : i == lowest ? 0.6 : 1.0;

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
/** A chord as it's struck. */
struct Strike { double time; Chord chord; };

/** What's been played: the loop in it, or else all of it. */
struct PlayedLoop
{
    FoundLoop chords;
    bool isLoop = false;            // it's gone round nearly twice
    bool isSettled = false;         // and it's sure enough to go by
};

/**
    Finds the loop in chords played by hand: from their order, so it needn't be in time, and it starts where
    they did. `end` is when the last was let go, or now if it's held.
*/
namespace PlayedLoops
{
    struct Run { int root, kind; double seconds; std::vector<Chord> as; };     // a chord until another's played

    /** How long a beat is, going by how far apart the chords are. */
    inline double beatIn (const std::vector<double>& gaps, const std::vector<double>& lengths, double beatsPerBar)
    {
        double best = std::numeric_limits<double>::infinity(), found = 0.6;
        for (double bpm = 40.0; bpm <= 200.0; bpm *= 1.01)
        {
            const double beat = 60.0 / bpm;
            double off = 0.0, awkward = 0.0;
            for (double g : gaps)
            {
                const double beats = g / beat, whole = std::max (1.0, std::round (beats));
                off += beats < 0.75 ? 0.15 + std::abs (beats - 0.5) : std::min (0.5, std::abs (beats - whole) / std::sqrt (whole));
            }
            for (double l : lengths)
            {
                // Chords mostly last a beat, half a bar, or bars
                const double beats = std::round (l / beat);
                awkward += beats < 1.0 ? 1.0 : beats < 2.0 || std::fmod (beats, beatsPerBar) <= 0.0 || std::abs (2.0 * beats - beatsPerBar) <= 0.0 ? 0.0 : 0.3;
            }
            const double cost = 2.0 * off / (double) std::max<size_t> (1, gaps.size()) + awkward / (double) std::max<size_t> (1, lengths.size()) + 0.35 * std::abs (std::log2 (bpm / 90.0));
            if (cost < best) { best = cost; found = beat; }
        }

        // Then as they were played, rather than the nearest it tried
        double seconds = 0.0, beats = 0.0;
        for (double g : gaps) if (const double b = std::round (g / found); b >= 1.0) { seconds += g; beats += b; }
        return beats > 0.0 ? seconds / beats : found;
    }

    inline double middleOf (std::vector<double> v)
    {
        std::sort (v.begin(), v.end());
        return v.empty() ? 0.0 : 0.5 * (v[v.size() / 2] + v[(v.size() - 1) / 2]);
    }

    /** The chord it was most often, e.g. with the seventh or without. */
    inline Chord usualOf (const std::vector<const Run*>& runs)
    {
        std::map<std::array<int, 2>, int> votes;
        Chord usual = runs.front()->as.front();
        int most = 0;
        for (const auto* r : runs) for (const auto& c : r->as)
            if (const int n = ++votes[{ c.quality, c.bass }]; n > most) { most = n; usual = c; }
        return usual;
    }

    inline PlayedLoop find (const std::vector<Strike>& strikes, double end, double silentFor, double beatsPerBar)
    {
        PlayedLoop result;
        if (strikes.empty()) return result;

        std::vector<Run> runs;
        std::vector<double> gaps, lengths;
        for (size_t i = 0; i < strikes.size(); ++i)
        {
            const auto& c = strikes[i].chord;
            const bool isLast = i + 1 == strikes.size();
            const double seconds = (isLast ? end : strikes[i + 1].time) - strikes[i].time;
            if (! isLast) gaps.push_back (seconds);
            if (const char kind = LoopFinding::kindOf (c.quality); runs.empty() || runs.back().root != c.root || runs.back().kind != kind)
                runs.push_back ({ c.root, kind, 0.0, {} });
            runs.back().seconds += seconds;
            runs.back().as.push_back (c);
        }
        for (size_t i = 0; i + 1 < runs.size(); ++i) lengths.push_back (runs[i].seconds);
        const double beat = beatIn (gaps, lengths, beatsPerBar);

        // The fewest chords after which they come again, over as much as goes round, up to the last: what came before
        // may be another try
        const int n = (int) runs.size();
        int around = 0, from = 0;
        for (int start = 0; start < n - 2 && around == 0; ++start)
            for (int k = 2; around == 0 && start + 2 * k <= n + (k > 2 ? 1 : 0); ++k)
            {
                if (start > 0 && k == 2 && n - start < 6) continue;      // two chords going back and forth at the end of something longer
                int same = 0;
                const int pairs = n - start - k;
                for (int i = start; i + k < n; ++i) same += runs[(size_t) i].root == runs[(size_t) (i + k)].root && runs[(size_t) i].kind == runs[(size_t) (i + k)].kind;
                if (same == pairs || (pairs >= 6 && same >= 0.85 * pairs && start == 0)) { around = k; from = start; }
            }

        const auto lengthOf = [&] (std::vector<double> seconds)
        {
            const double beats = middleOf (std::move (seconds)) / beat, bars = std::max (1.0, std::round (beats / beatsPerBar)) * beatsPerBar;
            return std::abs (beats - bars) < 0.18 * bars ? bars : std::max (1.0, std::round (beats));
        };
        auto& loop = result.chords;
        loop.bpm = std::clamp (60.0 / beat, 40.0, 240.0);
        if (around > 0)
        {
            double once = 0.0;
            for (int place = 0; place < around; ++place)
            {
                // The last was cut off when it was let go
                std::vector<const Run*> each;
                std::vector<double> seconds;
                for (int i = from + place; i < n; i += around)
                {
                    each.push_back (&runs[(size_t) i]);
                    if (i + 1 < n || seconds.empty()) seconds.push_back (runs[(size_t) i].seconds);
                }
                once += middleOf (seconds);
                loop.chords.push_back (usualOf (each).lasting (lengthOf (std::move (seconds))));
            }
            if (once > 0.0) loop.bpm = std::clamp (60.0 * beatsIn (loop.chords) / once, 40.0, 240.0);       // going round as fast as it was played
            loop.match = 1.0;
            result.isLoop = true;

            // Surely once it's stopped, or it's gone round twice and on into a third
            result.isSettled = silentFor >= std::max (1.5, 2.5 * beat) || n - from > 2 * around + std::max (1, around / 2);
        }
        else
        {
            const size_t first = runs.size() > 32 ? runs.size() - 32 : 0;
            for (size_t i = first; i < runs.size(); ++i)
            {
                // How long the last was meant to be can't be told: at least as long as the one before
                const bool isLast = i + 1 == runs.size();
                loop.chords.push_back (usualOf ({ &runs[i] }).lasting (lengthOf ({ isLast && i > first ? std::max (runs[i].seconds, runs[i - 1].seconds) : runs[i].seconds })));
            }
        }
        // More than a loop can have, e.g. a chord held for minutes: the last of it, which isn't what went round
        if (keepWithinLimits (loop.chords, beatsPerBar)) result.isLoop = result.isSettled = false;
        loop.home = LoopFinding::keyOf (loop.chords, true);
        return result;
    }
}

//==============================================================================
/**
    Follows the keys. A chord is what's struck together, however briefly it's held, with whatever's held
    on under it; not the end of the one before, which is often let go a little late. For one thread at a time.
*/
class PlayedChords
{
public:
    /** A chord that's been put in; one that corrects the last, e.g. as its seventh is added, takes its place. */
    struct Played { Chord chord; bool correctsLast; };

    void reset()                            { *this = {}; }

    /** Forgets the chords, but not which keys are held. */
    void forget()
    {
        strikes.clear();
        waiting.clear();
        isDeciding = false;
        last.reset();
    }

    /** The keys as they change, in order. */
    void add (const KeysHeld& held)
    {
        advanceTo (held.time);
        const Keys pressed = held.down & ~now.down, released = now.down & ~held.down;
        if (released.any())
        {
            for (size_t n = 0; n < released.size(); ++n) if (released[n]) letGoAt[n] = held.time;
            lastRelease = held.time;
            if (isDeciding && struckEnd < 0.0 && (released & struck).any()) struckEnd = held.time;
        }
        if (pressed.any())
        {
            const bool isTogether = isDeciding && struckEnd < 0.0 && held.time - lastPress <= together && held.time - struckAt <= 0.15;
            if (! isTogether)
            {
                if (isDeciding) decide (held.time);
                if (now.ringing.none() && held.time - silentSince > longestPause) strikes.clear();
                isDeciding = true;
                struckAt = held.time;
                struckEnd = -1.0;
                struck.reset();
                heldOver = now.down;
                ringingBefore = now.ringing;
            }
            struck |= pressed;
            lastPress = held.time;
        }
        if (held.ringing.none() && now.ringing.any()) silentSince = held.time;
        now = held;
    }

    /** Up to now, with nothing else having changed. */
    void advanceTo (double time)
    {
        clock = std::max (clock, time);
        if (! isDeciding) return;

        // At once when nothing else is held; otherwise once it's clear whether that's let go
        const bool isWaiting = (heldOver & now.down).any() || (lastNotes.any() && (lastNotes & ~now.ringing).none());
        double when = std::max (lastPress, (heldOver & ~now.down).any() ? lastRelease : 0.0) + together + 0.001;
        if (struckEnd >= 0.0) when = std::max (when, struckEnd + together);
        else if (isWaiting)   when = std::max (when, struckAt + 0.3);
        if (clock >= when) decide (struckEnd >= 0.0 ? struckEnd : when);
    }

    bool hasChords() const noexcept         { return ! strikes.empty(); }
    double getTime() const noexcept         { return clock; }
    const std::vector<Strike>& getStrikes() const noexcept    { return strikes; }

    /** The loop in the chords since forget(). */
    PlayedLoop findLoop (double beatsPerBar) const
    {
        const bool isSilent = now.ringing.none();
        const double end = isSilent ? silentSince : clock;
        return PlayedLoops::find (strikes, strikes.empty() ? end : std::max (end, strikes.back().time), isSilent && ! isDeciding ? clock - silentSince : 0.0, beatsPerBar);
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
    static constexpr double together = 0.06, longestPause = 4.0;       // seconds

    static int countOf (const Keys& keys)
    {
        Notes n = 0;
        for (size_t i = 0; i < keys.size(); ++i) if (keys[i]) n |= bit ((int) i);
        return count (n);
    }

    /** What's been struck is over at `end`: names it. */
    void decide (double end)
    {
        isDeciding = false;

        // Of what was held already, only what was held on, and under a whole chord that's a chance to have been let go
        Keys notes = struck, stayed;
        const bool isWhole = countOf (struck) > 2 && chordFrom (struck).has_value();
        for (size_t n = 0; n < heldOver.size(); ++n)
            if (heldOver[n] && (now.down[n] || letGoAt[n] >= end - together)) stayed.set (n);
        if (! isWhole || end - struckAt >= 0.25) notes |= stayed;
        if (countOf (notes) < 3) notes |= now.ringing;

        // Added to the last one, or the next note of one that's rolled
        const bool isAdded = lastNotes.any() && (lastNotes & ~ringingBefore).none() && (lastNotes & ~(stayed | now.ringing)).none() && (struck.count() == 1 || ! last.has_value());
        const auto chord = chordFrom (notes);
        lastNotes = notes;
        const double from = isAdded ? startedAt : struckAt;
        startedAt = from;
        if (! chord.has_value())
        {
            if (! isAdded) last.reset();
            return;
        }

        if (isAdded && last.has_value())
        {
            if (*chord == *last) return;
            waiting.push_back ({ *chord, true });
            if (! strikes.empty() && struckAt - from < 1.0) strikes.back().chord = *chord;       // later, it's more likely a tune
        }
        else
        {
            waiting.push_back ({ *chord, false });
            strikes.push_back ({ from, *chord });
            if (strikes.size() > 256) strikes.erase (strikes.begin());
        }
        if (waiting.size() > 16) waiting.pop_front();
        last = chord;
    }

    KeysHeld now;
    double clock = 0.0, silentSince = 0.0, lastRelease = 0.0;
    std::array<double, 128> letGoAt {};

    // What's being struck, until it's clear what it is
    bool isDeciding = false;
    double struckAt = 0.0, struckEnd = -1.0, lastPress = 0.0;       // the end: -1 until one of its keys is let go
    Keys struck, heldOver, ringingBefore;

    std::optional<Chord> last;      // the last chord, unless something without a name came after
    Keys lastNotes;
    double startedAt = 0.0;
    std::vector<Strike> strikes;
    std::deque<Played> waiting;
};
}
