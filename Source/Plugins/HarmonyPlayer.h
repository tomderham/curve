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

#include "HarmonyGroove.h"
#include "HarmonyTheory.h"

/**
    Plays progressions on an electric piano or soft strings, a bass and drums, for Harmony Ideas: a Score is worked out
    beforehand, and a Player goes round it until it's told to stop. The Player's for the audio thread:
    it neither allocates nor locks.
*/
namespace Harmony
{
struct Score
{
    struct Note { double at, beats; int note; float velocity; bool isBass; int strum; bool isHeld = false; };    // in beats, its place in the chord, and whether it's on the held sound
    struct Span { double from, to; int part, index; Chord chord; Shape shape; int bass; };

    struct Hit { double at; Drum drum; float velocity; };

    std::vector<Note> notes;        // in order
    std::vector<Hit> hits;          // the drums', in order
    std::vector<Span> spans;        // the chords, one after another
    double beats = 0.0, bpm = 100.0;
    bool isOnce = false;            // stops at the end
    double repeatsFrom = 0.0;       // where it goes back to at the end: what's before that is played once

    struct Part { Progression chords; std::vector<Shape> shapes; };

    /** The parts in order, their chords played where the genre has them in the bar, or as they're asked to be,
        with its drums and bass. In bars of three, they go as in 3/4 or 6/8. */
    static Score make (const std::vector<Part>& parts, const std::vector<double>& genreRhythm, const Groove& genreGroove, double beatsPerBar, double tempo,
                       Playing playing = Playing::genre, bool sixEight = false)
    {
        const bool isThree = isAbout (beatsPerBar, 3.0);
        const auto groove = isThree ? genreGroove.inThree (sixEight) : genreGroove;
        const auto& rhythm = isThree ? groove.rhythm : genreRhythm;
        if (playing == Playing::genre) playing = groove.playing;
        // Halfway through a beat, or later in triplets
        const double half = ! (isThree && sixEight) && (groove.feel == Feel::jazz || groove.feel == Feel::blues) ? 2.0 / 3.0 : .5;

        Score s;
        s.bpm = tempo;
        int last = 40;
        for (size_t p = 0; p < parts.size(); ++p)
            for (size_t i = 0; i < parts[p].chords.size() && i < parts[p].shapes.size(); ++i)
            {
                const auto& chord = parts[p].chords[i];
                const auto& shape = parts[p].shapes[i];
                const double from = s.beats, to = from + chord.beats;
                last = bassNear (chord.low(), last);
                s.spans.push_back ({ from, to, (int) p, (int) i, chord, shape, last });
                s.beats = to;

                const auto play = [&] (double at, double length, float velocity, bool isHeld = false)
                {
                    for (int n = 0; n < 4; ++n)
                        s.notes.push_back ({ at, length, shape[(size_t) n], velocity * (n == 3 ? 1.08f : .92f), false, isHeld ? 0 : n, isHeld });
                };

                if (playing == Playing::held)
                    play (from, (to - from) * .97, .8f, true);
                else if (playing == Playing::arpeggio)
                {
                    // Up and back, an eighth each, ringing on under the next few
                    static constexpr int inFour[] { 0, 1, 2, 3, 1, 2, 3, 2 }, inThree[] { 0, 1, 2, 3, 2, 1 };
                    int k = 0;
                    for (double beat = from; beat < to - 1.0e-9; beat += .5, ++k)
                    {
                        const double whole = std::floor (beat + 1.0e-9), at = beat - whole > .25 ? whole + half : beat;
                        if (at >= to - .05) break;
                        const int n = isThree ? inThree[k % 6] : inFour[k % 8];
                        s.notes.push_back ({ at, std::min (1.5, to - at) * .97, shape[(size_t) n], k == 0 ? .95f : k % 2 == 0 ? .8f : .7f, false, 0 });
                    }
                }
                else if (playing == Playing::offbeat)
                {
                    // Between the beats, or on a waltz's two and three, or 6/8's last two of each three
                    std::vector<double> places;
                    if (isThree) places = sixEight ? std::vector<double> { .5, 1, 2, 2.5 } : std::vector<double> { 1, 2 };
                    else for (int b = 0; b < beatsPerBar; ++b) places.push_back (b + half);
                    bool any = false;
                    for (int bar = (int) (from / beatsPerBar); bar * beatsPerBar < to; ++bar)
                        for (double place : places)
                            if (const double at = bar * beatsPerBar + place; at >= from - 1.0e-9 && at < to - .1)
                            {
                                play (at, .3, .8f);
                                any = true;
                            }
                    if (! any) play (from, .3, .8f);
                }
                else
                {
                    std::vector<double> hits { from };
                    for (int bar = (int) (from / beatsPerBar); bar * beatsPerBar < to; ++bar)
                        for (double h : rhythm)
                            if (const double at = bar * beatsPerBar + h; h < beatsPerBar && at >= from + (isThree ? .45 : .6) && at < to - .2)
                                hits.push_back (at);
                    for (size_t h = 0; h < hits.size(); ++h)
                        play (hits[h], ((h + 1 < hits.size() ? hits[h + 1] : to) - hits[h]) * .94, h == 0 ? .85f : .6f);
                }
            }
        s.addBass (groove, beatsPerBar);
        s.addDrums (groove, beatsPerBar);
        for (auto& n : s.notes)
        {
            const double end = groove.swung (n.at + n.beats);
            n.at = groove.swung (n.at);
            n.beats = std::max (.05, end - n.at);
        }
        for (auto& h : s.hits) h.at = groove.swung (h.at);
        std::stable_sort (s.notes.begin(), s.notes.end(), [] (const Note& a, const Note& b) { return a.at < b.at; });
        std::stable_sort (s.hits.begin(), s.hits.end(), [] (const Hit& a, const Hit& b) { return a.at < b.at; });
        return s;
    }

    /** The place of the chord that's sounding, or -1. */
    int spanAt (double beat) const noexcept
    {
        for (size_t i = 0; i < spans.size(); ++i)
            if (beat >= spans[i].from && beat < spans[i].to) return (int) i;
        return -1;
    }

    /** Which of a bass's notes to play, given the last. */
    static int bassNear (int note, int last)
    {
        const auto cost = [last] (int n) { return std::abs (n - last) + .35 * std::abs (n - 39); };
        int best = 33 + wrap (note - 33);
        if (best + 12 < 50 && cost (best + 12) < cost (best)) best += 12;
        return best;
    }

private:
    static bool isAbout (double a, double b)     { return std::abs (a - b) < 1.0e-9; }

    /** Whether there are patterns for it: in five and seven it's kept simple. */
    static bool hasPatterns (double beatsPerBar)  { return isAbout (beatsPerBar, 4.0) || isAbout (beatsPerBar, 3.0); }

    void addBass (const Groove& groove, double beatsPerBar)
    {
        const std::string pattern = hasPatterns (beatsPerBar) ? groove.bass : "";
        const bool startsWithRest = ! pattern.empty() && pattern[0] == ' ';
        for (size_t i = 0; i < spans.size(); ++i)
        {
            // Where it plays in this chord, and what
            const auto& span = spans[i];
            const auto& next = spans[(i + 1) % spans.size()];
            std::vector<std::pair<double, char>> places;
            if (pattern.empty())
            {
                places.push_back ({ span.from, '1' });
                for (int bar = (int) (span.from / beatsPerBar); bar * beatsPerBar < span.to; ++bar)
                    for (double at : { bar * beatsPerBar, bar * beatsPerBar + 2.0 })
                        if (at > span.from + .3 && at < span.to - .3) places.push_back ({ at, at > bar * beatsPerBar ? '5' : '1' });
            }
            else
            {
                const int perBar = Groove::stepsPerBar (pattern);
                const double step = beatsPerBar / perBar;
                if (! startsWithRest) places.push_back ({ span.from, '1' });
                for (int k = (int) std::ceil (span.from / step - 1.0e-9); k * step < span.to - .1; ++k)
                    if (const char c = pattern[(size_t) k % pattern.size()]; c != ' ' && (places.empty() || k * step > places.back().first + .2)) places.push_back ({ k * step, c });
                if (places.empty()) places.push_back ({ span.from, '1' });
            }

            const auto& tones = infoFor (span.chord.quality).tones;
            const auto holds = [&] (int t) { return std::find (tones.begin(), tones.end(), t) != tones.end(); };
            const bool onRoot = span.chord.low() == span.chord.root;
            const int fifth = holds (7) ? 7 : holds (6) ? 6 : holds (8) ? 8 : 12, third = holds (4) ? 4 : holds (3) ? 3 : fifth;
            const auto up = [&span] (int by) { return span.bass + by <= 52 ? span.bass + by : span.bass + by - 12 >= 28 ? span.bass + by - 12 : span.bass; };
            for (size_t h = 0; h < places.size(); ++h)
            {
                int note = span.bass;
                if (places[h].second == '8') note = up (12);
                if (places[h].second == '5' && onRoot) note = up (fifth);
                if (places[h].second == '3' && onRoot) note = up (third);
                if (places[h].second == 'a')
                {
                    // Only the last before another bass note leads into it
                    if (h + 1 == places.size() && next.bass != span.bass) note = next.bass > span.bass ? next.bass - 1 : next.bass + 1;
                    else if (onRoot) note = up (fifth);
                }
                const double gap = (h + 1 < places.size() ? places[h + 1].first : span.to) - places[h].first;
                notes.push_back ({ places[h].first, std::min (gap, 4.0) * .9, note, places[h].first <= span.from ? .95f : .75f, true, 0 });
            }
        }
    }

    void addDrums (const Groove& groove, double beatsPerBar)
    {
        if (! hasPatterns (beatsPerBar))
        {
            const auto bar = groove.inOddBar ((int) beatsPerBar);
            for (double from = 0.0; from < beats; from += beatsPerBar)
                for (const auto& [at, hit] : bar) if (from + at < beats) hits.push_back ({ from + at, hit.first, hit.second });
            return;
        }
        for (const auto& line : groove.drums)
        {
            const std::string pattern = line.hits;
            const double step = beatsPerBar / Groove::stepsPerBar (pattern);
            for (int k = 0; k * step < beats - 1.0e-9; ++k)
                if (const char c = pattern[(size_t) k % pattern.size()]; c != ' ') hits.push_back ({ k * step, line.drum, c == 'o' ? 1.0f : c == '-' ? .7f : .4f });
        }
    }
};

//==============================================================================
class Player
{
public:
    Player()
    {
        for (size_t i = 0; i < table.size(); ++i)
            table[i] = (float) std::sin (2.0 * 3.14159265358979323846 * (double) i / tableSize);
    }

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        kit.prepare (rate);
        glide = (float) (1.0 - std::exp (-1.0 / (.02 * rate)));
        for (size_t i = 0; i < lines.size(); ++i)
        {
            static constexpr double seconds[] { .0297, .0371, .0411, .0437 };
            lines[i].assign ((size_t) std::max (1.0, seconds[i] * rate), 0.0f);
            feedback[i] = (float) std::pow (10.0, -3.0 * seconds[i] / 1.1);      // to -60 dB in 1.1 s
        }
        reset();
    }

    /** Silent at once. */
    void reset() noexcept
    {
        for (auto& v : voices) v.active = false;
        for (auto& s : struck) s.left = 0;
        for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
        places = {};
        damped = {};
        score = nullptr;
        restSamples = 0;
        drumsNow = withDrums ? 1.0f : 0.0f;
        bassNow = withBass ? 1.0f : 0.0f;
    }

    /** Plays a score, which must last until another's given or the player's reset, from its start or from
        a place in it; or with none, lets what's sounding die away. */
    void play (const Score* newScore, double fromBeat = 0.0) noexcept
    {
        score = newScore != nullptr && newScore->beats > 0.0 && ! newScore->notes.empty() ? newScore : nullptr;
        for (auto& v : voices) v.letGo();
        beat = score != nullptr && fromBeat > 0.0 ? std::fmod (fromBeat, score->beats) : 0.0;
        if (score != nullptr) seek (beat);
    }

    /** Whether the drums and the bass are heard. */
    void setHeard (bool drums, bool bass) noexcept    { withDrums = drums; withBass = bass; }

    double getBeat() const noexcept     { return beat; }
    bool isPlaying() const noexcept     { return score != nullptr; }
    bool isSounding() const noexcept    { return score != nullptr || restSamples > 0; }

    /** Adds what it plays, at a gain that moves evenly from one to the other. */
    void add (float* left, float* right, int numSamples, float gainFrom, float gainTo) noexcept
    {
        const double perSample = score != nullptr ? score->bpm / 60.0 / rate : 0.0;
        for (int n = 0; n < numSamples; ++n)
        {
            if (score != nullptr)
            {
                while (next < score->notes.size() && score->notes[next].at <= beat) start (score->notes[next++]);
                while (nextHit < score->hits.size() && score->hits[nextHit].at <= beat) strike (score->hits[nextHit++]);
                beat += perSample;
                if (beat >= score->beats)
                {
                    if (score->isOnce)
                        score = nullptr;        // what's sounding dies away
                    else
                    {
                        beat += score->repeatsFrom - score->beats;
                        seek (score->repeatsFrom - 1.0e-9);
                    }
                }
                restSamples = (int) (2.0 * rate);
            }
            else if (restSamples > 0) --restSamples;
            else return;

            float keys = 0.0f, bass = 0.0f;
            for (auto& v : voices)
                if (v.active) (v.isBass ? bass : keys) += next1 (v);
            float drumsLeft = 0.0f, drumsRight = 0.0f;
            for (auto& s : struck)
                if (s.left > 0)
                {
                    const float x = s.gain * *s.at++;
                    --s.left;
                    drumsLeft += x * (1.0f - s.side);
                    drumsRight += x * (1.0f + s.side);
                }
            drumsNow += glide * ((withDrums ? 1.0f : 0.0f) - drumsNow);
            bassNow += glide * ((withBass ? 1.0f : 0.0f) - bassNow);
            drumsLeft *= drumsNow;
            drumsRight *= drumsNow;

            // It moves a little from side to side, in a small room
            pan += .5 / rate;
            if (pan >= 1.0) pan -= 1.0;
            const float side = .16f * sine (pan);
            keys *= .075f;
            bass *= .12f * bassNow;
            float roomLeft = 0.0f, roomRight = 0.0f;
            room (keys + .12f * (drumsLeft + drumsRight), roomLeft, roomRight);
            const float gain = gainFrom + (gainTo - gainFrom) * (float) (n + 1) / (float) numSamples;
            left[n] += gain * (keys * (1.0f + side) + bass + drumsLeft + roomLeft);
            right[n] += gain * (keys * (1.0f - side) + bass + drumsRight + roomRight);
        }
    }

private:
    static constexpr int tableSize = 2048;
    std::array<float, tableSize + 1> table {};

    float sine (double phase) const noexcept        // 0 to 1
    {
        const double x = phase * tableSize;
        const int i = (int) x;
        const float t = (float) (x - i);
        return table[(size_t) i] + t * (table[(size_t) i + 1] - table[(size_t) i]);
    }

    struct Voice
    {
        bool active = false, isBass = false, isHeld = false;
        double phase = 0.0, step = 0.0, tinePhase = 0.0, tineStep = 0.0;
        float gain = 0, body = 1, bodyFall = 1, bend = 0, bendFall = 1, second = 0, secondFall = 1, attack = 0, attackStep = 1, release = 1, releaseFall = 1;
        int wait = 0, left = 0;
        void letGo() noexcept       { left = 0; if (wait > 0) active = false; }
    };

    /** On to what's next from a place in the score. */
    void seek (double from) noexcept
    {
        next = nextHit = 0;
        while (next < score->notes.size() && score->notes[next].at < from) ++next;
        while (nextHit < score->hits.size() && score->hits[nextHit].at < from) ++nextHit;
    }

    struct Struck { const float* at = nullptr; int left = 0; float gain = 0.0f, side = 0.0f; Drum drum = kick; };

    void strike (const Score::Hit& hit) noexcept
    {
        //                                    kick, clubKick, longKick, snare, clap, rim, brush, hat, openHat, ride, shaker, conga
        static constexpr float gains[numDrums] { .34f, .27f, .28f, .27f, .28f, .26f, .30f, .15f, .12f, .26f, .13f, .27f };
        static constexpr float sides[numDrums] { 0, 0, 0, .05f, -.05f, .3f, .1f, .25f, .25f, -.3f, -.35f, .35f };
        const auto& sound = kit.get (hit.drum);
        if (sound.empty()) return;

        // A free one, or the one nearest its end. A closed hat stops an open one
        Struck* s = &struck[0];
        for (auto& x : struck)
        {
            if (hit.drum == hat && x.drum == openHat) x.left = std::min (x.left, 0);
            if (x.left < s->left) s = &x;
        }
        *s = { sound.data(), (int) sound.size(), gains[hit.drum] * hit.velocity, sides[hit.drum], hit.drum };
    }

    void start (const Score::Note& note) noexcept
    {
        // A free one, or the one that's faded most
        Voice* v = &voices[0];
        for (auto& x : voices)
        {
            if (! x.active) { v = &x; break; }
            if (x.release * x.body < v->release * v->body) v = &x;
        }

        const double f = 440.0 * std::exp2 ((note.note - 69) / 12.0);
        const auto fall = [this] (double perSecond) { return (float) std::exp (-perSecond / rate); };
        *v = {};
        v->active = true;
        v->isBass = note.isBass;
        v->isHeld = note.isHeld;
        v->step = f / rate;
        v->wait = (int) (.004 * note.strum * rate);
        v->left = std::max (1, (int) (note.beats * 60.0 / score->bpm * rate));
        if (note.isBass)
        {
            v->gain = note.velocity;
            v->bodyFall = fall (.7);
            v->bend = .5f;      v->bendFall = fall (1.6);
            v->second = .3f;    v->secondFall = fall (3.0);
            v->attackStep = (float) (1.0 / (.006 * rate));
            v->releaseFall = fall (60.0);
        }
        else if (note.isHeld)       // soft strings: two of each note, not quite together
        {
            v->gain = .5f * note.velocity * (float) std::pow (330.0 / f, .15);
            v->tineStep = 1.0035 * f / rate;
            v->attackStep = (float) (1.0 / (.15 * rate));
            v->releaseFall = fall (7.0);
        }
        else
        {
            v->gain = note.velocity * (float) std::pow (330.0 / f, .15);
            v->bodyFall = fall (.55 + f / 900.0);
            v->bend = (.25f + 1.1f * note.velocity) / 6.2831853f;     v->bendFall = fall (3.2);
            v->second = .16f * note.velocity;                         v->secondFall = fall (9.0);
            v->tineStep = std::min (f * 7.0, 9000.0) / rate;
            v->attackStep = (float) (1.0 / (.003 * rate));
            v->releaseFall = fall (22.0);
        }
    }

    float next1 (Voice& v) noexcept
    {
        if (v.wait > 0) { --v.wait; return 0.0f; }
        // Just below a whole number, the difference rounds to 1, past the table's end
        const auto wrapped = [] (double x) { const double r = x - std::floor (x); return r < 1.0 ? r : 0.0; };

        float x = 0.0f;
        const float fundamental = sine (v.phase);
        if (v.isBass)
            x = fundamental + v.bend * sine (wrapped (2.0 * v.phase)) + v.second * sine (wrapped (3.0 * v.phase));
        else if (v.isHeld)
        {
            x = fundamental + sine (v.tinePhase) + .4f * (sine (wrapped (2.0 * v.phase)) + sine (wrapped (2.0 * v.tinePhase))) + .16f * (sine (wrapped (3.0 * v.phase)) + sine (wrapped (3.0 * v.tinePhase)));
            v.tinePhase = wrapped (v.tinePhase + v.tineStep);
        }
        else
        {
            x = v.body * sine (wrapped (v.phase + (double) (v.bend * fundamental))) + v.second * sine (v.tinePhase);
            v.tinePhase = wrapped (v.tinePhase + v.tineStep);
        }
        if (v.isBass)       // driven a little, so that it can be made out on small speakers too
        {
            x *= 1.5f * v.body;
            x = 1.25f * x / (1.0f + .5f * std::abs (x));
        }
        x *= v.gain * v.attack * v.release;

        v.phase = wrapped (v.phase + v.step);
        v.body *= v.bodyFall;
        v.bend *= v.bendFall;
        v.second *= v.secondFall;
        v.attack = std::min (1.0f, v.attack + v.attackStep);
        if (v.left > 0) --v.left;
        else if ((v.release *= v.releaseFall) < 1.0e-4f) v.active = false;
        return x;
    }

    void room (float in, float& left, float& right) noexcept
    {
        std::array<float, 4> out {};
        for (size_t i = 0; i < 4; ++i)
        {
            damped[i] += .45f * (lines[i][places[i]] - damped[i]);
            out[i] = damped[i];
        }
        const float half = .5f * (out[0] + out[1] + out[2] + out[3]);
        for (size_t i = 0; i < 4; ++i)
        {
            lines[i][places[i]] = in * .5f + feedback[i] * (out[i] - half) + 1.0e-18f;
            if (++places[i] == lines[i].size()) places[i] = 0;
        }
        left = .35f * (out[0] - out[2]);
        right = .35f * (out[1] - out[3]);
    }

    double rate = 48000.0, beat = 0.0, pan = 0.0;
    const Score* score = nullptr;
    size_t next = 0, nextHit = 0;
    bool withDrums = true, withBass = true;
    float drumsNow = 1.0f, bassNow = 1.0f, glide = .001f;
    DrumKit kit;
    std::array<Struck, 16> struck {};
    int restSamples = 0;                                // left to run once it's stopped
    std::array<Voice, 40> voices {};
    std::array<std::vector<float>, 4> lines { std::vector<float> (1), std::vector<float> (1), std::vector<float> (1), std::vector<float> (1) };
    std::array<size_t, 4> places {};
    std::array<float, 4> damped {}, feedback {};
};
}
