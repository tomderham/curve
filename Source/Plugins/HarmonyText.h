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

/** Chords as they're typed, e.g. "Am7 F | C G/B": one to a bar, or with bar lines, those in a bar sharing it. */
namespace Harmony
{
/** One chord, e.g. "Bbmaj7" or "D/F#". False if it isn't one it knows. */
inline bool readChord (const std::string& text, Chord& result)
{
    size_t at = 0;
    const auto readNote = [&text, &at] (int& note)
    {
        static const std::string letters = "CxDxEFxGxAxB";
        const auto letter = at < text.size() ? letters.find ((char) (text[at] >= 'a' && text[at] <= 'g' ? text[at] - 32 : text[at])) : std::string::npos;
        if (letter == std::string::npos || letters[letter] == 'x') return false;
        note = (int) letter;
        for (++at; at < text.size() && (text[at] == '#' || text[at] == 'b'); ++at) note += text[at] == '#' ? 1 : -1;
        note = wrap (note);
        return true;
    };

    Chord c;
    if (! readNote (c.root)) return false;

    // The bass, unless it's a six-nine's slash
    auto type = text.substr (at);
    if (const auto slash = type.rfind ('/'); slash != std::string::npos && slash + 1 < type.size() && type[slash + 1] != '9')
    {
        at += slash + 1;
        type.resize (slash);
        if (! readNote (c.bass) || at != text.size()) return false;
        if (c.bass == c.root) c.bass = -1;
    }

    static const std::map<std::string, int> others {
        { "M", triad }, { "maj", triad }, { "min", minorTriad }, { "-", minorTriad }, { "M7", major7 }, { "Maj7", major7 }, { "ma7", major7 }, { "M9", major9 }, { "Maj9", major9 },
        { "min7", minor7 }, { "-7", minor7 }, { "min9", minor9 }, { "-9", minor9 }, { "min11", minor11 }, { "min6", minor6 }, { "-6", minor6 }, { "dom7", seven }, { "69", sixNine },
        { "mM7", minorMajor7 }, { "mmaj7", minorMajor7 }, { "minmaj7", minorMajor7 }, { "sus", sus4 }, { "7sus", sevenSus }, { "9sus", nineSus }, { "13sus", thirteenSus }, { "11", nineSus },
        { "+", augmented }, { "+7", augmented7 }, { "7+", augmented7 }, { "aug7", augmented7 }, { "7alt", sevenSharp5Sharp9 }, { "add2", addNine }, { "2", sus2 }, { "4", sus4 }, { "madd9", minorAdd9 },
        { "dim", diminishedTriad }, { "o", diminishedTriad }, { "o7", diminished7 }, { "m7-5", halfDiminished7 }, { "min7b5", halfDiminished7 }, { "hdim7", halfDiminished7 }, { "0", halfDiminished7 }, { "m69", minorSixNine },
        { "maj9#11", major7Sharp11 }, { "7#11", nineSharp11 } };
    c.quality = -1;
    for (int q = 0; q < numQualities && c.quality < 0; ++q) if (type == infoFor (q).suffix) c.quality = q;
    if (const auto it = others.find (type); c.quality < 0 && it != others.end()) c.quality = it->second;
    if (c.quality < 0) return false;
    result = c;
    return true;
}

/** A progression. If there's something wrong with it, it's empty and `error` says what. */
inline Progression readChords (const std::string& text, double beatsPerBar, std::string& error)
{
    error.clear();
    std::vector<std::vector<std::string>> bars { {} };
    const bool hasBars = text.find ('|') != std::string::npos;
    std::string word;
    const auto endWord = [&] { if (! word.empty()) { if (! hasBars && ! bars.back().empty()) bars.emplace_back(); bars.back().push_back (word); word.clear(); } };
    for (char ch : text)
    {
        if (ch == '|')                                                     { endWord(); if (! bars.back().empty()) bars.emplace_back(); }
        else if (ch == ' ' || ch == ',' || ch == '\t' || ch == '\n')        endWord();
        else                                                               word += ch;
    }
    endWord();

    Progression out;
    for (const auto& bar : bars)
    {
        if (bar.empty()) continue;
        if ((double) bar.size() > beatsPerBar)
        {
            error = "More chords than beats in a bar";
            return {};
        }

        // Shared evenly in whole beats, the first ones getting any left over
        const int each = (int) beatsPerBar / (int) bar.size(), over = (int) beatsPerBar % (int) bar.size();
        for (size_t i = 0; i < bar.size(); ++i)
        {
            const double beats = each + ((int) i < over ? 1 : 0);
            if (bar[i] == "%" && ! out.empty())
            {
                out.back().beats += beats;
                continue;
            }
            Chord c;
            if (! readChord (bar[i], c))
            {
                error = "\"" + bar[i] + "\" isn't a chord it knows";
                return {};
            }
            c.beats = beats;
            out.push_back (c);
        }
        if (out.size() > mostChords || beatsIn (out) > mostBeats)
        {
            error = "That's too long";
            return {};
        }
    }
    if (out.empty()) error = "Type some chords, e.g. Am F C G";
    return out;
}

/** As it would be typed: each bar's chords or, if they don't share it evenly, its beats, a chord held on as "%". */
inline std::string writeChords (const Progression& loop, const Home& home, double beatsPerBar)
{
    struct Piece { std::string name; int beats; };
    std::vector<std::vector<Piece>> bars { {} };
    const int bar = std::max (1, (int) beatsPerBar);
    int inBar = 0;
    for (const auto& c : loop)
    {
        auto name = nameOf (c, home);
        for (int left = std::max (1, (int) std::lround (c.beats)); left > 0;)
        {
            if (inBar == bar) { bars.emplace_back(); inBar = 0; }
            const int now = std::min (left, bar - inBar);
            bars.back().push_back ({ name, now });
            name = "%";
            left -= now;
            inBar += now;
        }
    }

    std::string out;
    const bool barEach = inBar == bar && std::all_of (bars.begin(), bars.end(), [] (const auto& b) { return b.size() == 1; });
    for (const auto& b : bars)
    {
        bool even = true;
        for (size_t i = 0; i < b.size(); ++i) even = even && b[i].beats == bar / (int) b.size() + ((int) i < bar % (int) b.size() ? 1 : 0);
        if (! barEach && ! out.empty()) out += " |";
        for (const auto& p : b)
            for (int i = 0; i < (even ? 1 : p.beats); ++i)
                out += (out.empty() ? "" : " ") + (i == 0 ? p.name : "%");
    }
    return ! barEach && bars.size() == 1 ? out + " |" : out;
}
}
