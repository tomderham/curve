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
#include <string>
#include <vector>

/**
    How each genre's drums and bass go, for Harmony Ideas' player, and the sound of the drums. They're all
    made here, by rule, rather than recorded.
*/
namespace Harmony
{
enum Drum { kick, clubKick, longKick, snare, clap, rim, brush, hat, openHat, ride, shaker, conga, numDrums };

struct Groove
{
    /** A drum's hits over a bar or two of four: o loud, - medium, . soft. A bar's 16 long, or 12 in triplets. */
    struct Line { Drum drum; const char* hits; };

    std::vector<Line> drums;

    /** The bass, written the same way: 1 the root, 3 and 5 the chord's, 8 the octave, a leads into the next
        chord. It plays the root wherever a chord starts too, unless it starts with a rest. */
    const char* bass = "1     1 1       ";
    double swing = 0.0;             // how late the second of each pair of sixteenths comes, 1 being as late as the next

    static int stepsPerBar (const std::string& hits)     { return hits.size() % 16 == 0 ? 16 : 12; }

    /** By the genre's id in the data. */
    static const Groove& forGenre (const std::string& id)
    {
        struct Row { const char* id; Groove groove; };
        static const char* const eighths = "- . - . - . - . ";
        static const char* const backbeat = "    o       o   ";
        static const std::vector<Row> rows {
            { "any",             { { { kick, "o     - o       " }, { snare, backbeat }, { hat, eighths } }, "1     1 1       " } },
            { "pop",             { { { kick, "o     - o -     " }, { snare, backbeat }, { hat, eighths } }, "1     1 1 1     " } },
            { "K-pop",           { { { clubKick, "o  o  o   o     " }, { clap, backbeat }, { hat, "-...-...-...-..." }, { openHat, "              . " } }, "1  1  1   1   5 " } },
            { "J-pop",           { { { kick, "o   . - o -     " }, { snare, backbeat }, { hat, "o . - . o . - . " } }, "1 1 1 1 1 1 1 5 " } },
            { "city pop",        { { { kick, "o  -  - o     . " }, { snare, backbeat }, { hat, "-...-...-...-..." }, { openHat, "              - " } }, "1  1  8 1   5 8 " } },
            { "soul & funk",     { { { kick, "o     -  . -    " }, { snare, "    o  . .  o   " }, { hat, "- . - . - . - . " } }, "1  1  8 1    5a " } },
            { "R&B",             { { { kick, "o      -  o     " }, { clap, backbeat }, { rim, "          .    ." }, { hat, "- . . . - . . . " } }, "1      1  1     ", .15 } },
            { "neo-soul",        { { { kick, "o  .   . o-     " }, { snare, "    -       -  ." }, { hat, "- . - . - . - . " } }, "1      1  5   a ", .3 } },
            { "gospel",          { { { kick, "o     - o     . " }, { snare, backbeat }, { ride, "- . - . - . - . " } }, "1     5 1   5 a " } },
            { "jazz",            { { { ride, "o  o .o  o ." }, { hat, "   -     -  " }, { kick, ".     .     " }, { brush, "   .     .  " } }, "1  3  5  a  " } },
            { "blues",           { { { kick, "o    .o     " }, { snare, "   o     o  " }, { hat, "- .- .- .- ." } }, "1  3  5  3 a" } },
            { "bossa nova",      { { { kick, "-  .-  .-  .-  ." }, { rim, "-     -     -       -     -     " }, { shaker, ". . . . . . . . " } }, "1     5 5     1 " } },
            { "latin",           { { { kick, "      -     -   " }, { rim, "o     o     o       o   o       " }, { shaker, "-.---.---.---.--" }, { conga, "    .     --    " } }, "1     5     8   " } },
            { "flamenco",        { { { conga, "o     . o .     " }, { clap, "  . -   .   - . " }, { shaker, ". . . . . . . . " } }, "1     1 5       " } },
            { "reggae",          { { { kick, "        o       " }, { rim, "        o       " }, { hat, "- . - . - . - . " } }, "1     1 3   5   " } },
            { "afrobeats",       { { { kick, "o       -  .    " }, { rim, "      o     o     o     o   o   " }, { shaker, "-.---.---.---.--" }, { conga, "   .      --  . " } }, "1     1   5   1 " } },
            { "trance & EDM",    { { { clubKick, "o   o   o   o   " }, { clap, "    -       -   " }, { openHat, "  -   -   -   - " }, { shaker, "................" } }, "  1   1   1   1 " } },
            { "house",           { { { clubKick, "o   o   o   o   " }, { clap, "    -       -   " }, { openHat, "  -   -   -   - " }, { shaker, "-.-.-.-.-.-.-.-." } }, "1  1  8   1   8 " } },
            { "UK garage",       { { { clubKick, "o         -     o      -  -     " }, { clap, backbeat }, { hat, "  -  .-   -  .- " }, { rim, "       .       ." } }, "1      1  8     ", .35 } },
            { "trap",            { { { longKick, "o     -         o         -     " }, { clap, "        o       " }, { hat, "- . - . - . - ..- . - ...... - ." } }, "1         1     " } },
            { "lo-fi hip hop",   { { { kick, "o      -  -     " }, { snare, "    -       -   " }, { hat, "- . . . - . . . " } }, "1      1 1      ", .35 } },
            { "rock",            { { { kick, "o     - o -     " }, { snare, backbeat }, { hat, "o - o - o - o - " } }, "1 1 1 1 1 1 1 1 " } },
            { "prog rock",       { { { kick, "o  -  -   -     " }, { snare, backbeat }, { ride, "- . - . - . - . " } }, "1     1 5     8 " } },
            { "metal",           { { { kick, "- .-. .-. .-. .-" }, { snare, backbeat }, { ride, "o   o   o   o   " } }, "1 111 111 111 11" } },
            { "folk & country",  { { { kick, "o       o       " }, { brush, "    o     . o   " }, { shaker, "- . - . - . - . " } }, "1       5       " } },
            { "classical",       { {}, "1       1       " } },
            { "film score",      { { { longKick, "o               -             . " } }, "1               " } },
            { "game score",      { { { clubKick, "o     - o       " }, { snare, backbeat }, { hat, "- . - . - . - . " } }, "1 8 1 8 1 8 1 8 " } } };
        for (const auto& r : rows) if (id == r.id) return r.groove;
        return rows.front().groove;
    }

    /** In bars of three, five or seven: the same drums, played simply. */
    std::vector<std::pair<double, std::pair<Drum, float>>> inOddBar (int beats) const
    {
        std::vector<std::pair<double, std::pair<Drum, float>>> out;
        const auto isIn = [] (int beat, std::initializer_list<int> of) { return std::find (of.begin(), of.end(), beat) != of.end(); };
        for (int b = 0; b < beats; ++b)
            for (const auto& l : drums)
                switch (l.drum)
                {
                    case kick: case clubKick: case longKick:
                        if (b == 0 || (beats == 5 && b == 3) || (beats == 7 && b == 4)) out.push_back ({ (double) b, { l.drum, b == 0 ? 1.0f : .8f } });
                        break;
                    case snare: case clap: case rim: case brush:
                        if (beats == 3 ? b == 2 : beats == 5 ? isIn (b, { 2, 4 }) : isIn (b, { 2, 6 })) out.push_back ({ (double) b, { l.drum, beats == 3 ? .5f : .8f } });
                        break;
                    case hat: case ride: case shaker: case conga: case openHat: case numDrums:
                    default:
                        out.push_back ({ (double) b, { l.drum == openHat ? hat : l.drum, b == 0 ? .7f : .5f } });
                        if (l.drum != conga) out.push_back ({ b + .5, { l.drum == openHat ? hat : l.drum, .35f } });
                        break;
                }
        return out;
    }

    /** A time in beats as it's swung. */
    double swung (double t) const
    {
        if (swing <= 0.0) return t;
        const double pair = std::floor (t * 2.0) / 2.0, in = t - pair;
        return pair + (in < .25 ? in * (1.0 + swing) : .25 * (1.0 + swing) + (in - .25) * (1.0 - swing));
    }
};

//==============================================================================
/** The drums' sounds. Making them allocates. */
class DrumKit
{
public:
    void prepare (double rate)
    {
        if (std::equal_to<double>() (rate, madeFor)) return;
        madeFor = rate;
        for (int d = 0; d < numDrums; ++d) sounds[(size_t) d] = make ((Drum) d, rate);
    }

    const std::vector<float>& get (int drum) const noexcept    { return sounds[(size_t) drum]; }

private:
    std::array<std::vector<float>, numDrums> sounds;
    double madeFor = 0.0;

    static std::vector<float> make (Drum drum, double rate)
    {
        static constexpr double pi = 3.14159265358979323846;
        static constexpr double seconds[] { .35, .4, .9, .3, .25, .09, .3, .09, .3, .7, .11, .3 };
        std::vector<float> out ((size_t) (seconds[(int) drum] * rate));

        // White noise, and the same with its lows or its highs taken off
        unsigned seed = 12345u + 777u * (unsigned) drum;
        double low = 0.0, low2 = 0.0, high = 0.0, was = 0.0, phase = 0.0;
        const auto part = [rate] (double hz) { return 1.0 - std::exp (-2.0 * pi * hz / rate); };
        const auto sine = [] (double x) { return std::sin (2.0 * pi * x); };
        const bool isMetal = drum == hat || drum == openHat || drum == ride;
        const double cutLow = part (isMetal ? 7500.0 : drum == shaker ? 5500.0 : drum == clap ? 900.0 : drum == brush ? 1500.0 : 1800.0), cutHigh = part (drum == clap ? 5000.0 : drum == brush ? 6000.0 : 14000.0);

        for (size_t i = 0; i < out.size(); ++i)
        {
            const double t = (double) i / rate;
            seed = seed * 1664525u + 1013904223u;
            const double white = (double) (seed >> 8) / 8388608.0 - 1.0;
            low += cutLow * (white - low);
            low2 += cutLow * (white - low - low2);
            high += cutHigh * (white - low - low2 - high);
            const double noise = high;
            const auto falls = [t] (double perSecond) { return std::exp (-perSecond * t); };
            const auto sweep = [&] (double hz, double extra, double fall) { phase += (hz + extra * falls (fall)) / rate; return sine (phase); };
            double metal = 0.0;
            if (isMetal)        // a few square waves that don't agree, as cymbals are often made
            {
                for (double hz : { 2010.0, 2683.0, 3151.0, 3947.0, 5212.0 }) metal += sine (hz * 1.31 * t) > 0.0 ? .2 : -.2;
                const double x = metal - was;
                was += part (6500.0) * x;
                metal = x;
            }

            double x = 0.0;
            switch (drum)
            {
                case kick:      x = 1.0 * sweep (52, 110, 38) * falls (13) + .25 * noise * falls (300); break;
                case clubKick:  x = std::tanh (1.6 * sweep (48, 190, 32) * falls (9)) + .2 * noise * falls (400); break;
                case longKick:  x = std::tanh (1.3 * sweep (46, 130, 40) * falls (3.6)); break;
                case snare:     x = .5 * sweep (185, 90, 60) * falls (26) + .75 * noise * falls (19); break;
                case clap:      x = 1.1 * noise * (falls (26) * (t > .022 ? 1.0 : 0.0) + (t < .033 ? std::exp (-190.0 * std::fmod (t, .011)) : 0.0)); break;
                case rim:       x = .55 * (sine (1650 * t) + .6 * sine (2480 * t) + .5 * sine (520 * t)) * falls (90); break;
                case brush:     x = .8 * noise * std::min (1.0, t / .006) * falls (17); break;
                case hat:       x = (.55 * noise + .5 * metal) * falls (60); break;
                case openHat:   x = (.55 * noise + .5 * metal) * falls (13); break;
                case ride:      x = (.22 * noise + .4 * metal) * (.55 * falls (28) + .45 * falls (6)) + .06 * sine (3300 * t) * falls (9); break;
                case shaker:    x = .7 * noise * std::min (1.0, t / .014) * falls (38); break;
                case conga:     x = .8 * sweep (205, 55, 60) * falls (17) + .1 * noise * falls (120); break;
                case numDrums:  break;
            }
            const double end = std::min (1.0, (double) (out.size() - i) / (.01 * rate));
            out[i] = (float) (x * end * std::min (1.0, t / .0005));
        }
        return out;
    }
};
}
