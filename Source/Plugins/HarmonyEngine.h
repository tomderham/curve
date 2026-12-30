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

#include <cstdlib>
#include <functional>
#include <set>

/**
    Harmony Ideas: given a progression going round, suggests where to take it. General moves (borrow a
    chord, slide in from above, change key by a shared chord) make candidates, and so do moves and loops
    that belong to a genre. Each is voiced and scored, against what the move usually scores so that none
    is offered to every song, and the best few that differ are picked.

    The genres, their moves and their habits are data (Assets/HarmonyIdeas.txt).
*/
namespace Harmony
{
enum class Kind { color, swap, go };
enum class Near { familiar, mixed, surprising };

/** What a new section's for. */
enum class Section { any, preChorus, chorus, bridge, ending };

struct Idea
{
    Kind kind = Kind::swap;
    std::string family, title, why;
    Progression prog;
    Home home;
    Progression lead;               // for a new section: the chords that lead there, in place of the loop's end,
    bool goesStraight = false;      // or it's in another key with none
    std::vector<Shape> shapes;      // how each chord's played, above its bass

    // For a new section: whether its chords are new, or it leaves from the middle of the loop, or it's the
    // loop's own chords with another start, or other chords of its key
    enum class From { fresh, middle, own, inKey };
    From from = From::fresh;
    double far = 0.0, score = 0.0;
    int order = 0;                  // among its kind, the best first

    // For choosing
    Notes top = 0;                                  // two notes held on top throughout
    const std::vector<std::string>* styles = nullptr;    // the genres whose own it is
    double common = 0.0, kept = 0.0;
    bool parallel = false;                          // one shape, moved in one piece
    int lineAt = -1;                                // where a moving voice starts, its steps from the root,
    std::vector<int> line;                          // and whether it lands in the next chord
    bool lineLands = false;
};

//==============================================================================
inline std::vector<std::string> splitText (const std::string& text, char at)
{
    std::vector<std::string> parts;
    size_t from = 0;
    for (size_t to; (to = text.find (at, from)) != std::string::npos; from = to + 1) parts.push_back (text.substr (from, to - from));
    parts.push_back (text.substr (from));
    return parts;
}

inline bool startsWith (const std::string& text, const char* start)    { return text.rfind (start, 0) == 0; }

struct Genre
{
    std::string name, group;
    double richness = 1.0;          // 0 plain chords, 1 sevenths, 2 ninths and more
    std::vector<double> rhythm;     // where in a bar its chords are played, in beats
};

/** A step of a loop: how far above home its chord is, and M major, m minor or d diminished. */
using Step = std::pair<int, char>;
using Loop = std::vector<Step>;

struct Data
{
    struct Part { int degree; int quality; double beats; int bass; };       // quality -1: a triad as home is; bass -1: the root
    struct Move { std::string family, title; Kind kind; std::string on; std::vector<std::string> styles; std::vector<Part> parts; std::string why; };
    struct Habits
    {
        struct Known { Loop loop; double share, lift; };
        std::vector<Known> loops;
        std::map<std::pair<Step, Step>, double> steps;
    };

    std::vector<Genre> genres;
    std::map<std::string, std::set<std::string>> also;              // the general moves that suit a genre
    std::vector<Move> moves;
    std::map<std::string, double> usual;
    std::map<std::string, std::array<Habits, 2>> habits;            // major, minor

    /** From the text of Assets/HarmonyIdeas.txt. False if it isn't that. */
    bool read (const std::string& text)
    {
        *this = {};
        Habits* current = nullptr;
        const auto number = [] (const std::string& s) { return std::strtod (s.c_str(), nullptr); };
        const auto loopFrom = [] (const std::string& s)
        {
            Loop loop;
            for (const auto& x : splitText (s, ' ')) if (x.size() > 1) loop.emplace_back (std::atoi (x.c_str()), x.back());
            return loop;
        };

        for (const auto& row : splitText (text, '\n'))
        {
            const auto f = splitText (row, '\t');
            if (f[0] == "genre" && f.size() == 5)
            {
                Genre g { f[1], f[2], number (f[3]), {} };
                for (const auto& at : splitText (f[4], ',')) g.rhythm.push_back (number (at));
                genres.push_back (std::move (g));
            }
            else if (f[0] == "also" && f.size() == 3)
            {
                for (const auto& family : splitText (f[2], ' ')) also[f[1]].insert (family);
            }
            else if (f[0] == "move" && f.size() == 8)
            {
                Move m { f[1], f[2], f[3] == "Go" ? Kind::go : Kind::swap, f[4], splitText (f[5], '|'), {}, f[7] };
                for (const auto& part : splitText (f[6], ';'))
                {
                    const auto p = splitText (part, ',');
                    if (p.size() < 3) return false;
                    const int quality = p[1] == "*" ? -1 : qualityFrom (p[1]);
                    if (quality < 0 && p[1] != "*") return false;
                    m.parts.push_back ({ std::atoi (p[0].c_str()), quality, number (p[2]), p.size() > 3 ? std::atoi (p[3].c_str()) : -1 });
                }
                moves.push_back (std::move (m));
            }
            else if (f[0] == "usual" && f.size() == 3)                          usual[f[1]] = number (f[2]);
            else if (f[0] == "habits" && f.size() == 4)                         current = &habits[f[1]][f[2] == "minor" ? 1 : 0];
            else if (f[0] == "loop" && f.size() == 4 && current != nullptr)     current->loops.push_back ({ loopFrom (f[1]), number (f[2]), number (f[3]) });
            else if (f[0] == "step" && f.size() == 3 && current != nullptr)
            {
                if (const auto s = loopFrom (f[1]); s.size() == 2) current->steps[{ s[0], s[1] }] = number (f[2]);
            }
        }
        return ! genres.empty() && ! moves.empty() && ! habits.empty();
    }
};

//==============================================================================
struct Request
{
    Progression loop;               // as it's played, in beats
    Home home;
    double beatsPerBar = 4.0;       // quarter notes
    std::string genre = "any";
    Near near = Near::mixed;
    Section section = Section::any;
    double richness = 1.0;
    std::array<int, 3> wanted { 1, 4, 2 };      // of each kind
};

class Engine
{
public:
    explicit Engine (const Data& d) : data (d) {}

    /** Called now and then as it works: if it returns true, ideas() gives up. */
    std::function<bool()> shouldStop;

    /** One chord alone, or a loop of a bar or two, gone round until it's four bars. */
    static Progression normal (Progression loop, double bar)
    {
        if (loop.size() == 1 && loop[0].beats > bar)
        {
            // Whole bars, and what's left over
            const auto chord = loop[0];
            const double left = std::fmod (chord.beats, bar);
            loop = Progression ((size_t) (chord.beats / bar), chord.lasting (bar));
            if (! isZero (left)) loop.push_back (chord.lasting (left));
        }
        for (double t = beatsIn (loop); t > 0.0 && t < 4 * bar && isZero (std::fmod (4 * bar, t)); t = beatsIn (loop))
        {
            const auto once = loop;
            loop.insert (loop.end(), once.begin(), once.end());
        }
        return loop;
    }

    /** How rich a loop's chords are, on a genre's scale, for ideas that suit any. */
    static double richnessOf (const Progression& loop)
    {
        double sevenths = 0.0, ninths = 0.0;
        for (const auto& c : loop)
        {
            const auto size = infoFor (c.quality).tones.size();
            if (size > 3) sevenths += c.beats;
            if (size > 4) ninths += c.beats;
        }
        const double total = std::max (1.0, beatsIn (loop));
        return ninths > 0.4 * total ? 1.5 : sevenths > 0.4 * total ? 1.0 : 0.0;
    }

    /** The loop, its end given to the chords that lead on. */
    static Progression merged (Progression loop, const Progression& lead)
    {
        double cut = beatsIn (lead);
        while (cut > 0.0 && ! loop.empty())
        {
            const auto c = loop.back();
            loop.pop_back();
            if (c.beats > cut) loop.push_back (c.lasting (c.beats - cut));
            cut -= c.beats;
        }
        loop.insert (loop.end(), lead.begin(), lead.end());
        return loop;
    }

    /** The best few of each kind, no two alike, each kind from the nearest to what's played to the farthest. */
    std::vector<Idea> ideas (const Request& request)
    {
        req = request;
        start = req.loop;
        home = req.home;
        bar = req.beatsPerBar;
        scale = home.scale();
        level = req.richness;
        if (start.empty() || ! (beatsIn (start) > 0.0)) return {};

        std::vector<Idea> result;
        std::map<std::string, int> used;
        for (auto kind : { Kind::color, Kind::swap, Kind::go })
        {
            made.clear();
            if (kind == Kind::color) colorMoves();
            if (kind == Kind::swap)  swapMoves();
            if (kind == Kind::go)    goMoves();
            if (kind == Kind::swap && req.near != Near::surprising) staples();

            std::vector<Idea> pool;
            for (auto& idea : made)
            {
                if (shouldStop != nullptr && shouldStop()) return {};
                idea.prog = wholeBeats (idea.prog);
                idea.lead = wholeBeats (idea.lead);
                if (judge (idea))
                {
                    rate (idea);
                    if (kind == Kind::go && req.section != Section::any)
                    {
                        const double suited = suits (idea);
                        if (suited <= 0.0) continue;
                        idea.score += suited;
                    }
                    pool.push_back (std::move (idea));
                }
            }
            pick (pool, kind, used, result);
        }
        return result;
    }

    /** A chord with its seventh, or more, as rich as asked for, keeping to the key where it's in the key. */
    Chord dress (const Chord& c, const Chord* next, const Home& key, double richness) const
    {
        const auto isAt = [] (double a, double b) { return std::abs (a - b) < 1.0e-9; };
        const int degree = wrap (c.root - key.tonic);
        if (isAt (richness, 0) || c.low() != c.root || c.voicing != Voicing::plain) return c;
        bool rich = richness >= 2;
        if (isAt (richness, 1.25)) rich = degree == 0 && c.quality != seven;       // the color kept for home and the four
        if (isAt (richness, 1.5))  rich = (degree == 0 || degree == 5) && c.quality != seven;

        if (key.mode == Mode::blues && (c.quality == triad || c.quality == seven) && (degree == 0 || degree == 5 || degree == 7))
            return c.with (! rich ? seven : degree != 5 ? thirteen : nine);

        const auto notes = key.scale();
        const auto inKey = [&] (int i) { return within (bit (c.root + i), notes); };
        const auto& tones = infoFor (c.quality).tones;
        const bool outside = std::any_of (tones.begin(), tones.end(), [&] (int i) { return ! inKey (i); });

        if (c.quality == triad || c.quality == major7 || c.quality == seven)
        {
            if (c.quality == seven || (c.quality == triad && inKey (10) && ! inKey (11)))
            {
                const bool toMinor = next != nullptr && (next->family() == Family::minor || next->family() == Family::halfDiminished) && wrap (next->root - c.root) == 5;
                return c.with (! rich ? seven : toMinor && outside ? sevenSharp9 : inKey (9) && inKey (2) ? thirteen : nine);
            }
            return c.with (rich && (outside || inKey (2)) ? major9 : major7);
        }
        if (c.quality == minorTriad || c.quality == minor7)
            return c.with (rich && (outside || inKey (2)) ? minor9 : minor7);
        return c;
    }

    Progression dressed (const Progression& prog, const Home& key, double richness) const
    {
        auto out = prog;
        for (size_t i = 0; i < prog.size(); ++i) out[i] = dress (prog[i], &prog[(i + 1) % prog.size()], key, richness);
        return out;
    }

    /** How to play a progression: the voicings that move least. */
    std::vector<Shape> shapesFor (const Progression& prog)
    {
        std::vector<Shape> shapes;
        double cost = 0.0;
        if (! prog.empty()) voicer.voice (prog, 0, shapes, cost);
        return shapes;
    }

private:
    const Data& data;
    Voicer voicer;
    Request req;
    Progression start;
    Home home;
    Notes scale = 0;
    double bar = 4.0, level = 1.0;
    std::vector<Idea> made;

    static bool isZero (double x)                          { return std::abs (x) < 1.0e-9; }
    static bool same (double a, double b)                  { return isZero (a - b); }
    static int up (const Chord& from, const Chord& to)     { return wrap (to.root - from.root); }
    static bool isOne (const std::string& x, std::initializer_list<const char*> of)    { return std::any_of (of.begin(), of.end(), [&x] (const char* o) { return x == o; }); }
    static bool isAny (int x, std::initializer_list<int> of)    { return std::find (of.begin(), of.end(), x) != of.end(); }
    std::string S (int note, bool leads = false) const     { return spell (note, home, leads); }
    std::string N (const Chord& c) const                   { return nameOf (c, home); }
    size_t n() const                                       { return start.size(); }
    Chord at (int degree, int quality, double beats = 4.0) const    { return { wrap (home.tonic + degree), quality, beats }; }

    Idea& add (Kind kind, std::string family, std::string title, std::string why, Progression prog, const Home& key)
    {
        Idea i;
        i.kind = kind;
        i.family = std::move (family);
        i.title = std::move (title);
        i.why = std::move (why);
        i.prog = std::move (prog);
        i.home = key;
        made.push_back (std::move (i));
        return made.back();
    }

    static std::string joined (const std::vector<std::string>& parts)
    {
        std::string out;
        for (const auto& p : parts) out += (out.empty() ? "" : " \xe2\x80\x93 ") + p;
        return out;
    }

    Progression marked (Progression prog) const
    {
        for (auto& c : prog)
            c.isNew = std::none_of (start.begin(), start.end(), [&c] (const Chord& o) { return o.root == c.root && o.family() == c.family(); });
        return prog;
    }

    /** In bars of five or seven, changes fall on the beat. */
    Progression wholeBeats (Progression prog) const
    {
        if (! same (bar, 5) && ! same (bar, 7)) return prog;
        double t = 0.0;
        int was = 0;
        for (auto& c : prog)
        {
            t += c.beats;
            const int now = (int) (t + 0.5);
            c.beats = now - was;
            was = now;
        }
        return prog;
    }

    /** Fills in {0} a chord, {r0} its root, {b0} its bass, {n0,4} its note that far up, {B} every bass, {T} and {home} home, {R} the relative major. */
    static std::string worded (const std::string& text, const Progression& prog, const Home& key, const std::string& homeName = {}, const std::string& relative = {})
    {
        std::string out;
        for (size_t i = 0; i < text.size(); ++i)
        {
            const auto end = text[i] == '{' ? text.find ('}', i) : std::string::npos;
            if (end == std::string::npos) { out += text[i]; continue; }
            const auto token = text.substr (i + 1, end - i - 1);
            i = end;
            const auto chord = [&] (size_t from) -> const Chord& { return prog[std::min (prog.size() - 1, (size_t) std::atoi (token.c_str() + from))]; };
            const auto bassOf = [&] (const Chord& c) { return noteName (c, c.low() - c.root, key); };
            if (token == "T") out += spell (key.tonic, key);
            else if (token == "home") out += homeName;
            else if (token == "R") out += relative;
            else if (token == "B") { std::vector<std::string> all; for (const auto& c : prog) all.push_back (bassOf (c)); out += joined (all); }
            else if (token[0] == 'r') out += rootName (chord (1), key);
            else if (token[0] == 'b') out += bassOf (chord (1));
            else if (token[0] == 'n') out += noteName (chord (1), std::atoi (token.c_str() + token.find (',') + 1), key);
            else out += nameOf (chord (0), key);
        }
        return out;
    }

    //==============================================================================
    // The same chords, colored
    static bool canHold (Family family, int interval)
    {
        static const auto mask = [] (std::initializer_list<int> notes) { Notes m = 0; for (int i : notes) m |= bit (i); return m; };
        static const std::array<Notes, 9> fits { mask ({ 0,2,4,6,7,9,11 }), mask ({ 0,2,3,5,7,9,10 }), mask ({ 0,2,4,6,7,9,10 }), mask ({ 0,1,3,4,7,8,10 }), mask ({ 0,2,5,7,9,10 }),
                                                 mask ({ 0,2,4,6,8,10,11 }), mask ({ 0,2,3,5,6,8,9,11 }), mask ({ 0,3,5,6,8,10 }), mask ({ 0,2,3,4,5,7,8,9,10,11 }) };
        return within (bit (interval), fits[(size_t) family]);
    }

    void colorMoves()
    {
        const double plain = std::min (1.0, level);
        holdTheTop();
        add (Kind::color, "rich", "Late-night voicings", "The same roots with ninths and thirteenths, each chord a small move from the last.", dressed (start, home, 2), home);
        walkingBass (plain);

        {
            auto prog = dressed (start, home, plain);
            for (auto& c : prog) if (c.root != home.tonic) c.bass = home.tonic;
            if (std::all_of (prog.begin(), prog.end(), [this] (const Chord& c) { return canHold (c.family(), home.tonic - c.root); }))
                add (Kind::color, "pedal", "One bass note", "The bass never leaves " + S (home.tonic) + ", so the chords drift over it rather than driving forward.", prog, home);
        }

        styled (Voicing::fourths, "quartal", "Stacked fourths", "The same roots with the notes piled in fourths rather than thirds: open and modern, neither happy nor sad.");
        styled (Voicing::cluster, "cluster", "Close clusters", "Each chord has its 9th tucked in beside the 3rd, so neighboring notes rub softly.");
        lineUp (plain);
        lineDown (plain);
    }

    void holdTheTop()
    {
        std::vector<Progression> ways;
        for (const auto& c : start)
        {
            Progression mine;
            const auto family = c.family();
            const auto plainOf = [&] (std::initializer_list<int> qualities) { for (int q : qualities) { mine.push_back (c.with (q)); mine.back().bass = -1; } };
            if (family == Family::major)                                               plainOf ({ major7, major9, addNine, sixNine, sixth });
            else if (family == Family::minor)                                          plainOf ({ minor7, minor9, minor11 });
            else if (family == Family::dominant || family == Family::suspended)        plainOf ({ nine, thirteen, nineSus, thirteenSus, seven });
            else                                                                       plainOf ({ c.quality });
            if (family == Family::major && within (bit (c.root + 10), scale) && ! within (bit (c.root + 11), scale))
                for (int q : { nineSus, thirteenSus, nine }) mine.push_back (c.with (q));
            if (family == Family::major || family == Family::dominant)
            {
                mine.push_back ({ wrap (c.root - 3), minor7, c.beats, wrap (c.root + 4) });
                mine.push_back ({ wrap (c.root + 4), minor7, c.beats, c.root });
            }
            Progression good;
            for (const auto& m : mine) if (within (m.notes(), scale)) good.push_back (m);
            ways.push_back (good.empty() ? Progression { c } : good);
        }

        double best = -std::numeric_limits<double>::infinity();
        std::pair<int, int> bestPair;
        Progression bestProg;
        for (int a = 0; a < 12; ++a) for (int b = a + 1; b < 12; ++b)
        {
            if (! within (bit (a) | bit (b), scale) || isAny (b - a, { 1, 11, 6 })) continue;
            const Notes pair = bit (a) | bit (b);
            Progression prog;
            for (const auto& options : ways)
                for (const auto& c : options)
                {
                    Notes upper = 0;
                    for (int i : infoFor (c.quality).upper) upper |= bit (c.root + i);
                    const auto& shapes = voicer.shapesFor (c.root, c.quality);
                    if (within (pair, upper) && std::any_of (shapes.begin(), shapes.end(), [pair] (const Shape& v) { return topTwo (v) == pair; }))
                    {
                        prog.push_back (c);
                        break;
                    }
                }
            if (prog.size() != start.size()) continue;

            std::vector<Shape> shapes;
            double cost = 0.0;
            if (! voicer.voice (prog, pair, shapes, cost)) continue;
            std::set<std::pair<int, int>> tops;
            for (const auto& v : shapes) tops.insert ({ v[2], v[3] });
            int moved = 0;
            for (size_t i = 0; i < n(); ++i) moved += prog[i].low() != start[i].root;
            const double worth = -cost - 4.0 * ((double) tops.size() - 1) - 1.0 * moved - ((pair & (bit (home.tonic) | bit (home.tonic + 7))) == 0 ? 1.5 : 0.0);
            if (worth > best) { best = worth; bestPair = { a, b }; bestProg = prog; }
        }

        if (! bestProg.empty())
            add (Kind::color, "hold", "Hold the top", S (bestPair.first) + " and " + S (bestPair.second) + " stay on top of every chord while the harmony moves beneath them.", bestProg, home)
                .top = bit (bestPair.first) | bit (bestPair.second);
    }

    /** A bass line by step, from inversions. */
    void walkingBass (double plain)
    {
        struct Row { int low; double cost; Progression prog; };
        std::vector<Row> rows;
        for (const auto& c : dressed (start, home, plain))
        {
            Progression options { c };
            const auto& tones = infoFor (c.quality).tones;
            for (size_t i = 1; i < tones.size(); ++i)
                if (isAny (tones[i], { 3, 4, 7, 10 })) options.push_back (c.over (wrap (c.root + tones[i])));

            std::vector<Row> next;
            for (const auto& o : options)
                for (int low = 33; low < 52; ++low)
                {
                    if (low % 12 != o.low()) continue;
                    const double own = o.low() == o.root ? 0.0 : isAny (wrap (o.low() - o.root), { 3, 4 }) ? 1.2 : 2.4;
                    Row best { low, std::numeric_limits<double>::infinity(), {} };
                    if (rows.empty())
                        best = { low, own + (o.low() == o.root ? 0 : 9), { o } };
                    const Row* from = nullptr;
                    for (const auto& r : rows)
                    {
                        const int gap = std::abs (low - r.low);
                        if (const double t = r.cost + (gap > 0 && gap <= 2 ? (double) gap : 3 + 0.3 * gap) + own; t < best.cost) { best.cost = t; from = &r; }
                    }
                    if (from != nullptr) { best.prog = from->prog; best.prog.push_back (o); }

                    const auto there = std::find_if (next.begin(), next.end(), [low] (const Row& r) { return r.low == low; });
                    if (there != next.end()) *there = std::move (best); else next.push_back (std::move (best));
                }
            rows = std::move (next);
        }
        const auto prog = std::min_element (rows.begin(), rows.end(), [] (const Row& a, const Row& b) { return a.cost < b.cost; })->prog;
        const auto steps = [] (const Progression& p)
        {
            int count = 0;
            for (size_t i = 0; i < p.size(); ++i) count += isAny (wrap (p[i].low() - p[(i + 1) % p.size()].low()), { 1, 2, 10, 11 });
            return count;
        };
        if (steps (prog) >= std::max (2, (int) n() - 1) && steps (prog) > steps (start))
        {
            std::vector<std::string> basses;
            for (const auto& c : prog) basses.push_back (S (c.low()));
            add (Kind::color, "bassline", "A bass with its own tune", "Some chords stand on a note other than their root, so the bass walks: " + joined (basses) + ".", prog, home);
        }
    }

    void styled (Voicing voicing, const char* family, const char* title, const char* why)
    {
        const bool blues = home.mode == Mode::blues;
        const auto one = [&] (const Chord& c)
        {
            int q = -1;
            switch (c.family())
            {
                case Family::minor:      q = voicing == Voicing::fourths ? minorFourths : minorAdd9; break;
                case Family::major:      q = voicing == Voicing::fourths ? sixNine : addNine; break;
                case Family::dominant:   q = voicing == Voicing::fourths ? thirteen : blues ? -1 : (int) addNine; break;
                case Family::suspended:  q = voicing == Voicing::fourths ? sevenSus : nineSus; break;
                case Family::altered: case Family::augmented: case Family::diminished: case Family::halfDiminished: case Family::open: break;
            }
            if (q >= 0)
            {
                auto x = c.with (q);
                x.voicing = voicing;
                if ((within (x.notes(), scale) || blues || ! within (c.notes(), scale)) && ! voicer.shapesFor (x.root, q, voicing).empty())
                    return x;
            }
            return dress (c, nullptr, home, 1);
        };
        Progression prog;
        size_t changed = 0;
        for (const auto& c : start) { prog.push_back (one (c)); changed += prog.back().voicing != Voicing::plain; }
        if (changed * 2 > n()) add (Kind::color, family, title, why, prog, home);
    }

    /** A line up inside a major chord: it lands on the next chord as that arrives, or goes up and back if the chord stays. */
    void lineUp (double plain)
    {
        for (size_t i = 0; i < n(); ++i)
        {
            const auto& c = start[i];
            const auto& t = start[(i + 1) % n()];
            const int u = up (c, t);
            const double b = c.beats;
            if (c.family() != Family::major || b < 3 || ! isAny (u, { 5, 2, 0 }) || (u == 0 && ((! same (b, 3) && ! same (b, 4)) || t.family() != Family::major))
                || (u == 5 && t.family() != Family::major && t.family() != Family::dominant)) continue;

            auto prog = dressed (start, home, plain);
            const auto tone = [&] (int k) { return toneOf (c.root, k, home); };
            Progression line;
            std::vector<int> steps;
            std::string why;
            if (u != 0)
            {
                const double late = std::min (4.0, std::floor (b / 2));
                line = { { c.root, triad, b - late }, { c.root, augmented, late, -1, true } };
                steps = { 7, 8 };
                why = "The bass holds " + S (c.root) + " while one voice climbs " + tone (7) + " \xe2\x80\x93 " + tone (8) + ", and it reaches " + tone (9) + " just as " + N (prog[(i + 1) % n()]) + " arrives.";
            }
            else
            {
                line = { { c.root, triad, 1 }, { c.root, augmented, 1, -1, true }, { wrap (c.root + 9), minorTriad, 1, c.root, true }, { c.root, augmented, 1, -1, true } };
                steps = { 7, 8, 9, 8 };
                line.resize ((size_t) b);
                steps.resize ((size_t) b);
                why = "The bass holds " + S (c.root) + " while one voice climbs " + joined ({ tone (7), tone (8), tone (9) }) + (same (b, 4) ? " and steps back" : "") + ", a beat at a time.";
            }
            addLine (prog, i, line, steps, u > 0, why);
            return;
        }
    }

    /** A line down inside a minor chord, in even steps. */
    void lineDown (double plain)
    {
        for (size_t i = 0; i < n(); ++i)
        {
            const auto& c = start[i];
            if (c.family() != Family::minor || c.beats < 3 || (c.root != home.tonic && start[(i + 1) % n()].root == home.tonic)) continue;
            const auto prog = dressed (start, home, plain);
            const int k = isZero (std::fmod (c.beats, 4)) ? 4 : 3;
            const double each = std::floor (c.beats / k);
            Progression line;
            std::vector<int> steps;
            std::vector<std::string> names { S (c.root) };
            const std::array<int, 4> qualities { minorTriad, minorMajor7, minor7, minor6 };
            for (int m = 0; m < k; ++m)
            {
                const int q = qualities[(size_t) m];
                line.push_back ({ c.root, q, m > 0 ? each : c.beats - each * (k - 1), -1, q == minorMajor7 || q == minor6 });
                steps.push_back (12 - m);
                if (m > 0) names.push_back (toneOf (c.root, 12 - m, home));
            }
            addLine (prog, i, line, steps, false, "The chord stays " + S (c.root) + " minor, but one voice slides " + joined (names) + " on its way to " + N (prog[(i + 1) % n()]) + ".");
        }
    }

    void addLine (Progression prog, size_t i, const Progression& line, const std::vector<int>& steps, bool lands, const std::string& why)
    {
        prog.erase (prog.begin() + (int) i);
        prog.insert (prog.begin() + (int) i, line.begin(), line.end());
        auto& idea = add (Kind::color, "line", "A line inside the chord", why, prog, home);
        idea.lineAt = (int) i;
        idea.line = steps;
        idea.lineLands = lands;
    }

    //==============================================================================
    // Other chords in the same place
    struct Local { std::string family, title, why; size_t where; Progression prog; };

    /** The end of a chord given to new ones: half of it, but at most a bar, and never less than a beat each. */
    static Progression split (const Progression& prog, size_t i, Progression added)
    {
        const double b = prog[i].beats, parts = (double) added.size();
        double give = same (b, 3) ? (added.size() == 1 ? 1 : 2) : std::min (4.0, b / 2);
        if (same (b, 5)) give = 2;
        if (same (b, 7)) give = added.size() == 1 ? 3 : 4;
        if (same (b, 6)) give = 3;
        if (added.size() == 2 && (same (b, 4) || same (b, 8))) give = b / 2;
        if (give / parts < 1) return {};
        for (auto& x : added) { x.beats = give / parts; x.isNew = true; }
        return replaced (prog, i, [&] { auto all = added; all.insert (all.begin(), prog[i].lasting (b - give)); return all; }());
    }

    static Progression replaced (Progression prog, size_t i, const Progression& with)
    {
        prog.erase (prog.begin() + (int) i);
        prog.insert (prog.begin() + (int) i, with.begin(), with.end());
        return prog;
    }

    std::vector<Local> localMoves() const
    {
        std::vector<Local> out;
        const auto put = [&out] (const char* family, const char* title, std::string why, size_t i, Progression prog)
        {
            if (! prog.empty()) out.push_back ({ family, title, std::move (why), i, std::move (prog) });
        };
        const auto base = dressed (start, home, level);
        const bool isStatic = std::all_of (start.begin(), start.end(), [this] (const Chord& c) { return c.root == start[0].root; });
        const bool rich = level >= 2, plain = isZero (level);

        for (size_t i = 0; i < n(); ++i)
        {
            const auto& c = base[i];
            const auto was = start[i].family();
            if (start[i].beats < 2) continue;
            const auto& t = base[(i + 1) % n()];
            const auto family = t.family();
            const auto above = [&t] (int k) { return wrap (t.root + k); };
            const auto to = N (t) + (i == n() - 1 ? " as it comes round" : "");

            if (was == Family::major && up (c, t) == 7 && family == Family::major)
                put ("plagal", "Major turns minor", S (c.root) + " darkens to minor before " + to + ": " + S (c.root + 4) + " falls to " + S (c.root + 3) + ", then to " + S (above (7)) + ".",
                     i, split (base, i, { { c.root, minor6 } }));

            if (isAny ((int) family, { (int) Family::minor, (int) Family::major, (int) Family::dominant }) && (t.root != c.root || isStatic || c == t))
            {
                const bool m = family == Family::minor;
                if (c.root != above (7))
                {
                    const Chord x { above (7), m ? sevenFlat9 : rich ? nine : seven };
                    if (! within (x.notes(), scale))
                        put ("secdom", "Borrow a pull", N (x) + " isn't in the key, but it's the chord that most wants to go to " + to + ".", i, split (base, i, { x }));
                    const Chord two { above (2), m ? halfDiminished7 : minor7 };
                    if (c.root != above (2))
                        put ("twofive", "A jazz run-up", N (two) + " and " + N (x) + " are the two-five that leads into " + to + ".", i, split (base, i, { two, x }));
                }
                if (c.root != above (1))
                {
                    const Chord x { above (1), nineSharp11 };
                    put ("tritone", "Slide in from above", N (x) + " stands in for " + S (above (7)) + "7, so the bass drops a semitone into " + to + ".", i, split (base, i, { x }));
                }
            }

            if ((family == Family::major || family == Family::dominant) && up (t, c) == 7 && (was == Family::major || was == Family::dominant))
            {
                const Chord x { c.root, augmented7 }, y { c.root, thirteenFlat9 };
                put ("wt", "Stretch the five", N (x) + " raises the 5th, " + toneOf (c.root, 7, home) + ", by a semitone, so it leans up into " + to + ".", i, split (base, i, { x }));
                put ("octatonic", "Bright and sour", N (y) + " mixes a sweet 13th with a dark \xe2\x99\xad" "9, from the diminished scale, before " + to + ".", i, split (base, i, { y }));
            }

            if (up (c, t) == 2 && (family == Family::minor || family == Family::major))
            {
                const Chord x { wrap (c.root + 1), diminished7 };
                put ("dim", "A step between", N (x) + " fills the gap, so the bass climbs by semitones: " + joined ({ S (c.root), S (x.root, true), S (t.root) }) + ".", i, split (base, i, { x }));
            }

            const int degree = wrap (c.root - home.tonic);
            if (t.root == home.tonic && ! home.isMinor() && (degree == 7 || degree == 2))
            {
                const auto four = at (5, rich ? minor9 : minor7, c.beats / 2).markedNew(), flatSeven = at (10, rich ? thirteen : nine, c.beats / 2).markedNew();
                put ("backdoor", "In by the back door", "Instead of the usual " + S (home.tonic + 7) + ", " + N (four) + " and " + N (flatSeven) + " come home from the minor side.",
                     i, replaced (base, i, { four, flatSeven }));
            }

            if (home.isMinor() && (was == Family::minor || was == Family::major) && (degree == 5 || degree == 8) && home.mode != Mode::dorian)
            {
                const auto x = at (5, nine, c.beats).markedNew();
                put ("dorian", "Let some light in", N (x) + " has " + S (home.tonic + 9) + " where the key has " + S (home.tonic + 8) + ": still minor, but warmer.", i, replaced (base, i, { x }));
            }

            for (const auto& [e, q] : swapsFor (degree, i > 0 && ! isStatic))
            {
                const auto x = at (e, ! plain ? q : q == major7 || q == nine || q == seven ? (int) triad : q == minor7 ? (int) minorTriad : q, c.beats).markedNew();
                Mode mode;
                if (! findMode (x.notes(), home, mode) || within (x.notes(), scale) || (home.mode == Mode::minor && e == 5)) continue;
                put ("borrow", "From the other side", N (x) + " is borrowed from " + S (home.tonic) + " " + nameOf (mode) + ": the same home, seen in a different light.", i, replaced (base, i, { x }));
            }

            if (i > 0 && c.root != home.tonic && base[i - 1].family() == Family::major)
            {
                const auto& b = base[i - 1];
                for (int k : { 4, 8, 3, 9 })
                {
                    const auto x = Chord { wrap (b.root + k), plain ? triad : major7, c.beats }.markedNew();
                    if (within (x.notes(), scale)) continue;
                    int shared = 0;
                    for (int p : { 7, 4, 0 }) if (isAny (wrap (b.root + p - x.root), { 0, 4, 7 })) shared = p;
                    put ("cmed", "Jump by a third", N (x) + " is a " + (k == 4 || k == 8 ? "major" : "minor") + " third " + (k < 6 ? "up" : "down") + " from " + N (b) + ". They share "
                                                        + (shared != 0 ? toneOf (b.root, shared, home) : S (b.root)) + ", and everything else shifts.", i, replaced (base, i, { x }));
                }
            }

            if (was == Family::minor && c.root != home.tonic)
                put ("mediant", "Minor turned major", S (c.root) + " minor becomes major: the same root, with " + toneOf (c.root, 4, home) + " shining through from another key.",
                     i, replaced (base, i, { Chord { c.root, major7, c.beats }.markedNew() }));
        }
        return out;
    }

    /** What the chord on a degree of the scale can be swapped for, from the key's other modes. */
    std::vector<std::pair<int, int>> swapsFor (int degree, bool homeToo) const
    {
        switch (degree)
        {
            case 0:   if (! homeToo) return {};
                      return home.isMinor() ? std::vector<std::pair<int, int>> { { 8, major7 }, { 1, major7 } } : std::vector<std::pair<int, int>> { { 3, major7 }, { 8, major7 } };
            case 1:   return { { 2, nine }, { 10, nine } };
            case 2:   return { { 5, minor7 }, { 8, major7 }, { 1, major7 }, { 2, halfDiminished7 }, { 2, seven } };
            case 3:   return { { 0, major7 }, { 1, major7 } };
            case 4:   return { { 3, major7 } };
            case 5:   return { { 5, minor7 }, { 8, major7 }, { 10, nine }, { 1, major7 }, { 2, nine } };
            case 7:   return { { 7, minor7 }, { 10, nine }, { 1, major7 }, { 10, major7 } };
            case 8:   return { { 5, seven }, { 1, major7 }, { 2, halfDiminished7 } };
            case 9:   return { { 8, major7 }, { 3, major7 } };
            case 10:  return { { 1, major7 }, { 7, minor7 }, { 5, seven }, { 10, major7 } };
            default:  return {};
        }
    }

    void swapMoves()
    {
        const auto local = localMoves();
        for (const auto& m : local) add (Kind::swap, m.family, m.title, m.why, m.prog, home);

        // Two at once, in different places: the best few of each pair of moves
        const auto base = dressed (start, home, level);
        const auto alone = [] (const std::string& f) { return f == "mediant" || f == "borrow" || f == "cmed"; };
        std::vector<std::pair<double, Idea>> pairs;
        for (size_t a = 0; a < local.size(); ++a) for (size_t b = a + 1; b < local.size(); ++b)
        {
            const auto& x = local[a];
            const auto& y = local[b];
            if (x.family == y.family || x.where == y.where || alone (x.family) || alone (y.family)) continue;
            Idea idea;
            for (size_t i = 0; i < n(); ++i)
            {
                const auto* from = i == x.where ? &x : i == y.where ? &y : nullptr;
                if (from == nullptr) idea.prog.push_back (base[i]);
                else idea.prog.insert (idea.prog.end(), from->prog.begin() + (int) i, from->prog.begin() + (int) (i + from->prog.size() - n() + 1));
            }
            auto second = y.title;
            second[0] = (char) std::tolower (second[0]);
            idea.kind = Kind::swap;
            idea.family = "pair:" + x.family + "+" + y.family;
            idea.title = x.title + ", and " + second;
            idea.why = x.why + " " + y.why;
            idea.home = home;
            const double f = -flow (idea);
            pairs.emplace_back (f, std::move (idea));
        }
        std::stable_sort (pairs.begin(), pairs.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        std::map<std::string, int> seen;
        for (auto& p : pairs) if (seen[p.second.family]++ < 2) made.push_back (std::move (p.second));

        wholeMoves();
        styleMoves (Kind::swap);
    }

    //==============================================================================
    // Moves on the whole loop
    /** Whether a four-bar pattern fits the loop, how much it's stretched to, and what's kept before it: a
        longer loop has it in place of its last four bars, if it leads round. */
    bool fits (bool leadsRound, Progression& kept, double& stretch) const
    {
        const double total = beatsIn (start), four = 4 * bar;
        kept.clear();
        if (same (total, four) || same (total, four / 2))
        {
            stretch = bar / 4 * total / four;
            return true;
        }
        if (total > four && leadsRound)
        {
            double t = 0.0;
            for (const auto& c : start)
            {
                if (t >= total - four) break;
                kept.push_back (c.lasting (std::min (c.beats, total - four - t)));
                t += c.beats;
            }
            stretch = bar / 4;
            return true;
        }
        return false;
    }

    struct Spec { int degree; int quality; double beats; };

    static Progression from (const std::vector<Spec>& spec, int key, double stretch, bool isNew = false)
    {
        Progression prog;
        for (const auto& s : spec) prog.push_back ({ wrap (key + s.degree), s.quality, s.beats * stretch, -1, isNew });
        return prog;
    }

    void whole (const char* family, const char* title, const char* why, const std::vector<Spec>& spec, int key, bool dressing = true, bool leadsRound = false)
    {
        Progression kept;
        double f = 1.0;
        if (! fits (leadsRound, kept, f)) return;
        for (const auto& s : spec) if (s.beats * f < 1) return;
        const std::string name (family);
        auto prog = from (spec, key, f);
        if (dressing)
            prog = dressed (prog, home.isMinor() && (name == "royal" || name == "soul" || name == "slide") ? homeAt (home.relative()) : home, std::max (1.0, level));
        prog = marked (prog);
        auto all = dressed (kept, home, level);
        all.insert (all.end(), prog.begin(), prog.end());
        add (Kind::swap, family, title, (kept.empty() ? "" : "In the last four bars: ") + worded (why, prog, home, S (home.tonic), S (home.relative())), all, home);
    }

    void wholeMoves()
    {
        const int R = home.relative(), T = home.tonic;
        const double lv = std::max (1.0, level);
        const int M = lv >= 2 ? major9 : major7, m = lv >= 2 ? minor9 : minor7;
        const bool minor = home.isMinor();
        whole ("royal", "Never quite home", "It opens on {0}, away from home, and goes round to {3} without resting on {R}.", { { 5, major7, 4 }, { 7, seven, 4 }, { 4, minor7, 4 }, { 9, minor7, 4 } }, R);
        whole ("soul", "Soul turnaround", "{1} pulls to {2}; {3} and {4} pull back round to {0}.", { { 5, major7, 4 }, { 4, seven, 4 }, { 9, minor7, 4 }, { 7, minor7, 2 }, { 0, seven, 2 } }, R);
        whole ("bright", "Bright from the minor", "{0} and {1} climb to a major {2}; then {3} turns minor to come round again.",
               { { 8, M, 2 }, { 10, M, 2 }, { 0, M, 4 }, { 5, M, 2 }, { 5, m, 2 }, { 0, M, 4 } }, T, false, true);
        whole ("slide", "Chromatic slide", "From {1} the chords slip down by semitones, by way of {2} and {4}.",
               { { 0, major7, 4 }, { 4, minor7, 2 }, { 3, minor7, 2 }, { 2, minor7, 4 }, { 1, nineSharp11, 4 } }, R, true, ! minor);
        whole ("thirds", "Floating thirds", "Four major sevenths from four keys, joined by the notes they share, not by any one scale.", { { 0, M, 4 }, { 3, M, 4 }, { 8, M, 4 }, { 1, M, 4 } }, R, false, ! minor);
        whole ("coltrane", "Three homes at once", "{0}, {2} and {4} are major thirds apart, each with its own five in front, so the key turns every bar.",
               { { 0, major7, 2 }, { 3, seven, 2 }, { 8, major7, 2 }, { 11, seven, 2 }, { 4, major7, 2 }, { 7, seven, 2 }, { 0, major7, 4 } }, R, false, ! minor);
        whole ("hexa", "Round by thirds", "{0}, {1} and {2} cut the octave into three equal parts. Each shares one note with the next.",
               { { 0, addNine, 4 }, { 4, addNine, 4 }, { 8, addNine, 4 }, { 0, addNine, 4 } }, R, false);

        Progression kept;
        double f = 1.0;
        if (! fits (false, kept, f))
        {
            if (home.mode == Mode::blues && same (beatsIn (start), 12 * bar)) bluesMoves();
            return;
        }
        chainMoves (f);

        // Loops that stay in one place: vamps on home, each showing a different mode
        if (std::set<int> roots; [&] { for (const auto& c : start) roots.insert (c.root); return roots.size() <= 2; }())
        {
            const auto vamp = [&] (Mode mode, const char* title, const char* why, const std::vector<Spec>& spec)
            {
                if (mode == home.mode) return;
                const auto prog = marked (from (spec, T, f));
                add (Kind::swap, std::string ("vamp") + nameOf (mode), title, worded (why, prog, home, S (T)), prog, home);
            };
            if (minor)
            {
                const int four = lv >= 2 ? thirteen : seven;
                vamp (Mode::dorian, "Let some light in", "{1} has a raised sixth, which makes {home} minor sound warmer.", { { 0, m, 4 }, { 5, four, 4 }, { 0, m, 4 }, { 5, four, 4 } });
                vamp (Mode::phrygian, "A shadow above", "{1} sits a semitone above home and leans down on it: dark, and a little Spanish.", { { 0, minor7, 4 }, { 1, major7, 4 }, { 0, minor7, 4 }, { 1, major7, 4 } });
                vamp (Mode::minor, "Drift", "Four chords from plain {home} minor, with no strong pull anywhere.", { { 0, m, 4 }, { 8, major7, 4 }, { 5, minor7, 4 }, { 7, minor7, 4 } });
            }
            else
            {
                vamp (Mode::lydian, "Weightless", "{1} lifts the fourth note of the scale: weightless, as if home were floating.", { { 0, major7, 4 }, { 2, nine, 4 }, { 0, major7, 4 }, { 2, nine, 4 } });
                vamp (Mode::mixolydian, "Earthy", "A flat seventh takes the push out of the scale: earthy and open, common in rock and soul.", { { 0, nineSus, 4 }, { 0, seven, 4 }, { 10, major7, 4 }, { 5, major7, 4 } });
            }
            const int q = minor ? m : start[0].family() == Family::dominant ? (int) nine : M;
            const auto prog = marked (from ({ { 0, q, 4 }, { 0, q, 4 }, { 1, q, 4 }, { 0, q, 4 } }, T, f));
            add (Kind::swap, "sideslip", "Step outside", "Everything shifts up a semitone for a bar, to " + N (prog[2]) + ", and back. The shape holds it together, not the key.", prog, home);
        }
    }

    /** Chains of the three smallest changes to a triad, each moving one note by a step. */
    void chainMoves (double f)
    {
        using Triad = std::pair<int, bool>;       // root, whether it's minor
        const auto change = [] (int which, Triad t) -> Triad
        {
            const auto [r, minor] = t;
            if (which == 0) return { r, ! minor };
            if (which == 1) return minor ? Triad { wrap (r + 8), false } : Triad { wrap (r + 4), true };
            return minor ? Triad { wrap (r + 3), false } : Triad { wrap (r + 9), true };
        };
        const auto family = start[0].family();
        const Triad first { start[0].root, family == Family::minor || family == Family::diminished || family == Family::halfDiminished };
        for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b) for (int c = 0; c < 3; ++c)
        {
            if (a == b || b == c) continue;
            std::vector<Triad> path { first };
            for (int which : { a, b, c }) path.push_back (change (which, path.back()));
            Progression prog;
            std::vector<std::string> names;
            for (const auto& [root, minor] : path)
            {
                prog.push_back ({ root, minor ? minorTriad : triad, 4 * f });
                names.push_back (N (prog.back()));
            }
            if (std::set<Triad> (path.begin(), path.end()).size() < 4 || std::all_of (prog.begin(), prog.end(), [this] (const Chord& x) { return within (x.notes(), scale); })) continue;
            add (Kind::swap, "nro", "One note at a time", "Each change moves a single note by a step: " + joined (names) + ".", marked (prog), home);
        }
    }

    void bluesMoves()
    {
        const auto D = [this] (int degree, int quality, double b = 1.0) { return at (degree, quality, b * bar); };
        Progression bars;
        for (const auto& c : dressed (start, home, level)) for (int k = 0; k < (int) (c.beats / bar); ++k) bars.push_back (c.lasting (bar));
        if (bars.size() != 12) return;
        const auto degree = [&] (size_t i) { return wrap (bars[i].root - home.tonic); };
        const auto put = [&] (const char* family, const char* title, const std::string& why, const std::map<size_t, Progression>& places)
        {
            Progression prog;
            for (size_t i = 0; i < 12; ++i)
            {
                const auto there = places.find (i);
                if (there == places.end()) prog.push_back (bars[i]);
                else prog.insert (prog.end(), there->second.begin(), there->second.end());
            }
            add (Kind::swap, family, title, why, marked (prog), home);
        };
        if (degree (4) == 5 && degree (5) == 5 && degree (6) == 0)
            put ("bluesdim", "A step between", "In bar 6 the bass climbs from " + S (home.tonic + 5) + " to " + S (home.tonic + 6) + " on " + N (D (6, diminished7)) + ", then home.", { { 5, { D (6, diminished7) } } });
        if (degree (7) == 0 && degree (8) == 7)
        {
            put ("jazzblues", "Jazz blues", N (D (9, sevenSharp9)) + " in bar 8 starts a chain of fifths through " + N (D (2, minor9)) + " and " + N (D (7, thirteen)) + " back to home, and it goes round again in the last two bars.",
                 { { 7, { D (9, sevenSharp9) } }, { 8, { D (2, minor9) } }, { 9, { D (7, thirteen) } }, { 10, { D (0, thirteen, .5), D (9, sevenSharp9, .5) } }, { 11, { D (2, minor9, .5), D (7, thirteen, .5) } } });
            put ("blueswalk", "Walk down to the two", N (D (4, minor7)) + ", " + N (D (3, minor7)) + " and " + N (D (2, minor9)) + " step down by semitones into the last four bars.",
                 { { 6, { D (0, thirteen) } }, { 7, { D (4, minor7, .5), D (3, minor7, .5) } }, { 8, { D (2, minor9) } }, { 9, { D (7, thirteen) } } });
            put ("bluesflat6", "Lean on the flat six", N (D (8, nine)) + " drops a semitone onto " + N (D (7, nine)) + ": the dark moment before the last line.", { { 8, { D (8, nine) } }, { 9, { D (7, nine) } } });
        }
    }

    //==============================================================================
    /** A chord as rich as the genre is: the most color is kept for home, the four and the opening. */
    int lighter (int q, int degree, bool first) const
    {
        if (level >= 2) return q;
        const bool keep = level > 1 && (first || (level < 1.5 ? degree == 0 : degree == 0 || degree == 5));
        switch (q)
        {
            case major9:       return keep ? major9 : major7;
            case minor9:
            case minor11:      return keep ? minor9 : minor7;
            case thirteen:     return seven;
            case nine:         return keep ? nine : seven;
            case thirteenSus:  return nineSus;
            case sixNine:      return keep ? sixNine : sixth;
            default:           return q;
        }
    }

    void styleMoves (Kind kind)
    {
        if (home.mode == Mode::blues) return;
        for (const auto& m : data.moves)
        {
            if (m.kind != kind || (m.on == "major" && home.isMinor()) || (m.on == "minor" && ! home.isMinor())) continue;
            Progression kept;
            double f = bar / 4;
            if (kind == Kind::swap)
            {
                const auto& last = m.parts.back();
                if (! fits (last.degree == 0 || last.degree == 7 || last.bass >= 0, kept, f)) continue;
                if (std::any_of (m.parts.begin(), m.parts.end(), [f] (const Data::Part& p) { return p.beats * f < 1; })) continue;
            }
            const auto h = m.on == "rel" && home.isMinor() ? homeAt (home.relative()) : home;
            const bool shape = m.family == "planing" || m.family == "funkslide";
            Progression prog;
            for (size_t i = 0; i < m.parts.size(); ++i)
            {
                const auto& p = m.parts[i];
                const int q = p.quality < 0 ? (home.isMinor() ? minorTriad : triad) : shape ? p.quality : lighter (p.quality, p.degree, i == 0);
                prog.push_back ({ wrap (h.tonic + p.degree), q, p.beats * f, p.bass < 0 || p.bass % 12 == p.degree ? -1 : wrap (h.tonic + p.bass) });
            }
            const auto fresh = marked (prog);
            for (size_t i = 0; i < prog.size(); ++i) prog[i].isNew = kind == Kind::go || fresh[i].isNew;
            prog = wholeBeats (prog);
            auto all = kept;
            all.insert (all.end(), prog.begin(), prog.end());
            auto& idea = add (kind, m.family, m.title, (kept.empty() ? "" : "In the last four bars: ") + worded (m.why, prog, h), all, h);
            idea.styles = &m.styles;
            idea.parallel = m.family == "planing" || m.family == "suschain" || m.family == "organstab";
        }
    }

    //==============================================================================
    // What the genre does anyway
    static char stepFamily (const Chord& c)
    {
        const auto f = c.family();
        return f == Family::minor ? 'm' : f == Family::diminished || f == Family::halfDiminished ? 'd' : 'M';
    }

    static Loop stepsOf (const Progression& prog, const Home& key)
    {
        Loop out;
        for (const auto& c : prog)
            if (const Step s { wrap (c.root - key.tonic), stepFamily (c) }; out.empty() || out.back() != s) out.push_back (s);
        if (out.size() > 1 && out.front() == out.back()) out.pop_back();
        return out;
    }

    static Loop least (const Loop& g)
    {
        auto best = g;
        for (size_t k = 1; k < g.size(); ++k)
        {
            auto turned = g;
            std::rotate (turned.begin(), turned.begin() + (int) k, turned.end());
            best = std::min (best, turned);
        }
        return best;
    }

    static std::string numerals (const Loop& g)
    {
        static const char* const names[] { "I", "\xe2\x99\xad" "II", "II", "\xe2\x99\xad" "III", "III", "IV", "\xe2\x99\xaf" "IV", "V", "\xe2\x99\xad" "VI", "VI", "\xe2\x99\xad" "VII", "VII" };
        std::string out;
        for (const auto& [d, f] : g)
        {
            std::string s = names[d];
            if (f != 'M') for (auto& c : s) if (c == 'I' || c == 'V') c = (char) (c + 32);
            out += (out.empty() ? "" : "\xe2\x80\x93") + s + (f == 'd' ? "\xc2\xb0" : "");
        }
        return out;
    }

    /** The share of the genre's songs that make each of its changes, averaged: 1 is everyday, 0 unheard of. */
    double familiar (const Idea& idea) const
    {
        const auto s = stepsOf (idea.prog, idea.home);
        if (s.size() < 2) return 0.5;
        const auto found = data.habits.find (req.genre);
        if (found == data.habits.end()) return 0.5;
        const auto& steps = found->second[idea.home.isMinor() ? 1 : 0].steps;
        double sum = 0.0;
        for (size_t i = 0; i < s.size(); ++i)
        {
            const auto it = steps.find ({ s[i], s[(i + 1) % s.size()] });
            sum += std::min (1.0, (it != steps.end() ? it->second : 0.0) / 0.3);
        }
        return sum / (double) s.size();
    }

    void staples()
    {
        const auto found = data.habits.find (req.genre);
        if (found == data.habits.end() || home.mode == Mode::blues || ! same (beatsIn (start), 4 * bar)) return;
        const auto& loops = found->second[home.isMinor() ? 1 : 0].loops;
        const auto was = least (stepsOf (start, home));
        std::map<size_t, double> top;
        for (const auto& l : loops) top[l.loop.size()] = std::max ({ top[l.loop.size()], 0.01, l.share });

        static const std::map<size_t, std::vector<double>> lengths { { 2, { 8, 8 } }, { 3, { 4, 4, 8 } }, { 4, { 4, 4, 4, 4 } }, { 5, { 4, 4, 4, 2, 2 } }, { 6, { 4, 4, 2, 2, 2, 2 } } };
        for (const auto& l : loops)
        {
            const auto beats = lengths.find (l.loop.size());
            if (beats == lengths.end() || least (l.loop) == was) continue;
            Progression prog;
            for (size_t i = 0; i < l.loop.size(); ++i)
            {
                const auto [d, f] = l.loop[i];
                prog.push_back (at (d, f == 'm' ? minorTriad : f == 'M' ? triad : d == (home.isMinor() ? 2 : 11) ? halfDiminished7 : diminished7, beats->second[i] * bar / 4));
            }
            prog = marked (wholeBeats (dressed (prog, home, level)));
            const auto name = numerals (l.loop);
            const size_t size = l.loop.size();
            auto& idea = add (Kind::swap, "staple:" + name, name, about (l.loop, prog), prog, home);
            idea.common = 0.25 + (! isZero (l.lift) ? 0.45 * l.share / top[size] + 0.2 * std::min (1.5, std::max (-1.0, l.lift - 1)) : 0.45) - (size == 3 || size == 6 ? 0.15 : 0.0);
        }
    }

    /** What to say about a loop: the most telling thing in it. */
    std::string about (const Loop& g, const Progression& p) const
    {
        const auto T = S (home.tonic);
        const bool minor = home.isMinor();
        const size_t size = g.size();
        std::pair<int, std::string> best { 100, {} };
        const auto note = [&best] (int rank, const std::string& text) { if (rank < best.first) best = { rank, text }; };
        for (size_t i = 0; i < size; ++i)
        {
            const size_t j = (i + 1) % size;
            const auto [d, f] = g[i];
            const int e = g[j].first, u = wrap (e - d);
            const auto a = N (p[i]), b = N (p[j]);
            const auto third = toneOf (p[i].root, 4, home);
            const bool M = f == 'M';
            if ((M && u == 5 && ! isAny (d, { 0, 7, 5, 8, 10, 3 })) || (M && u == 5 && d == 0 && minor))
                note (1, d == 0 ? a + " is home turned major for a moment, which makes it the five of " + b + "." : a + " isn't in the key: it's the five of " + b + ", borrowed to push the loop on.");
            else if (d == 7 && M && e == 0) note (minor ? 2 : 4, a + " falls a fifth home to " + b + ", the strongest pull there is" + (minor ? ", helped by " + third + ", which plain " + T + " minor doesn't have." : "."));
            else if (d == 7 && M && e == 5) note (2, a + " steps back to " + b + " rather than going home, which keeps things rolling.");
            else if (d == 7 && M && e == (minor ? 8 : 9)) note (2, a + " promises home, but " + b + " comes instead.");
            else if (d == 7 && M && minor) note (3, a + " is major, so it carries " + third + ", the note that leans up to " + T + ".");
            else if (d == 5 && e == 0) note (3, a + " goes home the gentle way, with no leading note.");
            else if (d == 7 && f == 'm') note (2, a + " is a minor five, so nothing pushes hard towards home.");
            else if (d == 2 && e == 7 && f == 'm') note (4, a + " and " + b + " are a two-five.");
            else if (d == 2 && f == 'd' && e == 7) note (3, a + " and " + b + " are the two-five of the minor key.");
            else if (d == 10 && e == 0) note (3, a + " rises a tone to home, a step rather than a pull.");
            else if (d == 10 && ! minor) note (1, a + " is built on the flat seven, borrowed from the minor side.");
            else if (d == 8 && e == 7) note (3, a + " drops a semitone onto " + b + ".");
            else if (d == 5 && f == 'm' && ! minor) note (1, a + " is borrowed from " + T + " minor, and its " + S (home.tonic + 8) + " wants to sink to " + S (home.tonic + 7) + ".");
            else if (d == 5 && M && minor) note (1, a + " is a major four, brighter than plain " + T + " minor allows.");
            else if (d == 1 && M) note (1, a + " sits a semitone above home and leans down on it.");
            else if (M && ! within (bit (d), notesOf (minor ? Mode::minor : Mode::major, 0))) note (2, a + " is borrowed from outside " + T + (minor ? " minor." : " major."));
            else if (f == 'd' && (u == 1 || u == 11)) note (2, a + " slides by a semitone into " + b + ".");
        }
        if (std::none_of (g.begin(), g.end(), [] (const Step& s) { return s.first == 0; })) note (1, "Home, " + T + ", never appears, so the loop keeps floating.");
        if (size == 2 && best.first == 100)
        {
            std::set<std::string> shared;
            for (int i : infoFor (p[0].quality).tones)
                if (within (bit (p[0].root + i), p[1].notes()) && Names::fifthsTo (i) > -100) shared.insert (toneOf (p[0].root, i, home));
            std::string names;
            for (const auto& s : shared) names += (names.empty() ? "" : " and ") + s;
            note (5, "Two chords, two bars each. " + (shared.empty() ? "No note is shared, so each change is plain to hear." : "They share " + names + ", so little has to move."));
        }
        note (5, "Every chord is in " + T + (minor ? " minor" : " major") + ", and none of them pulls hard, so it can go round for a long time.");
        std::string names;
        for (const auto& c : p) names += (names.empty() ? "" : ", ") + N (c);
        return "Home ground for " + (req.genre == "any" ? std::string ("popular") : req.genre) + ": " + names + ". " + best.second;
    }

    //==============================================================================
    // Another section
    void goMoves()
    {
        const double lv = isZero (level) ? 0.0 : std::max (1.0, level), f = bar / 4;
        const int R = home.relative(), T = home.tonic;
        const bool minor = home.isMinor(), rich = lv >= 2;
        const auto major = homeAt (R);
        const auto section = [&] (const char* family, const char* title, const std::string& why, const std::vector<Spec>& spec, int key, const Home& h, bool dressing = true)
        {
            auto prog = from (spec, key, f, true);
            if (dressing) prog = dressed (prog, h, lv);
            prog = asPlain (prog);
            if (std::string (family) == "buildup") for (auto& c : prog) if (c.root != wrap (key + 7)) c.bass = wrap (key + 7);
            add (Kind::go, family, title, worded (why, prog, h, S (T), spell (R, h)), prog, h);
        };
        section ("climb", "The climb", "A pre-chorus that stays in the key but keeps rising: {0}, {1}, {2}, {3}. It's asking for a chorus.", { { 2, minor7, 4 }, { 4, minor7, 4 }, { 5, major7, 4 }, { 7, nineSus, 4 } }, R, major);
        section ("breathe", "Room to breathe", "Fewer chords: {0} for two bars, then {1} and {2}, so a new tune has space.", { { 5, major7, 8 }, { 4, minor7, 4 }, { 9, minor7, 4 } }, R, major);
        if (minor) section ("relative", "Out of the shade", "The same notes, but resting on {0} instead of {home}: the relative major.", { { 0, major7, 4 }, { 5, major7, 4 }, { 9, minor7, 4 }, { 7, seven, 4 } }, R, major);
        else       section ("relative", "Into the shade", "The same notes, but resting on {0} instead of {home}: the relative minor.", { { 9, minor7, 4 }, { 4, minor7, 4 }, { 5, major7, 4 }, { 7, seven, 4 } }, R, major);
        const int a = rich ? nine : seven, b = rich ? thirteen : seven;
        section ("bridge", "Chain of fives", "Four sevenths, each pulling to the next: {0}, {1}, {2}, {3}. A classic way to build a bridge.", { { 4, a, 4 }, { 9, b, 4 }, { 2, a, 4 }, { 7, b, 4 } }, R, major, false);
        section ("fallout", "Falling away", "{0} turns minor, then slips to {2} and {3}: a bridge that sinks before it comes back.", { { 5, major7, 4 }, { 5, minor7, 4 }, { 4, minor7, 4 }, { 9, seven, 4 } }, R, major);
        section ("plateau", "Big sky", "Two wide chords from the minor side, {0} and {1}, two bars each. No hurry, all scenery.", { { 8, major9, 8 }, { 10, sixNine, 8 } }, T, homeAt (T, minor), false);
        section ("buildup", "Hold the door", "Everything sits over {R}'s five, " + spell (R + 7, major) + ", in the bass, so the whole section wants to fall into the next one.",
                 { { 5, triad, 4 }, { 7, triad, 4 }, { 2, minorTriad, 4 }, { 7, sevenSus, 4 } }, R, major, false);

        styleMoves (Kind::go);

        // Another key, by a chord that belongs to both
        struct Feel { const char* feel; std::vector<Spec> spec; };
        static const std::vector<Feel> inMajor { { "opens away from home", { { 5, major7, 4 }, { 7, seven, 4 }, { 4, minor7, 4 }, { 9, minor7, 4 } } },
                                                 { "falls back through its minor side", { { 0, major7, 4 }, { 4, minor7, 4 }, { 5, major7, 4 }, { 5, minor7, 2 }, { 10, seven, 2 } } },
                                                 { "leans on its fourth chord", { { 0, major7, 4 }, { 7, minor7, 2 }, { 0, seven, 2 }, { 5, major7, 4 }, { 5, minor7, 2 }, { 10, seven, 2 } } },
                                                 { "walks down from its fourth chord", { { 5, major7, 4 }, { 4, minor7, 4 }, { 2, minor7, 4 }, { 0, major7, 4 } } } },
                                       inMinor { { "is dark and wide", { { 0, minor7, 4 }, { 8, major7, 4 }, { 3, major7, 4 }, { 10, seven, 4 } } },
                                                 { "climbs to its home", { { 8, major7, 4 }, { 10, seven, 4 }, { 0, minor7, 4 }, { 5, seven, 4 } } },
                                                 { "rocks between two chords", { { 0, minor7, 4 }, { 5, seven, 4 }, { 0, minor7, 4 }, { 5, seven, 4 } } } };
        static const std::map<int, const char*> steps { { 1, "up a semitone" }, { 2, "up a tone" }, { 3, "up a minor third" }, { 4, "up a major third" }, { 5, "up a fourth" }, { 8, "down a major third" }, { 9, "down a minor third" }, { 10, "down a tone" } };
        const std::array<Notes, 3> sides { scale, homeAt (T, ! minor).scale(), homeAt (T, minor).scale() };       // its own notes, and its parallel key's
        for (const auto& [step, kind] : steps) for (bool toMinor : { false, true })
        {
            const auto h = homeAt (T + step, toMinor);
            if (h.majorKey() == home.majorKey()) continue;
            const Chord two { wrap (h.tonic + 2), toMinor ? halfDiminished7 : minor7, 2 * f, -1, true }, five { wrap (h.tonic + 7), isZero (level) ? seven : toMinor ? sevenFlat9 : nineSus, 2 * f, -1, true };
            int most = 0;
            for (auto side : sides) most = std::max (most, count (two.notes() & side));
            const double shared = most / 4.0;
            const auto& feels = toMinor ? inMinor : inMajor;
            for (size_t j = 0; j < feels.size(); ++j)
            {
                const auto prog = asPlain (dressed (from (feels[j].spec, h.tonic, f, true), h, lv));
                const auto way = wayTo (h, step, two, five, most == 4, prog[0]);
                auto& idea = add (Kind::go, "key+" + std::to_string (step) + (toMinor ? "m" : "") + "+sec" + (toMinor ? "1" : "0") + std::to_string (j),
                                  "Into " + spell (h.tonic, h) + (toMinor ? " minor" : " major"), std::string ("The next section is ") + kind + ", and " + feels[j].feel + ". " + way.why, prog, h);
                idea.lead = way.lead;
                idea.goesStraight = way.lead.empty();
                idea.score = 1.5 * shared + (isAny (step, { 3, 8, 9, 4 }) ? 0.8 : 0.0) + (toMinor != minor ? 0.5 : 0.0) - 0.12 * std::abs (count (h.scale() & scale) - 4);
            }
        }

        // The same tonic in the other mode
        const auto h = homeAt (T, ! minor);
        const auto prog = asPlain (dressed (from (minor ? inMajor[1].spec : inMinor[0].spec, T, f, true), h, lv));
        add (Kind::go, "parallel", "Same home, other light", S (T) + " stays home but turns " + (minor ? "major" : "minor") + ": " + nameOf (prog[0], h) + ", then " + nameOf (prog[1], h) + ".", prog, h);

        turnMoves();
        ownMoves();
        liftMoves();
        if (req.section == Section::ending) endings();
        knownMoves();
        inKeyMoves();
    }

    struct Way { Progression lead; std::string why; };

    /** How to get to another key, as the genre does it: by its two and five, by its five alone, by a
        diminished seventh, or straight there. */
    Way wayTo (const Home& key, int step, const Chord& two, const Chord& five, bool isPivot, const Chord& first) const
    {
        const bool byTwoFive = req.genre == "any" ? ! isZero (level) : isOne (req.genre, { "jazz", "blues", "bossa nova", "latin", "neo-soul", "R&B", "gospel", "city pop", "soul & funk", "lo-fi hip hop" });
        if (byTwoFive)
            return { { two, five }, nameOf (two, key) + (isPivot ? " belongs to both keys, so it opens the door." : " and " + nameOf (five, key) + " lead the way.") };

        // The highest note of the first chord that's in the one before too
        const auto& last = start.back();
        int shared = -1;
        for (int i : infoFor (first.quality).tones) if (within (bit (first.root + i), last.notes())) shared = i;
        const bool isThird = isAny (step, { 3, 4, 8, 9 }), isScore = isOne (req.genre, { "classical", "film score", "game score", "prog rock" });
        if (isThird && shared >= 0)
            return { {}, "It goes straight there: " + noteName (first, shared, key) + " is in both " + N (last) + " and " + nameOf (first, key) + ", and carries the ear across." };
        if (isScore)
        {
            const Chord turn { wrap (key.tonic + 11), diminished7, two.beats, -1, true };
            return { { turn }, nameOf (turn, key) + " is the way in: a diminished seventh can turn towards almost any key." };
        }
        if (isAny (step, { 1, 2 }))
            return { {}, "It goes straight there, with nothing to announce it: that's the lift." };
        const Chord push { five.root, isZero (level) ? (int) triad : (int) seven, five.beats, -1, true };
        return { { push }, nameOf (push, key) + ", the new key's five, leads the way." };
    }

    /** The song's own loop, moved up: the plainest change of key there is. */
    void liftMoves()
    {
        if (beatsIn (start) < 2 * bar) return;
        for (int step : { 1, 2 })
        {
            const Home h { wrap (home.tonic + step), home.mode };
            auto prog = start;
            for (auto& c : prog)
            {
                c.root = wrap (c.root + step);
                if (c.bass >= 0) c.bass = wrap (c.bass + step);
            }
            const std::string by = step == 1 ? "a semitone" : "a tone";
            auto& idea = add (Kind::go, "lift+" + std::to_string (step), "Your loop, up " + by,
                              "The same chords, all " + by + " higher, in " + spell (h.tonic, h) + " " + nameOf (h.mode) + ". No preparation: it lifts the last chorus, and the tune can stay as it is.", marked (prog), h);
            idea.from = Idea::From::own;
            idea.goesStraight = true;
        }
    }

    /** Ways to finish: each comes to rest at home. */
    void endings()
    {
        const double lv = isZero (level) ? 0.0 : std::max (1.0, level), f = bar / 4;
        const auto finish = [&] (const char* family, const char* title, const char* why, const std::vector<Spec>& spec, int still = -1)
        {
            auto prog = from (spec, home.tonic, f);
            for (size_t i = 0; i < prog.size(); ++i) if (spec[i].degree == still) prog[i].bass = home.tonic;
            prog = marked (asPlain (dressed (prog, home, lv)));
            add (Kind::go, std::string ("end:") + family, title, worded (why, prog, home), prog, home);
        };
        if (home.isMinor())
        {
            finish ("home", "The plain way home", "{0} and {1} lead to {2}, which gets two bars to settle.", { { 5, minorTriad, 4 }, { 7, seven, 4 }, { 0, minorTriad, 8 } });
            finish ("light", "Major at the last moment", "{0} and {1} promise {T} minor, and {2} arrives instead: one note higher in the middle, and the sun's out.", { { 5, minorTriad, 4 }, { 7, triad, 4 }, { 0, triad, 8 } });
            finish ("rise", "Home from below", "{0} and {1} climb by whole tones to {2}.", { { 8, triad, 4 }, { 10, triad, 4 }, { 0, minorTriad, 8 } });
            finish ("amen", "Over a still bass", "{T} stays in the bass while {r0} minor gives way to {1}, twice.", { { 5, minorTriad, 4 }, { 0, minorTriad, 4 }, { 5, minorTriad, 4 }, { 0, minorTriad, 4 } }, 5);
            finish ("fall", "Down from the six", "{0} drops a semitone to {1}, and {1} lets go to {2}.", { { 8, triad, 4 }, { 7, seven, 4 }, { 0, minorTriad, 8 } });
        }
        else
        {
            finish ("home", "The plain way home", "{0} and {1} lead to {2}, which gets two bars to settle.", { { 2, minorTriad, 4 }, { 7, triad, 4 }, { 0, triad, 8 } });
            finish ("shade", "The long goodbye", "{0} turns to {1}, and one falling note leads back to {2}.", { { 5, triad, 4 }, { 5, minorTriad, 4 }, { 0, triad, 8 } });
            finish ("rise", "Home from the minor side", "{0} and {1} are borrowed from {T} minor, and climb by whole tones to a bright {2}.", { { 8, triad, 4 }, { 10, triad, 4 }, { 0, triad, 8 } });
            finish ("amen", "Over a still bass", "{T} stays in the bass while {r0} gives way to {1}, twice.", { { 5, triad, 4 }, { 0, triad, 4 }, { 5, triad, 4 }, { 0, triad, 4 } }, 5);
            finish ("soft", "Without the five", "{0} and {1} drift down to {2}. Nothing pushes, so it ends as softly as it can.", { { 5, triad, 4 }, { 2, minorTriad, 4 }, { 0, triad, 8 } });
        }
        finish ("twice", "Not yet, then home", home.isMinor() ? "The first time, {1} goes to {2} instead of home. The second time it gets there." : "The first time, {1} goes to {2} instead of home. The second time it gets there.",
                home.isMinor() ? std::vector<Spec> { { 5, minorTriad, 2 }, { 7, triad, 2 }, { 8, triad, 4 }, { 5, minorTriad, 2 }, { 7, triad, 2 }, { 0, minorTriad, 4 } }
                               : std::vector<Spec> { { 5, triad, 2 }, { 7, triad, 2 }, { 9, minorTriad, 4 }, { 5, triad, 2 }, { 7, triad, 2 }, { 0, triad, 4 } });

        // The loop's last two bars again, and home
        if (const double total = beatsIn (start); total >= 2 * bar)
        {
            Progression ending;
            double t = 0.0;
            for (const auto& c : start)
            {
                if (t + c.beats > total - 2 * bar) ending.push_back (c.lasting (t + c.beats - std::max (t, total - 2 * bar)));
                t += c.beats;
            }
            auto prog = ending;
            prog.insert (prog.end(), ending.begin(), ending.end());
            const auto rest = dressed ({ at (0, home.isMinor() ? minorTriad : triad, 2 * bar) }, home, level);
            prog.insert (prog.end(), rest.begin(), rest.end());
            add (Kind::go, "end:tag", "Say it again, and stop", "Your own last two bars, twice, and then " + N (rest[0]) + " to rest on.", marked (asPlain (prog)), home);
        }
    }

    /** How well an idea does as the section that's asked for: none at all if it's 0 or less. */
    double suits (const Idea& idea) const
    {
        const auto& first = idea.prog.front();
        const auto& last = idea.prog.back();
        const bool sameHome = idea.home.tonic == home.tonic, isMoved = ! sameHome && idea.home.majorKey() != home.majorKey();
        const bool sevenRests = home.mode == Mode::blues || home.mode == Mode::mixolydian;
        const auto isHome = [&] (const Chord& c) { return c.root == idea.home.tonic && c.low() == c.root && (sevenRests || ! isDominant (c.quality)); };
        const auto degree = [&] (const Chord& c) { return wrap (c.root - idea.home.majorKey()); };
        const bool isOpen = last.family() != Family::minor && (degree (last) == 7 || wrap (last.root - idea.home.tonic) == 7);
        const auto family = moveOf (idea);
        double atHome = 0.0;
        for (const auto& c : idea.prog) if (isHome (c)) atHome += c.beats / beatsIn (idea.prog);

        switch (req.section)
        {
            case Section::preChorus:        // holds home back, and ends asking for it
                if (isMoved || isHome (last) || last.root == home.tonic || startsWith (family, "parallel")) return 0.0;
                return (isOpen ? 1.6 : isAny (degree (last), { 5, 2 }) ? 0.6 : -0.4) - 1.5 * atHome - (isHome (first) ? 0.6 : 0.0) - std::max (0.0, idea.far - 0.3)
                       + (isOne (family, { "climb", "buildup", "turnlift", "turnpush" }) ? 0.6 : 0.0);

            case Section::chorus:           // arrives, and starts afresh
                if (idea.from == Idea::From::middle || isOne (family, { "climb", "buildup" })) return 0.0;
                return (isHome (first) ? 1.3 : degree (first) == 5 ? 0.9 : degree (first) == 0 ? 1.0 : degree (first) == 9 ? 0.6 : 0.0) + (atHome > 0.0 ? 0.4 : -0.5)
                       + (startsWith (family, "lift") ? 0.4 : isMoved ? -0.3 : 0.0) - (sameHome ? 1.2 * std::max (0.0, idea.far - 0.3) : 0.0);

            case Section::bridge:           // somewhere else, with home to come back to
                if (first.root == start[0].root || startsWith (family, "lift") || startsWith (family, "own")) return 0.0;
                return 0.6 + (isMoved ? 0.5 : 0.8 * (1.0 - 2.0 * atHome)) + (isOpen && ! isMoved ? 0.4 : 0.0) + (isOne (family, { "bridge", "fallout", "plateau", "slowjam", "relative" }) ? 0.5 : 0.0)
                       - (idea.from == Idea::From::middle ? 0.8 : 0.0);

            case Section::ending:           // comes to rest
                return sameHome && isHome (last) ? 1.0 + (last.beats >= 2 * bar ? 0.4 : 0.0) : 0.0;

            case Section::any:
            default:
                return 0.0;
        }
    }

    /** For a plain song, without the sevenths that only add color. */
    Progression asPlain (Progression prog) const
    {
        if (isZero (level))
            for (auto& c : prog)
                c.quality = c.quality == major7 || c.quality == major9 || c.quality == sixNine ? (int) triad : c.quality == minor7 ? (int) minorTriad : c.quality == nineSus || c.quality == sevenSus ? (int) sus4 : c.quality == seven && c.root == wrap (home.majorKey() + 7) ? (int) triad : c.quality;
        return prog;
    }

    /** A chord of the key, as rich as the loop's are. */
    Chord inKey (int degree, double beats) const
    {
        const int kind = isAny (degree, { 2, 4, 9 }) ? minorTriad : triad;
        const Chord c { wrap (home.majorKey() + degree), kind, beats };
        const auto homeKey = homeAt (home.majorKey());
        for (const auto& o : start) if (o.root == c.root && o.family() != Family::suspended && kindIs (o, kind)) return o.lasting (beats).over (-1);
        return dress (c, nullptr, homeKey, level);
    }

    static bool kindIs (const Chord& c, int kind)     { return (c.family() == Family::minor) == (kind == minorTriad); }

    /** The song's own chords again, but starting somewhere else: how most second sections are made. */
    void ownMoves()
    {
        const double total = beatsIn (start);
        if (home.mode == Mode::blues || total < 2 * bar) return;
        const auto section = [&] (const Progression& prog, const std::string& family, const std::string& title, const std::string& why, double likely)
        {
            auto& idea = add (Kind::go, "own:" + family, title, why, marked (prog), home);
            idea.from = Idea::From::own;
            idea.score = likely;
        };

        // Another first chord, the rest as it is
        struct Door { int degree; double likely; const char* why; };
        const bool allSame = std::all_of (start.begin(), start.end(), [this] (const Chord& c) { return c.root == start[0].root; });
        for (const auto& d : { Door { 9, 1.5, "darker, but not a step out of the key" }, Door { 5, 1.3, "a lift, since home's put off" }, Door { 0, 1.3, "brighter, and at rest" },
                               Door { 2, 1.1, "softer, and on its way somewhere" }, Door { 4, 1.0, "paler, and a little further from home" } })
        {
            const auto first = inKey (d.degree, start[0].beats);
            if (allSame || first.root == start[0].root || first.root == start[1].root) continue;
            auto prog = start;
            prog[0] = first;
            section (prog, "door" + std::to_string (d.degree), "Start on " + N (first), "The same way round, but from " + N (first) + " where " + N (start[0]) + " was: " + d.why + ".", d.likely);
        }

        // Another first half, the same ending
        if (same (total, 4 * bar) && ! allSame)
        {
            Progression ending;
            double t = 0.0;
            for (const auto& c : start)
            {
                if (t + c.beats > 2 * bar) ending.push_back (c.lasting (t + c.beats - std::max (t, 2 * bar)));
                t += c.beats;
            }
            for (const auto& [a, b, likely] : { std::tuple { 9, 5, 1.0 }, { 5, 0, 0.9 }, { 2, 9, 0.8 }, { 9, 4, 0.8 }, { 5, 9, 0.8 }, { 5, 7, 0.8 } })
            {
                const auto one = inKey (a, bar), two = inKey (b, bar);
                if (one.root == start[0].root || two.root == ending[0].root) continue;
                Progression prog { one, two };
                prog.insert (prog.end(), ending.begin(), ending.end());
                section (prog, "ending" + std::to_string (a), "New start, same ending", N (one) + " and " + N (two) + " open it, and then your own last two bars bring it round.", likely);
            }
        }

        // The loop from another of its chords
        double t = start[0].beats;
        for (size_t i = 1; i < start.size(); t += start[i++].beats)
        {
            const int degree = wrap (start[i].root - home.majorKey());
            if (! isZero (std::fmod (t, bar)) || start[i].root == start[0].root || ! isAny (degree, { 5, 9, 2 })) continue;
            auto prog = start;
            std::rotate (prog.begin(), prog.begin() + (int) i, prog.end());
            section (prog, "turned", "Pick it up from " + N (start[i]), "The very same loop, but " + N (start[i]) + " is where it begins now. A new tune over it does the rest.", 0.6 + (degree == 5 ? .1 : 0.0));
        }
    }

    /** Every way through four chords of the key that starts away from the loop's first and is left open at
        the end: the plainest pre-choruses and bridges. The genre's songs say which are likely. */
    void inKeyMoves()
    {
        if (home.mode == Mode::blues) return;
        for (auto& idea : made)                 // those with names of their own
            if (isOne (idea.family, { "relative", "climb", "breathe" }))
            {
                idea.from = Idea::From::inKey;
                idea.common = 0.25;
            }

        const int R = home.majorKey();
        static const std::map<int, const char*> starts { { 9, "the relative minor" }, { 5, "the four" }, { 2, "the two" }, { 4, "the three" }, { 0, "the relative major" } };
        for (int one : { 9, 5, 2, 4, 0 }) for (int two : { 0, 2, 4, 5, 7, 9 }) for (int three : { 0, 2, 4, 5, 7, 9 }) for (int four : { 7, 5 })
        {
            const bool toChorus = req.section == Section::chorus;        // which starts at home as often as not
            if ((one == 0 && ! home.isMinor() && ! toChorus) || (wrap (R + one) == start[0].root && ! toChorus) || one == two || two == three || three == four || one == four) continue;
            const auto prog = marked (asPlain (dressed ({ inKey (one, bar), inKey (two, bar), inKey (three, bar), inKey (four, bar) }, homeAt (R), level)));
            std::string names;
            for (const auto& c : prog) names += (names.empty() ? "" : ", ") + N (c);
            auto& idea = add (Kind::go, "path" + std::to_string (one), "From " + N (prog[0]) + " to " + N (prog[3]),
                              "All in the key: " + names + ". It starts on " + (one == 0 && ! home.isMinor() ? "home" : starts.at (one)) + (four == 7 ? " and stops on the five, which asks for whatever's next." : " and is left hanging on the four."), prog, home);
            idea.from = Idea::From::inKey;
            idea.common = (four == 7 ? 0.1 : 0.0) + (one == 9 ? 0.1 : 0.0);
        }
    }

    /** Loops the genre's songs use, from a chord other than the one this loop starts on. */
    void knownMoves()
    {
        if (req.near == Near::surprising || home.mode == Mode::blues) return;
        const auto found = data.habits.find (req.genre);
        if (found == data.habits.end()) return;
        const auto& loops = found->second[home.isMinor() ? 1 : 0].loops;
        const auto was = least (stepsOf (start, home));
        double top = 0.01;
        for (const auto& l : loops) if (l.loop.size() == 4) top = std::max (top, l.share);

        for (const auto& l : loops)
        {
            if (l.loop.size() != 4 || least (l.loop) == was) continue;
            for (size_t turn = 0; turn < 4; ++turn)
            {
                auto loop = l.loop;
                std::rotate (loop.begin(), loop.begin() + (int) turn, loop.end());
                const int first = wrap (loop[0].first + home.tonic - home.majorKey());
                const bool toChorus = req.section == Section::chorus;
                if (! (isAny (first, { 5, 9, 2 }) || (first == 0 && toChorus)) || (wrap (loop[0].first + home.tonic) == start[0].root && ! toChorus)) continue;
                Progression prog;
                for (const auto& [d, f] : loop) prog.push_back (at (d, f == 'm' ? minorTriad : f == 'M' ? triad : d == (home.isMinor() ? 2 : 11) ? halfDiminished7 : diminished7, bar));
                prog = marked (dressed (prog, home, level));
                auto& idea = add (Kind::go, "known:" + numerals (loop), numerals (loop), about (loop, prog), prog, home);
                idea.from = Idea::From::inKey;
                idea.common = 0.3 * l.share / top;
            }
        }
    }

    /** Ways out from the middle of the loop: its first half as it's played, then somewhere else. The other
        moves to a new section, twice as fast, and some of just two chords. */
    void turnMoves()
    {
        const double total = beatsIn (start), four = 4 * bar, rest = total >= 2 * four ? four : 2 * bar, keeping = total - rest;
        if (keeping < bar) return;
        Progression kept;
        double t = 0.0;
        for (const auto& c : start)
        {
            if (t >= keeping) break;
            kept.push_back (c.lasting (std::min (c.beats, keeping - t)).markedNew (false));
            t += c.beats;
        }

        const auto turn = [&] (const Progression& then, const std::string& family, const std::string& title, const std::string& why, const Home& h) -> Idea*
        {
            if (then.empty() || then.front().root == kept.back().root) return nullptr;
            auto all = kept;
            all.insert (all.end(), then.begin(), then.end());
            auto& idea = add (Kind::go, family, title, why, all, h);
            idea.from = Idea::From::middle;
            return &idea;
        };

        for (size_t i = 0, size = made.size(); i < size; ++i)
        {
            const auto idea = made[i];
            if (idea.goesStraight) continue;    // nothing to take the half
            if (! idea.lead.empty())            // to another key: its way there takes the whole half
            {
                auto longer = idea;
                longer.family = "half:" + idea.family;
                longer.title += ", from halfway";
                longer.from = Idea::From::middle;
                for (auto& c : longer.lead) c.beats = 2 * bar / (double) longer.lead.size();
                made.push_back (std::move (longer));
                continue;
            }
            if (isOne (idea.family, { "breathe", "plateau", "parallel", "anthem", "suschain" })) continue;     // no use at twice the speed, or said to start a section
            const double faster = rest / beatsIn (idea.prog);
            auto then = idea.prog;
            for (auto& c : then) c.beats *= faster;
            if (faster > 1 || std::any_of (then.begin(), then.end(), [this] (const Chord& c) { return c.beats < bar / 2; })) continue;
            if (auto* const added = turn (then, "half:" + idea.family, idea.title + ", from halfway", "Your loop as far as its middle, then a turn. " + idea.why, idea.home))
                added->styles = idea.styles;
        }

        struct Way { const char* family; const char* title; const char* why; std::vector<Spec> spec; bool majorOnly; };
        const int plainOr = isZero (level) ? triad : nineSus;
        const std::string relative = spell (home.relative() + 9, homeAt (home.relative() + 9, true));
        for (const auto& w : { Way { "turnlift", "Up to the edge", "From the middle, {0} and {1} climb and stop on the edge, so whatever comes next lands.", { { 5, triad, 1 }, { 7, plainOr, 1 } }, false },
                               Way { "turnpush", "A brighter push", "From the middle, {0} brings in a note from outside the key, and {1} holds you there, ready to drop.", { { 2, triad, 1 }, { 7, plainOr, 1 } }, false },
                               Way { "turnsky", "Lift from the minor side", "From the middle, {0} and {1} are borrowed from the minor key and rise by whole tones: big, and open at the end.", { { 8, triad, 1 }, { 10, triad, 1 } }, true },
                               Way { "turnsink", "A shadow falls", "From the middle, {0} turns to {1}: one note drops, and it asks to be answered.", { { 5, triad, 1 }, { 5, minorTriad, 1 } }, false },
                               Way { "turnshade", home.isMinor() ? "Stop on the five" : "Towards the dark", home.isMinor() ? "From the middle, {0} and {1} pull hard and stop, so the next section can land at home." : "From the middle, {0} and {1} point to {rel} minor, so the next section can open there.", { { 11, halfDiminished7, 1 }, { 4, isZero (level) ? seven : sevenFlat9, 1 } }, false },
                               Way { "turnroad", "Open road", "From the middle, {0} and {1} step off the expected path and leave it hanging.", { { 10, triad, 1 }, { 5, triad, 1 } }, false } })
        {
            if (w.majorOnly && home.isMinor()) continue;
            const auto h = homeAt (home.relative());
            std::string why = w.why;
            if (const auto at = why.find ("{rel}"); at != std::string::npos) why.replace (at, 5, relative);
            const auto then = marked (dressed (from (w.spec, h.tonic, rest / 2), h, level));
            turn (then, w.family, w.title, worded (why, then, home), home);
        }

        if (home.mode != Mode::blues) lateMoves (kept);
    }

    /** From the middle, a chord from outside the key where the next was due. That comes a bar late, then
        falls to one that isn't home, so the phrase is longer than the loop. */
    void lateMoves (const Progression& kept)
    {
        const double keeping = beatsIn (kept);
        double t = 0.0;
        const Chord* due = nullptr;
        for (const auto& c : start)
        {
            if (t + 1.0e-9 >= keeping) { due = &c; break; }
            t += c.beats;
        }
        if (due == nullptr) return;

        struct Cut { int degree; int quality; double usual; };
        static const std::vector<Cut> inMajor { { 2, triad, .3 }, { 10, triad, .2 }, { 8, triad, .1 }, { 5, minorTriad, .2 }, { 4, triad, .2 } },
                                      inMinor { { 5, triad, .4 }, { 2, triad, 0 }, { 7, triad, .2 }, { 0, triad, .1 }, { 1, triad, -.1 } };
        for (const auto& cut : home.isMinor() ? inMinor : inMajor)
        {
            const Chord in { wrap (home.tonic + cut.degree), cut.quality, bar, -1, true };
            const int odd = count (in.notes() & ~scale);
            if (odd == 0 || in.root == kept.back().root || in.root == due->root) continue;

            // To the nearest below it, for choice
            for (int degree : { 2, 4, 5, 7, 9 })
            {
                const auto last = marked ({ inKey (degree, 2 * bar) })[0];
                const int down = wrap (due->root - last.root);
                if (last.root == home.tonic || last.root == in.root || down == 0) continue;
                std::string outside;
                for (int i : infoFor (in.quality).tones)
                    if (! within (bit (in.root + i), scale)) outside += (outside.empty() ? "" : " and ") + toneOf (in.root, i, home);
                auto all = kept;
                all.push_back (in);
                all.push_back (due->lasting (bar).markedNew (false));
                all.push_back (last);
                auto& idea = add (Kind::go, "late" + std::to_string (cut.degree) + "+to" + std::to_string (degree), "A late arrival, after " + N (in),
                                  N (in) + " cuts in where " + N (*due) + " was due, with " + outside + " from outside the key. " + N (*due) + " comes a bar late, and falls to " + N (last) + " rather than home.", all, home);
                idea.from = Idea::From::middle;
                idea.score = 0.8 + cut.usual - 0.3 * (odd - 1) + (down <= 2 ? 0.3 : 0.0) + (last.family() == Family::minor ? 0.1 : 0.0);
            }
        }
    }

    //==============================================================================
    // Judging
    /** How well each chord leads to the next. */
    static double flow (const Idea& idea)
    {
        static constexpr double motion[] { .45, .7, .6, .5, .5, 1.0, .1, .55, .7, .7, .6, .9 };
        const auto& prog = idea.prog;
        const auto notes = idea.home.scale();
        double f = 0.0;
        for (size_t i = 0; i < prog.size(); ++i)
        {
            const auto& c = prog[i];
            const auto& t = prog[(i + 1) % prog.size()];
            const int u = up (c, t);
            const auto family = c.family();
            f += motion[u];
            const bool blues = idea.home.mode == Mode::blues && isAny (wrap (c.root - idea.home.tonic), { 0, 5, 7 });
            if ((family == Family::dominant || family == Family::altered) && ! blues && ! within (c.notes(), notes) && u != 5 && u != 11 && ! (u == 2 && t.root == idea.home.tonic)) f -= 1.5;
            if (family == Family::diminished && u != 1 && u != 7) f -= 1.5;
        }
        return f / (double) prog.size();
    }

    static Progression expanded (const Progression& prog)
    {
        Progression out;
        for (const auto& c : prog) out.insert (out.end(), (size_t) (c.beats * 2), c);
        return out;
    }

    /** Works out how it's played, how far it is from what's played, and its first score. False if it can't
        be played, or changes nothing. */
    bool judge (Idea& idea)
    {
        const auto& prog = idea.prog;
        double cost = 0.0;
        if (! (idea.parallel ? voicer.voiceInParallel (prog, idea.shapes, cost) : voicer.voice (prog, idea.top, idea.shapes, cost))) return false;
        if (idea.lineAt >= 0 && ! voiceLine (idea)) return false;

        double outside = 0.0;
        for (const auto& c : prog) outside += c.beats * count (c.notes() & ~scale) / count (c.notes());
        idea.far = toHundredths (std::min (1.0, 2.2 * (outside / beatsIn (prog)) + 0.08 * std::max (0, (int) prog.size() - (int) n())));

        const auto a = expanded (start), b = expanded (prog);
        const auto sameRoot = [] (const Chord& x, const Chord& y) { return x.root == y.root; };
        int kept = 0;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) kept += sameRoot (a[i], b[i]);
        idea.kept = kept / (double) std::max (a.size(), b.size());
        if (idea.kind != Kind::color && std::equal (a.begin(), a.end(), b.begin(), b.end(), [&] (const Chord& x, const Chord& y) { return sameRoot (x, y) && x.family() == y.family(); })) return false;

        idea.score += (idea.kind == Kind::go ? 1.0 : 1.2) * flow (idea) - 0.14 * cost;
        if (idea.kind == Kind::swap) idea.score += 0.5 * idea.kept + 0.9 * std::min (idea.far, .5);
        if (idea.kind == Kind::go)   idea.score += (idea.from == Idea::From::own ? 0.5 : 1.0 * (1 - idea.kept)) - (prog[0].root == start[0].root && idea.from != Idea::From::middle && idea.family != "parallel" && idea.styles == nullptr ? 0.8 : 0.0);
        return true;
    }

    static double toHundredths (double x)
    {
        char text[32];
        std::snprintf (text, sizeof (text), "%.2f", x);
        return std::strtod (text, nullptr);
    }

    /** One voice makes the line; the rest hold. */
    bool voiceLine (Idea& idea)
    {
        const auto& prog = idea.prog;
        const size_t i = (size_t) idea.lineAt, size = prog.size();
        const int root = prog[i].root, middle = idea.line[1];
        double best = std::numeric_limits<double>::infinity();
        std::vector<Shape> bestShapes;
        for (const auto& v : voicer.shapesFor (root, prog[i + 1].quality))
        {
            const auto isMoving = [&] (int x) { return wrap (x - root) == middle % 12; };
            const auto moving = std::find_if (v.begin(), v.end(), isMoving);
            const auto has = [] (const Shape& s, int note) { return std::find (s.begin(), s.end(), note) != s.end(); };
            if (moving == v.end() || has (v, *moving + 1) || has (v, *moving - 1) || std::count_if (v.begin(), v.end(), isMoving) > 1) continue;
            const auto place = (size_t) (moving - v.begin());

            auto all = idea.shapes;
            for (size_t k = 0; k < idea.line.size(); ++k)
            {
                auto s = v;
                s[place] += idea.line[k] - middle;
                std::sort (s.begin(), s.end());
                all[i + k] = s;
            }
            if (idea.lineLands)
            {
                const size_t k = (i + 2) % size;
                const auto& after = all[(i + 3) % size];
                double least = std::numeric_limits<double>::infinity();
                Shape landing {};
                for (const auto& w : voicer.shapesFor (prog[k].root, prog[k].quality, prog[k].voicing))
                    if (has (w, *moving + 1))
                        if (const double t = distance (v, w) + distance (w, after) + costOf (w); t < least) { least = t; landing = w; }
                if (! std::isfinite (least)) continue;
                all[k] = landing;
            }
            double total = 0.0;
            for (size_t k = 0; k < size; ++k) total += distance (all[k], all[(k + 1) % size]);
            total += 3 * costOf (v);
            if (total < best) { best = total; bestShapes = all; }
        }
        if (bestShapes.empty()) return false;
        idea.shapes = bestShapes;
        return true;
    }

    /** Its move, whether it's made from the middle of the loop or not. */
    static std::string moveOf (const Idea& i)         { return startsWith (i.family, "half:") ? i.family.substr (5) : i.family; }
    static std::string usualName (const Idea& i)      { const auto f = moveOf (i); return f.substr (0, f.find ("+sec")); }

    /** How much of an idea is of the genre, 0 to 1. */
    double belongs (const Idea& i) const
    {
        if (i.styles != nullptr) return std::find (i.styles->begin(), i.styles->end(), req.genre) != i.styles->end() ? 1.0 : 0.0;
        const auto family = moveOf (i);
        const auto found = data.also.find (req.genre);
        const auto parts = startsWith (family, "lift") ? std::vector<std::string> { "key" + family.substr (4) } : startsWith (family, "key") ? std::vector<std::string> { usualName (i) } : splitText (startsWith (family, "pair:") ? family.substr (5) : family, '+');
        if (found == data.also.end()) return 0.0;
        double sum = 0.0;
        for (const auto& p : parts) sum += found->second.count (p) > 0;
        return sum / (double) parts.size();
    }

    /** Its score beside other ideas: against what its move usually has, and as the genre goes. */
    void rate (Idea& j) const
    {
        if (const auto u = data.usual.find (usualName (j)); u != data.usual.end()) j.score -= 0.85 * u->second;
        // Moves that only exist for a form or a mode: where one fits, it's what a player of that music would reach for
        for (const char* idiom : { "vamp", "blues", "jazzblues", "sideslip", "dorian" }) if (startsWith (j.family, idiom)) { j.score += 0.6; break; }
        if (isZero (level))         // plain songs mostly stay plain
            j.score -= 1.2 * (double) std::count_if (j.prog.begin(), j.prog.end(), [] (const Chord& c) { return infoFor (c.quality).tones.size() > 3 && c.quality != seven; }) / (double) j.prog.size();
        if (req.genre != "any" && j.styles != nullptr && isZero (belongs (j))) j.score -= 1.4;        // another genre's own
        if (j.from == Idea::From::inKey)
        {
            // Better with home held back, so there's something to come back to, and with no chord heard twice
            std::set<int> roots;
            for (const auto& c : j.prog) roots.insert (c.root);
            j.score = j.common + (req.near == Near::surprising ? 0.4 : 0.9) * familiar (j) + (roots.count (home.tonic) == 0 ? 0.25 : 0.0) - (roots.size() < j.prog.size() ? 0.25 : 0.0);
            return;
        }
        if (startsWith (j.family, "staple")) j.score = j.common;
        else j.score += (req.near == Near::familiar ? .6 : 1.2) * belongs (j);
        if (j.kind != Kind::color)
        {
            const double known = familiar (j);
            j.score += (req.near == Near::familiar ? 1.6 : req.near == Near::surprising ? -1.6 : 0.0) * (known - .5) - (req.near == Near::surprising && known > .6 ? .5 : 0.0);
        }
        if (j.kind == Kind::swap && (home.mode == Mode::blues || home.mode == Mode::mixolydian)         // its home has a flat seventh
            && std::any_of (j.prog.begin(), j.prog.end(), [this] (const Chord& c) { return c.root == home.tonic && (c.quality == major7 || c.quality == major9); })) j.score -= 0.5;
    }

    static std::set<std::string> familiesOf (const Idea& i)
    {
        const auto family = moveOf (i);
        if (startsWith (family, "lift")) return { "key", "lift" };
        if (startsWith (family, "key"))
        {
            std::set<std::string> f { "key" };
            if (const auto s = family.find ("+sec"); s != std::string::npos) f.insert (family.substr (s + 4));
            return f;
        }
        const auto parts = splitText (startsWith (family, "pair:") ? family.substr (5) : family, '+');
        return { parts.begin(), parts.end() };
    }

    /** Whether they'd be heard as the same: the same roots and kinds of chord at the same times. */
    static bool isLike (const Idea& x, const Idea& y)
    {
        const auto a = expanded (x.prog), b = expanded (y.prog);
        return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (const Chord& c, const Chord& d) { return c.root == d.root && c.family() == d.family(); });
    }

    void pick (std::vector<Idea>& pool, Kind kind, std::map<std::string, int>& used, std::vector<Idea>& result) const
    {
        const int wanted = req.wanted[(size_t) kind];
        std::vector<Idea> got;
        std::set<std::string> taken;
        const auto isStaple = [] (const Idea& i) { return startsWith (i.family, "staple"); };
        const auto isKey = [] (const Idea& i) { return startsWith (moveOf (i), "key") || startsWith (i.family, "lift"); };
        const auto isLate = [] (const Idea& i) { return startsWith (i.family, "late"); };
        const auto isPair = [] (const Idea& i) { std::set<std::pair<int, int>> s; for (const auto& c : i.prog) s.insert ({ c.root, (int) c.family() }); return s.size() == 2; };
        const auto drop = [&pool] (auto&& test) { pool.erase (std::remove_if (pool.begin(), pool.end(), test), pool.end()); };

        // Each way to make a section has its share: other chords of the key are the commonest in songs, and
        // the rest are there for the surprise
        const auto turnedMore = [this, &got, &pool] (const Idea& i)
        {
            if (i.kind != Kind::go) return 0.0;
            const auto had = [this, &got] (Idea::From from)
            {
                const double share = from != Idea::From::inKey ? 1.0 : req.near == Near::familiar ? 2.5 : req.near == Near::mixed ? 1.75 : 0.75;
                return (double) std::count_if (got.begin(), got.end(), [from] (const Idea& g) { return g.from == from; }) / share;
            };
            auto fewest = had (i.from);
            for (const auto& p : pool) fewest = std::min (fewest, had (p.from));
            return 1.5 * (had (i.from) - fewest);
        };

        // A way out from the middle that's only a swap offered already isn't another
        drop ([&] (const Idea& i) { return i.from == Idea::From::middle && i.lead.empty() && std::any_of (result.begin(), result.end(), [&] (const Idea& o) { return isLike (o, i); }); });

        // Once every move's been had, another turn for those that are left
        auto rest = pool;
        const auto refill = [&]
        {
            taken.clear();
            pool = rest;
            drop ([&] (const Idea& i) { return std::any_of (got.begin(), got.end(), [&] (const Idea& g) { return isLike (g, i) || (isKey (i) && usualName (g) == usualName (i)); }); });
            rest = pool;
        };

        while ((int) got.size() < wanted)
        {
            if (pool.empty()) refill();
            if (pool.empty()) break;
            size_t best = 0;
            double most = -std::numeric_limits<double>::infinity();
            const auto keys = (size_t) std::count_if (got.begin(), got.end(), isKey);
            for (size_t i = 0; i < pool.size(); ++i)
            {
                if (isKey (pool[i]) && keys > got.size() / 4) continue;         // a change of key now and then
                if (isLate (pool[i]) && std::count_if (got.begin(), got.end(), isLate) > 1) continue;
                const auto families = familiesOf (pool[i]);
                int before = 0;
                for (const auto& f : families) if (const auto u = used.find (f); u != used.end()) before += u->second;
                const bool asFar = std::any_of (got.begin(), got.end(), [&] (const Idea& g) { return std::abs (pool[i].far - g.far) < .08; });
                if (const double s = pool[i].score - 0.5 * before / (double) families.size() - (asFar ? 0.6 : 0.0) - turnedMore (pool[i]); s > most) { most = s; best = i; }
            }
            if (! std::isfinite (most)) break;
            got.push_back (pool[best]);
            got.back().order = (int) got.size();
            const auto chosen = pool[best];
            const auto families = familiesOf (chosen);
            taken.insert (families.begin(), families.end());
            if (isStaple (chosen) && req.near != Near::familiar) drop (isStaple);
            if (isStaple (chosen) && isPair (chosen)) drop ([&] (const Idea& i) { return isStaple (i) && isPair (i); });

            // Mostly a chord or two are changed
            const auto played = expanded (chosen.prog);
            const auto different = std::count_if (got.begin(), got.end(), [] (const Idea& g) { return g.kept < .5; });
            const bool enoughDifferent = different >= std::max (1, wanted / 3) + (req.near == Near::familiar ? wanted : wanted / 2);
            drop ([&] (const Idea& i)
            {
                const auto f = familiesOf (i);
                return std::any_of (f.begin(), f.end(), [&taken] (const std::string& x) { return x != "key" && taken.count (x) > 0; }) || (isKey (i) && isKey (chosen) && usualName (i) == usualName (chosen)) || expanded (i.prog) == played || (kind == Kind::swap && i.kept < .5 && enoughDifferent);
            });
            for (const auto& f : families) ++used[f];
        }
        std::stable_sort (got.begin(), got.end(), [] (const Idea& a, const Idea& b) { return a.far < b.far; });
        result.insert (result.end(), std::make_move_iterator (got.begin()), std::make_move_iterator (got.end()));
    }
};
}
