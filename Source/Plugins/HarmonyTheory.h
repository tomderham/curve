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

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

#pragma clang fp contract(off)      // the same scores on every Mac

/**
    Chords, keys, their names, and how chords are voiced, for Harmony Ideas (see HarmonyEngine.h).
    Notes are pitch classes from C, or MIDI notes; sets of them are 12-bit masks.
*/
namespace Harmony
{
using Notes = unsigned;

inline int wrap (int n) noexcept                   { return ((n % 12) + 12) % 12; }
inline Notes bit (int note) noexcept               { return 1u << wrap (note); }
inline bool within (Notes a, Notes b) noexcept     { return (a & ~b) == 0; }
inline int count (Notes n) noexcept                { return __builtin_popcount (n); }

//==============================================================================
enum class Family { major, minor, dominant, altered, suspended, augmented, diminished, halfDiminished, open };

enum Quality { triad, minorTriad, sixth, sixNine, addNine, major7, major9, minor7, minor9, minor11, minor6, minorMajor7, seven, nine, thirteen,
               sevenFlat9, sevenSharp9, nineSharp11, nineSus, thirteenSus, augmented, augmented7, thirteenFlat9, major7Sharp11, minorAdd9, sevenSus,
               minorFourths, minorSixNine, sus2, sus4, sevenSharp5Sharp9, fifth, diminished7, halfDiminished7, diminishedTriad, numQualities };

struct QualityInfo
{
    const char* id;                 // in the data
    const char* suffix;             // on a chart
    std::vector<int> tones, upper;  // from the root: all of them, and those played above the bass
    Family family;
};

inline const QualityInfo& infoFor (int quality)
{
    using F = Family;
    static const std::array<QualityInfo, numQualities> table { {
        { "", "", { 0,4,7 }, { 0,4,7 }, F::major },                              { "m", "m", { 0,3,7 }, { 0,3,7 }, F::minor },
        { "6", "6", { 0,4,7,9 }, { 0,4,7,9 }, F::major },                        { "69", "6/9", { 0,2,4,7,9 }, { 2,4,7,9 }, F::major },
        { "add9", "add9", { 0,2,4,7 }, { 0,2,4,7 }, F::major },                  { "M7", "maj7", { 0,4,7,11 }, { 0,4,7,11 }, F::major },
        { "M9", "maj9", { 0,2,4,7,11 }, { 2,4,7,11 }, F::major },                { "m7", "m7", { 0,3,7,10 }, { 0,3,7,10 }, F::minor },
        { "m9", "m9", { 0,2,3,7,10 }, { 2,3,7,10 }, F::minor },                  { "m11", "m11", { 0,2,3,5,7,10 }, { 2,3,5,10 }, F::minor },
        { "m6", "m6", { 0,3,7,9 }, { 0,3,7,9 }, F::minor },                      { "mM7", "m(maj7)", { 0,3,7,11 }, { 0,3,7,11 }, F::minor },
        { "7", "7", { 0,4,7,10 }, { 0,4,7,10 }, F::dominant },                   { "9", "9", { 0,2,4,7,10 }, { 2,4,7,10 }, F::dominant },
        { "13", "13", { 0,2,4,7,9,10 }, { 2,4,9,10 }, F::dominant },             { "7b9", "7b9", { 0,1,4,7,10 }, { 1,4,7,10 }, F::altered },
        { "7#9", "7#9", { 0,3,4,7,10 }, { 3,4,7,10 }, F::altered },              { "9#11", "9#11", { 0,2,4,6,10 }, { 2,4,6,10 }, F::dominant },
        { "9sus", "9sus4", { 0,2,5,7,10 }, { 2,5,7,10 }, F::suspended },         { "13sus", "13sus4", { 0,2,5,9,10 }, { 2,5,9,10 }, F::suspended },
        { "+", "aug", { 0,4,8 }, { 0,4,8 }, F::augmented },                      { "7#5", "7#5", { 0,4,8,10 }, { 0,4,8,10 }, F::altered },
        { "13b9", "13b9", { 0,1,4,7,9,10 }, { 1,4,9,10 }, F::altered },          { "M7#11", "maj7#11", { 0,4,6,7,11 }, { 4,6,7,11 }, F::major },
        { "madd9", "m(add9)", { 0,2,3,7 }, { 0,2,3,7 }, F::minor },              { "7sus", "7sus4", { 0,5,7,10 }, { 0,5,7,10 }, F::suspended },
        { "m7q", "m11", { 0,3,5,7,10 }, { 3,5,7,10 }, F::minor },                { "m69", "m6/9", { 0,2,3,7,9 }, { 2,3,7,9 }, F::minor },
        { "sus2", "sus2", { 0,2,7 }, { 0,2,7 }, F::suspended },                  { "sus4", "sus4", { 0,5,7 }, { 0,5,7 }, F::suspended },
        { "7#5#9", "7#5#9", { 0,3,4,8,10 }, { 3,4,8,10 }, F::altered },          { "5", "5", { 0,7 }, { 0,7 }, F::open },
        { "dim7", "dim7", { 0,3,6,9 }, { 0,3,6,9 }, F::diminished },             { "hd7", "m7b5", { 0,3,6,10 }, { 0,3,6,10 }, F::halfDiminished },
        { "dim", "dim", { 0,3,6 }, { 0,3,6 }, F::diminished } } };
    return table[(size_t) quality];
}

/** From its id in the data, or -1. */
inline int qualityFrom (const std::string& id)
{
    for (int q = 0; q < numQualities; ++q)
        if (id == infoFor (q).id)
            return q;
    return -1;
}

inline bool isDominant (int quality)               { const auto f = infoFor (quality).family; return f == Family::dominant || f == Family::altered; }
inline bool isMajorSeventh (int quality) noexcept  { return quality == major7 || quality == major9 || quality == major7Sharp11; }

//==============================================================================
enum class Voicing { plain, fourths, cluster };

struct Chord
{
    int root = 0, quality = triad;
    double beats = 4.0;
    int bass = -1;                  // if it isn't the root
    bool isNew = false;             // not in what was played
    Voicing voicing = Voicing::plain;

    int low() const noexcept        { return bass < 0 ? root : bass; }
    Family family() const           { return infoFor (quality).family; }
    Notes notes() const
    {
        Notes n = bit (low());
        for (int i : infoFor (quality).tones) n |= bit (root + i);
        return n;
    }

    Chord with (int newQuality) const           { auto c = *this; c.quality = newQuality; return c; }
    Chord lasting (double newBeats) const       { auto c = *this; c.beats = newBeats; return c; }
    Chord over (int newBass) const              { auto c = *this; c.bass = newBass; return c; }
    Chord markedNew (bool shouldBe = true) const    { auto c = *this; c.isNew = shouldBe; return c; }

    bool operator== (const Chord& o) const noexcept
    {
        return root == o.root && quality == o.quality && std::equal_to<double>() (beats, o.beats) && bass == o.bass && isNew == o.isNew && voicing == o.voicing;
    }
    bool operator!= (const Chord& o) const noexcept   { return ! operator== (o); }
};

using Progression = std::vector<Chord>;
constexpr double mostBeats = 224.0;            // of a loop
constexpr size_t mostChords = 64;

inline double beatsIn (const Progression& p)      { double t = 0.0; for (const auto& c : p) t += c.beats; return t; }

/** Leaves the last of one that's more than a loop can have, a lone chord in whole bars. Whether it was. */
inline bool keepWithinLimits (Progression& p, double beatsPerBar)
{
    size_t first = 0;
    double beats = beatsIn (p);
    while (first + 1 < p.size() && (p.size() - first > mostChords || beats > mostBeats)) beats -= p[first++].beats;
    p.erase (p.begin(), p.begin() + (std::ptrdiff_t) first);
    const bool isTooLong = ! p.empty() && beats > mostBeats;
    if (isTooLong) p.back().beats = std::floor (mostBeats / beatsPerBar) * beatsPerBar;
    return first > 0 || isTooLong;
}

//==============================================================================
enum class Mode { major, minor, dorian, mixolydian, lydian, phrygian, harmonicMinor, blues };

inline Notes notesOf (Mode m, int tonic)
{
    static const std::array<std::array<int, 7>, 8> scales { { { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 }, { 0,2,3,5,7,9,10 }, { 0,2,4,5,7,9,10 }, { 0,2,4,6,7,9,11 },
                                                             { 0,1,3,5,7,8,10 }, { 0,2,3,5,7,8,11 }, { 0,2,4,5,7,9,10 } } };
    Notes n = 0;
    for (int i : scales[(size_t) m]) n |= bit (tonic + i);
    return n;
}

inline const char* nameOf (Mode m)
{
    static const char* const names[] { "major", "minor", "Dorian", "Mixolydian", "Lydian", "Phrygian", "harmonic minor", "blues" };
    return names[(int) m];
}

/** A key: its tonic and mode. */
struct Home
{
    int tonic = 0;
    Mode mode = Mode::major;

    bool isMinor() const noexcept       { return mode == Mode::minor || mode == Mode::dorian || mode == Mode::phrygian || mode == Mode::harmonicMinor; }
    Notes scale() const                 { return notesOf (mode, tonic); }
    int relative() const noexcept       { return isMinor() ? wrap (tonic + 3) : tonic; }     // the major key its moves are told in

    /** The major key of the same notes, which its chords are named in. */
    int majorKey() const noexcept
    {
        static constexpr int up[] { 0, 3, 10, 5, 7, 8, 3, 5 };
        return wrap (tonic + up[(int) mode]);
    }

    bool operator== (const Home& o) const noexcept    { return tonic == o.tonic && mode == o.mode; }
    bool operator!= (const Home& o) const noexcept    { return ! operator== (o); }
};

inline Home homeAt (int tonic, bool minor = false)     { return { wrap (tonic), minor ? Mode::minor : Mode::major }; }

/** The mode on the same tonic, other than home's, that has these notes, the usual ones first; false if none has. */
inline bool findMode (Notes notes, const Home& home, Mode& found)
{
    static const std::vector<Mode> fromMajor { Mode::minor, Mode::dorian, Mode::mixolydian, Mode::phrygian, Mode::lydian, Mode::harmonicMinor },
                                   fromMinor { Mode::major, Mode::dorian, Mode::harmonicMinor, Mode::phrygian, Mode::minor, Mode::mixolydian, Mode::lydian };
    for (auto m : home.isMinor() ? fromMinor : fromMajor)
        if (m != home.mode && within (notes, notesOf (m, home.tonic)))
        {
            found = m;
            return true;
        }
    return false;
}

//==============================================================================
// Names, by place on the line of fifths
namespace Names
{
    inline const std::vector<std::string>& line()
    {
        static const std::vector<std::string> names { "Fb", "Cb", "Gb", "Db", "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#", "G#", "D#", "A#" };
        return names;
    }

    /** Where a note is on it, as the key spells it. */
    inline int placeOf (int note, const Home& home, bool leads = false)
    {
        int f = home.majorKey() * 7 % 12;
        if (f > (home.isMinor() ? 5 : 6)) f -= 12;
        const int low = f - (leads ? 1 : 5);
        const int p = low + wrap (note * 7 - low);
        return (p > 10 ? p - 12 : p < -8 ? p + 12 : p) + 8;
    }

    /** How far a chord's note is from its root on it; -100 for one that's named by the key instead. */
    inline int fifthsTo (int interval)
    {
        static constexpr int fifths[] { 0, -100, 2, -3, 4, -100, -100, 1, 8, 3, -2, 5 };
        return fifths[wrap (interval)];
    }

    /** Any place, double sharps and flats too. */
    inline std::string fromC (int fifths)
    {
        const int n = fifths + 1, accidentals = n >= 0 ? n / 7 : -((-n + 6) / 7);
        return std::string (1, "FCGDAEB"[n - 7 * accidentals]) + std::string ((size_t) std::abs (accidentals), accidentals > 0 ? '#' : 'b');
    }
}

inline std::string spell (int note, const Home& home, bool leads = false)    { return Names::line()[(size_t) Names::placeOf (note, home, leads)]; }

/** A chord's note by its place in the chord: E's major third is G#, never Ab. */
inline std::string toneOf (int root, int interval, const Home& home)
{
    if (Names::fifthsTo (interval) == -100)     // one it has no place for
        return spell (wrap (root + interval), home);
    const int size = (int) Names::line().size(), p = Names::placeOf (root, home) + Names::fifthsTo (interval);
    return Names::line()[(size_t) (p >= size ? p - 12 : p < 0 ? p + 12 : p)];
}

inline std::string rootName (const Chord& c, const Home& home)
{
    // A tritone substitute is named as the flat second of where it goes, e.g. Gb9#11 to F
    if (c.quality == nineSharp11)
        if (const int p = Names::placeOf (c.root - 1 + 12, home) - 5; p >= 0)
            return Names::line()[(size_t) p];
    return spell (c.root, home, c.family() == Family::diminished || c.family() == Family::halfDiminished);
}

inline std::string nameOf (const Chord& c, const Home& home)
{
    const auto n = rootName (c, home) + infoFor (c.quality).suffix;
    if (c.low() == c.root) return n;
    const int interval = wrap (c.low() - c.root);
    return n + "/" + (Names::fifthsTo (interval) > -100 ? toneOf (c.root, interval, home) : spell (c.low(), home));
}

/** Any note of a chord, as its place in the chord spells it. */
inline std::string noteName (const Chord& c, int interval, const Home& home)
{
    const auto& tones = infoFor (c.quality).tones;
    const auto family = c.family();
    const bool third = std::find (tones.begin(), tones.end(), 4) != tones.end();
    static constexpr int usual[] { 0, -5, 2, -3, 4, -1, -6, 1, -4, 3, -2, 5 };
    const int i = wrap (interval);
    int fifths = usual[i];
    if (i == 3 && third) fifths = 9;
    if (i == 6 && third) fifths = 6;
    if (i == 9 && family == Family::diminished) fifths = -9;
    if (i == 8 && (c.quality == augmented || c.quality == augmented7 || c.quality == sevenSharp5Sharp9)) fifths = 8;

    const auto root = rootName (c, home);
    const auto& line = Names::line();
    return Names::fromC ((int) (std::find (line.begin(), line.end(), root) - line.begin()) - 8 + fifths);
}

//==============================================================================
using Shape = std::array<int, 4>;       // four notes above the bass, lowest first

inline double distance (const Shape& a, const Shape& b) noexcept
{
    int sum = 0;
    for (size_t i = 0; i < 4; ++i) sum += std::abs (a[i] - b[i]);
    return sum + 0.7 * std::max (0, std::abs (a[3] - b[3]) - 2);
}

inline double costOf (const Shape& v) noexcept
{
    return 0.12 * std::abs ((v[0] + v[1] + v[2] + v[3]) / 4.0 - 64.5) + 0.05 * std::max (0, v[3] - v[0] - 12);
}

inline Notes topTwo (const Shape& v) noexcept    { return bit (v[2]) | bit (v[3]); }

/** Finds how to play chords, keeping what it's worked out. For one thread at a time. */
class Voicer
{
public:
    const std::vector<Shape>& shapesFor (int root, int quality, Voicing voicing = Voicing::plain)
    {
        auto& kept = cache[(size_t) (((int) voicing * numQualities + quality) * 12 + root)];
        if (! kept.done)
        {
            kept.shapes = make (root, quality, infoFor (quality).upper, voicing);
            kept.done = true;
        }
        return kept.shapes;
    }

    /** Over a bass that isn't its root, a chord that leaves the root to the bass has it above instead of the
        note the bass has, or the one it can best do without. */
    const std::vector<Shape>& shapesFor (const Chord& c)
    {
        auto upper = infoFor (c.quality).upper;
        const auto find = [&upper] (int interval) { return std::find (upper.begin(), upper.end(), interval); };
        if (c.low() == c.root || find (0) != upper.end()) return shapesFor (c.root, c.quality, c.voicing);

        auto spare = find (wrap (c.low() - c.root));
        if (spare == upper.end()) spare = find (7);
        if (spare == upper.end()) spare = upper.begin();       // its ninth
        const auto place = (int) (spare - upper.begin());
        auto& kept = rooted[(((int) c.voicing * numQualities + c.quality) * 12 + c.root) * 4 + place];
        if (! kept.done)
        {
            *spare = 0;
            kept.shapes = make (c.root, c.quality, upper, c.voicing);
            kept.done = true;
        }
        return kept.shapes.empty() ? shapesFor (c.root, c.quality, c.voicing) : kept.shapes;
    }

    /** The voicings that move least from chord to chord, the last to the first too, and how far that is
        on average; with a pair of notes on top throughout, if there's one. False if there's no way. */
    bool voice (const Progression& prog, Notes top, std::vector<Shape>& result, double& cost)
    {
        const size_t n = prog.size();
        std::vector<std::vector<Shape>> options (n);
        for (size_t i = 0; i < n; ++i)
        {
            const auto& all = shapesFor (prog[i]);
            if (top != 0)
                std::copy_if (all.begin(), all.end(), std::back_inserter (options[i]), [top] (const Shape& v) { return topTwo (v) == top; });
            if (options[i].empty()) options[i] = all;
            if (options[i].empty()) return false;
        }

        auto firsts = options[0];
        std::stable_sort (firsts.begin(), firsts.end(), [] (const Shape& a, const Shape& b) { return costOf (a) < costOf (b); });
        if (firsts.size() > 14) firsts.resize (14);

        // Of equally good ways, the lowest, chord by chord, so there's always one answer
        std::vector<std::vector<double>> total (n);
        std::vector<std::vector<int>> from (n);
        const auto pathTo = [&] (size_t at, int place)
        {
            std::vector<int> path (at + 1);
            for (size_t i = at + 1; i-- > 0;) { path[i] = place; if (i > 0) place = from[i][(size_t) place]; }
            return path;
        };

        double best = std::numeric_limits<double>::infinity();
        for (const auto& first : firsts)
        {
            total[0] = { 0.0 };
            for (size_t i = 1; i < n; ++i)
            {
                const auto& here = options[i];
                total[i].assign (here.size(), 0.0);
                from[i].assign (here.size(), 0);
                for (size_t v = 0; v < here.size(); ++v)
                {
                    const double own = costOf (here[v]);
                    double least = std::numeric_limits<double>::infinity();
                    int place = -1;
                    for (size_t u = 0; u < total[i - 1].size(); ++u)
                    {
                        const auto& before = i == 1 ? first : options[i - 1][u];
                        const double t = total[i - 1][u] + distance (before, here[v]) + own;
                        if (t < least || (std::equal_to<double>() (t, least) && pathTo (i - 1, (int) u) < pathTo (i - 1, place)))
                        {
                            least = t;
                            place = (int) u;
                        }
                    }
                    total[i][v] = least;
                    from[i][v] = place;
                }
            }

            for (size_t v = 0; v < total[n - 1].size(); ++v)
            {
                const auto& last = n == 1 ? first : options[n - 1][v];
                if (const double t = total[n - 1][v] + distance (last, first); t < best)
                {
                    best = t;
                    const auto path = pathTo (n - 1, (int) v);
                    result.assign (n, first);
                    for (size_t i = 1; i < n; ++i) result[i] = options[i][(size_t) path[i]];
                }
            }
        }
        cost = best / (double) n;
        return true;
    }

    /** One shape for every chord, each time moved the shorter way that keeps it on the keyboard. */
    bool voiceInParallel (const Progression& prog, std::vector<Shape>& result, double& cost)
    {
        const double n = (double) prog.size();
        double best = std::numeric_limits<double>::infinity();
        for (const auto& v : shapesFor (prog[0].root, prog[0].quality))
        {
            int at = 0;
            std::vector<Shape> all { v };
            for (size_t i = 1; i < prog.size(); ++i)
            {
                const int up = at + wrap (prog[i].root - prog[i - 1].root), down = up - 12;
                const auto off = [&v] (int d) { return ! (52 <= v[0] + d && v[3] + d <= 79); };
                at = std::make_pair (off (down), std::abs (down)) < std::make_pair (off (up), std::abs (up)) ? down : up;
                auto moved = v;
                for (auto& note : moved) note += at;
                all.push_back (moved);
            }
            if (std::any_of (all.begin(), all.end(), [] (const Shape& s) { return s[0] < 52 || s[3] > 79; }))
                continue;

            double shapes = 0.0;
            int moves = 0;
            for (size_t i = 0; i < all.size(); ++i)
            {
                shapes += costOf (all[i]);
                moves += std::abs (all[i][0] - all[(i + 1) % all.size()][0]);
            }
            if (const double c = shapes / n + moves / n; c < best)
            {
                best = c;
                result = all;
            }
        }
        cost = best;
        return std::isfinite (best);
    }

private:
    struct Kept { bool done = false; std::vector<Shape> shapes; };
    std::array<Kept, 3 * numQualities * 12> cache;
    std::map<int, Kept> rooted;

    static std::vector<Shape> make (int root, int quality, const std::vector<int>& upper, Voicing voicing)
    {
        std::vector<std::vector<int>> sets;
        if (upper.size() == 4)      sets = { upper };
        else if (upper.size() == 2) sets = { { upper[0], upper[1], upper[0], upper[1] } };
        else                        sets = { { upper[0], upper[1], upper[2], upper[0] }, { upper[0], upper[1], upper[2], upper[2] } };

        const bool flat9 = quality == sevenFlat9 || quality == thirteenFlat9;
        std::vector<Shape> out;
        const auto notesFor = [root] (int interval)
        {
            std::vector<int> notes;
            for (int n = 53; n < 77; ++n) if (n % 12 == wrap (root + interval)) notes.push_back (n);
            return notes;
        };

        for (const auto& set : sets)
            for (int a : notesFor (set[0])) for (int b : notesFor (set[1])) for (int c : notesFor (set[2])) for (int d : notesFor (set[3]))
            {
                Shape v { a, b, c, d };
                std::sort (v.begin(), v.end());
                const std::array<int, 3> gaps { v[1] - v[0], v[2] - v[1], v[3] - v[2] };
                const auto how = [&gaps] (auto&& test) { return std::count_if (gaps.begin(), gaps.end(), test); };
                if (how ([] (int g) { return g < 1 || g > 9; }) > 0 || v[3] - v[0] > (quality == fifth ? 19 : 17) || gaps[2] == 1 || how ([] (int g) { return g == 1; }) > 1)
                    continue;
                bool harsh = false;
                for (size_t i = 0; i < 4; ++i) for (size_t j = i + 1; j < 4; ++j) harsh = harsh || (! flat9 && v[j] - v[i] == 13);
                if (harsh || (gaps[0] < 3 && v[0] < 57)) continue;
                if (voicing == Voicing::fourths && (how ([] (int g) { return g < 4 || g > 6; }) > 0 || how ([] (int g) { return g == 4; }) >= 2)) continue;
                if (voicing == Voicing::cluster && (how ([] (int g) { return g < 3; }) < 2 || v[3] - v[0] > 9)) continue;
                out.push_back (v);
            }
        std::sort (out.begin(), out.end());
        out.erase (std::unique (out.begin(), out.end()), out.end());
        return out;
    }
};
}
