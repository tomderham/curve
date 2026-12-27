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

#include "HarmonyTheory.h"

/**
    How chords are played on a guitar in standard tuning: a shape for each, near the one before, and which
    finger goes where. Nothing's held that a hand can't reach: four frets, and a barre where it takes one.
*/
namespace Harmony
{
struct GuitarShape
{
    static constexpr int numStrings = 6;
    static constexpr std::array<int, numStrings> open { 40, 45, 50, 55, 59, 64 };       // as MIDI notes, from the low E

    std::array<int, numStrings> frets { -1, -1, -1, -1, -1, -1 };       // -1: not played
    std::array<int, numStrings> fingers {};                             // 1 for the first finger to 4; 0 for none
    int barreFrom = -1, barreTo = -1;                                   // the strings the first finger lies across, if it does

    bool isValid() const noexcept       { return std::any_of (frets.begin(), frets.end(), [] (int f) { return f >= 0; }); }

    /** The lowest fret that's held down, or 0 with all strings open. */
    int position() const noexcept
    {
        int lowest = 0;
        for (int f : frets) if (f > 0 && (lowest == 0 || f < lowest)) lowest = f;
        return lowest;
    }

    bool operator== (const GuitarShape& o) const noexcept   { return frets == o.frets; }
};

/** Finds the shapes, keeping what it's worked out. For one thread at a time. */
class GuitarShapes
{
public:
    /** A shape for each chord, so the hand moves little from one to the next. */
    std::vector<GuitarShape> shapesFor (const Progression& chords)
    {
        std::vector<GuitarShape> line (chords.size());
        std::vector<const std::vector<Option>*> options;
        for (const auto& c : chords) options.push_back (&optionsFor (c.root, c.quality, c.low()));

        std::vector<std::vector<double>> total (chords.size());
        std::vector<std::vector<size_t>> from (chords.size());
        for (size_t i = 0; i < chords.size(); ++i)
            for (const auto& o : *options[i])
            {
                double least = i == 0 ? 0.0 : std::numeric_limits<double>::infinity();
                size_t place = 0;
                for (size_t u = 0; i > 0 && u < total[i - 1].size(); ++u)
                    if (const double t = total[i - 1][u] + 0.3 * std::abs (o.shape.position() - (*options[i - 1])[u].shape.position()); t < least)
                    {
                        least = t;
                        place = u;
                    }
                total[i].push_back (least + o.cost);
                from[i].push_back (place);
            }

        if (chords.empty()) return line;
        size_t place = (size_t) (std::min_element (total.back().begin(), total.back().end()) - total.back().begin());
        for (size_t i = chords.size(); i-- > 0;)
        {
            line[i] = (*options[i])[place].shape;
            place = from[i][place];
        }
        return line;
    }

private:
    struct Option { double cost; GuitarShape shape; };
    std::map<std::array<int, 3>, std::vector<Option>> cache;

    const std::vector<Option>& optionsFor (int root, int quality, int low)
    {
        auto& kept = cache[{ root, quality, low }];
        if (! kept.empty()) return kept;

        // An unusual bass can leave no way to hold it all: then without what's least missed, and last, as if it were on its root
        const auto& tones = infoFor (quality).tones;
        const Notes all = notesFrom (root, tones);
        const bool isPlain = tones.size() <= 3;
        const bool needsFifth = isPlain || quality == diminished7 || quality == halfDiminished7;
        Notes need = isPlain || quality == sixth || quality == minor6 || quality == diminished7 || quality == halfDiminished7 || quality == addNine
                         ? all : notesFrom (root, infoFor (quality).upper);
        if (! needsFifth) need &= ~bit (root + 7);
        if (quality == thirteen || quality == thirteenSus || quality == minor11) need &= ~bit (root + 2);
        kept = find (root, quality, low, need | bit (low), quality == fifth ? 3 : 4);
        if (kept.empty()) kept = find (root, quality, low, (need & ~bit (root) & ~bit (root + 7)) | bit (low), 3);
        if (kept.empty() && low != root) kept = optionsFor (root, quality, root);
        if (kept.empty()) kept.push_back ({ 0.0, {} });
        return kept;
    }

    static Notes notesFrom (int root, const std::vector<int>& intervals)
    {
        Notes n = 0;
        for (int i : intervals) n |= bit (root + i);
        return n;
    }

    static std::vector<Option> find (int root, int quality, int low, Notes need, int fewestStrings)
    {
        constexpr int numStrings = GuitarShape::numStrings;
        const Notes whole = notesFrom (root, infoFor (quality).tones) | bit (low);
        std::vector<Option> found;
        for (int base = 1; base <= 10; ++base)
        {
            std::array<std::vector<int>, numStrings> choices;
            for (size_t s = 0; s < choices.size(); ++s)
            {
                choices[s].push_back (-1);
                if (base <= 3 && (bit (GuitarShape::open[s]) & whole) != 0) choices[s].push_back (0);
                for (int f = base; f < base + 4; ++f)
                    if ((bit (GuitarShape::open[s] + f) & whole) != 0) choices[s].push_back (f);
            }
            GuitarShape shape;
            add (shape, 0, choices, root, quality, low, need, fewestStrings, found);
        }
        std::sort (found.begin(), found.end(), [] (const Option& a, const Option& b) { return a.cost < b.cost || (! (b.cost < a.cost) && a.shape.frets < b.shape.frets); });
        found.erase (std::unique (found.begin(), found.end(), [] (const Option& a, const Option& b) { return a.shape == b.shape; }), found.end());
        if (found.size() > 14) found.resize (14);
        return found;
    }

    /** Tries every choice for the strings from this one up. */
    static void add (GuitarShape& shape, size_t string, const std::array<std::vector<int>, GuitarShape::numStrings>& choices,
                     int root, int quality, int low, Notes need, int fewestStrings, std::vector<Option>& found)
    {
        if (string < choices.size())
        {
            for (int f : choices[string])
            {
                shape.frets[string] = f;
                add (shape, string + 1, choices, root, quality, low, need, fewestStrings, found);
            }
            return;
        }

        int used = 0, first = -1, last = -1, note = 0, firstGap = 0;
        Notes notes = 0;
        for (int s = 0; s < GuitarShape::numStrings; ++s)
        {
            const int f = shape.frets[(size_t) s];
            if (f < 0) continue;
            const int n = GuitarShape::open[(size_t) s] + f;
            if (first < 0)
            {
                if (s > 2 || wrap (n) != low) return;
                first = s;
            }
            else
            {
                if (n <= note) return;
                if (used == 1) firstGap = n - note;
            }
            note = n;
            last = s;
            ++used;
            notes |= bit (n);
        }
        const int gaps = last - first + 1 - used;
        if (used < fewestStrings || ! within (need, notes) || gaps > 1 || ! giveFingers (shape)) return;

        int fingers = 0, opens = 0, highest = 0, upperOpens = 0;
        for (size_t s = 0; s < shape.frets.size(); ++s)
        {
            fingers |= shape.fingers[s] > 0 ? 1 << shape.fingers[s] : 0;
            opens += shape.frets[s] == 0;
            upperOpens += s > 0 && shape.frets[s] == 0;
            highest = std::max (highest, shape.frets[s]);
        }
        const int position = shape.position();
        double cost = 1.6 * gaps + 0.5 * __builtin_popcount ((unsigned) fingers) + 0.5 * (highest - position) + 0.22 * position + (shape.barreFrom >= 0 ? 0.9 : 0.0)
                      + 0.45 * (GuitarShape::numStrings - used) + (highest > 4 ? 0.8 * opens : 0.0) + (firstGap < 4 ? 1.2 : 0.0) + (last < 4 ? 0.4 : 0.0);
        if (quality != triad && quality != minorTriad && quality != seven && quality != major7 && quality != minor7)
            cost += 0.8 * upperOpens;
        if (low == root && isUsual (root, quality, shape))
            cost -= 3.0;
        found.push_back ({ cost, shape });
    }

    /** Gives each held string a finger; false if a hand can't hold it. */
    static bool giveFingers (GuitarShape& shape)
    {
        shape.fingers = {};
        shape.barreFrom = shape.barreTo = -1;
        const int lowest = shape.position();
        std::vector<std::pair<int, int>> held;      // fret, string
        std::vector<int> atLowest;
        for (int s = 0; s < GuitarShape::numStrings; ++s)
            if (const int f = shape.frets[(size_t) s]; f > 0)
            {
                if (f - lowest > 3) return false;
                held.push_back ({ f, s });
                if (f == lowest) atLowest.push_back (s);
            }
        if (held.empty()) return true;

        bool canBarre = atLowest.size() > 1;
        for (int s = atLowest.front(); s <= atLowest.back(); ++s) canBarre = canBarre && shape.frets[(size_t) s] >= lowest;
        int next = 1;
        if (held.size() > 4 || (atLowest.size() > 2 && canBarre))
        {
            if (! canBarre) return false;
            shape.barreFrom = atLowest.front();
            shape.barreTo = atLowest.back();
            for (int s : atLowest) shape.fingers[(size_t) s] = 1;
            held.erase (std::remove_if (held.begin(), held.end(), [lowest] (const auto& h) { return h.first == lowest; }), held.end());
            next = 2;
        }
        std::sort (held.begin(), held.end());
        if ((int) held.size() > 5 - next) return false;

        // Of the ways to give out the fingers in order, the one nearest a finger to a fret
        int least = std::numeric_limits<int>::max();
        unsigned best = 0;
        for (unsigned set = 0; set < 32; ++set)
        {
            if ((set & ((1u << next) - 1)) != 0 || (size_t) __builtin_popcount (set) != held.size()) continue;
            int off = 0;
            size_t i = 0;
            for (int finger = next; finger <= 4; ++finger)
                if ((set >> finger & 1) != 0) off += std::abs (finger - 1 - (held[i++].first - lowest));
            if (off < least || (off == least && lowerFirst (set, best))) { least = off; best = set; }
        }
        size_t i = 0;
        for (int finger = next; finger <= 4; ++finger)
            if ((best >> finger & 1) != 0) shape.fingers[(size_t) held[i++].second] = finger;
        return true;
    }

    /** Whether the first finger the sets differ in is in a. */
    static bool lowerFirst (unsigned a, unsigned b) noexcept    { const unsigned differs = a ^ b; return (a & differs & (~differs + 1)) != 0; }

    /** The shapes every guitarist learns first. */
    static bool isUsual (int root, int quality, const GuitarShape& shape)
    {
        static const std::map<std::pair<int, int>, std::string> usual {
            { { 0, triad }, "x32010" }, { { 2, triad }, "xx0232" }, { { 4, triad }, "022100" }, { { 5, triad }, "133211" }, { { 7, triad }, "320003" }, { { 9, triad }, "x02220" }, { { 11, triad }, "x24442" },
            { { 2, minorTriad }, "xx0231" }, { { 4, minorTriad }, "022000" }, { { 5, minorTriad }, "133111" }, { { 9, minorTriad }, "x02210" }, { { 11, minorTriad }, "x24432" },
            { { 0, major7 }, "x32000" }, { { 2, major7 }, "xx0222" }, { { 5, major7 }, "xx3210" }, { { 7, major7 }, "3x443x" }, { { 9, major7 }, "x02120" },
            { { 4, minor7 }, "020000" }, { { 2, minor7 }, "xx0211" }, { { 9, minor7 }, "x02010" }, { { 11, minor7 }, "x20202" },
            { { 0, seven }, "x32310" }, { { 7, seven }, "320001" }, { { 9, seven }, "x02020" }, { { 4, seven }, "020100" }, { { 2, seven }, "xx0212" } };
        const auto it = usual.find ({ root, quality });
        if (it == usual.end()) return false;
        for (size_t s = 0; s < shape.frets.size(); ++s)
            if (shape.frets[s] != (it->second[s] == 'x' ? -1 : it->second[s] - '0')) return false;
        return true;
    }
};
}
