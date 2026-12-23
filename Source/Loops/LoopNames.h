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
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/**
    What a loop's file and folder names say: its tempo, key, kind (full kit, hats, a fill...), and
    whether it's a loop or a one-shot. Free of JUCE so tests/loop-library can check it on its own.

    Sample packs name things in many ways, so tempos come in strengths:

    - Strong: a number marked as a tempo ("85 BPM", "_104bpm", "BPM 120", "[156]"), or a folder
      named only by a number ("110").
    - A pack code: letters, a number and a word, underscored ("ABCD_76_JAZZ_LP_22" is 76 BPM).
    - Weak: any other number on its own in the tempo range ("Tom Loop 94"). Only taken when the
      loop's length is then a whole number of bars, as a stray number seldom makes it one.

    Strong and code tempos outside 50 to 200 BPM are halved or doubled into it (a "220" jazz
    groove plays as 110, the way a beat grid would count it); weak ones outside it are ignored.
*/
namespace Loops
{
constexpr double lowestTempo = 50.0;
constexpr double highestTempo = 200.0;

//==============================================================================
namespace NameDetail
{
    inline bool isDigit (char c) { return c >= '0' && c <= '9'; }
    inline bool isAlpha (char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
    inline bool isUpper (char c) { return c >= 'A' && c <= 'Z'; }
    inline bool isLower (char c) { return c >= 'a' && c <= 'z'; }
    inline char lower (char c)   { return isUpper (c) ? (char) (c - 'A' + 'a') : c; }

    inline std::string toLower (std::string_view s)
    {
        std::string out (s);
        for (auto& c : out)
            c = lower (c);
        return out;
    }

    inline bool isSeparator (char c)
    {
        return ! isDigit (c) && ! isAlpha (c) && c != '#' && c != '.';
    }

    inline bool isNumber (std::string_view s)
    {
        return ! s.empty() && std::all_of (s.begin(), s.end(), [] (char c) { return isDigit (c); });
    }

    inline bool isWord (std::string_view s)
    {
        return ! s.empty() && std::all_of (s.begin(), s.end(), [] (char c) { return isAlpha (c); });
    }

    struct Token
    {
        std::string text;
        char before = 0;            // the separator before it, or 0 at the start
        char after = 0;             // and after it, or 0 at the end
    };

    /** Splits a name at spaces, underscores, dashes, brackets and the like. Dots stay inside
        tokens ("92.5"), unless they end one ("Vol." is "Vol"). */
    inline std::vector<Token> tokens (std::string_view name)
    {
        std::vector<Token> out;
        size_t i = 0;

        while (i < name.size())
        {
            const size_t start = i;

            while (i < name.size() && ! isSeparator (name[i]))
                ++i;

            if (i > start)
            {
                Token t;
                t.text = std::string (name.substr (start, i - start));

                while (! t.text.empty() && t.text.back() == '.')
                    t.text.pop_back();

                while (! t.text.empty() && t.text.front() == '.')
                    t.text.erase (t.text.begin());

                t.before = start > 0 ? name[start - 1] : 0;
                t.after = i < name.size() ? name[i] : 0;

                if (! t.text.empty())
                    out.push_back (std::move (t));
            }

            while (i < name.size() && isSeparator (name[i]))
                ++i;
        }

        return out;
    }

    /** Words for matching kinds: lowercase, split at separators, at camel case ("ClosedHH" is
        "closed", "hh") and between letters and digits ("Ride03" is "ride", "03"). */
    inline std::vector<std::string> words (std::string_view name)
    {
        std::vector<std::string> out;
        std::string current;

        auto flush = [&]
        {
            if (! current.empty())
                out.push_back (toLower (current));
            current.clear();
        };

        for (size_t i = 0; i < name.size(); ++i)
        {
            const char c = name[i];

            if (! isAlpha (c) && ! isDigit (c))
            {
                flush();
                continue;
            }

            if (! current.empty())
            {
                const char p = current.back();
                const bool lowerToUpper = isLower (p) && isUpper (c);
                const bool letterDigit = isAlpha (p) != isAlpha (c);
                const bool upperRunEnds = isUpper (p) && isUpper (c) && i + 1 < name.size() && isLower (name[i + 1])
                                       && current.size() > 1;

                if (lowerToUpper || letterDigit || upperRunEnds)
                    flush();
            }

            current += c;
        }

        flush();
        return out;
    }

    inline bool contains (std::initializer_list<const char*> list, const std::string& word)
    {
        for (const char* w : list)
            if (word == w)
                return true;

        return false;
    }

    inline double parseNumber (std::string_view s)
    {
        return std::strtod (std::string (s).c_str(), nullptr);
    }

    /** A tempo to the range by halving or doubling, or 0 if it can't be brought there. */
    inline double foldTempo (double bpm, bool& folded)
    {
        folded = false;

        if (bpm <= 0 || ! std::isfinite (bpm))
            return 0;

        for (int i = 0; i < 3 && bpm > highestTempo; ++i)
            bpm *= 0.5, folded = true;

        for (int i = 0; i < 3 && bpm < lowestTempo; ++i)
            bpm *= 2.0, folded = true;

        return bpm >= lowestTempo && bpm <= highestTempo ? bpm : 0;
    }

    /** A number token, 2 or 3 digits with an optional decimal, with no leading zero ("05" is a
        take, not a tempo). */
    inline bool tempoLikeNumber (std::string_view s)
    {
        const size_t dot = s.find ('.');
        const auto whole = s.substr (0, dot);

        if (whole.size() < 2 || whole.size() > 3 || ! isNumber (whole) || whole[0] == '0')
            return false;

        if (dot == std::string_view::npos)
            return true;

        const auto fraction = s.substr (dot + 1);
        return ! fraction.empty() && fraction.size() <= 2 && isNumber (fraction);
    }
} // namespace NameDetail

//==============================================================================
struct TempoCandidate
{
    enum class Strength { weak, code, strong };

    double bpm = 0;
    Strength strength = Strength::weak;
    bool folded = false;            // halved or doubled into the range
};

/** The tempos a file name (without its extension) gives, strongest first. */
inline std::vector<TempoCandidate> tempoCandidatesFromName (std::string_view name)
{
    using namespace NameDetail;
    std::vector<TempoCandidate> out;
    const auto lowerName = toLower (name);

    auto add = [&out] (double bpm, TempoCandidate::Strength strength)
    {
        TempoCandidate c;
        c.strength = strength;

        if (strength == TempoCandidate::Strength::weak)
        {
            if (bpm < lowestTempo || bpm > highestTempo)
                return;
            c.bpm = bpm;
        }
        else
        {
            c.bpm = foldTempo (bpm, c.folded);
        }

        if (c.bpm > 0)
            out.push_back (c);
    };

    // "85 BPM", "_104bpm", "92.5bpm", and "BPM 120", "bpm_120"
    for (size_t at = lowerName.find ("bpm"); at != std::string::npos; at = lowerName.find ("bpm", at + 3))
    {
        size_t end = at;
        while (end > 0 && (lowerName[end - 1] == ' ' || lowerName[end - 1] == '_' || lowerName[end - 1] == '-'))
            --end;

        size_t start = end;
        while (start > 0 && (isDigit (lowerName[start - 1]) || lowerName[start - 1] == '.'))
            --start;

        if (start < end && tempoLikeNumber (std::string_view (lowerName).substr (start, end - start))
            && (start == 0 || ! isDigit (lowerName[start - 1])))
        {
            add (parseNumber (std::string_view (lowerName).substr (start, end - start)), TempoCandidate::Strength::strong);
            continue;
        }

        size_t numberStart = at + 3;
        while (numberStart < lowerName.size() && (lowerName[numberStart] == ' ' || lowerName[numberStart] == '_'
                                                  || lowerName[numberStart] == '-' || lowerName[numberStart] == ':'))
            ++numberStart;

        size_t numberEnd = numberStart;
        while (numberEnd < lowerName.size() && (isDigit (lowerName[numberEnd]) || lowerName[numberEnd] == '.'))
            ++numberEnd;

        if (numberEnd > numberStart && tempoLikeNumber (std::string_view (lowerName).substr (numberStart, numberEnd - numberStart))
            && (numberEnd == lowerName.size() || ! isAlpha (lowerName[numberEnd])))
            add (parseNumber (std::string_view (lowerName).substr (numberStart, numberEnd - numberStart)), TempoCandidate::Strength::strong);
    }

    const auto parts = tokens (name);

    // "[156]"
    for (const auto& t : parts)
        if (t.before == '[' && t.after == ']' && tempoLikeNumber (t.text))
            add (parseNumber (t.text), TempoCandidate::Strength::strong);

    // A pack code: "ABCD_76_JAZZ", "abc_130_drum"
    for (size_t i = 0; i + 2 < parts.size(); ++i)
    {
        const auto& code = parts[i].text;
        const auto& number = parts[i + 1].text;
        const auto& word = parts[i + 2].text;

        if (code.size() >= 2 && code.size() <= 6 && isWord (code) && parts[i].after == '_'
            && isNumber (number) && tempoLikeNumber (number) && parts[i + 1].after == '_'
            && word.size() >= 3 && isWord (word))
            add (parseNumber (number), TempoCandidate::Strength::code);
    }

    // Weak: any other number on its own, except next to a unit ("8 bars", "24 bit")
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& t = parts[i];

        if (! tempoLikeNumber (t.text) || t.before == '[')
            continue;

        const auto next = i + 1 < parts.size() ? toLower (parts[i + 1].text) : std::string();

        if (contains ({ "bpm", "bit", "bits", "khz", "hz", "k", "ms", "s", "sec", "bar", "bars", "beat", "beats", "st", "x" }, next))
            continue;

        add (parseNumber (t.text), TempoCandidate::Strength::weak);
    }

    std::stable_sort (out.begin(), out.end(), [] (const TempoCandidate& a, const TempoCandidate& b) { return a.strength > b.strength; });
    return out;
}

/** The tempos a folder name gives: as a file name's, but without weak ones, and a folder named
    by a number alone ("110") is strong. */
inline std::vector<TempoCandidate> tempoCandidatesFromFolder (std::string_view name)
{
    using namespace NameDetail;
    auto out = tempoCandidatesFromName (name);
    out.erase (std::remove_if (out.begin(), out.end(), [] (const TempoCandidate& c) { return c.strength == TempoCandidate::Strength::weak; }),
               out.end());

    const auto parts = tokens (name);

    if (out.empty() && parts.size() == 1 && tempoLikeNumber (parts[0].text))
    {
        TempoCandidate c;
        c.strength = TempoCandidate::Strength::strong;
        c.bpm = foldTempo (parseNumber (parts[0].text), c.folded);

        if (c.bpm > 0)
            out.push_back (c);
    }

    return out;
}

//==============================================================================
/** How a tempo fits a loop's length. */
struct LengthFit
{
    double beats = 0;               // the length in beats, at the tempo
    int wholeBeats = 0;             // the nearest whole number of beats
    bool whole = false;             // within a few hundredths of a beat of it
    bool nearlyWhole = false;       // within a quarter beat: trimmed short, or with a tail
    bool trimmed = false;           // nearly whole, and short of it
    bool wholeBars = false;         // whole, and a whole number of bars (or half a bar)
};

inline LengthFit fitLength (double seconds, double bpm, int beatsPerBar = 4)
{
    LengthFit fit;

    if (seconds <= 0 || bpm <= 0)
        return fit;

    beatsPerBar = beatsPerBar > 0 ? beatsPerBar : 4;
    fit.beats = seconds * bpm / 60.0;
    fit.wholeBeats = (int) std::lround (fit.beats);

    const double off = fit.beats - fit.wholeBeats;
    const double tolerance = std::max (0.03, 0.004 * fit.beats);

    fit.whole = fit.wholeBeats > 0 && std::abs (off) <= tolerance;
    fit.nearlyWhole = fit.wholeBeats > 0 && std::abs (off) <= 0.25;
    fit.trimmed = fit.nearlyWhole && ! fit.whole && off < 0;
    fit.wholeBars = fit.whole && (fit.wholeBeats % beatsPerBar == 0 || fit.wholeBeats * 2 == beatsPerBar);
    return fit;
}

/** Whether a weak tempo is believable for a loop this long: a whole number of bars, 1 to 32. */
inline bool weakTempoFits (double seconds, double bpm, int beatsPerBar = 4)
{
    const auto fit = fitLength (seconds, bpm, beatsPerBar);
    return fit.wholeBars && fit.wholeBeats >= beatsPerBar && fit.wholeBeats <= 32 * beatsPerBar;
}

//==============================================================================
struct Key
{
    enum class Mode { unknown, major, minor };

    int root = -1;                  // 0 is C, 11 is B; -1 if none
    Mode mode = Mode::unknown;

    bool known() const { return root >= 0; }
    bool operator== (const Key& other) const { return root == other.root && mode == other.mode; }

    std::string name() const
    {
        static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

        if (! known())
            return {};

        return std::string (names[root % 12]) + (mode == Mode::minor ? "m" : (mode == Mode::major ? "" : "?"));
    }
};

namespace NameDetail
{
    /** A key root ("F", "F#", "Gb"), with whatever follows it in the same token. */
    inline bool parseRoot (std::string_view s, int& root, std::string_view& rest, bool& accidental)
    {
        static const int letters[] { 9, 11, 0, 2, 4, 5, 7 };   // A to G

        if (s.empty())
            return false;

        const char c = lower (s[0]);

        if (c < 'a' || c > 'g')
            return false;

        root = letters[c - 'a'];
        size_t i = 1;
        accidental = false;

        if (i < s.size() && (s[i] == '#' || s[i] == 'b'))
        {
            // "Bb" and "Eb" are flats; "Ebmin" too. But "bmin" is B minor, so only after the letter
            root = (root + (s[i] == '#' ? 1 : 11)) % 12;
            accidental = true;
            ++i;
        }

        rest = s.substr (i);
        return true;
    }

    /** "m", "min", "minor", "maj", "major" (any case, but "m" only as lowercase). */
    inline bool parseMode (std::string_view s, Key::Mode& mode)
    {
        const auto l = toLower (s);

        if (s == "m" || l == "min" || l == "minor")
            return mode = Key::Mode::minor, true;

        if (l == "maj" || l == "major")
            return mode = Key::Mode::major, true;

        return false;
    }
} // namespace NameDetail

/** The key a name gives: "F# Min", "Amin", "Gbmin", "D#maj", "Am", a lone "Ab" or "F#", and a
    lone letter at the end ("Bass Loop 120 C") when `allowBareLetter` (not for drums, whose
    names end in section letters: "Groove A"), or straight after a tempo ("140_C_Name").
    Folders: pass false. */
inline Key keyFromName (std::string_view name, bool allowBareLetter)
{
    using namespace NameDetail;
    const auto parts = tokens (name);

    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& text = parts[i].text;
        int root = -1;
        std::string_view rest;
        bool accidental = false;

        if (! parseRoot (text, root, rest, accidental))
            continue;

        const bool upperRoot = isUpper (text[0]);
        Key::Mode mode = Key::Mode::unknown;

        // In the same token: "Amin", "Gbmin", "D#maj", "Am" (but not "am", a word)
        if (! rest.empty())
        {
            if (parseMode (rest, mode) && (upperRoot || rest.size() > 1))
                return { root, mode };
            continue;
        }

        // The mode in the next token: "F# Min", "C minor", "A m"
        if (i + 1 < parts.size() && parseMode (parts[i + 1].text, mode) && (upperRoot || parts[i + 1].text.size() > 1))
            return { root, mode };

        if (! upperRoot)
            continue;

        // A lone sharp or flat root: "F#", "Ab"
        if (accidental)
            return { root, Key::Mode::unknown };

        // A lone letter straight after the tempo, as packs name "140_C_Name"
        if (allowBareLetter && i > 0 && tempoLikeNumber (parts[i - 1].text))
            return { root, Key::Mode::unknown };

        // A lone letter, last, after a word that isn't a section's
        if (allowBareLetter && i + 1 == parts.size() && i > 0)
        {
            const auto previous = toLower (parts[i - 1].text);

            if (previous.size() > 1
                && ! contains ({ "part", "section", "groove", "fill", "verse", "chorus", "var", "variation", "take", "beat",
                                 "loop", "version", "ver", "pattern", "mix", "kit", "side", "track", "intro", "outro",
                                 "bridge", "hook", "drop", "break", "bar", "bars", "alt", "type", "set", "style", "no",
                                 "vol", "room", "mic", "layer", "round", "rr", "sample", "sound", "scene", "song", "the" },
                               previous))
                return { root, Key::Mode::unknown };
        }
    }

    return {};
}

//==============================================================================
enum class Kind
{
    unknown,
    fullKit,
    kickAndSnare,
    kick,
    snare,
    hats,
    cymbals,
    percussion,
    top,            // hats, cymbals or percussion together, without kick and snare
    fill,
    pitched,        // bass, keys, music, voice
    effects
};

inline const char* kindName (Kind k)
{
    switch (k)
    {
        case Kind::fullKit:      return "full kit";
        case Kind::kickAndSnare: return "kick and snare";
        case Kind::kick:         return "kick";
        case Kind::snare:        return "snare";
        case Kind::hats:         return "hats";
        case Kind::cymbals:      return "cymbals";
        case Kind::percussion:   return "percussion";
        case Kind::top:          return "top";
        case Kind::fill:         return "fill";
        case Kind::pitched:      return "pitched";
        case Kind::effects:      return "effects";
        case Kind::unknown:      break;
    }

    return "unknown";
}

inline bool isDrumKind (Kind k)
{
    return k != Kind::unknown && k != Kind::pitched && k != Kind::effects;
}

/** The kind a name gives, from its words. A fill is a fill whatever plays in it; then the drums
    named (kick and snare and hats is a full kit); then a top loop, effects, pitched parts, and
    last the general drum words ("drums", "groove", "kit"). `generic` says when only those gave
    it, so a folder that names something more particular ("Bass") can win. */
inline Kind kindFromName (std::string_view name, bool* generic = nullptr)
{
    if (generic != nullptr)
        *generic = false;

    using namespace NameDetail;
    auto w = words (name);

    // "Drum & Bass" and "Drum n Bass" are a genre, not drums and a bass part
    for (size_t i = 0; i + 1 < w.size(); ++i)
    {
        const bool genre = (w[i] == "drum" || w[i] == "drums")
                        && ((w[i + 1] == "bass") || (i + 2 < w.size() && (w[i + 1] == "and" || w[i + 1] == "n") && w[i + 2] == "bass"));

        if (genre)
        {
            const size_t count = w[i + 1] == "bass" ? 2 : 3;
            w.erase (w.begin() + (long) i, w.begin() + (long) (i + count));
            --i;
        }
    }

    w.erase (std::remove (w.begin(), w.end(), "dnb"), w.end());

    bool fill = false, kick = false, snare = false, hats = false, cymbals = false, percussion = false;
    bool top = false, effects = false, pitched = false, drums = false;

    for (size_t i = 0; i < w.size(); ++i)
    {
        const auto& s = w[i];
        const auto next = i + 1 < w.size() ? w[i + 1] : std::string();

        if (contains ({ "fill", "fills" }, s))
            fill = true;
        else if (contains ({ "kick", "kicks", "kik", "kikz", "kiks", "bd", "bassdrum" }, s) || (s == "bass" && next == "drum"))
            kick = true, i += s == "bass" ? 1 : 0;
        else if (contains ({ "snare", "snares", "snr", "snrs", "snarez", "sidestick" }, s))
            snare = true;
        else if (contains ({ "hat", "hats", "hihat", "hihats", "hh", "hhs", "closedhh", "openhh" }, s))
            hats = true;
        else if (contains ({ "cymbal", "cymbals", "ride", "rides", "crash", "crashes", "china", "splash" }, s))
            cymbals = true;
        else if (contains ({ "perc", "percs", "percussion", "shaker", "shakers", "tamb", "tambo", "tambos", "tambourine",
                             "tambourines", "conga", "congas", "bongo", "bongos", "clap", "claps", "cowbell", "rim",
                             "rimshot", "clave", "claves", "guiro", "cabasa", "triangle", "tom", "toms", "timbale",
                             "timbales", "djembe", "snap", "snaps", "cajon", "hand" }, s))
            percussion = true;
        else if (contains ({ "top", "tops", "toploop", "toploops" }, s))
            top = true;
        else if (contains ({ "fx", "sfx", "riser", "risers", "uplift", "uplifter", "downlifter", "impact", "impacts",
                             "sweep", "sweeps", "whoosh", "foley", "texture", "textures", "noise", "crackle" }, s))
            effects = true;
        else if (contains ({ "bass", "bassline", "808", "808s", "sub", "keys", "piano", "epiano",
                             "organ", "synth", "synths", "pad", "pads", "lead", "leads", "arp", "chord", "chords",
                             "melody", "melodic", "guitar", "guitars", "gtr", "strings", "brass", "horn", "horns",
                             "sax", "flute", "bell", "bells", "pluck", "plucks", "vocal", "vocals", "vox", "voice",
                             "music", "tonal", "marimba", "vibes", "mallet", "mallets", "choir", "trumpet" }, s))
            pitched = true;
        else if (contains ({ "drum", "drums", "drumloop", "drumloops", "kit", "kits", "full", "fullmix", "groove",
                             "grooves", "break", "breaks", "breakbeat", "breakbeats", "beat", "beats" }, s))
            drums = true;
    }

    if (fill)
        return Kind::fill;

    if (kick && snare)
        return (hats || cymbals) ? Kind::fullKit : Kind::kickAndSnare;

    const int others = (hats ? 1 : 0) + (cymbals ? 1 : 0) + (percussion ? 1 : 0);

    if (kick && others == 0)
        return Kind::kick;
    if (snare && others == 0)
        return Kind::snare;
    if (kick || snare)
        return Kind::fullKit;
    if (others > 1)
        return Kind::top;
    if (hats)
        return Kind::hats;
    if (cymbals)
        return Kind::cymbals;
    if (percussion)
        return Kind::percussion;
    if (top)
        return Kind::top;
    if (effects)
        return Kind::effects;
    if (pitched)
        return Kind::pitched;
    if (drums)
    {
        if (generic != nullptr)
            *generic = true;
        return Kind::fullKit;
    }

    return Kind::unknown;
}

//==============================================================================
enum class Role { unknown, loop, oneShot };

inline const char* roleName (Role r)
{
    return r == Role::loop ? "loop" : (r == Role::oneShot ? "one-shot" : "unknown");
}

/** A pack's name without what's in parentheses, which is usually who made it ("Dry Drums (Loop Loft)"). */
inline std::string withoutParentheses (std::string_view name)
{
    std::string out;
    int depth = 0;

    for (const char c : name)
    {
        if (c == '(')
            ++depth;
        else if (c == ')' && depth > 0)
            --depth;
        else if (depth == 0)
            out += c;
    }

    return out;
}

/** Whether a name says loop or one-shot ("One Shots", "Hits", "Loop", "Grooves"). */
inline Role roleFromName (std::string_view name)
{
    using namespace NameDetail;
    const auto w = words (name);

    for (size_t i = 0; i < w.size(); ++i)
    {
        const auto& s = w[i];

        if (contains ({ "oneshot", "oneshots", "hit", "hits", "shot", "shots" }, s))
            return Role::oneShot;
    }

    for (const auto& s : w)
        if (contains ({ "loop", "loops", "drumloop", "drumloops", "toploop", "toploops", "groove", "grooves",
                        "fill", "fills", "break", "breaks", "breakbeat", "breakbeats" }, s))
            return Role::loop;

    return Role::unknown;
}

//==============================================================================
/** A name made comparable across copies: lowercase, every run of separators one space, and
    "full mix" one word. Letters outside ASCII (UTF-8 bytes from 0x80) are kept as they are, so names
    in other scripts stay apart. */
inline std::string normalizedName (std::string_view name)
{
    using namespace NameDetail;
    std::string out;
    bool space = false;

    for (char c : name)
    {
        if (isAlpha (c) || isDigit (c) || c == '#' || (unsigned char) c >= 0x80)
        {
            if (space && ! out.empty())
                out += ' ';
            out += lower (c);
            space = false;
        }
        else
        {
            space = true;
        }
    }

    for (size_t at = out.find ("full mix"); at != std::string::npos; at = out.find ("full mix", at))
        out.erase (at + 4, 1);

    return out;
}

/** Whether a folder only says what format its files are in ("WAV", "APPLE LOOPS 16 BIT",
    "AIFF 24bit"): copies of the same loops in different formats sit in folders like these. */
inline bool isFormatFolder (std::string_view name)
{
    using namespace NameDetail;
    const auto w = words (name);
    bool format = false;

    for (const auto& s : w)
    {
        if (contains ({ "apple", "wav", "wavs", "wave", "aif", "aiff", "aifs", "aiffs", "acid", "acidized", "rex", "rx2", "bit" }, s))
            format = true;
        else if (! contains ({ "loop", "loops", "16", "24", "32", "44", "48", "96", "1", "khz", "k", "format", "formats", "files", "version" }, s))
            return false;
    }

    return format;
}

/** A microphone's place in a multitrack drum recording ("OH", "room", "kit", "close"): words
    that name a mic, not an instrument, so only a recording's stems are named by them. */
inline bool isMicWord (const std::string& word)
{
    return NameDetail::contains ({ "oh", "ohs", "overhead", "overheads", "ovh", "room", "rooms", "amb", "ambience",
                                   "ambient", "kit", "mono", "close", "mic", "mics", "far", "near" },
                                 word);
}

/** The part a stem of a multitrack groove is named by: a mic, or the drum it's on ("kick",
    "snare"), which is also how a pack names a loop of one part. */
inline bool isStemWord (const std::string& word)
{
    return isMicWord (word)
        || NameDetail::contains ({ "kick", "kik", "bd", "snare", "snr", "sd", "tom", "toms", "hat", "hats", "hihat",
                                   "hh", "ride", "crash", "cymbal", "cymbals", "perc" },
                                 word);
}

inline bool isFullMixWord (const std::string& word)
{
    return NameDetail::contains ({ "fullmix", "mix", "mixed", "full", "master", "stereo" }, word);
}
} // namespace Loops
