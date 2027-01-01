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
#include <memory>
#include <vector>

#include "ReverbDsp.h"

//==============================================================================
/**
    The Granular plug-in's processing: pieces of what was just played, replayed in other orders, speeds
    and densities.

    The input is always being recorded, into a memory of some 20 seconds. Voices each play one piece of
    it: from a place, at a speed, forwards or backwards, under an envelope. A mode only decides when
    voices start and with what:

    - Loops: up to eight short loops at once. On each step of Time one starts, if there's room, on the
      latest note played, or failing that the last Time's worth. It plays for Repeats steps, fading,
      each time through taking Time at normal speed, half as long at double. With no room, one on a note
      not looped yet takes over from the oldest, if that's half way through its life, so new playing is
      soon heard. Each takes the next of the Speeds. With Slide, their speeds slide between the Speeds.
    - Texture: many overlapping grains, about Time long, from here and there in the recent playing:
      Density is how many sound at once and how far back they reach. Once the playing stops they
      go on from its last moments, dying away over Repeats.
    - Slicer: the last Density steps' worth of playing, cut into slices on the steps of Time, or with
      Per Note at each note, and played back a slice a step, some out of order and some left out, each
      at one of the Speeds. Which are is the Order's: the same number, the same order, whatever is
      played. It goes round Repeats times, fading; newer playing takes its place
      as Loops' does, or sooner if there wasn't enough to fill it.
    - Trails: each note played sets off a trail of the last Density notes, in order, one a step and
      each ringing on over the next. The trail is played Repeats times, fading, each time at the next
      of the Speeds. Three trails go on at once: a fourth ends the first.
    - Drone: the body of the latest note, sustained by overlapping pieces, each lined up with the one it
      follows so they don't cancel: a layer for each of the Speeds, or two a little apart for just one.
      Density is how far their length and place wander. It dies away over Repeats.
    - Stutter: on some steps, more often with Repeats, a burst: the step cut into two to eight, and those
      filled from the last few steps, the same slice again and again, or with more Density others,
      turned round, at other Speeds, or left out. With Mute Dry it's instead of the playing, not over it.

    Speeds above normal read copies of the memory at a half and a quarter of the rate, so they don't
    alias. They also use up the recording faster than it's made, so such a piece starts far enough back
    not to catch up with it. One that the recording would come round to and write over isn't started.

    Hold keeps the last note, or the phrase if its notes are short, from its attack on, and the modes go on
    drawing on it for as long as it's on: they sound as they did as it was played, but nothing dies
    away, and what's played over it is left alone. The recording stops, so what's held isn't written
    over. Pressed early in a note, or before one, it goes on listening, the effect playing as usual,
    until there are 2 s of it, another starts, or it dies away.

    After the voices, on them alone: vibrato (Mod), Crush, a resonant low-pass (Filter), Level, and Reverb, a
    reverb. Mix is equal-power. The dry sound has no latency, and is untouched at Mix 0. Nothing is fed
    back, so it can't run away, and without Hold every setting dies out.

    Decisions are made on ticks of 64 samples and at events between them, counted from the start, so the
    output doesn't depend on the block size. Random choices come from a fixed seed. No allocation after
    prepare().
*/
namespace GranularDsp
{
constexpr double pi = 3.14159265358979323846;

enum Mode { loops, texture, slicer, trails, drone, stutter, numModes };
enum SpeedBits { halfSpeed = 1, normalSpeed = 2, doubleSpeed = 4, quadSpeed = 8 };
enum ReverbKind { room, hall, cloud };

constexpr double minSeconds = 0.03, maxSeconds = 4.0;
constexpr double memorySeconds = 21.8;              // at least: rounded up to a power of two
constexpr double reachBack = memorySeconds - 0.1;   // how old a sound can still be played, whole
constexpr int maxVoices = 48, maxLoops = 8, minRepeats = 1, maxRepeats = 16;
constexpr double minEdgeSeconds = 0.003;            // no envelope is steeper
constexpr double loopEdgeSeconds = 0.012;
constexpr double maxGrainSeconds = 1.0, maxOverlap = 20.0;
constexpr double minWashSeconds = 0.3, maxWashSeconds = 15.0;
constexpr int minSteps = 2, maxSteps = 16, maxTrailNotes = 8, maxTrails = 3;
constexpr double detuneCents = 5.0;                 // Texture's grains, either way
constexpr double quietDb = -60.0;                   // no piece is taken from below this
constexpr double playingBelowDb = 24.0, referenceFallDbPerSecond = 2.0;   // what counts as still playing
constexpr double leastHoldSeconds = 0.05, chokedSeconds = 0.5, noteHoldSeconds = 0.7, maxHoldSeconds = 4.0;
constexpr double holdDropGain = 0.0316;             // a note 30 dB down may be only hum
constexpr double maxVibratoCents = 100.0, maxVibratoSeconds = 0.01;
constexpr int maxOrders = 99;
constexpr double leastCrushHz = 1800.0, mostCrushHz = 20000.0;      // the rate it's brought down to
constexpr double minFilterHz = 100.0, maxFilterHz = 20000.0;

struct Controls
{
    int mode = loops;
    double timeSeconds = 0.4;
    double density = 0.5;          // 0 .. 1
    double repeats = 0.4;           // 0 .. 1
    double envelope = 0.5;             // 0 slow attack .. 0.5 even .. 1 plucked
    int speeds = normalSpeed | doubleSpeed;
    double slide = 0.0;             // Loops: 0 off, else 0 .. 1 how fast
    int order = 1;                  // Slicer: 1 .. maxOrders, each its own order
    double crush = 0.0;             // 0 .. 1 fewer samples, and coarser
    bool perNote = false;           // Slicer: cut at each note, not on the steps
    bool muteDry = true;            // Stutter: a burst is heard instead of the dry sound
    bool reverse = false;
    bool hold = false;
    double filterHz = maxFilterHz;  // at the top, out
    double resonance = 0.0;         // 0 .. 1
    double modRateHz = 1.0;
    double modDepth = 0.0;          // 0 .. 1
    double reverb = 0.0;             // 0 .. 1 all reverb
    int reverbKind = hall;
    double levelDb = 0.0;
    double mix = 0.5;               // 0 dry .. 1 wet, equal power
};

/** What Density and Repeats ask for. How many of them the memory has room for: see countsFor(). */
inline int loopCount (double density) noexcept     { return 1 + (int) std::lround (std::clamp (density, 0.0, 1.0) * (maxLoops - 1)); }
inline int loopRepeats (double repeats) noexcept    { return minRepeats + (int) std::lround (std::clamp (repeats, 0.0, 1.0) * (maxRepeats - minRepeats)); }
inline int slicerSteps (double density) noexcept { return minSteps + (int) std::lround (std::clamp (density, 0.0, 1.0) * (maxSteps - minSteps)); }
inline int trailNotes (double density) noexcept    { return 1 + (int) std::lround (std::clamp (density, 0.0, 1.0) * (maxTrailNotes - 1)); }

/** How many loops, steps or notes there are, and how many times they play: what Density and Repeats ask for, or as
    many as end before the recording comes round to what they play. For Loops, Slicer and Trails. */
struct Counts { int parts = 1, repeats = 1; };

constexpr double leastNotesBack = 4.0, mostNotesBack = 8.0;     // where the notes to play are looked for, seconds

inline Counts countsFor (const Controls& c) noexcept
{
    const double step = std::clamp (c.timeSeconds, minSeconds, maxSeconds);
    const auto most = [] (double room) { return std::max (1, (int) std::floor (room + 1.0e-6)); };
    Counts n { 1, loopRepeats (c.repeats) };
    if (c.mode == slicer)
    {
        // Behind by the pattern itself, and by a step more, for a slice that's reversed or starts early.
        // Per Note's slices can be from further back
        const double room = reachBack - 1.25 * step;
        const auto passes = [&] (int steps) { return (room - (c.perNote ? std::max (0.0, leastNotesBack - steps * step) : 0.0)) / (steps * step) - (c.perNote ? 1.0 : 0.0); };
        for (n.parts = slicerSteps (c.density); n.parts > 1 && passes (n.parts) < 1.0;)
            --n.parts;
        n.repeats = std::min (n.repeats, most (passes (n.parts)));
    }
    else if (c.mode == trails)
    {
        // A note rings for up to 2 s
        const double room = (reachBack - leastNotesBack - 2.0) / step;
        n.parts = std::min (trailNotes (c.density), most (room));
        n.repeats = std::min (n.repeats, most (room / n.parts));
    }
    else
    {
        // A loop is of up to two steps ago
        n.parts = loopCount (c.density);
        n.repeats = std::min (n.repeats, most (reachBack / step - 2.0));
    }
    return n;
}

inline double burstChance (double repeats) noexcept { return std::clamp (repeats, 0.0, 1.0); }
inline double grainSeconds (double time) noexcept   { return std::clamp (time, minSeconds, maxGrainSeconds); }
inline double grainOverlap (double density) noexcept   { return std::pow (maxOverlap, std::clamp (density, 0.0, 1.0)); }
inline double grainsPerSecond (const Controls& c) noexcept  { return grainOverlap (c.density) / grainSeconds (c.timeSeconds); }
inline double reachSeconds (double density) noexcept   { return 0.15 + 1.85 * std::clamp (density, 0.0, 1.0); }
inline double washSeconds (double repeats) noexcept
{
    return minWashSeconds * std::pow (maxWashSeconds / minWashSeconds, std::clamp (repeats, 0.0, 1.0));
}

//==============================================================================
/** Half a raised cosine, 0 to 1. */
class RiseTable
{
public:
    RiseTable()
    {
        for (size_t i = 0; i < values.size(); ++i)
            values[i] = (float) (0.5 - 0.5 * std::cos (pi * (double) i / (double) (values.size() - 2)));
        values.back() = values[values.size() - 2] = 1.0f;
    }

    float at (float x) const noexcept
    {
        const float p = std::clamp (x, 0.0f, 1.0f) * (float) (values.size() - 2);
        const auto i = (size_t) p;
        return values[i] + (p - (float) i) * (values[std::min (i + 1, values.size() - 1)] - values[i]);
    }

private:
    std::array<float, 1026> values {};
};

//==============================================================================
/**
    A stereo recording that goes round, addressed by time in samples since the start, with copies at a
    half and a quarter of the rate. A copy's sample k is the sound at 2k or 4k, low-passed, so it comes a
    little after the sample it's named for: behind by margin, all of them can be read.
*/
class Memory
{
public:
    static constexpr int levels = 3;
    static constexpr int reach = 15;            // the half-band filter's, either side
    static constexpr int margin = 64;           // over 3 * reach, and 2 samples of the slowest copy

    void prepare (double rate)
    {
        int64_t wanted = 1024;
        while ((double) wanted < memorySeconds * rate)
            wanted *= 2;
        size = wanted;
        for (int l = 0; l < levels; ++l)
            for (auto& side : rings[(size_t) l])
                side.assign ((size_t) (size >> l), 0.0f);

        // A windowed sinc: every other tap but the center's is zero
        double sum = 0.5;
        for (int i = 0; i < (int) taps.size(); ++i)
        {
            const double n = 2 * i + 1, x = n / (reach + 1.0);
            const double window = 0.42 + 0.5 * std::cos (pi * x) + 0.08 * std::cos (2.0 * pi * x);
            taps[(size_t) i] = (float) (std::sin (pi * n / 2.0) / (pi * n) * window);
            sum += 2.0 * taps[(size_t) i];
        }
        for (auto& t : taps)
            t = (float) (t * 0.5 / (sum - 0.5));
        now = 0;
    }

    void reset() noexcept
    {
        for (auto& level : rings)
            for (auto& side : level)
                std::fill (side.begin(), side.end(), 0.0f);
        now = 0;
    }

    void write (float left, float right) noexcept
    {
        const auto at = (size_t) (now & (size - 1));
        rings[0][0][at] = left;
        rings[0][1][at] = right;
        reduce (1, now);
        ++now;
    }

    /** Samples recorded: the next will be at this time. */
    int64_t time() const noexcept       { return now; }
    int64_t capacity() const noexcept   { return size; }

    mutable int64_t badReads = 0;       // counted only for tests, with CURVE_GRANULAR_CHECK_READS

    /** Both sides at a time, from a copy: cubic, exact on its samples. */
    void read (int level, double position, float& left, float& right) const noexcept
    {
        const double p = level == 0 ? position : level == 1 ? position * 0.5 : position * 0.25;
        const double whole = std::floor (p);
        const auto i = (int64_t) whole;
        const auto f = (float) (p - whole);
        const int64_t mask = (size >> level) - 1;
       #ifdef CURVE_GRANULAR_CHECK_READS
        // For tests: what's read has been recorded, and not written over
        if (((i + (f == 0.0f ? 0 : 2)) << level) + (level > 0 ? 3 * reach : 0) >= now || ((i - 1) << level) < now - size)
            ++badReads;
       #endif
        left = cubic (rings[(size_t) level][0].data(), mask, i, f);
        right = cubic (rings[(size_t) level][1].data(), mask, i, f);
    }

private:
    static float cubic (const float* ring, int64_t mask, int64_t i, float f) noexcept
    {
        const float y1 = ring[i & mask];
        if (f == 0.0f)
            return y1;
        const float y0 = ring[(i - 1) & mask], y2 = ring[(i + 1) & mask], y3 = ring[(i + 2) & mask];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    /** Sample `newest` of the copy above has come: the one it completes in this copy, if any, and on down. */
    void reduce (int level, int64_t newest) noexcept
    {
        const int64_t center = newest - reach;
        if (level >= levels || (center & 1) != 0)
            return;

        const int64_t from = (size >> (level - 1)) - 1, to = (size >> level) - 1;
        for (size_t s = 0; s < 2; ++s)
        {
            const float* x = rings[(size_t) level - 1][s].data();
            float y = 0.5f * x[center & from];
            for (int i = 0; i < (int) taps.size(); ++i)
                y += taps[(size_t) i] * (x[(center - 2 * i - 1) & from] + x[(center + 2 * i + 1) & from]);
            rings[(size_t) level][s][(size_t) ((center >> 1) & to)] = y;
        }
        reduce (level + 1, center >> 1);
    }

    std::array<std::array<std::vector<float>, 2>, levels> rings;
    std::array<float, (reach + 1) / 2> taps {};
    int64_t size = 0, now = 0;
};

//==============================================================================
/** One piece of the recording to play. */
struct Piece
{
    int64_t at = 0;                 // when it starts to sound, in samples put out
    double position = 0.0;          // where it reads first, in the recording's time
    int length = 0;                 // how long it sounds, in samples
    double speedLog = 0.0;          // octaves from normal
    double glideTo = 0.0;           // slides between the two, there and back
    double glidePhase = 0.0, glideStep = 0.0;   // cycles, and per sample; 0: no slide
    bool reverse = false;
    int attack = 1, release = 1;    // samples; the rest of its length is even
    bool plucked = false;           // the release falls fast, then slower, as a string's does
    float left = 1.0f, right = 1.0f;

    double fastest() const noexcept { return std::exp2 (glideStep > 0.0 ? std::max (speedLog, glideTo) : speedLog); }
    double slowest() const noexcept { return std::exp2 (glideStep > 0.0 ? std::min (speedLog, glideTo) : speedLog); }
};

class Voice
{
public:
    bool active() const noexcept { return remaining > 0; }

    /** The furthest on it can come to read. */
    double readsTo() const noexcept { return piece.reverse ? position : position + remaining * piece.fastest(); }

    void start (const Piece& p) noexcept
    {
        piece = p;
        position = p.position;
        remaining = p.length;
        age = 0;
        updateSpeed();
    }

    /** Adds to the output: the memory must hold everything up to the end of these samples. */
    void render (const Memory& memory, const RiseTable& rise, float* left, float* right, int numSamples) noexcept
    {
        const int n = std::min (numSamples, remaining);
        for (int i = 0; i < n; ++i, ++age, --remaining)
        {
            if (piece.glideStep > 0.0 && (age & 15) == 0)
                updateSpeed();

            float l, r;
            memory.read (level, position, l, r);
            if (blend > 0.0f)
            {
                float l2, r2;
                memory.read (level + 1, position, l2, r2);
                l += blend * (l2 - l);
                r += blend * (r2 - r);
            }

            float gain = 1.0f;
            if (age < piece.attack)
                gain = rise.at (((float) age + 0.5f) / (float) piece.attack);
            if (remaining <= piece.release)
            {
                const float fall = rise.at (((float) remaining - 0.5f) / (float) piece.release);
                gain *= piece.plucked ? fall * fall : fall;
            }

            left[i] += l * gain * piece.left;
            right[i] += r * gain * piece.right;
            position += step;
        }
    }

private:
    void updateSpeed() noexcept
    {
        double octaves = piece.speedLog;
        if (piece.glideStep > 0.0)
        {
            const double phase = piece.glidePhase + age * piece.glideStep;
            octaves += (piece.glideTo - piece.speedLog) * (0.5 - 0.5 * std::cos (2.0 * pi * phase));
        }
        const double speed = std::exp2 (octaves);
        step = piece.reverse ? -speed : speed;

        // Between two copies' speeds, some of each
        const double copy = std::clamp (octaves, 0.0, (double) (Memory::levels - 1));
        level = std::min ((int) (copy + 1.0e-9), Memory::levels - 1);
        blend = level < Memory::levels - 1 ? (float) std::max (0.0, copy - level) : 0.0f;
        if (blend < 0.01f)
            blend = 0.0f;           // a few cents up: nothing to hear
    }

    Piece piece;
    double position = 0.0, step = 1.0;
    int level = 0, remaining = 0, age = 0;
    float blend = 0.0f;
};

//==============================================================================
/**
    Where notes start in what's recorded, and whether anything is being played. A note starts where the
    level jumps 6 dB over its recent average, as for Volume's Swell, or what's above 3 kHz does, over a
    shorter one: a pick's click, which shows a note played over others still ringing. On two guitars that
    finds about three in four of the notes a spectral analysis does, against half by the level alone, and
    about one in six of those it finds isn't one. More within 0.1 s of a note are its strum.
*/
class Listener
{
public:
    static constexpr int tick = 64;
    static constexpr double threshold = 0.0056;     // -45 dBFS: below it, nothing starts a note

    void prepare (double newRate, int64_t memorySize)
    {
        rate = newRate;
        release = std::exp (-1.0 / (0.015 * rate));
        followRate = 1.0 - std::exp (-1.0 / (0.08 * rate));
        clickRelease = std::exp (-1.0 / (0.005 * rate));
        clickFollow = 1.0 - std::exp (-1.0 / (0.05 * rate));
        clickSplit = 1.0 - std::exp (-2.0 * pi * 3000.0 / rate);
        levels.assign ((size_t) (memorySize / tick), 0.0f);
        reset();
    }

    void reset() noexcept
    {
        std::fill (levels.begin(), levels.end(), 0.0f);
        notes.fill (-1);
        newest = 0;
        lastTick = -1;
        fast = average = low1 = low2 = clickFast = clickAverage = 0.0;
        peak = 0.0f;
        referenceDb = quietDb;
        armed = clickArmed = true;
        playedUntil = -1;
    }

    void push (int64_t time, float left, float right) noexcept
    {
        peak = std::max ({ peak, std::abs (left), std::abs (right) });
        if (startsNote (left, right))
        {
            const auto start = std::max<int64_t> (0, time - (int64_t) (0.005 * rate));
            if (notes[newest] < 0 || start - notes[newest] > (int64_t) (0.1 * rate))
            {
                newest = (newest + 1) % notes.size();
                notes[newest] = start;
            }
        }

        if ((time + 1) % tick == 0)
            endTick (time);
    }

    /** What's played while nothing is recorded: followed, so it isn't taken for a note starting as the
        recording goes on. */
    void follow (float left, float right) noexcept      { startsNote (left, right); }

private:
    bool startsNote (float left, float right) noexcept
    {
        const float level = std::max (std::abs (left), std::abs (right));
        fast = std::max ((double) level, fast * release);
        average += followRate * (fast - average);

        const double x = 0.5 * ((double) left + right);
        low1 += clickSplit * (x - low1);
        const double high = x - low1;
        low2 += clickSplit * (high - low2);
        clickFast = std::max (std::abs (high - low2), clickFast * clickRelease);
        clickAverage += clickFollow * (clickFast - clickAverage);

        if (fast < 1.4 * average)
            armed = true;
        if (clickFast < 1.3 * clickAverage)
            clickArmed = true;

        // A click is some 30 dB under the level at the least, or it's only noise
        const bool jump = armed && fast > 2.0 * average;
        const bool click = clickArmed && clickFast > 2.0 * clickAverage && clickFast > 0.03 * fast;
        if (fast > threshold && (jump || click))
        {
            armed = armed && ! jump;
            clickArmed = clickArmed && ! click;
            return true;
        }
        return false;
    }

public:
    /** The latest note that started no later than this, or -1. */
    int64_t noteBefore (int64_t time) const noexcept
    {
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto n = notes[(newest + notes.size() - i) % notes.size()];
            if (n < 0)
                return -1;
            if (n <= time)
                return n;
        }
        return -1;
    }

    /** The first note that started after this, or -1. */
    int64_t noteAfter (int64_t time) const noexcept
    {
        int64_t result = -1;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto n = notes[(newest + notes.size() - i) % notes.size()];
            if (n <= time)
                break;
            result = n;
        }
        return result;
    }

    /** When something was last being played, or -1 if nothing has been. */
    int64_t lastPlayed() const noexcept     { return playedUntil; }

    /** Whether a note was really played, and isn't a stir in the hum or the tail of one before it. */
    bool wasPlayed (int64_t note) const noexcept
    {
        return 20.0 * std::log10 (std::max ((double) loudest (note, note + (int64_t) (0.2 * rate)), 1.0e-6)) > referenceDb - playingBelowDb;
    }

    /** The end of what's louder than this between two times, or the first of them. */
    int64_t lastLouder (float level, int64_t from, int64_t to) const noexcept
    {
        const auto count = (int64_t) levels.size();
        for (auto t = std::min (to / tick - 1, lastTick); t >= 0 && t > lastTick - count && t * tick > from; --t)
            if (levels[(size_t) (t % count)] > level)
                return (t + 1) * tick;
        return from;
    }

    /** The loudest between two times, in whole ticks: of what's been heard and is still kept. */
    float loudest (int64_t from, int64_t to) const noexcept
    {
        float result = 0.0f;
        const auto count = (int64_t) levels.size();
        const auto last = std::min (to / tick, lastTick);
        for (auto t = std::max ({ (int64_t) 0, from / tick, lastTick - count + 1 }); t <= last; ++t)
            result = std::max (result, levels[(size_t) (t % count)]);
        return result;
    }

private:
    void endTick (int64_t time) noexcept
    {
        lastTick = time / tick;
        levels[(size_t) (lastTick % (int64_t) levels.size())] = peak;
        const double db = 20.0 * std::log10 (std::max ((double) peak, 1.0e-6));
        referenceDb = std::max ({ quietDb + playingBelowDb, db, referenceDb - referenceFallDbPerSecond * tick / rate });
        if (db > referenceDb - playingBelowDb)
            playedUntil = time;
        peak = 0.0f;
    }

    double rate = 48000.0, release = 0.999, followRate = 0.001, fast = 0.0, average = 0.0, referenceDb = quietDb;
    double clickRelease = 0.999, clickFollow = 0.001, clickSplit = 0.3, low1 = 0.0, low2 = 0.0, clickFast = 0.0, clickAverage = 0.0;
    std::vector<float> levels;                      // each tick's peak
    std::array<int64_t, 32> notes {};
    size_t newest = 0;
    int64_t lastTick = -1;
    float peak = 0.0f;
    bool armed = true, clickArmed = true;
    int64_t playedUntil = -1;
};

//==============================================================================
/** The stretch of the recording Hold keeps: which, and when there's enough of it. */
class HeldStretch
{
public:
    void reset() noexcept
    {
        from = to = wantedFrom = -1;
        choked = false;
    }

    /** Called on each tick, with the time in the recording, and how much is enough, in seconds. True as
        it takes hold. */
    bool update (bool wanted, const Listener& listener, int64_t now, int64_t oldest, double rate, double enough) noexcept
    {
        if (! wanted)
        {
            reset();
            return false;
        }
        if (holding())
            return false;
        const auto end = now - Memory::margin;
        const auto samples = [rate] (double seconds) { return (int64_t) std::lround (seconds * rate); };
        const auto note = listener.noteBefore (end);
        if (note < oldest)
            return false;

        const auto dropped = [&] (int64_t since) { return (float) holdDropGain * listener.loudest (since, since + samples (0.2)); };
        const auto ringing = [&] (int64_t since) { return listener.loudest (end - samples (0.1), end) > dropped (since); };
        const bool played = listener.wasPlayed (note);

        // The note ringing when it's pressed, or else the next
        if (wantedFrom < 0)
        {
            if (! played || ! ringing (note))
                return false;
            wantedFrom = std::max (note, end - samples (maxHoldSeconds));
            choked = false;
        }

        // Until another note comes (it's held without that one), it dies away, or there's enough. Short
        // notes are held together, as a phrase
        const bool another = played && note - wantedFrom >= samples (noteHoldSeconds);
        const bool over = ! another && ! ringing (wantedFrom);
        const auto until = another ? note : end;
        if (! another && ! over && ! choked && until - wantedFrom < samples (enough))
            return false;

        // Without the silence after it
        const auto heard = listener.lastLouder (dropped (wantedFrom), wantedFrom, until);
        choked = choked || (over && heard - wantedFrom < samples (chokedSeconds));
        if (choked && ! another && until - wantedFrom < samples (enough + chokedSeconds))
        {
            // One that rings close behind it takes its place. The click of a string being stopped, which
            // is heard as a note too, doesn't
            const bool follows = note > wantedFrom && played
                && listener.loudest (end - samples (0.1), end) > 0.1f * listener.loudest (wantedFrom, wantedFrom + samples (0.2));
            if (follows && end - note >= samples (chokedSeconds))
            {
                wantedFrom = note;
                choked = false;
                return false;
            }
            if (follows || until - wantedFrom < samples (noteHoldSeconds))
                return false;
        }

        from = wantedFrom;
        to = std::max (heard, from + samples (leastHoldSeconds));
        return true;
    }

    bool holding() const noexcept   { return to > from; }
    int64_t start() const noexcept  { return from; }
    int64_t end() const noexcept    { return to; }

private:
    int64_t from = -1, to = -1, wantedFrom = -1;
    bool choked = false;
};

//==============================================================================
/** Steps of Time: on their own, or in time with a song. */
class Clock
{
public:
    void reset() noexcept
    {
        last = -1.0e18;
        lastStep = -1;
        locked = false;
    }

    /** At the start of a block. songSteps is the song's position in steps, if it's playing. */
    void begin (int64_t now, double stepSamples, bool following, double songSteps) noexcept
    {
        step = std::max (1.0, stepSamples);
        if (following)
        {
            const auto next = (int64_t) std::ceil (songSteps - 1.0e-6);
            // Moved to elsewhere in the song: whatever comes next counts
            if (! locked || next < lastStep || next > lastStep + 1)
                lastStep = next - 1;
            nextStep = lastStep + 1;
            due = (double) now + ((double) nextStep - songSteps) * step;
        }
        else if (last < 0.0)
            due = (double) now;
        else
            due = std::max ((double) now, last + step);
        locked = following;
    }

    int64_t nextTime() const noexcept   { return (int64_t) std::ceil (due - 1.0e-3); }

    double exactTime() const noexcept   { return due; }

    void advance() noexcept
    {
        last = due;
        lastStep = nextStep++;
        due += step;
    }

private:
    double step = 1.0, last = -1.0e18, due = 0.0;
    int64_t lastStep = -1, nextStep = 0;
    bool locked = false;
};

//==============================================================================
class Granular
{
public:
    void setControls (const Controls& c) noexcept   { controls = c; }

    /** The song's position in quarter notes and its tempo while it's playing, so steps of Time land on
        its beats; call before each block. Without it, stopped, or given what's no position at all, they
        run on their own. */
    void setSong (bool playing, double quarters = 0.0, double bpm = 120.0) noexcept
    {
        songPlaying = playing && bpm > 0.0 && std::isfinite (bpm) && std::abs (quarters) < 1.0e9;     // not for a NaN either
        songSeconds = songPlaying ? quarters * 60.0 / bpm : 0.0;
    }

    /** Told of every piece as it starts, for tests. */
    void (*observer) (void* context, const Piece&) = nullptr;
    void* observerContext = nullptr;

    void prepare (double newRate)
    {
        rate = newRate > 0.0 ? newRate : 48000.0;
        memory.prepare (rate);
        listener.prepare (rate, memory.capacity());
        recordStep = (float) (1.0 / (0.005 * rate));
        muteStep = (float) (1.0 / (minEdgeSeconds * rate));
        reverb.setControls (reverbControls());
        reverb.prepare (rate);

        int size = 256;
        while (size < 2.0 * maxVibratoSeconds * rate + 8.0)
            size *= 2;
        for (auto& side : vibrato)
            side.assign ((size_t) size, 0.0f);
        gainGlide = (float) (1.0 - std::exp (-1.0 / (0.02 * rate)));
        reset();
    }

    void reset() noexcept
    {
        memory.reset();
        listener.reset();
        clearHold();
        sounded = 0;
        clock.reset();
        for (auto& v : voices)  v = {};
        for (auto& l : running) l = {};
        clearModes();
        for (auto& side : vibrato)
            std::fill (side.begin(), side.end(), 0.0f);
        vibratoAt = 0;
        vibratoPhase = 0.0;
        vibratoDepth = vibratoTarget();
        filters = {};
        filterG = filterTarget();
        filterIn = controls.filterHz >= maxFilterHz ? 0.0f : 1.0f;
        crushIn = controls.crush > 0.0 ? 1.0f : 0.0f;
        crushed = {};
        crushPhase = 1.0;
        reverb.setControls (reverbControls());
        reverb.reset();
        reverbTicks = 0;
        random = 0x9e3779b9u;
        nextGrain = oldest = 0;
        lastNoteLooped = lastNoteTrailed = -1;
        speedTurn = panTurn = 0;
        started = dropped = 0;
        mute = 0.0f;
        dryGain = dryTarget();
        wetGain = wetTarget();
    }

    /** Starts afresh on the audio thread, e.g. switched back on: nothing sounds, and nothing recorded
        before now is played, so the memory needn't be cleared. */
    void restart() noexcept
    {
        oldest = memory.time();
        listener.reset();
        clearHold();
        clock.reset();
        for (auto& v : voices)  v = {};
        for (auto& l : running) l = {};
        clearModes();
        for (auto& side : vibrato)
            std::fill (side.begin(), side.end(), 0.0f);
        filters = {};
        crushed = {};
        reverb.reset();
        reverbTicks = 0;
        nextGrain = 0;
        lastNoteLooped = lastNoteTrailed = -1;
    }

    /** Processes in place. left and right are the output; with monoInput, the input is in left only. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        const auto now = sounded;
        const double step = std::clamp (controls.timeSeconds, minSeconds, maxSeconds) * rate;
        clock.begin (now, step, songPlaying, songSeconds * rate / step);

        for (int done = 0; done < numSamples;)
        {
            const auto t = sounded;
            decide (t);
            const auto next = nextDecision (t);
            const int n = (int) std::min<int64_t> (numSamples - done, next - t);
            render (left + done, right + done, monoInput, n);
            done += n;
            sounded += n;
        }
    }

    int voicesActive() const noexcept
    {
        return (int) std::count_if (voices.begin(), voices.end(), [] (const Voice& v) { return v.active(); });
    }

    bool isHolding() const noexcept             { return held.holding(); }
    int64_t badReads() const noexcept           { return memory.badReads; }
    int64_t piecesStarted() const noexcept      { return started; }
    /** Pieces there was no voice for. */
    int64_t piecesDropped() const noexcept      { return dropped; }

private:
    //==============================================================================
    struct Loop
    {
        bool active = false, leaving = false;
        double start = 0.0;             // of its piece, in the recording
        double born = 0.0, next = 0.0;  // when it began, and when it next goes round
        double step = 0.0;              // Time, when it began
        int life = 0;                   // in steps
        double speedLog = 0.0, glideTo = 0.0;
        float gain = 1.0f, pan = 0.0f;
    };

    void decide (int64_t t) noexcept
    {
        if (t % Listener::tick == 0)
        {
            const bool was = held.holding();
            // Held again, it's a note since the last was let go
            if (held.update (controls.hold, listener, memory.time(), std::max (oldest, letGoAt), rate, std::clamp (controls.timeSeconds, 1.0, maxSeconds)))
            {
                // Pieces already playing may be about to read what's not recorded yet: record on till then
                recordUntil = memory.time();
                for (const auto& v : voices)
                    if (v.active())
                        recordUntil = std::max (recordUntil, (int64_t) std::ceil (v.readsTo()) + Memory::margin);
                keptTo = held.end();
                // Loops of what came before finish, and leave it to what's held
                for (auto& l : running)
                    l.leaving = l.leaving || l.start < (double) held.start();
                clearModes();
            }
            else if (was && ! held.holding())
            {
                letGoAt = memory.time();
                // They finish from half way through their fade, where they were held
                pattern.pass = pattern.life / 2;
                for (auto& c : playingTrails)
                    c.at = c.count * (c.passes / 2);
            }
            updateFilter();
        }
        if (controls.mode != modeBefore)
        {
            modeBefore = controls.mode;
            clearModes();
        }

        // Those that are over first, so another can take their place at once
        goRound (t);
        while (clock.nextTime() <= t)
        {
            const double due = clock.exactTime();
            clock.advance();
            if (controls.mode == loops)
                beginLoop (t, due);
            else if (controls.mode == slicer)
                stepSlicer (t);
            else if (controls.mode == trails)
                stepTrails (t);
            else if (controls.mode == stutter)
                stepStutter (t);
        }
        goRound (t);
        for (auto& w : waiting)
            if (w.at >= 0 && w.at <= t)
            {
                begin (w);
                w.at = -1;
            }
        if (controls.mode == drone)
            for (int i = 0; i < droneLayers(); ++i)
                while (layers[(size_t) i].next <= t)
                    beginDrone (i, t);

        if (controls.mode == texture)
        {
            nextGrain = std::max (nextGrain, t);
            while (nextGrain <= t)
                beginGrain (t);
        }
    }

    void goRound (int64_t t) noexcept
    {
        for (auto& l : running)
            while (l.active && (int64_t) std::ceil (l.next - 1.0e-3) <= t)
                goRound (l, t);
    }

    void clearHold() noexcept
    {
        held.reset();
        recordGain = 1.0f;
        recordUntil = 0;
        keptTo = letGoAt = -1;
    }

    int64_t nextDecision (int64_t t) const noexcept
    {
        auto next = std::min ((t / Listener::tick + 1) * Listener::tick, clock.nextTime());
        for (const auto& l : running)
            if (l.active)
                next = std::min (next, (int64_t) std::ceil (l.next - 1.0e-3));
        if (controls.mode == texture)
            next = std::min (next, nextGrain);
        for (const auto& w : waiting)
            if (w.at >= 0)
                next = std::min (next, w.at);
        if (controls.mode == drone)
            for (int i = 0; i < droneLayers(); ++i)
                next = std::min (next, layers[(size_t) i].next);
        return std::max (next, t + 1);
    }

    //==============================================================================
    void beginLoop (int64_t t, double due) noexcept
    {
        const auto [count, life] = countsFor (controls);
        Loop* spare = nullptr;
        Loop* oldestLoop = nullptr;
        int busy = 0;
        for (auto& l : running)
        {
            if (! l.active)
                spare = spare == nullptr ? &l : spare;
            else if (! l.leaving)
            {
                ++busy;
                if (oldestLoop == nullptr || l.born < oldestLoop->born)
                    oldestLoop = &l;
            }
        }
        if (spare == nullptr)
            return;
        const bool full = busy >= count;
        if (full && (busy > count || ((double) t - oldestLoop->born) / oldestLoop->step < 0.5 * oldestLoop->life))
            return;

        const double step = std::clamp (controls.timeSeconds, minSeconds, maxSeconds) * rate;
        // On the latest note there's time to play, or else the last step's worth
        const double octaves = octavesOf (speedTurn);
        const double turn = step / std::exp2 (octaves);         // once through
        const double back = controls.reverse ? step : std::max (0.0, step - turn);
        const auto recorded = memory.time();
        const auto latest = recorded - (int64_t) std::ceil (back) - Memory::margin;
        auto note = listener.noteBefore (latest);
        double start = note >= 0 && (double) (recorded - note) < 2.0 * step ? (double) note : (double) recorded - step - Memory::margin;
        if (held.holding())
        {
            // The last of the notes held with enough left after it, or the first
            note = listener.noteBefore (held.end() - (int64_t) std::min (step, 0.5 * (double) (held.end() - held.start())));
            note = std::max (note, held.start());
            // Not a faint one, as in the tail of another
            const auto stepOn = std::min (held.end(), note + (int64_t) step);
            if (listener.loudest (note, stepOn) < 0.25f * listener.loudest (held.start(), held.end()))
                note = held.start();
            start = (double) note;
        }
        if (full && (held.holding() || note <= lastNoteLooped))
            return;
        if (start < (double) oldest || listener.loudest ((int64_t) start, held.holding() ? held.end() : recorded - 1) < quietLevel)
            return;

        // The one it takes over from finishes the time through it's on
        if (full)
            oldestLoop->leaving = true;
        lastNoteLooped = std::max (lastNoteLooped, note);

        spare->active = true;
        spare->leaving = false;
        spare->start = start;
        spare->born = spare->next = std::min ((double) t, due);     // not rounded, so it stays on the grid
        spare->step = step;
        spare->life = life;
        spare->speedLog = octaves;
        spare->glideTo = otherSpeed (octaves);
        // As loud together however many there are; the higher ones, which stand out, a little quieter
        spare->gain = (float) (loopsLevel * std::pow (10.0, -2.5 * std::max (0.0, octaves) / 20.0) / std::sqrt ((double) std::min (count, life)));
        constexpr std::array<float, 8> places { 0.0f, -0.6f, 0.6f, -0.3f, 0.3f, -0.9f, 0.9f, 0.0f };
        spare->pan = places[(size_t) (panTurn++ % 8)];
        ++speedTurn;
    }

    /** Plays a loop once through, and works out when it's next due. */
    void goRound (Loop& l, int64_t t) noexcept
    {
        const double age = (l.next - l.born) / l.step;
        if (l.leaving || age >= l.life - 1.0e-6)
        {
            l.active = false;
            return;
        }

        const double turn = l.step / std::exp2 (l.speedLog);
        const int edge = (int) std::lround (loopEdgeSeconds * rate);
        Piece p;
        p.at = t;
        // As long again as its fade, which the next time through fades in over
        p.length = (int) std::lround (turn) + std::min (edge, (int) (turn * 0.25));
        p.speedLog = l.speedLog;
        p.reverse = controls.reverse;
        if (controls.slide > 0.0)
        {
            // There and back over 16 steps at its slowest, 1 at its fastest
            p.glideTo = l.glideTo;
            p.glideStep = std::pow (16.0, std::min (1.0, controls.slide) - 1.0) / l.step;
            p.glidePhase = (l.next - l.born) * p.glideStep;
        }
        // Held, they all stay at the middle of their fade
        const float fade = (float) std::pow (10.0, -loopFadeDb * (held.holding() ? 0.5 : age / l.life) / 20.0);
        place (p, l.pan, l.gain * fade);
        shapeEnvelope (p, std::min (edge, (int) (turn * 0.25)));
        p.position = p.reverse ? l.start + l.step : l.start;
        if (held.holding() && l.start >= (double) held.start())
            p.position = std::min (p.position, (double) held.end());
        l.next += turn;

        if (! begin (p))
            l.active = false;
    }

    void beginGrain (int64_t t) noexcept
    {
        const double seconds = grainSeconds (controls.timeSeconds) * (0.7 + 0.6 * chance());
        const double overlap = grainOverlap (controls.density);
        const double gap = grainSeconds (controls.timeSeconds) * rate / overlap;
        nextGrain = t + std::max<int64_t> (1, (int64_t) std::lround (gap * (0.5 + chance())));

        // The dice are thrown whether or not it plays, so a rest doesn't change what follows
        const double octaves = octavesOf ((int) (chance() * 4096.0));
        const double detune = (2.0 * chance() - 1.0) * detuneCents / 1200.0;
        const double back = chance() * reachSeconds (controls.density) * rate;
        const auto pan = (float) ((2.0 * chance() - 1.0) * 0.9);

        Piece p;
        p.at = t;
        p.length = std::max (16, (int) std::lround (seconds * rate));
        p.speedLog = octaves + detune;
        p.reverse = controls.reverse;
        const double speed = std::exp2 (p.speedLog);
        double from = 0.0, fadeDb = 0.0;
        if (held.holding())
        {
            // From the body of what's held: its later part has died away
            const double held0 = (double) held.start(), size = (double) (held.end() - held.start());
            const int whole = p.length;
            p.length = std::max (16, std::min (p.length, (int) (size / speed)));
            // Shorter, to fit: more of them, so as many sound at once
            nextGrain = t + std::max<int64_t> (1, (nextGrain - t) * p.length / whole);
            const double room = std::max (0.0, size - p.length * speed);
            from = held0 + back / (reachSeconds (controls.density) * rate) * std::min (room, std::max (0.5, reachSeconds (controls.density)) * rate);
        }
        else
        {
            // Let go, it goes on from what was held until something else is played
            const auto played = listener.lastPlayed();
            if (played < 0)
                return;
            const bool after = letGoAt >= 0 && played <= letGoAt;
            const auto anchor = after ? keptTo : played;
            const double since = (double) (memory.time() - (after ? letGoAt : played)) / rate;
            fadeDb = 60.0 * std::max (0.0, since - 0.05) / washSeconds (controls.repeats);
            from = (double) anchor - back - p.length * speed;       // it ends by the anchor
        }
        if (fadeDb > 60.0)
            return;
        const double span = p.length * speed;
        if (from < (double) oldest || listener.loudest ((int64_t) from, (int64_t) (from + span)) < quietLevel)
            return;
        p.position = p.reverse ? from + span : from;
        place (p, pan, (float) (textureLevel * std::pow (10.0, (-fadeDb - 2.5 * std::max (0.0, octaves)) / 20.0) / std::sqrt (std::max (1.0, overlap))));
        shapeEnvelope (p, p.length / 2);
        begin (p);
    }

    //==============================================================================
    /** Part of the recording: a note, or a step. Without an end, up to the next note or as far as there is. */
    struct Slice { double start = 0.0, end = -1.0; };

    struct Pattern
    {
        bool active = false, thin = false;      // thin: there wasn't enough played to fill it
        int sources = 0, at = 0, pass = 0, life = 1;
        int64_t taken = 0;                      // when, in the recording's time
        float loudest = 0.0f;
        std::array<Slice, maxSteps> slices {};
    };

    /** What an Order's number stands for, for all the steps there can be. */
    struct Order
    {
        int number = -1;
        struct Step { bool rest = false, other = false; double which = 0.0; int speed = 0; float pan = 0.0f; };
        std::array<Step, maxSteps> steps {};

        void set (int newNumber) noexcept
        {
            if (newNumber == number)
                return;
            number = newNumber;
            uint32_t dice = (uint32_t) number * 0x9e3779b9u + 0x7f4a7c15u;
            const auto roll = [&dice]
            {
                dice += 0x9e3779b9u;
                uint32_t x = dice;
                x = (x ^ (x >> 16)) * 0x85ebca6bu;
                x = (x ^ (x >> 13)) * 0xc2b2ae35u;
                return (double) (x ^ (x >> 16)) / 4294967296.0;
            };
            for (int i = 0; i < maxSteps; ++i)
            {
                // It starts as it was played: on the first slice, at the first of the speeds
                const double other = roll(), which = roll(), rest = roll(), speed = roll(), pan = roll();
                steps[(size_t) i] = { i > 0 && rest < 0.15, i > 0 && other >= 0.6, which, i == 0 ? 0 : (int) (speed * 4096.0), (float) (1.2 * pan - 0.6) };
            }
        }
    };

    struct Trail
    {
        bool active = false;
        int count = 0, at = 0, passes = 1;      // at: in steps since it began
        int64_t born = 0;
        float pan = 0.0f;
        std::array<Slice, maxTrailNotes> notes {};
    };

    /** One of Drone's: when its next piece is due, and the last one, to line it up with. */
    struct Layer
    {
        int64_t next = 0, at = 0;
        bool sounding = false;
        double position = 0.0, step = 1.0;
        int64_t ends = 0;
    };

    void clearModes() noexcept
    {
        pattern = {};
        for (auto& c : playingTrails)  c.active = false;
        for (auto& w : waiting) w.at = -1;
        for (auto& l : layers)  l = {};
        muteUntil = 0;
    }

    double stepSamples() const noexcept     { return std::clamp (controls.timeSeconds, minSeconds, maxSeconds) * rate; }
    int samples (double seconds) const noexcept { return (int) std::lround (seconds * rate); }

    /** The last notes really played, up to this many, in order, from what's held or since `earliest`. A long
        silence between two ends them. */
    template <size_t size>
    int recentNotes (std::array<Slice, size>& slices, int most, int64_t earliest) const noexcept
    {
        const bool holding = held.holding();
        const auto end = holding ? held.end() - 1 : memory.time() - Memory::margin;
        const auto from = holding ? held.start() : std::max (earliest, oldest);
        const float loudest = listener.loudest (std::max (from, end - samples (4.0)), end);
        std::array<Slice, size> found {};
        int count = 0;
        int64_t next = -1;
        for (auto n = listener.noteBefore (end); n >= from && count < most; n = listener.noteBefore (n - 1))
        {
            if (next >= 0 && next - n > samples (2.5))
                break;
            // Not a stir in the hum, nor a string being stopped
            const auto until = std::min (next < 0 ? end : next, n + samples (0.2));
            if (listener.loudest (n, until) < std::max (quietLevel, 0.06f * loudest))
                continue;
            found[(size_t) count++] = { (double) n, holding && next < 0 ? (double) held.end() : (double) next };
            next = n;
        }
        // Held from a little into a note, or a swell without one
        if (count == 0 && holding)
            found[(size_t) count++] = { (double) held.start(), (double) held.end() };
        for (int i = 0; i < count; ++i)
            slices[(size_t) i] = found[(size_t) (count - 1 - i)];
        return count;
    }

    /** A piece from a slice's start, no longer than this, that the recording stays ahead of. Too soon after
        a note to play it faster, it's at normal speed. Length 0: there's too little of it. */
    Piece pieceOf (const Slice& slice, int64_t t, double octaves, double longest, bool reverse) const noexcept
    {
        const auto recorded = held.holding() ? held.end() : memory.time() - Memory::margin;
        double end = slice.end;
        if (end < 0.0)
            if (const auto next = listener.noteAfter ((int64_t) slice.start); next >= 0)
                end = (double) next;
        const double least = 0.02 * rate, there = (double) recorded - slice.start - 4 * Memory::margin;
        const auto lengthAt = [&] (double speed)
        {
            double length = longest;
            if (end >= 0.0)
                length = std::min (length, (end - slice.start) / speed);
            if (reverse || held.holding())
                length = std::min (length, there / speed);
            else if (speed > 1.0)
                length = std::min (length, there / (speed - 1.0));
            return length;
        };
        if (octaves > 0.0 && lengthAt (std::exp2 (octaves)) < std::min (3.0 * least, 0.5 * longest / std::exp2 (octaves)))
            octaves = 0.0;

        Piece p;
        p.at = t;
        p.speedLog = octaves;
        p.reverse = reverse;
        const double speed = std::exp2 (octaves), length = lengthAt (speed);
        p.length = length < least ? 0 : (int) length;
        p.position = reverse ? slice.start + p.length * speed : slice.start;
        return p;
    }

    /** Level over a life, falling to its fade; held, at the middle of it. */
    float fadeOver (double share) const noexcept
    {
        return (float) std::pow (10.0, -loopFadeDb * (held.holding() ? 0.5 : share) / 20.0);
    }

    static double levelOf (double octaves) noexcept     { return std::pow (10.0, -2.5 * std::max (0.0, octaves) / 20.0); }

    //==============================================================================
    void stepSlicer (int64_t t) noexcept
    {
        const auto [steps, life] = countsFor (controls);
        const double step = stepSamples();
        const bool holding = held.holding();
        // Something played since, not only what was ringing
        const bool newer = ! holding && listener.lastPlayed() > pattern.taken + (int64_t) (0.5 * step);
        const bool louder = newer && listener.loudest (pattern.taken, memory.time() - Memory::margin) > 4.0f * pattern.loudest;
        bool retake = false;
        if (pattern.active && pattern.at >= steps)
        {
            pattern.at = 0;
            ++pattern.pass;
            if (! holding && pattern.pass >= pattern.life)
                pattern.active = false;
            retake = ! holding && newer && (pattern.thin || louder || 2 * pattern.pass >= pattern.life);
        }
        // Taken early in the playing, it's taken again as soon as there's more, not only at its end
        retake = retake || (pattern.thin && newer && pattern.at >= 2 * pattern.sources);
        // It goes on if there's nothing to take in its place
        if (pattern.active && retake)
            if (const auto before = pattern; ! takePattern (steps, life, step))
                pattern = before;
        if (! pattern.active && ((! holding && ! newer) || ! takePattern (steps, life, step)))
            return;

        order.set (controls.order);
        const int at = pattern.at++;
        const auto& now = order.steps[(size_t) at];
        if (now.rest)
            return;
        int slice = now.other ? std::min (pattern.sources - 1, (int) (now.which * pattern.sources)) : at % pattern.sources;
        const int edge = samples (loopEdgeSeconds);
        const double octaves = octavesOf (now.speed);
        const auto cut = [&] { return pieceOf (pattern.slices[(size_t) slice], t, octaves, step + edge, controls.reverse); };
        auto p = cut();
        // In place of one the recording would come round to, the first that it wouldn't
        while (p.length > 0 && ! isKept (p) && slice < pattern.sources - 1)
        {
            ++slice;
            p = cut();
        }
        if (p.length <= 0)
            return;
        place (p, now.pan, (float) (slicerLevel * levelOf (p.speedLog)) * fadeOver ((double) pattern.pass / pattern.life));
        shapeEnvelope (p, std::min (edge, p.length / 4));
        begin (p);
    }

    /** Cuts what was just played, or what's held, into slices. */
    bool takePattern (int steps, int life, double step) noexcept
    {
        const bool holding = held.holding();
        const auto recorded = memory.time();
        int count = 0;
        if (controls.perNote)
        {
            // No further back than can still be played at the end
            const double most = reachBack * rate - (life * steps + 1.25) * step;
            count = recentNotes (pattern.slices, steps, recorded - (int64_t) std::min (std::max (2.0 * steps * step, leastNotesBack * rate), most));
        }
        else
        {
            const double first = holding ? (double) held.start() : (double) recorded - steps * step;
            const double end = holding ? (double) held.end() : (double) recorded;
            const float loudest = listener.loudest ((int64_t) std::max (first, (double) oldest), (int64_t) end - Memory::margin);
            for (int k = 0; k < steps; ++k)
            {
                double start = first + k * step;
                if (start < (double) (oldest + 3 * Memory::margin) && ! holding)
                {
                    // Before there was anything: what there is of this step, if most of it
                    if (start + 0.5 * step < (double) oldest)
                        continue;
                    start = (double) (oldest + 3 * Memory::margin);
                }
                if (k > 0 && end - start < (holding ? 0.25 : 0.5) * step)
                    break;
                // Onto a note that starts near by, so it isn't cut into, or later if there's nothing before it
                const auto note = listener.noteAfter ((int64_t) (start - 0.2 * step));
                if (note >= 0 && (double) note < start + 0.7 * step && (double) note > start - 0.2 * step && note >= oldest && (! holding || note >= held.start())
                    && ((double) note < start + 0.35 * step
                        || listener.loudest ((int64_t) start, note - Listener::tick) < 0.25f * listener.loudest (note, note + samples (0.1))))
                    start = (double) note;
                const double until = std::min (end, start + step);
                if (listener.loudest ((int64_t) start, (int64_t) until - Memory::margin) < std::max (quietLevel, 0.03f * loudest))
                    continue;
                pattern.slices[(size_t) count++] = { start, start + step };
            }
        }
        // Something above the hum, or it waits
        pattern.loudest = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const auto& slice = pattern.slices[(size_t) i];
            const auto until = std::min (slice.end >= 0.0 ? (int64_t) slice.end : recorded, recorded - Memory::margin);
            pattern.loudest = std::max (pattern.loudest, listener.loudest ((int64_t) slice.start, until));
        }
        if (count == 0 || pattern.loudest < (holding ? quietLevel : (float) Listener::threshold))
            return false;

        pattern.active = true;
        pattern.sources = count;
        pattern.thin = ! holding && count < steps;
        pattern.at = pattern.pass = 0;
        pattern.life = life;
        pattern.taken = recorded;
        return true;
    }

    //==============================================================================
    void stepTrails (int64_t t) noexcept
    {
        const bool holding = held.holding();
        const double step = stepSamples();
        const auto note = listener.noteBefore (memory.time() - samples (0.03));
        const bool any = std::any_of (playingTrails.begin(), playingTrails.end(), [] (const Trail& c) { return c.active; });
        if (holding ? ! any : note > lastNoteTrailed && note >= oldest)
            beginTrail (note, t);

        for (auto& c : playingTrails)
        {
            if (! c.active)
                continue;
            const int pass = c.at / c.count;
            const double share = (double) pass / c.passes;
            const auto& slice = c.notes[(size_t) (c.at % c.count)];
            if (++c.at >= c.count * c.passes && ! holding)
                c.active = false;
            auto p = pieceOf (slice, t, octavesOf (pass), std::clamp (4.0 * step, 0.6 * rate, 2.0 * rate), controls.reverse);
            if (p.length <= 0)
                continue;
            // As loud together however many ring at once
            const double overlap = std::clamp (p.length / step, 1.0, 4.0);
            // From one side to the other along the trail
            const float along = c.count > 1 ? (float) ((c.at - 1) % c.count) / (float) (c.count - 1) - 0.5f : 0.0f;
            place (p, std::clamp (c.pan + 0.8f * along, -0.9f, 0.9f), (float) (trailsLevel * levelOf (p.speedLog) / std::sqrt (overlap)) * fadeOver (share));
            shapeEnvelope (p, std::min (samples (loopEdgeSeconds), p.length / 4));
            // Rings away rather than stops
            p.release = std::max (p.release, std::min (p.length - p.attack, (int) (0.4 * p.length)));
            begin (p);
        }
    }

    void beginTrail (int64_t note, int64_t t) noexcept
    {
        Trail c;
        const auto [count, passes] = countsFor (controls);
        const double most = reachBack - 2.0 - count * passes * stepSamples() / rate;
        c.count = recentNotes (c.notes, count, memory.time() - samples (std::clamp (most, leastNotesBack, mostNotesBack)));
        lastNoteTrailed = std::max (lastNoteTrailed, note);
        // The note itself was too faint
        if (c.count == 0 || (! held.holding() && c.notes[(size_t) c.count - 1].start < (double) note - samples (0.1)))
            return;
        c.active = true;
        c.passes = passes;
        c.born = t;
        constexpr std::array<float, 3> places { 0.0f, -0.4f, 0.4f };
        c.pan = places[(size_t) (panTurn++ % 3)];
        // In the place of one that's over, or the oldest
        auto& place = *std::min_element (playingTrails.begin(), playingTrails.end(), [] (const Trail& a, const Trail& b)
        {
            return a.active != b.active ? ! a.active : a.born < b.born;
        });
        place = c;
    }

    //==============================================================================
    int droneLayers() const noexcept
    {
        int count = 0;
        for (int bit = 0; bit < 4; ++bit)
            count += (controls.speeds >> bit) & 1;
        return std::max (2, count);
    }

    void beginDrone (int index, int64_t t) noexcept
    {
        auto& layer = layers[(size_t) index];
        const bool holding = held.holding();
        const int count = droneLayers();
        const bool pair = std::abs (octavesOf (0) - octavesOf (1)) < 0.5;
        const double octaves = octavesOf (index) + (pair ? (index == 0 ? -1.0 : 1.0) * detuneCents / 1200.0 : 0.0);
        const double speed = std::exp2 (octaves), move = std::clamp (controls.density, 0.0, 1.0);
        const double seconds = (double) t / rate;
        const auto sway = [&] (double hz, double phase) { return std::sin (2.0 * pi * hz * seconds + phase + 1.7 * index); };

        const double least = 0.06 * rate;
        double length = std::clamp (controls.timeSeconds, 0.06, 2.0) * rate * (1.0 + 0.5 * move * sway (0.07 + 0.023 * index, 0.0));
        layer.next = t + samples (0.02);        // if there's nothing yet, soon again

        double fadeDb = 0.0;
        const auto recorded = memory.time() - Memory::margin;
        double from, end;
        if (holding)
        {
            from = (double) held.start() + std::min (0.06 * rate, 0.25 * (double) (held.end() - held.start()));
            end = (double) held.end();
            length = std::min (length, (end - from) / speed);
        }
        else
        {
            const auto played = listener.lastPlayed();
            if (played < 0)
            {
                layer.sounding = false;
                return;
            }
            const auto since = letGoAt >= 0 && played <= letGoAt ? letGoAt : played;
            fadeDb = 60.0 * std::max (0.0, (double) (memory.time() - since) / rate - 0.05) / washSeconds (controls.repeats);

            // Past the pick of the latest note there's enough of, or without one lately, what was last played
            const double needed = speed > 1.0 ? least * (speed - 1.0) : 0.0;
            const auto wanted = (int64_t) (0.06 * rate + (controls.reverse ? least * speed : needed));
            const auto note = listener.noteBefore (recorded - wanted);
            if (note >= oldest && played - note < samples (3.0))
            {
                from = (double) note + 0.06 * rate;
                const auto next = listener.noteAfter (note);
                end = next >= 0 ? (double) next : (double) recorded;
                const double there = (double) recorded - from;
                if (controls.reverse)
                    length = std::min (length, there / speed);
                else if (speed > 1.0)
                    length = std::min (length, there / (speed - 1.0));
            }
            else
            {
                end = (double) std::min (played, recorded);
                // Shorter, if the recording would come round to it
                length = std::min (length, ((double) (memory.capacity() - 4 * Memory::margin) - ((double) memory.time() - end)) / (1.0 + speed));
                from = end - length * speed;
            }
        }
        if (fadeDb > 60.0 || length < 0.5 * least || from < (double) oldest)
        {
            layer.sounding = false;
            return;
        }
        const double room = std::clamp (end - from - length * speed, 0.0, 0.4 * rate);
        from += move * room * (0.5 + 0.5 * sway (0.11 + 0.017 * index, 2.0));
        if (listener.loudest ((int64_t) from, (int64_t) std::min (end, from + length * speed)) < quietLevel)
        {
            layer.sounding = false;
            return;
        }

        Piece p;
        p.at = t;
        p.length = (int) length;
        p.speedLog = octaves;
        p.reverse = controls.reverse;
        p.position = p.reverse ? from + length * speed : from;
        if (layer.sounding && layer.ends > t)
            p.position = linedUp (p.position, layer.position + (double) (t - layer.at) * layer.step, p.reverse ? -speed : speed);

        const float spread = count > 1 ? 1.4f * (float) index / (float) (count - 1) - 0.7f : 0.0f;
        place (p, spread, (float) (droneLevel * levelOf (octaves) * std::pow (10.0, -fadeDb / 20.0) / std::sqrt ((double) count)));
        shapeEnvelope (p, p.length / 2);
        layer.at = t;
        layer.next = t + std::max (1, p.length / 2);
        layer.ends = t + p.length;
        layer.position = p.position;
        layer.step = p.reverse ? -speed : speed;
        layer.sounding = begin (p);
    }

    /** Near a place to read from, up to a low note's cycle on, where the sound goes on most like it does from
        `other`: what crossfades then adds up. */
    double linedUp (double position, double other, double speed) const noexcept
    {
        constexpr int points = 96;
        const auto recorded = (double) (held.holding() ? held.end() : memory.time() - Memory::margin);
        const double spacing = std::max (1.0, std::round (0.0002 * rate)) * (speed < 0.0 ? -1.0 : 1.0);
        const double span = spacing * points, reachOn = 0.0125 * rate, finest = std::max (1.0, std::round (rate / 12000.0));
        const auto readable = [&] (double at)
        {
            return std::min (at, at + span) > (double) (std::max (oldest, memory.time() - memory.capacity()) + 2 * Memory::margin) && std::max (at, at + span) < recorded;
        };
        const auto at = [&] (double time)
        {
            float l, r;
            memory.read (0, std::floor (time), l, r);
            return l + r;
        };
        if (! readable (other) || ! readable (position) || ! readable (position + reachOn))
            return position;
        std::array<float, points> goal {};
        for (int i = 0; i < points; ++i)
            goal[(size_t) i] = at (other + i * spacing);
        double best = position;
        float most = 0.0f;
        for (double shift = 0.0; shift <= reachOn; shift += finest)
        {
            float same = 0.0f, power = 1.0e-9f;
            for (int i = 0; i < points; ++i)
            {
                const float x = at (position + shift + i * spacing);
                same += x * goal[(size_t) i];
                power += x * x;
            }
            const float score = same / std::sqrt (power);
            if (score > most)
            {
                most = score;
                best = position + shift;
            }
        }
        return best;
    }

    //==============================================================================
    void stepStutter (int64_t t) noexcept
    {
        const bool holding = held.holding();
        const double step = stepSamples(), amount = std::clamp (controls.density, 0.0, 1.0);
        const bool burst = chance() < burstChance (controls.repeats);
        const double cut = chance();
        if (! burst)
            return;

        // Into more with Density, but none shorter than 35 ms
        constexpr std::array<int, 6> cuts { 2, 2, 3, 4, 6, 8 };
        int slices = cuts[(size_t) std::min (5, (int) (cut * (2.0 + 4.0 * amount)))];
        slices = std::clamp ((int) (step / (0.035 * rate)), 1, slices);
        const double length = step / slices;

        // From the start of what's held, before it has died away
        const double reach = (1.0 + std::round (3.0 * amount)) * step;
        const double end = holding ? std::min ((double) held.end(), (double) held.start() + reach) : (double) (memory.time() - Memory::margin);
        const double first = std::max (holding ? (double) held.start() : (double) (oldest + 3 * Memory::margin), end - reach);
        if (end - first < 0.5 * length)
            return;
        const float loudest = listener.loudest ((int64_t) first, (int64_t) end - 1);
        if (loudest < (holding ? quietLevel : (float) Listener::threshold))
            return;

        // First, the latest note there is a slice of, so it's known for what was played
        const auto note = listener.noteBefore ((int64_t) (end - length));
        double start = (double) note >= first ? (double) note : std::max (first, end - step), octaves = octavesOf (0);
        bool reverse = controls.reverse, rest = false, sounds = false;
        float pan = 0.0f;
        for (int i = 0; i < slices; ++i)
        {
            const bool other = chance() < amount;
            const double place1 = chance(), speed = chance(), turned = chance(), left = chance(), side = chance();
            if (i > 0 && other)
            {
                start = first + std::floor (place1 * std::max (1.0, (end - first) / length)) * length;
                octaves = octavesOf ((int) (speed * 4096.0));
                reverse = controls.reverse != (turned < 0.35);
                rest = left < 0.2;
                pan = (float) (1.4 * side - 0.7);
            }
            if (rest)
                continue;
            Piece p;
            p.at = t + (int64_t) std::lround (i * length);
            p.speedLog = octaves;
            p.reverse = reverse;
            const int edge = std::min (samples (minEdgeSeconds), (int) (length / 4.0));
            const double pace = std::exp2 (octaves);
            p.length = (int) std::min (length + edge, (end - first) / pace);
            const double span = p.length * pace, from = std::max (first, std::min (start, end - span));
            if (p.length < 2 * edge || listener.loudest ((int64_t) from, (int64_t) (from + span) - 1) < std::max (quietLevel, 0.03f * loudest))
                continue;
            p.position = reverse ? from + span : from;
            place (p, pan, (float) (stutterLevel * levelOf (octaves)));
            shapeEnvelope (p, edge);
            sounds = true;
            for (auto& w : waiting)
                if (w.at < 0)
                {
                    w = p;
                    break;
                }
        }
        if (sounds)
            muteUntil = t + (int64_t) std::lround (step);
    }

    //==============================================================================
    /** Envelope: an even middle has this edge at both ends; towards 0 the attack takes over the length,
        towards 1 the release does. */
    void shapeEnvelope (Piece& p, int edge) const noexcept
    {
        const int least = std::min ((int) std::lround (minEdgeSeconds * rate), p.length / 2);
        const double shape = std::clamp (controls.envelope, 0.0, 1.0), lean = std::abs (2.0 * shape - 1.0);
        const auto near = std::max (least, (int) std::lround (edge + (least - edge) * lean));
        const auto far = std::max (least, (int) std::lround (edge + (p.length - least - edge) * lean));
        p.attack = std::max (1, shape < 0.5 ? far : near);
        p.release = std::max (1, shape < 0.5 ? near : far);
        p.plucked = shape > 0.5 && lean > 0.5;

        // Made up, up to 3 dB, for what leaning takes from an even middle or a grain's own rise and fall
        const auto power = [&] (double attack, double release, double releasePower)
        {
            return (p.length - (1.0 - 0.375) * attack - (1.0 - releasePower) * release) / p.length;
        };
        const double makeup = std::sqrt (power (edge, edge, 0.375) / std::max (0.05, power (p.attack, p.release, p.plucked ? 0.273 : 0.375)));
        const auto gain = (float) std::clamp (makeup, 1.0, 1.41);
        p.left *= gain;
        p.right *= gain;
    }

    static void place (Piece& p, float pan, float gain) noexcept
    {
        // Equal power, unity in the middle
        const double angle = 0.25 * pi * (1.0 + pan);
        p.left = gain * (float) (std::sqrt (2.0) * std::cos (angle));
        p.right = gain * (float) (std::sqrt (2.0) * std::sin (angle));
    }

    /** Whether what a piece plays is still there when it ends. */
    bool isKept (const Piece& p) const noexcept
    {
        const double behind = (double) memory.time() - p.position
                                + (p.reverse ? p.length * (1.0 + p.fastest()) : std::max (0.0, p.length * (1.0 - p.slowest())));
        return behind <= (double) (memory.capacity() - 2 * Memory::margin);
    }

    /** Starts a piece, moved back if it would read what isn't recorded yet. False if by its end the
        recording would have come round to it, or there's no voice free. */
    bool begin (Piece p) noexcept
    {
        const double fastest = p.fastest();
        const auto recorded = (double) memory.time();
        double latest = recorded - Memory::margin - (p.reverse ? 0.0 : std::max (0.0, p.length * (fastest - 1.0)));
        if (held.holding())
        {
            // Nothing more is coming: it ends, sooner if need be, where what's held does
            const double left = p.reverse ? p.position - (double) held.start() : (double) held.end() - p.position;
            const int most = (int) (left / fastest);
            if (most < 64)
                return false;
            if (p.length > most)
            {
                p.length = most;
                p.release = std::min (p.release, most / 2);
                p.attack = std::min (p.attack, most - p.release);
            }
            latest = (double) held.end();
        }
        p.position = std::min (p.position, latest);
        // The first few samples there are can't be read, as the reading takes in some before
        if (! p.reverse && p.position < (double) (oldest + 2 * Memory::margin))
            p.position = std::min (latest, (double) (oldest + 2 * Memory::margin));

        // On a whole sample of the copy it reads, where the reading is exact
        if (p.glideStep <= 0.0 && std::abs (p.speedLog - std::round (p.speedLog)) < 1.0e-9)
        {
            const double grid = std::exp2 (std::max (0.0, p.speedLog));
            p.position = std::floor (p.position / grid) * grid;
        }

        const double lowest = p.position - (p.reverse ? p.length * fastest : 0.0);
        if (! isKept (p) || lowest < (double) oldest + Memory::margin)
            return false;

        for (auto& v : voices)
            if (! v.active())
            {
                v.start (p);
                ++started;
                if (observer != nullptr)
                    observer (observerContext, p);
                return true;
            }
        ++dropped;
        return false;
    }

    //==============================================================================
    /** The nth of the speeds chosen, in turn, in octaves. */
    double octavesOf (int n) const noexcept
    {
        std::array<int, 4> chosen {};
        int count = 0;
        // Normal first, so a lone loop is the one expected
        for (const int octave : { 0, 1, -1, 2 })
            if ((controls.speeds & (1 << (octave + 1))) != 0)
                chosen[(size_t) count++] = octave;
        return count == 0 ? 0.0 : (double) chosen[(size_t) (n % count)];
    }

    /** Where Slide takes a speed: the next one chosen, or an octave down from the only one. */
    double otherSpeed (double octaves) const noexcept
    {
        for (int i = 0; i < 4; ++i)
            if (std::abs (octavesOf (i) - octaves) < 0.5 && std::abs (octavesOf (i + 1) - octaves) > 0.5)   // whole octaves
                return octavesOf (i + 1);
        return octaves - 1.0;
    }

    double chance() noexcept
    {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        return random / 4294967296.0;
    }

    //==============================================================================
    void render (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        std::array<float, Listener::tick> wetL {}, wetR {};

        // Recorded first, so a voice can play what's a moment old
        for (int i = 0; i < numSamples; ++i)
        {
            float l = left[i], r = monoInput ? left[i] : right[i];
            // A NaN or infinity let in would stay in the memory and the reverb,
            // or go through dry
            if (! std::isfinite (l) || ! std::isfinite (r))
                l = r = left[i] = right[i] = 0.0f;
            record (l, r);
        }

        for (auto& v : voices)
            if (v.active())
                v.render (memory, rise, wetL.data(), wetR.data(), numSamples);

        applyVibrato (wetL.data(), wetR.data(), numSamples);
        applyCrush (wetL.data(), wetR.data(), numSamples);
        applyFilter (wetL.data(), wetR.data(), numSamples);
        applyReverb (wetL.data(), wetR.data(), numSamples);

        const float dry = dryTarget(), wet = wetTarget();
        // In Stutter's bursts, unless there'd be nothing else to hear, or it's what's played over a hold
        const bool mutes = controls.mode == stutter && controls.muteDry && controls.mix > 0.0 && ! held.holding();
        for (int i = 0; i < numSamples; ++i)
        {
            glideTo (dryGain, dry);
            glideTo (wetGain, wet);
            mute = mutes && sounded + i < muteUntil ? std::min (1.0f, mute + muteStep) : std::max (0.0f, mute - muteStep);
            const float l = left[i], r = monoInput ? left[i] : right[i];
            left[i] = l * dryGain * (1.0f - mute) + wetL[(size_t) i] * wetGain;
            right[i] = r * dryGain * (1.0f - mute) + wetR[(size_t) i] * wetGain;
        }
    }

    /** Not while something's held, with a fade out and in at the join. */
    void record (float l, float r) noexcept
    {
        const bool stopping = held.holding() && memory.time() >= recordUntil;
        recordGain = stopping ? std::max (0.0f, recordGain - recordStep) : std::min (1.0f, recordGain + recordStep);
        if (stopping && recordGain <= 0.0f)
        {
            listener.follow (l, r);
            return;
        }
        listener.push (memory.time(), l, r);
        memory.write (l * recordGain, r * recordGain);
    }

    void glideTo (float& value, float target) const noexcept
    {
        value += gainGlide * (target - value);
        if (std::abs (target - value) < 1.0e-5f)
            value = target;
    }

    float dryTarget() const noexcept
    {
        const double m = std::clamp (controls.mix, 0.0, 1.0);
        return m >= 1.0 ? 0.0f : (float) std::cos (0.5 * pi * m);
    }

    float wetTarget() const noexcept
    {
        return (float) (std::sin (0.5 * pi * std::clamp (controls.mix, 0.0, 1.0)) * std::pow (10.0, controls.levelDb / 20.0));
    }

    /** The delay's swing, in samples, for Depth's detuning at this rate. */
    float vibratoTarget() const noexcept
    {
        const double depth = std::clamp (controls.modDepth, 0.0, 1.0), hz = std::clamp (controls.modRateHz, 0.05, 12.0);
        const double deviation = std::exp2 (maxVibratoCents * depth * depth / 1200.0) - 1.0;
        return (float) (std::min (maxVibratoSeconds, deviation / (2.0 * pi * hz)) * rate);
    }

    void applyVibrato (float* left, float* right, int numSamples) noexcept
    {
        const float target = vibratoTarget();
        const double step = 2.0 * pi * std::clamp (controls.modRateHz, 0.05, 12.0) / rate;
        const auto mask = (int64_t) vibrato[0].size() - 1;
        for (int i = 0; i < numSamples; ++i, ++vibratoAt)
        {
            vibrato[0][(size_t) (vibratoAt & mask)] = left[i];
            vibrato[1][(size_t) (vibratoAt & mask)] = right[i];
            vibratoDepth += 0.1f * gainGlide * (target - vibratoDepth);
            if (std::abs (target - vibratoDepth) < 1.0e-3f)
                vibratoDepth = target;
            if (vibratoDepth <= 0.0f)
                continue;

            vibratoPhase += step;
            if (vibratoPhase > 2.0 * pi)
                vibratoPhase -= 2.0 * pi;
            // The right a quarter cycle on. Two samples back at the least, for the cubic
            const float in = std::min (1.0f, vibratoDepth * 0.5f);      // eases in from no delay at all
            const auto read = [&] (const std::vector<float>& line, double sine)
            {
                const double p = (double) vibratoAt - (2.0 * in + vibratoDepth * (1.0 + sine));
                const double whole = std::floor (p);
                const auto k = (int64_t) whole;
                const auto f = (float) (p - whole);
                const float y0 = line[(size_t) ((k - 1) & mask)], y1 = line[(size_t) (k & mask)];
                const float y2 = line[(size_t) ((k + 1) & mask)];
                const float y3 = k + 2 <= vibratoAt ? line[(size_t) ((k + 2) & mask)] : y2;
                const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                return ((c3 * f + c2) * f + c1) * f + y1;
            };
            left[i] = read (vibrato[0], std::sin (vibratoPhase));
            right[i] = read (vibrato[1], std::cos (vibratoPhase));
        }
    }

    /** Held between samples of a lower rate, and to fewer levels: closer together for quiet sounds, so what
        dies away gets rough rather than cutting out. */
    void applyCrush (float* left, float* right, int numSamples) noexcept
    {
        const double amount = std::clamp (controls.crush, 0.0, 1.0);
        const float target = amount > 0.0 ? 1.0f : 0.0f;
        if (target == 0.0f && crushIn == 0.0f)
        {
            crushPhase = 1.0;
            return;
        }
        if (amount > 0.0)
        {
            crushStep = std::min (1.0, mostCrushHz * std::pow (leastCrushHz / mostCrushHz, amount) / rate);
            crushLevels = (float) std::exp2 (10.0 - 6.5 * amount);      // either side of zero
        }
        const auto coarse = [this] (float x)
        {
            constexpr float curve = 100.0f, most = 4.61512052f;         // ln (1 + curve)
            const float bent = std::log1p (curve * std::min (4.0f, std::abs (x))) / most;
            const float y = std::expm1 (std::round (bent * crushLevels) / crushLevels * most) / curve;
            return x < 0.0f ? -y : y;
        };
        for (int i = 0; i < numSamples; ++i)
        {
            glideTo (crushIn, target);
            crushPhase += crushStep;
            if (crushPhase >= 1.0)
            {
                crushPhase -= std::floor (crushPhase);
                crushed = { coarse (left[i]), coarse (right[i]) };
            }
            left[i] += crushIn * (crushed[0] - left[i]);
            right[i] += crushIn * (crushed[1] - right[i]);
        }
    }

    float filterTarget() const noexcept
    {
        return (float) std::tan (pi * std::min (std::clamp (controls.filterHz, minFilterHz, maxFilterHz), 0.45 * rate) / rate);
    }

    void updateFilter() noexcept
    {
        filterG += 0.2f * (filterTarget() - filterG);
        filterK = (float) (std::sqrt (2.0) * std::pow (0.07, std::clamp (controls.resonance, 0.0, 1.0)));     // 1/Q: 0.7 to 10
        const float a1 = 1.0f / (1.0f + filterG * (filterG + filterK));
        filterA = { a1, filterG * a1, filterG * filterG * a1 };
    }

    void applyFilter (float* left, float* right, int numSamples) noexcept
    {
        const float target = controls.filterHz >= maxFilterHz ? 0.0f : 1.0f;
        if (target == 0.0f && filterIn == 0.0f)
        {
            filters = {};
            return;
        }
        for (int i = 0; i < numSamples; ++i)
        {
            glideTo (filterIn, target);
            for (size_t s = 0; s < 2; ++s)
            {
                float& x = s == 0 ? left[i] : right[i];
                auto& z = filters[s];
                const float v3 = x - z[1];
                const float v1 = filterA[0] * z[0] + filterA[1] * v3;
                const float v2 = z[1] + filterA[1] * z[0] + filterA[2] * v3;
                z = { 2.0f * v1 - z[0], 2.0f * v2 - z[1] };
                x += filterIn * (v2 - x);
            }
        }
    }

    ReverbDsp::Controls reverbControls() const noexcept
    {
        ReverbDsp::Controls r;
        r.mix = std::clamp (controls.reverb, 0.0, 1.0);
        r.preDelayMs = 0.0;
        if (controls.reverbKind == room)       { r.size = 0.3; r.decaySeconds = 0.9; r.highDecay = 0.6; }
        else if (controls.reverbKind == hall)  { r.size = 0.7; r.decaySeconds = 3.5; r.highDecay = 0.45; }
        else                                  { r.size = 0.8; r.decaySeconds = 7.0; r.character = ReverbDsp::cloud; }
        return r;
    }

    void applyReverb (float* left, float* right, int numSamples) noexcept
    {
        // Left out once its Mix has glided to 0
        const int glide = (int) (0.3 * rate);
        const bool wasIn = reverbTicks > 0;
        reverbTicks = controls.reverb > 0.0 ? glide : std::max (0, reverbTicks - numSamples);
        if (reverbTicks <= 0)
        {
            // Or its tail would go on from here when it's turned up again
            if (wasIn)
                reverb.reset();
            return;
        }
        reverb.setControls (reverbControls());
        reverb.process (left, right, false, numSamples);
    }

    static constexpr double loopsLevel = 1.41, textureLevel = 1.68;     // on a guitar, about as loud as it
    static constexpr double slicerLevel = 1.65, trailsLevel = 0.8, droneLevel = 1.03, stutterLevel = 0.97;
    static constexpr double loopFadeDb = 10.0;              // over a loop's life
    static constexpr float quietLevel = 0.001f;             // quietDb

    Controls controls;
    double rate = 48000.0;
    Memory memory;
    Listener listener;
    HeldStretch held;
    int64_t recordUntil = 0, keptTo = -1, letGoAt = -1;     // in the recording's time
    float recordGain = 1.0f, recordStep = 0.01f;
    int64_t sounded = 0;                                    // samples put out: the recording's time stops, this doesn't
    Clock clock;
    RiseTable rise;
    std::array<Voice, maxVoices> voices;
    std::array<Loop, maxLoops + 4> running;     // some to spare, for those leaving
    Pattern pattern;
    Order order;
    std::array<Trail, maxTrails> playingTrails;
    std::array<Layer, 4> layers;
    std::array<Piece, 8> waiting;               // Stutter's, until they're due
    int modeBefore = loops;
    int64_t muteUntil = 0;                      // in samples put out
    float mute = 0.0f, muteStep = 0.01f;
    ReverbDsp::Reverb reverb;
    int reverbTicks = 0;

    bool songPlaying = false;
    double songSeconds = 0.0;
    uint32_t random = 0x9e3779b9u;
    int64_t nextGrain = 0, oldest = 0, lastNoteLooped = -1, lastNoteTrailed = -1, started = 0, dropped = 0;
    int speedTurn = 0, panTurn = 0;

    std::array<std::vector<float>, 2> vibrato;
    int64_t vibratoAt = 0;
    double vibratoPhase = 0.0;
    float vibratoDepth = 0.0f;
    double crushPhase = 1.0, crushStep = 1.0;
    float crushIn = 0.0f, crushLevels = 1024.0f;
    std::array<float, 2> crushed {};
    std::array<std::array<float, 2>, 2> filters {};
    std::array<float, 3> filterA {};
    float filterG = 1.0f, filterK = 1.414f, filterIn = 0.0f;
    float dryGain = 1.0f, wetGain = 0.0f, gainGlide = 0.001f;
};

//==============================================================================
/** What a mode does with two picked notes, for the window's picture: every piece, when it sounds and at
    what pitch. Off the audio thread. Allocates. */
struct Preview
{
    struct Bar { double from = 0.0, to = 0.0, octaves = 0.0; float level = 0.0f, pan = 0.0f; };
    static constexpr double seconds = 8.0;
    static constexpr std::array<double, 2> notes { 0.25, 1.75 };
    std::vector<Bar> bars;
};

inline Preview preview (Controls c)
{
    constexpr double rate = 8000.0;
    std::vector<float> left ((size_t) (Preview::seconds * rate)), right;
    for (double note : Preview::notes)
        for (size_t i = (size_t) (note * rate); i < left.size(); ++i)
        {
            const double t = (double) i / rate - note;
            left[i] += (float) (0.3 * std::exp (-t / 0.5) * std::sin (2.0 * pi * 220.0 * t));
        }
    right = left;

    // Not what's after the pieces, nor Hold, which would go on for good
    c.reverb = c.modDepth = c.crush = 0.0;
    c.filterHz = maxFilterHz;
    c.levelDb = 0.0;
    c.hold = false;

    Preview result;
    auto engine = std::make_unique<Granular>();
    engine->setControls (c);
    engine->prepare (rate);
    engine->observerContext = &result;
    engine->observer = [] (void* context, const Piece& p)
    {
        const float power = std::sqrt (0.5f * (p.left * p.left + p.right * p.right));
        static_cast<Preview*> (context)->bars.push_back ({ (double) p.at / rate, (double) (p.at + p.length) / rate, p.speedLog,
                                                           power, power > 0.0f ? (p.right - p.left) / (p.right + p.left) : 0.0f });
    };
    engine->process (left.data(), right.data(), false, (int) left.size());
    return result;
}

} // namespace GranularDsp
