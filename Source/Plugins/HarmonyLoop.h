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
    Finds the loop in a stream of chords as they're heard (see ChordDsp.h): how long it is, from the
    chords' times alone; the chord at each place in it; how many beats it is, which key it's in and
    where it most likely starts.
*/
namespace Harmony
{
struct Heard
{
    double start = 0.0, end = 0.0;      // seconds
    int root = -1;                      // -1: no chord
    int quality = triad;
    int bass = -1;                      // its lowest note, if that's known
};

struct FoundLoop
{
    Progression chords;                 // in beats
    double bpm = 0.0;
    Home home;
    double match = 0.0;                 // how much of what was heard agrees with it, 0 to 1
    bool isValid() const noexcept       { return ! chords.empty(); }
};

namespace LoopFinding
{
    struct Part { int root, quality; double seconds; int bass = -1; };

    inline char kindOf (int quality)
    {
        switch (infoFor (quality).family)
        {
            case Family::minor:                                       return 'm';
            case Family::diminished: case Family::halfDiminished:     return 'd';
            case Family::suspended:                                   return 's';
            case Family::major: case Family::dominant: case Family::altered: case Family::augmented: case Family::open:
            default:                                                  return 'M';
        }
    }

    /** Which key a loop's chords fit best, by how long each lasts, and by the first, if where it starts is known. */
    inline Home keyOf (const Progression& loop, bool startIsKnown)
    {
        static const std::map<int, double> majorInMajor { { 0, 2 }, { 5, 1.2 }, { 7, 1 }, { 9, -.5 }, { 2, -.3 }, { 4, -.2 }, { 10, .1 }, { 8, 0 }, { 3, -.2 } },
                                           minorInMajor { { 9, 1.2 }, { 2, 1 }, { 4, .9 }, { 5, -.2 }, { 7, -.3 } },
                                           majorInMinor { { 3, 1.1 }, { 8, 1.2 }, { 10, 1.2 }, { 7, 1 }, { 5, .1 }, { 0, -.6 }, { 1, .1 } },
                                           minorInMinor { { 0, 2 }, { 5, 1.1 }, { 7, .8 }, { 10, -.3 }, { 2, -.2 } };
        // A blues: sevenths on its one and four, and nothing but its one, four and five
        for (const auto& c : loop)
            if (c.quality == seven && std::any_of (loop.begin(), loop.end(), [&c] (const Chord& x) { return x.quality == seven && wrap (x.root - c.root) == 5; })
                && std::all_of (loop.begin(), loop.end(), [&c] (const Chord& x) { return kindOf (x.quality) == 'M' && within (bit (x.root - c.root), bit (0) | bit (5) | bit (7)); }))
            {
                double one = 0.0, four = 0.0;
                for (const auto& x : loop) (x.root == c.root ? one : four) += x.root == wrap (c.root + 7) ? 0.0 : x.beats;
                if (one >= four || (startIsKnown && c == loop.front())) return { c.root, Mode::blues };
            }

        double best = -std::numeric_limits<double>::infinity();
        Home found;
        for (bool minor : { false, true }) for (int tonic = 0; tonic < 12; ++tonic)
        {
            // Home's nearly always one of them
            double fit = std::any_of (loop.begin(), loop.end(), [tonic, minor] (const Chord& c) { return c.root == tonic && (kindOf (c.quality) == 'm') == minor; }) ? 0.0 : -2.0;
            for (size_t i = 0; i < loop.size(); ++i)
            {
                const auto& c = loop[i];
                const auto& next = loop[(i + 1) % loop.size()];
                const auto& before = loop[(i + loop.size() - 1) % loop.size()];
                const int degree = wrap (c.root - tonic);
                const char kind = kindOf (c.quality);
                const bool leadsOn = c.quality == seven && wrap (next.root - c.root) == 5;      // to whatever's next, so it says little about home
                const auto& table = kind == 'm' ? (minor ? minorInMinor : minorInMajor) : (minor ? majorInMinor : majorInMajor);
                const auto it = table.find (degree);
                const double fits = kind == 'd' ? -.2 : it != table.end() ? it->second : -1.0;
                fit += std::min (c.beats, 8.0) * (leadsOn ? std::max (0.0, fits) : fits);

                if (c.quality == seven && degree == 0)  fit -= 4.0;
                if (c.quality == major7)                fit += degree == 7 ? -4.0 : degree == 0 || degree == 5 ? 1.0 : 0.0;
                if (startIsKnown && i == 0 && degree == 0 && (kind == 'm') == minor)
                    fit += 2.0;                                                                 // it more often starts at home

                // Five to one, and more so from the two
                if (degree == 7 && kind == 'M' && next.root == tonic && next.quality != seven && (kindOf (next.quality) == 'm') == minor)
                    fit += 2.0 + (c.quality == seven ? 2.0 : 0.0) + (wrap (before.root - tonic) == 2 && kindOf (before.quality) == (minor ? 'd' : 'm') ? 2.0 : 0.0);
            }
            if (fit > best) { best = fit; found = homeAt (tonic, minor); }
        }

        // Its mode, from the chords' triads
        Notes notes = 0;
        for (const auto& c : loop)
        {
            const char kind = kindOf (c.quality);
            notes |= bit (c.root) | (kind == 's' ? 0 : bit (c.root + (kind == 'M' ? 4 : 3))) | bit (c.root + (kind == 'd' ? 6 : 7));
        }
        if (! within (notes, found.scale()))
            for (auto m : found.isMinor() ? std::vector<Mode> { Mode::dorian, Mode::phrygian } : std::vector<Mode> { Mode::mixolydian, Mode::lydian })
                if (within (notes, notesOf (m, found.tonic))) { found.mode = m; break; }
        return found;
    }

    inline Chord chordOf (const Part& p, double beats)     { return { p.root, p.quality, beats, p.bass == p.root ? -1 : p.bass }; }

    /** The loop's parts in beats. Its length is taken as whole bars, at a tempo people play. */
    inline Progression inBeats (const std::vector<Part>& parts, double beatsPerBar, double& bpm)
    {
        double seconds = 0.0;
        for (const auto& p : parts) seconds += p.seconds;
        double best = std::numeric_limits<double>::infinity();
        std::vector<int> bestBeats;
        for (int bars = 1; bars <= 32; ++bars)
        {
            const double total = bars * beatsPerBar, tempo = total * 60.0 / seconds;
            if (tempo < 60 || tempo > 185 || std::fmod (total, 1.0) > 0) continue;
            double t = 0.0, off = 0.0, offBar = 0.0;
            std::vector<int> beats;
            int was = 0;
            for (const auto& p : parts)
            {
                t += p.seconds * total / seconds;
                const int now = (int) std::lround (t);
                off += std::abs (t - now);
                offBar += std::fmod (now, beatsPerBar) > 0 ? 1.0 : 0.0;
                beats.push_back (now - was);
                was = now;
            }
            if (std::any_of (beats.begin(), beats.end(), [] (int b) { return b < 1; })) continue;
            const double n = (double) parts.size();
            const double cost = 2.0 * off / n + 0.35 * offBar / n + 0.35 * std::abs (std::log2 (tempo / 108.0)) + ((bars & (bars - 1)) == 0 ? 0.0 : bars == 12 ? 0.1 : 0.3);
            if (cost < best) { best = cost; bestBeats = beats; bpm = tempo; }
        }
        Progression out;
        for (size_t i = 0; i < bestBeats.size(); ++i) out.push_back (chordOf (parts[i], bestBeats[i]));
        return out;
    }

    /** Turned to start where it most likely does: on home, or where most changes fall on bar lines. */
    inline Progression fromItsStart (const Progression& loop, const Home& home, double beatsPerBar)
    {
        size_t best = 0;
        double most = -1.0;
        for (size_t i = 0; i < loop.size(); ++i)
        {
            double t = 0.0, score = 0.0;
            for (size_t k = 0; k < loop.size(); ++k)
            {
                score += std::fmod (t, beatsPerBar) > 0 ? 0.0 : 2.0 / (double) loop.size();
                t += loop[(i + k) % loop.size()].beats;
            }
            if (loop[i].root == home.tonic) score += 1.0 + 0.02 * loop[i].beats;
            if (score > most + 1.0e-9) { most = score; best = i; }
        }
        auto out = loop;
        std::rotate (out.begin(), out.begin() + (int) best, out.end());
        return out;
    }
}

/** The loop in what's been heard, if it's gone round nearly twice. Chords before a long silence don't count. */
inline FoundLoop findLoop (const std::vector<Heard>& all, double beatsPerBar)
{
    using namespace LoopFinding;
    constexpr double step = 0.05, longestGap = 3.0;

    std::vector<Heard> heard;
    for (const auto& h : all)
    {
        if (! (h.end > h.start)) continue;
        if (h.root < 0)
        {
            if (h.end - h.start > longestGap) heard.clear();
            else if (! heard.empty()) heard.back().end = h.end;         // a gap belongs to the chord before it
        }
        else heard.push_back (h);
    }
    if (heard.empty()) return {};

    const auto id = [] (const Heard& h) { return h.root * 4 + (int) std::string ("Mmds").find (kindOf (h.quality)); };
    const double first = heard.front().start;
    const int n = (int) ((heard.back().end - first) / step);
    if (n < (int) (6.0 / step)) return {};
    std::vector<int> ids ((size_t) n), which ((size_t) n);
    for (size_t i = 0, j = 0; i < (size_t) n; ++i)
    {
        while (j + 1 < heard.size() && first + ((double) i + .5) * step >= heard[j].end) ++j;
        ids[i] = id (heard[j]);
        which[i] = (int) j;
    }

    // How much of it is the same some time later
    const auto matchAt = [&] (int lag)
    {
        int same = 0;
        for (int i = 0; i + lag < n; ++i) same += ids[(size_t) i] == ids[(size_t) (i + lag)];
        return same / (double) (n - lag);
    };
    const int shortest = (int) (2 / step), longest = (int) (n * .62);
    std::vector<double> match ((size_t) std::max (0, longest), 0.0);
    double top = 0.0;
    for (int lag = shortest; lag < longest; ++lag) top = std::max (top, match[(size_t) lag] = matchAt (lag));
    const double enough = std::max (.6, top - .06);
    int lag = shortest;
    while (lag < longest && match[(size_t) lag] < enough) ++lag;
    if (lag >= longest) return {};

    // The shortest that's nearly as good as any, then sharpened by a later time round
    for (int l = lag, end = std::min (longest, lag + (int) (1 / step)); l < end; ++l) if (match[(size_t) l] >= match[(size_t) lag]) lag = l;
    double period = lag;
    const int rounds = std::max (1, (int) std::lround (n / period));
    for (int times : { rounds - 1, rounds - 2 })
        if (times > 1 && period * times < n * .8)
        {
            double most = -1.0;
            int found = 0;
            for (int l = (int) (period * times) - times * 4; l < (int) (period * times) + times * 4; ++l)
                if (l < n * .85) if (const double m = matchAt (l); m >= most) { most = m; found = l; }
            if (most >= 0.0) period = found / (double) times;
            break;
        }

    // What's heard most at each place in it, and with which sevenths
    const int places = std::max (1, (int) std::lround (period));
    std::vector<std::map<int, int>> at ((size_t) places);
    for (int i = 0; i < n; ++i) ++at[(size_t) std::min (places - 1, (int) (std::fmod (i, period) / period * places))][ids[(size_t) i]];
    std::vector<std::pair<int, double>> runs;
    int agreeing = 0;
    for (const auto& votes : at)
    {
        if (votes.empty()) { if (! runs.empty()) runs.back().second += step; continue; }
        const int most = std::max_element (votes.begin(), votes.end(), [] (const auto& a, const auto& b) { return a.second < b.second; })->first;
        agreeing += votes.at (most);
        if (! runs.empty() && runs.back().first == most) runs.back().second += step; else runs.push_back ({ most, step });
    }
    if (runs.size() > 1 && runs.front().first == runs.back().first)
    {
        runs.front().second += runs.back().second;
        runs.pop_back();
    }

    // Slivers go to the chord before them
    for (size_t i = 0; i < runs.size() && runs.size() > 1;)
        if (runs[i].second < .35)
        {
            runs[i == 0 ? runs.size() - 1 : i - 1].second += runs[i].second;
            runs.erase (runs.begin() + (int) i);
        }
        else ++i;
    std::vector<std::pair<int, double>> clean;
    for (const auto& r : runs) if (! clean.empty() && clean.back().first == r.first) clean.back().second += r.second; else clean.push_back (r);

    std::vector<Part> parts;
    for (const auto& [chord, seconds] : clean)
    {
        std::map<std::pair<int, int>, double> kinds;        // its quality and bass
        for (const auto& h : heard) if (id (h) == chord) kinds[{ h.quality, h.bass }] += h.end - h.start;
        const auto [quality, bass] = std::max_element (kinds.begin(), kinds.end(), [] (const auto& a, const auto& b) { return a.second < b.second; })->first;
        parts.push_back ({ chord / 4, quality, seconds, bass });
    }

    FoundLoop loop;
    loop.chords = inBeats (parts, beatsPerBar, loop.bpm);
    if (loop.chords.empty()) return {};

    // Two sections each go round, but not one as the other
    loop.match = std::min (match[(size_t) lag], agreeing / (double) n);
    loop.home = keyOf (loop.chords, false);
    loop.chords = fromItsStart (loop.chords, loop.home, beatsPerBar);
    return loop;
}

//==============================================================================
/** Says when a loop's sure enough to go by: once it's been the same for a while, longer if less of what's
    heard agrees with it. */
class LoopSettler
{
public:
    void reset()    { *this = {}; }

    /** The loop in the chords heard so far, up to `now` seconds: over the last minute and a half or, if the
        song's moved on since, less. True once it's settled. */
    bool update (const std::vector<Heard>& all, double now, double beatsPerBar)
    {
        FoundLoop best;
        for (double seconds : { 90.0, 45.0, 24.0 })
        {
            auto recent = all;
            recent.erase (std::remove_if (recent.begin(), recent.end(), [&] (const Heard& h) { return h.end <= now - seconds; }), recent.end());
            for (auto& h : recent) h.start = std::max (h.start, now - seconds);
            const auto found = findLoop (recent, beatsPerBar);
            if (found.isValid() && found.match > best.match + (best.isValid() ? .05 : 0.0)) best = found;
            if (best.match >= .85) break;
        }

        if (! best.isValid()) { reset(); return false; }
        if (! isSame (best, loop)) since = now;
        loop = best;
        isSteady = now - since >= 1.0;
        return now - since >= (loop.match >= .8 ? 2.5 : 8.0);
    }

    FoundLoop loop;
    bool isSteady = false;          // the same for a moment: the first guesses, from barely two times round, are often off

private:
    static bool isSame (const FoundLoop& a, const FoundLoop& b)
    {
        return a.chords.size() == b.chords.size()
               && std::equal (a.chords.begin(), a.chords.end(), b.chords.begin(), [] (const Chord& x, const Chord& y) { return x.root == y.root && LoopFinding::kindOf (x.quality) == LoopFinding::kindOf (y.quality) && std::abs (x.beats - y.beats) < .5; });
    }

    double since = 0.0;
};

/** The last few chords heard as a progression, for something that doesn't go round. */
inline FoundLoop lastOf (const std::vector<Heard>& heard, size_t most, double beatsPerBar)
{
    std::vector<LoopFinding::Part> parts;
    for (auto h = heard.rbegin(); h != heard.rend() && parts.size() < most; ++h)
        if (h->root >= 0 && h->end - h->start >= .35)
        {
            if (! parts.empty() && parts.front().root == h->root && LoopFinding::kindOf (parts.front().quality) == LoopFinding::kindOf (h->quality)) parts.front().seconds += h->end - h->start;
            else parts.insert (parts.begin(), { h->root, h->quality, h->end - h->start, h->bass });
        }

    FoundLoop loop;
    if (parts.empty()) return loop;
    loop.chords = LoopFinding::inBeats (parts, beatsPerBar, loop.bpm);

    // The first and last are cut off somewhere, so unless they happen to count out evenly, all get as long as the longest
    double t = 0.0;
    bool isEven = ! loop.chords.empty();
    for (const auto& c : loop.chords) { t += c.beats; isEven = isEven && std::fmod (t, beatsPerBar) <= 0.0; }
    if (! isEven)
    {
        double longest = 0.0, beats = beatsPerBar;
        for (const auto& p : parts) longest = std::max (longest, p.seconds);
        loop.bpm = beats * 60.0 / longest;
        while (loop.bpm < 60.0 && beats < 4.0 * beatsPerBar) { loop.bpm *= 2.0; beats *= 2.0; }
        while (loop.bpm > 185.0 && std::fmod (beats, 2.0) <= 0.0) { loop.bpm *= 0.5; beats *= 0.5; }
        loop.bpm = std::clamp (loop.bpm, 40.0, 240.0);
        loop.chords.clear();
        for (const auto& p : parts) loop.chords.push_back (LoopFinding::chordOf (p, beats));
    }
    loop.home = LoopFinding::keyOf (loop.chords, false);
    return loop;
}
}
