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

#include "HarmonyEngine.h"

/**
    The theory behind an idea of Harmony Ideas, worked out from its chords: what each does in the key, how
    its notes move on to the next, and what there is to learn from the idea as a whole.
*/
namespace Harmony
{
struct Explained
{
    enum class Device { none, five, minorFive, secondary, twoFive, tritone, diminished, minorFour, backDoor, dorian, borrowed, raised, outside };

    std::string numeral, role;
    Device device = Device::none;
};

struct Lesson { std::string heading, text, deeper; };

class Explainer
{
public:
    /** What each chord of a progression that goes round is doing. */
    static std::vector<Explained> explain (const Progression& prog, const Home& home)
    {
        std::vector<Explained> out;
        for (size_t i = 0; i < prog.size(); ++i) out.push_back (one (prog, i, home));
        return out;
    }

    /** A chord's degree of the key, e.g. V or bVI, without what's added to it. */
    static std::string degreeOf (const Chord& c, const Home& home)
    {
        static const char* const names[] { "I", "♭II", "II", "♭III", "III", "IV", "♯IV", "V", "♭VI", "VI", "♭VII", "VII" };
        std::string n = names[wrap (c.root - home.tonic)];
        if (isMinorish (c))
            for (auto& letter : n) if (letter == 'I' || letter == 'V') letter = (char) (letter - 'A' + 'a');
        return n;
    }

    /** A note's place in its chord, e.g. 5th. */
    static std::string placeIn (const Chord& c, int interval)
    {
        const int i = wrap (interval);
        const auto f = c.family();
        const bool third = has (c, 4);
        switch (i)
        {
            case 0:  return "root";
            case 1:  return "♭9";
            case 2:  return c.quality == sus2 ? "2nd" : "9th";
            case 3:  return third ? "♯9" : "minor 3rd";
            case 4:  return "3rd";
            case 5:  return f == Family::suspended ? "4th" : "11th";
            case 6:  return third ? "♯11" : "♭5";
            case 7:  return "5th";
            case 8:  return c.quality == augmented || c.quality == augmented7 || c.quality == sevenSharp5Sharp9 ? "♯5" : "♭13";
            case 9:  return f == Family::diminished ? "dim. 7th" : has (c, 10) ? "13th" : "6th";
            case 10: return isAnyOf (f, { Family::dominant, Family::altered }) ? "7th" : "minor 7th";
            default: return "major 7th";
        }
    }

    /** How the notes get from one chord to the next, e.g. "C stays; E falls a semitone to Eb". */
    static std::string moves (const Chord& a, const Shape& from, const Chord& b, const Shape& to, const Home& home)
    {
        const auto goes = paired (from, to);
        std::vector<std::string> held;
        std::vector<std::pair<int, std::string>> moved;
        for (size_t i = 0; i < 4; ++i)
        {
            const int by = goes[i] - from[i];
            const auto x = noteName (a, from[i] - a.root, home), y = noteName (b, goes[i] - b.root, home);
            if (by == 0) { if (std::find (held.begin(), held.end(), y) == held.end()) held.push_back (y); continue; }
            auto text = x + (std::abs (by) == 1 ? by > 0 ? " rises a semitone to " : " falls a semitone to " : by > 0 ? " up to " : " down to ") + y;
            if (std::none_of (moved.begin(), moved.end(), [&text] (const auto& m) { return m.second == text; })) moved.emplace_back (std::abs (by), std::move (text));
        }
        std::stable_sort (moved.begin(), moved.end(), [] (const auto& x, const auto& y) { return x.first < y.first; });
        std::string out;
        for (const auto& h : held) out += (out.empty() ? "" : ", ") + h;
        if (! held.empty()) out += held.size() > 1 ? " stay" : " stays";
        for (const auto& m : moved) out += (out.empty() ? "" : "; ") + m.second;
        return out;
    }

    /** The second chord's notes in the order of the first's that go to them, each as near as can be. */
    static Shape paired (const Shape& from, Shape to)
    {
        std::sort (to.begin(), to.end());
        auto best = to;
        int least = std::numeric_limits<int>::max();
        do
        {
            int cost = 0;
            for (size_t i = 0; i < 4; ++i) cost += 8 * std::abs (from[i] - to[i]) - (from[i] == to[i]);
            if (cost < least) { least = cost; best = to; }
        }
        while (std::next_permutation (to.begin(), to.end()));
        return best;
    }

    /** What there is to learn from an idea, the most telling first, given the key of the loop it's for. */
    static std::vector<Lesson> lessons (const Idea& idea, const Home& loopHome)
    {
        Explainer e (idea, loopHome);
        if (idea.prog.empty()) return {};
        e.wholeIdea();
        e.devices();
        e.otherHabits();

        std::vector<Lesson> out;
        for (auto& l : e.found)
            if (out.size() < 3 && std::none_of (out.begin(), out.end(), [&l] (const Lesson& o) { return o.heading == l.heading; }))
                out.push_back (std::move (l));
        return out;
    }

private:
    using Device = Explained::Device;

    const Idea& idea;
    const Progression& p;
    const Home& h;
    const Home& old;
    std::vector<Explained> info;
    std::vector<Lesson> found;

    Explainer (const Idea& i, const Home& o) : idea (i), p (i.prog), h (i.home), old (o), info (explain (i.prog, i.home)) {}

    static bool isAnyOf (Family f, std::initializer_list<Family> of)    { return std::find (of.begin(), of.end(), f) != of.end(); }
    static bool isMinorish (const Chord& c)     { return isAnyOf (c.family(), { Family::minor, Family::diminished, Family::halfDiminished }); }
    static bool pulls (const Chord& c)          { return isAnyOf (c.family(), { Family::dominant, Family::altered }); }
    static bool isMajorish (const Chord& c)     { return isAnyOf (c.family(), { Family::major, Family::dominant, Family::altered }); }
    static bool has (const Chord& c, int interval)
    {
        const auto& tones = infoFor (c.quality).tones;
        return std::find (tones.begin(), tones.end(), interval) != tones.end();
    }
    static Notes tonesOf (const Chord& c)       { return c.over (-1).notes(); }

    static std::string addedTo (const Chord& c)
    {
        switch (c.quality)
        {
            case minorTriad: return "";
            case minor7: return "7";                case minor9: return "9";            case minor11: case minorFourths: return "11";
            case minor6: return "6";                case minorMajor7: return "(maj7)";  case minorAdd9: return "(add9)";
            case minorSixNine: return "6/9";        case diminished7: return "°7";      case halfDiminished7: return "ø7";      case diminishedTriad: return "°";
            case augmented: return "+";             default: return infoFor (c.quality).suffix;
        }
    }

    static std::string listed (const std::vector<std::string>& parts)
    {
        std::string out;
        for (size_t i = 0; i < parts.size(); ++i) out += (i == 0 ? "" : i + 1 < parts.size() ? ", " : " and ") + parts[i];
        return out;
    }

    static std::vector<std::string> outsideNotes (const Chord& c, const Home& home)
    {
        std::vector<std::string> out;
        for (int i : infoFor (c.quality).tones) if (! within (bit (c.root + i), home.scale())) out.push_back (noteName (c, i, home));
        return out;
    }

    static std::string keyName (const Home& k)      { return spell (k.tonic, k) + " " + Harmony::nameOf (k.mode); }

    //==============================================================================
    static Explained one (const Progression& prog, size_t i, const Home& home)
    {
        const size_t n = prog.size();
        const auto& c = prog[i];
        size_t next = (i + 1) % n;                  // the next one on another root
        while (next != i && prog[next].root == c.root) next = (next + 1) % n;
        const auto& t = prog[next];
        const auto N = [&home] (const Chord& x) { return Harmony::nameOf (x, home); };
        const int T = home.tonic, d = wrap (c.root - T), up = wrap (t.root - c.root);
        const bool inKey = within (tonesOf (c), home.scale()), minor = home.isMinor(), isDominant = pulls (c), isHome = t.root == T;
        const auto tail = addedTo (c), to = degreeOf (t, home), third = noteName (c, 4, home), tonic = spell (T, home);

        Explained e { degreeOf (c, home) + tail, "", Device::none };
        const auto say = [&e] (std::string role, Device device = Device::none, std::string numeral = {})
        {
            e.role = std::move (role);
            e.device = device;
            if (! numeral.empty()) e.numeral = std::move (numeral);
            return e;
        };

        // What gives a mode its sound
        if (home.mode == Mode::blues && d == 0 && isDominant)               return say ("Home. In blues a seventh chord can be home: the flat seventh is color, not tension.");
        if (home.mode == Mode::blues && d == 5 && isDominant)               return say ("The four, as a seventh chord too. In blues it needs no resolving.");
        if (inKey && home.mode == Mode::dorian && d == 5)                   return say ("The major four: what makes this minor Dorian.", Device::dorian);
        if (inKey && home.mode == Mode::phrygian && d == 1)                 return say ("The flat two: what makes this minor Phrygian. It leans down onto home.");
        if (inKey && home.mode == Mode::lydian && d == 2)                   return say ("The major two: what makes this major Lydian.");
        if (inKey && home.mode == Mode::mixolydian && d == 10)              return say ("The flat seven: what makes this major Mixolydian. It steps up to home.");
        if (inKey && home.mode == Mode::mixolydian && d == 7 && isMinorish (c))    return say ("The minor five: it has the flat seventh, so it pulls home only softly.");
        if (home.mode == Mode::minor && d == 5 && isMajorish (c) && ! (up == 5 && isDominant))
            return say ("The major four. " + third + " comes from Dorian, the brighter minor scale.", Device::dorian);

        // What leads somewhere
        if (d == 7 && isMajorish (c) && (minor || home.mode == Mode::mixolydian))
            return say ("The major five. " + third + ", its 3rd, is the leading note that " + (home.mode == Mode::minor ? "plain minor" : home.mode == Mode::harmonicMinor ? "plain minor" : std::string ("the ") + Harmony::nameOf (home.mode) + " scale") + " lacks: it leans up into " + tonic + ".", Device::minorFive);
        if (isMajorish (c) && ! inKey && up == 5 && ! isHome && (isDominant || c.quality == triad) && ! (d == 1 || d == 6 || d == 10))
            return say ("The five of " + N (t) + ", not of the key: a secondary dominant.", Device::secondary, "V" + tail + "/" + to);
        if (isDominant && ! inKey && up == 11)
            return say ("A tritone substitute for " + spell (wrap (t.root + 7), home) + "7, falling a semitone to " + N (t) + ".", Device::tritone, "sub V" + tail + (isHome ? "" : "/" + to));
        if (c.quality == minor6 && up == 7 && ! isHome && ! inKey)
            return say ("The minor four of " + N (t) + ", as if that were home.", Device::minorFour, "iv6/" + to);
        if (c.family() == Family::diminished && up == 1)
            return say ("A passing diminished chord, leading up a semitone to " + N (t) + ".", Device::diminished, "vii°7" + (isHome ? std::string() : "/" + to));
        if (isAnyOf (c.family(), { Family::minor, Family::halfDiminished }) && up == 5 && pulls (t) && (c.isNew || t.isNew))
        {
            size_t last = (next + 1) % n;
            while (last != next && prog[last].root == t.root) last = (last + 1) % n;
            if (const auto& target = prog[last]; wrap (target.root - t.root) == 5)
                return say ("The two of a two-five into " + N (target) + ".", Device::twoFive, target.root == T ? "" : "ii" + tail + "/" + degreeOf (target, home));
        }
        if (d == 10 && ! minor && isHome && ! isMinorish (c))
            return say ("The back door: it goes up a tone to home, not down a fifth.", Device::backDoor);
        if (d == 5 && ! minor && isMinorish (c))
            return say ("The minor four, borrowed from " + tonic + " minor: " + noteName (c, 3, home) + " wants to sink to " + spell (wrap (T + 7), home) + ".", Device::minorFour);

        if (inKey || (d == 7 && c.family() != Family::minor && ! isMinorish (c)))
        {
            static const char* const inMajor[] { "Home: the tonic.", "In the key.", "Subdominant family: it usually leads to the five.", "Tonic family: rests almost as well as home.", "Tonic family: close to home, but lighter.",
                                                 "Subdominant: a step away from home, with little pull.", "In the key.", "Dominant: it leans back towards home.", "Subdominant family: dark, away from home.",
                                                 "Tonic family: the relative minor of home.", "Subdominant family: it leans gently, by a tone, towards home.", "Dominant family: its root leans up into home." };
            if (minor && d == 2)  return say ("Subdominant family: it usually leads to the five.");
            if (minor && d == 3)  return say ("The relative major: the brighter home of the same notes.");
            if (minor && d == 5)  return say ("The minor four: a step away from home, with little pull.");
            if (minor && d == 7 && isMinorish (c))  return say ("The minor five: a softer pull home, without the leading note.");
            if (minor && d == 10) return up == 5 && isDominant ? say ("The five of " + N (t) + ", the relative major.", Device::none, "V" + tail + "/" + to) : say ("The chord a tone below home: it steps up rather than pulling.");
            return say (inMajor[d], d == 7 && isMajorish (c) && isHome ? Device::five : Device::none);
        }
        if (c.family() == Family::augmented)    return say ("Augmented: its 5th is raised to " + noteName (c, 8, home) + ", which leans up a semitone.", Device::raised);
        if (Mode m; findMode (tonesOf (c), home, m))
            return say ("Borrowed from " + spell (T, home) + " " + Harmony::nameOf (m) + ", which has the same home.", Device::borrowed);
        const auto outs = outsideNotes (c, home);
        return say ("From outside the key: " + listed (outs) + (outs.size() > 1 ? " aren't in it." : " isn't in it."), Device::outside);
    }

    //==============================================================================
    std::string N (const Chord& c) const            { return Harmony::nameOf (c, h); }
    std::string S (int note) const                  { return spell (wrap (note), h); }
    std::string root (const Chord& c) const         { return rootName (c, h); }
    std::string tone (const Chord& c, int i) const  { return noteName (c, i, h); }

    void add (std::string heading, std::string text, std::string deeper)    { found.push_back ({ std::move (heading), std::move (text), std::move (deeper) }); }

    static std::string counted (int n, const char* what)
    {
        static const char* const names[] { "no", "one", "two", "three", "four", "five", "six", "seven" };
        return std::string (names[std::clamp (n, 0, 7)]) + " " + what + (n == 1 ? "" : "s");
    }

    static std::pair<int, const char*> apart (int from, int to)
    {
        const int d = wrap ((to - from) * 7);
        return d <= 6 ? std::pair (d, "clockwise") : std::pair (12 - d, "counterclockwise");
    }

    bool is (const char* family) const
    {
        for (const auto& f : splitText (startsWith (idea.family, "pair:") ? idea.family.substr (5) : idea.family, '+')) if (f == family) return true;
        return false;
    }

    /** The next chord on another root, which may be the first. */
    size_t after (size_t i) const
    {
        size_t k = (i + 1) % p.size();
        while (k != i && p[k].root == p[i].root) k = (k + 1) % p.size();
        return k;
    }

    //==============================================================================
    /** What the idea as a whole does. */
    void wholeIdea()
    {
        if (idea.kind == Kind::go) sections();

        if (is ("hold") && idea.top != 0)
        {
            std::vector<int> held;
            for (int i = 0; i < 12; ++i) if ((idea.top & bit (i)) != 0) held.push_back (i);
            const int a = held.front();
            std::string places;
            std::set<std::string> seen;
            for (const auto& c : p)
                if (seen.insert (N (c)).second && seen.size() <= 4)
                    if (const auto place = placeIn (c, a - c.root); true)
                        places += (places.empty() ? "" : ", then ") + std::string (startsWith (place, "11") ? "an " : "the ") + place + " of " + N (c);
            add ("Common tones", S (a) + " and " + S (held.back()) + " change meaning with each chord: " + S (a) + " is " + places + ". The ear follows both as a thread, so the chords can move without the harmony sounding busy.",
                 "Hold a small shape with the right hand and change only the bass and what's beneath it. It's a good way to find extended chords without thinking of their names.");
        }
        if (is ("rich"))
            add ("Extended chords", "Chords are stacked thirds: root, 3rd, 5th, then 7th, 9th and 13th. The roots, and what each chord does in the key, haven't changed; only the stack is taller.",
                 "The 3rd and 7th say what a chord is, and the 9th and 13th add color, so the 5th, and even the root if a bass has it, can be left out.");
        if (is ("pedal"))
            add ("Pedal point", "With " + S (h.tonic) + " held in the bass, each chord is heard against home, so some rub and some melt in.",
                 "The upper chords keep their own jobs while the bass denies them, which blurs the changes. Ambient, house and film music use this to move without seeming to.");
        if (is ("quartal"))
            add ("Quartal harmony", "Most chords stack thirds. These stack fourths, which don't say major or minor as plainly, so the sound is open.",
                 "Any three notes a fourth apart can belong to several chords, so the same shape can move over a still bass, or stay while the bass moves.");
        if (is ("cluster"))
            for (const auto& c : p)
                if (c.voicing == Voicing::cluster && has (c, 2))
                {
                    add ("Clusters", "In " + N (c) + " the 9th, " + tone (c, 2) + ", sits right beside the 3rd. Chords built of seconds blur a little, which suits quiet songs.",
                         "Seconds are the harshest close interval and also the warmest, depending on where they are. Keep them around the middle of the keyboard: lower down they turn to mud.");
                    break;
                }
        if (is ("line") && idea.lineAt >= 0 && ! idea.line.empty())
        {
            const auto& c = p[(size_t) idea.lineAt];
            std::vector<std::string> steps;
            for (size_t i = 0; i < idea.line.size() && (size_t) idea.lineAt + i < p.size(); ++i)
                if (const auto& x = p[(size_t) idea.lineAt + i]; true) steps.push_back (tone (x, c.root + idea.line[i] - x.root));
            std::string line;
            for (const auto& s : steps) line += (line.empty() ? "" : " – ") + s;
            add ("Line cliché", "The chord doesn't change what it does; one voice does the moving: " + line + ".",
                 "The chords in between are just what the line makes on its way, and some would be tense on their own. Keep that voice where it can be heard, at the top or in the middle.");
        }
        if (is ("bassline"))
            add ("Inversions", "A chord with its 3rd or 7th in the bass is less settled than one on its root, so it wants to step on, and the bass becomes a melody.",
                 "The outer voices are heard best. Try a tune that goes the opposite way to the bass.");
        if (idea.parallel)
            add ("Planing", "One shape slides about without changing, so the ear follows the shape rather than what each chord does in the key.",
                 "Moving every voice the same way is what classical harmony tells you to avoid, and here it's the point: it makes the chords one thick melody. Chord memory on a synth does the same.");
        if (is ("nro"))
            add ("One voice at a time", "Each change keeps two notes and moves the third by a semitone or a tone. The roots jump about, but the hand barely moves, so it sounds smooth however far it goes.",
                 "On the map of shared notes each chord is a triangle, and these moves flip it over one of its sides. It's the logic of a lot of film music, where the key matters less than the next small step.");
        if (is ("hexa"))
            add ("Equal thirds", "The roots are a major third apart each time, so they divide the octave equally and none outranks another. The ear holds on to the note each pair shares.",
                 "On the circle of fifths they form a triangle, four steps apart, as far as three points can be.");
        if (is ("coltrane"))
            add ("Three homes", "The resting chords are major thirds apart, and split the octave into three. Each is prepared by its own five, so every home is properly reached, but none lasts.",
                 "It works best as a short burst, usually where a plain two-five back home would go. Over it, a tune has to change scale with every pair of chords.");
        if (startsWith (idea.family, "vamp") && p.size() > 1) mode();
        if (startsWith (idea.family, "staple:"))
            add ("A familiar loop", idea.family.substr (7) + " is well worn in this style. Familiar changes leave the listener free for the words, the tune or the groove.",
                 "The numerals count from home, so the same loop can be played in any key. Capitals are major chords and small letters minor.");
    }

    void sections()
    {
        const auto numerals = [&]
        {
            std::string out;
            for (size_t i = 0; i < p.size(); ++i) if (i == 0 || p[i].root != p[i - 1].root) out += (out.empty() ? "" : " – ") + degreeOf (p[i], h);
            return out;
        };

        if (h.majorKey() != old.majorKey() && h.tonic != old.tonic)
        {
            const auto [steps, turn] = apart (old.majorKey(), h.majorKey());
            const int shared = count (h.scale() & old.scale());
            std::string text = keyName (old) + " to " + keyName (h) + " is " + (steps < 6 ? counted (steps, "step") + " " + turn : std::string ("six steps")) + " on the circle of fifths" + (steps < 6 ? "" : ", as far apart as keys can be") + ". ";
            if (idea.lead.size() >= 2)
            {
                const auto &two = idea.lead[idea.lead.size() - 2], &five = idea.lead.back();
                if (within (tonesOf (two), old.scale()))
                    text += N (two) + " belongs to " + keyName (old) + " already, and it's the two of " + keyName (h) + ": a pivot, heard one way as it arrives and another as it leaves. " + N (five) + " then confirms the new key.";
                else
                    text += N (two) + " – " + N (five) + " is the two-five of the new key, and its pull is strong enough to take the ear along.";
            }
            else if (idea.lead.size() == 1 && idea.lead[0].family() == Family::diminished)
                text += N (idea.lead[0]) + " leads there. Its notes are evenly spaced, so any of them can be the leading note: here it's " + spell (idea.lead[0].root, h, true) + ", a semitone below " + S (h.tonic) + ".";
            else if (idea.lead.size() == 1)
                text += N (idea.lead[0]) + " is the five of the new key, and its pull is enough to take the ear along.";
            else if (idea.goesStraight)
                text += "Nothing prepares it: the new key is simply there, and the ear catches up within a chord or two.";
            add ("Changing key", text, "The two keys share " + counted (shared, "note") + " of seven, so " + (shared <= 4 ? "the change feels like a new place rather than a new shade." : "the change is gentle.")
                                           + (isAnyStep (h.tonic - old.tonic) ? " Keys a third apart like these lift a chorus without the obvious push of a key change by a semitone." : ""));
        }
        else if (h.tonic == old.tonic && h.isMinor() != old.isMinor())
            add ("Parallel keys", keyName (old) + " and " + keyName (h) + " share a home but not a key signature. " + (h.isMinor() ? "The move to minor goes counterclockwise on the circle of fifths, towards the flats, and sounds like a light going out." : "The move to major goes clockwise on the circle of fifths, towards the sharps, and sounds like a light coming on."),
                 "The change is easy to hear because home and its 5th, " + S (h.tonic + 7) + ", stay put while the 3rd moves a semitone.");
        else if (h.majorKey() == old.majorKey() && h.tonic != old.tonic)
            relativeKeys (old, h);

        if (startsWith (idea.family, "own:door") || startsWith (idea.family, "own:ending"))
            add ("Same chords, another start", "The ear takes the first chord of a section as its footing. With " + N (p[0]) + " there" + (p[0].root == h.tonic ? "" : ", and home held back") + ", the chords that follow are heard in a new light, though little has changed.",
                 "Second sections in songs mostly reuse the first one's chords: it's cheaper on the ear than new ones, and it keeps the song in one piece. A change of tune, register or drums on top does the rest.");
        else if (startsWith (idea.family, "own:"))
            add ("Turned round", "The same chords in another order: each keeps its job in the key, but leads somewhere else.", "What a chord does depends as much on what comes after it as on its notes, so changing the order is the least you can do to get a new section.");
        else if (startsWith (idea.family, "late"))
        {
            for (size_t i = 0; i + 1 < p.size(); ++i)
                if (p[i].isNew)
                {
                    const auto outs = outsideNotes (p[i], h);
                    add ("A delayed arrival", "By now the ear knows what comes next, so " + N (p[i]) + " in its place is a surprise" + (outs.empty() ? "" : ", and " + listed (outs) + (outs.size() > 1 ? " aren't" : " isn't") + " in the key") + ". " + N (p[i + 1]) + " then turns up late, and lands with more weight than it had.",
                         "Holding back something expected works on rhythm as well as harmony: the loop you've taught the listener is what makes it possible, so let it go round a few times first. It often makes the section longer by a bar or two, which is fine.");
                    break;
                }
        }
        if (idea.from == Idea::From::middle && ! startsWith (idea.family, "late"))
            add ("Leaving halfway", "The section starts as your loop does, so nothing seems to have changed until the turn in the middle. That makes the turn the surprise, not the downbeat.",
                 "Many songs join their sections this way: the last time round is cut short or bent, so the next part is already under way before the listener notices.");
        if (startsWith (idea.family, "known:"))
            add ("A familiar loop", idea.family.substr (6) + " is well worn in songs. Familiar changes leave the listener free for the words, the tune or the groove.",
                 "The numerals count from home, so the same loop can be played in any key. Capitals are major chords and small letters minor.");
        else if (idea.from == Idea::From::inKey)
        {
            const bool held = std::none_of (p.begin(), p.end(), [this] (const Chord& c) { return c.root == h.tonic; });
            add ("Other chords of the key", numerals() + ": every chord is from " + keyName (h) + ". " + (held ? "Home, " + S (h.tonic) + ", never appears, so the section feels on its way somewhere, and coming back to it is the reward." : "Only the order, and where home falls, is new."),
                 "The commonest way to write a second section is to stay in the key and move the weight: a verse that sits on home is answered by a section that starts on the four, the two or the six.");
        }
    }

    static bool isAnyStep (int d)       { d = wrap (d); return d == 3 || d == 4 || d == 8 || d == 9; }

    void relativeKeys (const Home& from, const Home& to)
    {
        add ("Relative keys", keyName (from) + " and " + keyName (to) + " share every note, so they're at the same place on the circle of fifths. What changes is where the music rests.",
             "A new section can move home without any new notes: start on " + spell (to.tonic, to) + ", come back to it often, and let the tune end on its notes.");
    }

    void mode()
    {
        const auto name = idea.family.substr (4);
        struct Row { const char* name; Mode mode; int note; const char* place; };
        for (const auto& r : { Row { "Dorian", Mode::dorian, 9, "raised sixth" }, Row { "Phrygian", Mode::phrygian, 1, "flat second" }, Row { "Lydian", Mode::lydian, 6, "raised fourth" },
                               Row { "Mixolydian", Mode::mixolydian, 10, "flat seventh" }, Row { "minor", Mode::minor, 8, "flat sixth" } })
            if (name == r.name)
            {
                const Home key { h.tonic, r.mode };
                add (r.mode == Mode::minor ? "Plain minor" : name + " mode", "With one home and little movement, the choice of scale is the harmony. The note to listen for is " + spell (wrap (h.tonic + r.note), key) + ", the " + r.place + ": it's what makes this " + keyName (key) + " and not another scale.",
                     keyName (key) + " has the notes of " + spell (key.majorKey(), key) + " major, but home is " + spell (h.tonic, key) + ". Repetition keeps it there rather than a dominant, so avoid a strong five chord, or the ear will drift to " + spell (key.majorKey(), key) + " major.");
            }
    }

    //==============================================================================
    /** What the chords do, those that are new first. */
    void devices()
    {
        for (bool isNew : { true, false })
            for (size_t i = 0; i < p.size(); ++i)
                if (p[i].isNew == isNew && (isNew || info[i].device == Device::secondary || info[i].device == Device::tritone || info[i].device == Device::borrowed || info[i].device == Device::backDoor || info[i].device == Device::minorFour))
                    device (i);
        mediants();
    }

    void device (size_t i)
    {
        const auto &c = p[i], &t = p[after (i)];
        const bool toMinor = isMinorish (t);
        const std::string step = "On the circle of fifths, falling a fifth is one step counterclockwise, and it's the strongest move in harmony. ";
        const bool resolves = wrap (t.root - c.root) == 5;
        switch (info[i].device)
        {
            case Device::secondary:
            {
                const Chord five { c.root, seven };
                add ("Secondary dominant", step + N (c) + " makes that step to " + N (t) + ", treating it as home for a moment. In numerals that's " + info[i].numeral + ": the five of " + degreeOf (t, h) + ".",
                     "The pull comes from " + tone (five, 4) + ", its 3rd, which rises a semitone to " + tone (t, 0) + (pulls (c) && has (t, toMinor ? 3 : 4) ? ", while its 7th, " + tone (five, 10) + ", falls a " + (toMinor ? "tone" : "semitone") + " to " + tone (t, toMinor ? 3 : 4) + "." : "."));
                break;
            }
            case Device::minorFive:
                add ("The major five", (resolves ? step + N (c) + " makes that step home to " + N (t) + ". " : std::string()) + keyName (h.mode == Mode::harmonicMinor ? homeAt (h.tonic, true) : h) + " by itself gives a minor five, with a much weaker pull.",
                     "The difference is one note: " + spell (wrap (c.root + 3), h) + " is raised to " + tone (c, 4) + ", a semitone below home. In a minor key, that's the harmonic minor scale.");
                break;
            case Device::five:
                add ("The five of home", step + N (c) + " makes that step home to " + N (t) + ".",
                     tone (c, 4) + ", its 3rd, is the leading note: it's a semitone below " + S (h.tonic) + " and wants to rise to it." + (pulls (c) ? " Its 7th, " + tone (c, 10) + ", wants to fall. The two are a tritone apart, and that's where the tension is." : " Add the 7th, " + tone (c.with (seven), 10) + ", and it pulls harder."));
                break;
            case Device::twoFive:
            {
                const auto& target = p[after (after (i))];
                add ("Two-five", N (c) + " – " + N (t) + " – " + N (target) + " is two steps in a row counterclockwise on the circle of fifths. The two sets up the five, and the five pulls to its target. It's the basic phrase of jazz harmony, and it can lead into almost any chord.",
                     has (c, 10) && has (t, 4) ? "The 7th of " + N (c) + ", " + tone (c, 10) + ", falls a semitone to " + tone (t, 4) + ", the 3rd of " + N (t) + ", while its 3rd, " + tone (c, 3) + ", stays as the 7th. Those two notes, the guide tones, spell out the harmony by themselves."
                                               : "Give both their 7ths and two notes spell out the harmony by themselves: the 3rd and 7th of each chord, which move by a semitone or not at all.");
                break;
            }
            case Device::tritone:
            {
                const Chord v { wrap (t.root + 7), seven };
                add ("Tritone substitution", N (c) + " and " + N (v) + " are opposite each other on the circle of fifths, yet pull to the same place, because they share the two notes that do the pulling: " + tone (v, 4) + " and " + tone (v, 10) + ". Swap one for the other, and the bass slides down a semitone in place of falling a fifth.",
                     "A " + std::string ("♯11 on top would be ") + root (v) + ", the root of the chord it replaces. The scale that fits is " + root (c) + " major with a raised fourth and a flat seventh, called Lydian dominant.");
                break;
            }
            case Device::diminished:
            {
                const Chord v { wrap (t.root + 7), seven };
                add ("Passing diminished", N (c) + " fills the semitone below " + root (t) + ", so the bass climbs into it. It's also a dominant in disguise: it has the notes of " + root (v) + "7♭9 without its root, so it pulls to " + N (t) + " as " + root (v) + "7 would.",
                     "A diminished seventh stacks minor thirds, so it divides the octave evenly and any of its four notes can act as the root. There are only three different ones, and each can lead to several places by semitone, which makes them handy for sudden key changes.");
                break;
            }
            case Device::minorFour:
                add ("Borrowed minor four", N (c) + " is the four chord of " + root (homeOf (c)) + " minor, borrowed while " + root (homeOf (c)) + " is " + (isMinorish (homeOf (c)) ? "minor already" : "major") + ". Swapping chords between keys with the same home is called modal interchange.",
                     tone (c, 3) + ", its 3rd, is the note that isn't in the major key. It falls a semitone to " + S (c.root + 2) + ", so the way home is a sigh rather than a push.");
                break;
            case Device::backDoor:
                add ("Back-door cadence", N (c) + " is built on the flat seven of " + S (h.tonic) + ", borrowed from the minor side. It goes home by stepping up a tone, where the usual five would fall a fifth.",
                     "The five's leading note, " + spell (wrap (h.tonic + 11), h, true) + ", is missing, so nothing pushes up into " + S (h.tonic) + ". The arrival is softer, and sounds bright because of where it came from.");
                break;
            case Device::dorian:
                add ("Dorian color", "The plain minor scale has a minor four. " + N (c) + " is a major one, with " + tone (c, 4) + ", the raised sixth of " + S (h.tonic) + ": brighter, but still minor.",
                     N (c) + " needn't lead anywhere, even with a seventh: in Dorian that's color, not tension. For tunes, " + tone (c, 4) + " is the note to lean on: it's the one that differs from plain " + S (h.tonic) + " minor.");
                break;
            case Device::borrowed:
                if (Mode m; findMode (tonesOf (c), h, m))
                {
                    const auto outs = outsideNotes (c, h);
                    if (outs.empty()) break;
                    add ("Modal interchange", N (c) + " comes from " + S (h.tonic) + " " + Harmony::nameOf (m) + ". Swapping chords between scales that share a home is modal interchange: home doesn't move, so this is a change of light, not of place.",
                         std::string (outs.size() > 1 ? "The notes that give it away: " : "The note that gives it away: ") + listed (outs) + ". A tune can use " + (outs.size() > 1 ? "them" : "it") + " while this chord lasts, then go back to " + keyName (h) + ".");
                }
                break;
            case Device::raised:
                add ("Raised fifth", N (c) + " raises its 5th to " + tone (c, 8) + ", which leans up a semitone to " + S (c.root + 9) + ".",
                     "The notes of an augmented chord are all a major third apart, so none sounds like the root and it hangs in the air for a moment before landing.");
                break;
            case Device::none: case Device::outside: break;
        }
    }

    /** The chord a borrowed minor four belongs to: the next, or home. */
    Chord homeOf (const Chord& c) const
    {
        if (wrap (c.root - h.tonic) == 5)
        {
            for (const auto& x : p) if (x.root == h.tonic) return x;
            return { h.tonic, triad };
        }
        return { wrap (c.root + 7), triad };
    }

    /** Two major or two minor chords a third apart, one of them new. */
    void mediants()
    {
        for (size_t i = 0; i < p.size(); ++i)
        {
            const auto &a = p[i], &b = p[(i + 1) % p.size()];
            if (! isAnyStep (b.root - a.root) || ! (a.isNew || b.isNew)) continue;
            const bool major = a.family() == Family::major && b.family() == Family::major, minor = a.family() == Family::minor && b.family() == Family::minor;
            if (! major && ! minor) continue;
            for (int q : { 0, major ? 4 : 3, 7 })
                if (const int up = wrap (a.root + q - b.root); up == 0 || up == 7 || up == (major ? 4 : 3))
                {
                    add ("Chromatic mediant", N (a) + " to " + N (b) + " moves by a third, and both are " + (major ? "major" : "minor") + ". On the circle of fifths that's " + counted (apart (a.root, b.root).first, "step") + " at once, so it sounds like a jump, but it holds together because " + tone (a, q) + " is in both.",
                         "In a key, chords a third apart normally differ, one major and one minor, and share two notes. These share just one, so the color changes without a sense of pull. Film scores use it for wonder or strangeness.");
                    return;
                }
        }
    }

    //==============================================================================
    /** What there is to say about any progression, for when there's room. */
    void otherHabits()
    {
        for (size_t i = 0; i < p.size(); ++i)
        {
            const auto &c = p[i], &t = p[after (i)];
            const int d = wrap (c.root - h.tonic), to = wrap (t.root - h.tonic);
            if (d == 7 && isMajorish (c) && to == (h.isMinor() ? 8 : 9) && isMinorish (t) != h.isMinor())
                add ("A deceptive turn", N (c) + " promises home, but " + N (t) + " comes instead. It works because the two have most of their notes in common, so it's a near miss rather than a mistake.",
                     "It's a way to keep a section going when it could have ended: do it once, then go home properly the second time.");
            if (info[i].device == Device::five) device (i);
            if (d == 5 && to == 0 && ! isMinorish (c))
                add ("Four to home", N (c) + " goes home to " + N (t) + " the gentle way: the leading note, " + spell (wrap (h.tonic + 11), h, true) + ", isn't there to push.",
                     "It's the amen at the end of a hymn. " + S (h.tonic) + " is in both chords, so home is half there before it arrives.");
        }
        const auto& last = p.back();
        if (wrap (last.root - h.tonic) == 7 && ! isMinorish (last))
            add ("An open ending", "It ends on the five, " + N (last) + ", which asks for home. That makes it a good lead into a section that starts on " + S (h.tonic) + ", such as a chorus.",
                 last.family() == Family::suspended ? "It's suspended: its 4th, " + tone (last, 5) + ", is held in place of the 3rd, " + tone (last.with (triad), 4) + ". That softens the pull."
                                                    : "For a softer lift, make it a sus4: " + tone (last.with (sus4), 5) + " in place of " + tone (last, 4) + ".");
        if (std::none_of (p.begin(), p.end(), [this] (const Chord& c) { return c.root == h.tonic; }))
            add ("Home held back", "Home, " + S (h.tonic) + ", never appears, so it keeps floating.", "A section without home gives the one after it something to deliver: put " + S (h.tonic) + " on its first beat.");
        std::map<int, int> standing;        // a bass that's held needs no more said about it
        for (const auto& c : p) if (c.low() != c.root) ++standing[c.low()];
        for (const auto& c : p)
            if (c.low() != c.root && standing[c.low()] < 2)
            {
                add ("Another note in the bass", N (c) + " has " + tone (c, c.low() - c.root) + " in the bass, not its root, which makes it less settled and smooths the way to its neighbors.", "The bass and the top line are heard best, so it's worth treating the bass as a second tune.");
                break;
            }
        if (found.empty() && std::all_of (p.begin(), p.end(), [this] (const Chord& c) { return within (tonesOf (c), h.scale()); }))
            add ("Staying in the key", "Every chord is from " + keyName (h) + ", and none of them pulls hard, so it can go round for a long time.", "With so little tension in the chords, the tune, the rhythm and what's added or taken away have to give it its shape.");
    }
};
}
