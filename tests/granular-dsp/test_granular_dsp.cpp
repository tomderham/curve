// Tests for GranularDsp: the memory and its slower copies (level, timing, aliasing); note starts; clicks; pieces never ahead of
// the recording nor overtaken by it, over random settings; loops on the grid, on their own and with a song;
// loops playing back what was played; speeds; what Slicer, Trails, Drone and
// Stutter play, and when; Hold; the same output at any block size; Mix; dying out;
// bad input; no allocation; cost.

#define CURVE_GRANULAR_CHECK_READS 1
#include "../../Source/Plugins/GranularDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <random>
#include <string>

using namespace GranularDsp;

namespace
{
constexpr const char* names[] { "Loops", "Texture", "Slicer", "Trails", "Drone", "Stutter" };
int failures = 0;
bool counting = false;
int allocations = 0;

void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-74s %10.4f (expected %.4f to %.4f)\n", ok ? "ok  " : "FAIL", what, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkTrue (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

struct Stereo { std::vector<float> left, right; };

double db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-12)); }

double peakOf (const std::vector<float>& x, size_t from, size_t to)
{
    float p = 0.0f;
    for (size_t i = from; i < std::min (to, x.size()); ++i)
        p = std::max (p, std::abs (x[i]));
    return p;
}

double rmsOf (const std::vector<float>& x, size_t from, size_t to)
{
    double s = 0.0;
    for (size_t i = from; i < to; ++i)
        s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (to - from));
}

/** The amplitude of a sine in a signal. */
double toneIn (const std::vector<float>& x, size_t from, size_t to, double hz, double rate)
{
    double re = 0.0, im = 0.0, weight = 0.0;
    for (size_t i = from; i < to; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) (i - from) / (double) (to - from));
        re += w * x[i] * std::cos (2.0 * pi * hz * (double) i / rate);
        im += w * x[i] * std::sin (2.0 * pi * hz * (double) i / rate);
        weight += w;
    }
    return 2.0 * std::hypot (re, im) / weight;
}

/** Plucks half a second apart for a while, then silence. */
Stereo plucks (double rate, double playSeconds, double totalSeconds)
{
    Stereo s;
    const double notes[] { 196.0, 246.9, 293.7, 392.0 };
    s.left.assign ((size_t) (totalSeconds * rate), 0.0f);
    for (int k = 0; k * 0.5 < playSeconds; ++k)
    {
        const auto start = (size_t) (k * 0.5 * rate);
        for (size_t i = start; i < s.left.size(); ++i)
        {
            const double t = (double) (i - start) / rate, f = 2.0 * pi * notes[k % 4] * t;
            if (t > 3.0)
                break;
            s.left[i] += (float) (0.2 * std::exp (-t / 0.4) * (std::sin (f) + 0.5 * std::sin (2.0 * f) + 0.3 * std::sin (3.0 * f)));
        }
    }
    s.right = s.left;
    return s;
}

using Change = std::function<void (Granular&, Controls&, double)>;

/** A sine's level over a stretch, a tenth of a second at a time, whatever its phase in each: pieces have their own. */
double tonesIn (const std::vector<float>& x, size_t from, size_t to, double hz, double rate)
{
    double power = 0.0;
    int n = 0;
    for (const auto each = (size_t) (0.1 * rate); from + each <= to; from += each, ++n)
        power += std::pow (toneIn (x, from, from + each, hz, rate), 2.0);
    return std::sqrt (power / std::max (1, n));
}

Stereo run (Granular& g, const Controls& c, const Stereo& in, double rate, std::vector<int> sizes = { 512, 64, 333, 1, 128 }, Change change = nullptr)
{
    g.setControls (c);
    g.prepare (rate);
    Stereo s = in;
    Controls k = c;
    size_t at = 0;
    for (size_t block = 0; at < s.left.size(); ++block)
    {
        const auto n = std::min<size_t> (s.left.size() - at, (size_t) sizes[block % sizes.size()]);
        if (change)
            change (g, k, (double) at / rate);
        g.setControls (k);
        g.process (s.left.data() + at, s.right.data() + at, false, (int) n);
        at += n;
    }
    return s;
}

struct Log
{
    std::vector<Piece> pieces;
    static void add (void* context, const Piece& p) { static_cast<Log*> (context)->pieces.push_back (p); }
};

//==============================================================================
/** Every repeat that the controls say there are is heard, however long Time is: none is lost to the memory. */
void testReach()
{
    std::printf ("\nHow far back it reaches\n");
    const double rate = 48000.0;
    // Mode, Time, Density, Per Note
    const struct { int mode; double time, density; bool perNote; } cases[] {
        { slicer, 0.5, 0.43, false }, { slicer, 1.5, 1.0, false }, { slicer, 4.0, 1.0, false }, { slicer, 0.5, 0.43, true }, { slicer, 2.0, 1.0, true },
        { trails, 0.5, 1.0, false }, { trails, 4.0, 1.0, false }, { loops, 2.0, 0.0, false }, { loops, 4.0, 0.0, false } };
    for (const auto& s : cases)
        for (const bool reverse : { false, true })
        {
            Controls c;
            c.mode = s.mode;
            c.timeSeconds = s.time;
            c.density = s.density;
            c.perNote = s.perNote;
            c.repeats = 1.0;
            c.reverse = reverse;
            c.speeds = normalSpeed;
            const auto n = countsFor (c);
            const double all = n.parts * n.repeats * s.time;
            // Played for as long as it takes to fill a pattern, then nothing more
            const double playing = s.mode == slicer ? n.parts * s.time + 0.5 : 4.0;
            Log log;
            auto g = std::make_unique<Granular>();
            g->observer = Log::add;
            g->observerContext = &log;
            run (*g, c, plucks (rate, playing, playing + 2.0 * s.time + 30.0), rate);
            const double last = log.pieces.empty() ? 0.0 : (double) (log.pieces.back().at + log.pieces.back().length) / rate;
            char what[120];
            std::snprintf (what, sizeof (what), "%s%s%s, Time %.1f s: %d of %d times: goes on for, s", names[s.mode], s.perNote ? " per note" : "", reverse ? " reversed" : "", s.time, n.parts, n.repeats);
            // Loops' parts sound at once, not one after another
            const double wanted = s.mode == loops ? n.repeats * s.time : all;
            checkRange (what, last, 0.8 * wanted, playing + 2.0 * wanted + 2.0 * s.time + 3.0);
        }

    Controls c;
    c.mode = slicer;
    c.timeSeconds = 0.5;
    c.density = 6.0 / 14.0;
    c.repeats = 0.4;
    checkTrue ("8 steps of 0.5 s asked for 7 times: 5", countsFor (c).parts == 8 && countsFor (c).repeats == 5);
    c.timeSeconds = 0.125;
    checkTrue ("of an eighth of a second: 7", countsFor (c).parts == 8 && countsFor (c).repeats == 7);
}

/** What was loud a whole memory ago isn't taken for what comes next. */
void testStaleLevels()
{
    std::printf ("\nLevels from the last time round\n");
    const double rate = 48000.0;
    const int64_t size = 1 << 20;
    Listener listener;
    listener.prepare (rate, size);
    int64_t t = 0;
    for (; t < size + 48000; ++t)
    {
        const float x = t < 3 * 48000 ? 0.5f : 0.0f;
        listener.push (t, x, x);
    }
    checkRange ("silent for 19 s: the loudest from now on", listener.loudest (t - 64, t + 9600), 0.0, 1.0e-6);
    checkTrue ("and nothing's been played", ! listener.wasPlayed (t - 64));
}

/** A song position or tempo that's no number doesn't hang it; it goes on by itself. */
void testBadSong()
{
    std::printf ("\nA song that makes no sense\n");
    const double rate = 48000.0, inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    const std::pair<double, double> songs[] { { nan, 120.0 }, { inf, 120.0 }, { -inf, 120.0 }, { 1.0e300, 120.0 }, { 1.0, inf }, { 1.0, nan }, { nan, nan } };
    for (const auto& [quarters, bpm] : songs)
    {
        Log log;
        auto g = std::make_unique<Granular>();
        g->observer = Log::add;
        g->observerContext = &log;
        const double q = quarters, b = bpm;
        const auto out = run (*g, {}, plucks (rate, 2.0, 3.0), rate, { 256 }, [q, b] (Granular& engine, Controls&, double) { engine.setSong (true, q, b); });
        char what[80];
        std::snprintf (what, sizeof (what), "at %g quarters and %g bpm: it plays", q, b);
        checkTrue (what, ! log.pieces.empty() && std::isfinite (peakOf (out.left, 0, out.left.size())));
    }
}

/** Reverb turned off with its tail ringing, and up again long after: silence. And bad input stays out of the dry sound. */
void testReverbAndDry()
{
    std::printf ("\nReverb's tail, and bad input\n");
    const double rate = 48000.0;
    Controls c;
    c.reverb = 0.4;
    c.reverbKind = cloud;
    auto g = std::make_unique<Granular>();
    const auto out = run (*g, c, plucks (rate, 4.0, 50.0), rate, { 480 }, [] (Granular&, Controls& k, double t) { k.reverb = t < 4.0 || t > 40.0 ? 0.4 : 0.0; });
    checkRange ("turned up again after 36 s: peak", peakOf (out.left, (size_t) (40.0 * rate), out.left.size()), 0.0, 1.0e-5);

    auto in = plucks (rate, 1.0, 1.0);
    for (size_t i = 100; i < in.left.size(); i += 977)
        in.left[i] = i % 2 == 0 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
    for (const double mix : { 0.0, 0.5, 1.0 })
    {
        c.mix = mix;
        const auto wet = run (*g, c, in, rate);
        checkTrue ("bad input: what comes out is finite", std::all_of (wet.left.begin(), wet.left.end(), [] (float x) { return std::isfinite (x); }));
    }
}

//==============================================================================
void testMemory()
{
    std::printf ("\nMemory\n");
    const double rate = 48000.0;
    auto m = std::make_unique<Memory>();
    m->prepare (rate);
    checkRange ("seconds kept", (double) m->capacity() / rate, 20.0, 41.0);

    // Goes round once and more, so every wrap is passed
    const auto fill = [&] (double hz)
    {
        m->reset();
        for (int64_t i = 0; i < m->capacity() + 50000; ++i)
        {
            const auto x = (float) std::sin (2.0 * pi * hz * (double) i / rate);
            m->write (x, -x);
        }
    };

    fill (1000.0);
    double worst[3] {};
    for (int l = 0; l < 3; ++l)
        for (int64_t t = m->time() - Memory::margin; t > m->time() - 100000; t -= 4)
        {
            float a, b;
            m->read (l, (double) t, a, b);
            worst[l] = std::max (worst[l], std::abs (a - std::sin (2.0 * pi * 1000.0 * (double) t / rate)));
            worst[l] = std::max (worst[l], (double) std::abs (a + b));
        }
    checkRange ("1 kHz, as recorded: worst error", worst[0], 0.0, 1.0e-6);
    checkRange ("1 kHz, half-rate copy: worst error, up to the margin", worst[1], 0.0, 1.0e-3);
    checkRange ("1 kHz, quarter-rate copy", worst[2], 0.0, 2.0e-3);

    // What would fold down is gone from the copies
    const auto left = [&] (int l)
    {
        double sum = 0.0;
        int n = 0;
        for (int64_t t = m->time() - 80000; t < m->time() - 200; t += 4, ++n)
        {
            float a, b;
            m->read (l, (double) t, a, b);
            sum += (double) a * a;
        }
        return db (std::sqrt (2.0 * sum / n));
    };
    fill (17000.0);
    checkRange ("17 kHz left in the half-rate copy, dB", left (1), -200.0, -55.0);
    fill (8800.0);
    checkRange ("8.8 kHz left in the quarter-rate copy, dB", left (2), -200.0, -50.0);
}

//==============================================================================
void testNotes()
{
    std::printf ("\nNotes\n");
    for (double rate : { 44100.0, 96000.0 })
    {
        // Plucks 0.15 s apart, each a tenth as loud as what's still ringing, with a pick's click: the
        // level alone shows only the first
        std::vector<float> x ((size_t) (3.0 * rate));
        std::mt19937 dice (3);
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / rate, since = std::fmod (t, 0.15);
            x[i] = (float) (0.2 * std::sin (2.0 * pi * 147.0 * t) + 0.02 * std::exp (-since / 0.05) * std::sin (2.0 * pi * 440.0 * since));
            if (since < 0.003)
                x[i] += (float) (0.03 * std::uniform_real_distribution<double> (-1.0, 1.0) (dice));
        }
        Listener listener;
        listener.prepare (rate, 1 << 20);
        int found = 0;
        double worst = 0.0;
        int64_t last = -1;
        for (size_t i = 0; i < x.size(); ++i)
        {
            listener.push ((int64_t) i, x[i], x[i]);
            if (const auto n = listener.noteBefore ((int64_t) i); n != last)
            {
                last = n;
                ++found;
                const double t = (double) n / rate + 0.005;
                worst = std::max (worst, std::abs (t - std::round (t / 0.15) * 0.15));
            }
        }
        checkRange ("notes found over one ringing, of 20", found, 20.0, 20.0);
        checkRange ("furthest from where one starts, ms", 1000.0 * worst, 0.0, 6.0);
    }
}

//==============================================================================
void testClicks()
{
    std::printf ("\nClicks\n");
    const double rate = 48000.0;
    Stereo in;
    in.left.resize ((size_t) (12.0 * rate));
    for (size_t i = 0; i < in.left.size(); ++i)
        in.left[i] = (float) (0.2 * std::sin (2.0 * pi * 200.0 * (double) i / rate) * std::min (1.0, (double) i / rate / 0.05));
    in.right = in.left;

    for (int trial = 0; trial < 4 * numModes; ++trial)
    {
        Controls c;
        c.mode = trial / 4;
        c.repeats = 0.6;
        c.muteDry = false;
        c.timeSeconds = trial & 1 ? 0.12 : 0.5;
        c.density = 0.7;
        c.speeds = 15;
        c.slide = trial & 2 ? 0.6 : 0.0;
        c.envelope = trial & 2 ? 0.7 : 0.5;
        c.mix = 1.0;
        auto g = std::make_unique<Granular>();
        const auto out = run (*g, c, in, rate, { 256 }, [&] (Granular&, Controls& k, double t)
        {
            k.hold = t > 3.0 && t < 7.0;
            k.reverse = t > 5.0;
            k.mode = t > 9.0 ? (c.mode + 1) % numModes : c.mode;
        });
        // Nothing here reaches 6 kHz but a click: a high-pass, four one-poles steep
        std::array<double, 4> z {};
        const double a = 1.0 - std::exp (-2.0 * pi * 6000.0 / rate);
        double worst = 0.0;
        for (float v : out.left)
        {
            double y = v;
            for (auto& low : z)
            {
                low += a * (y - low);
                y -= low;
            }
            worst = std::max (worst, std::abs (y));
        }
        checkRange ((std::string (names[c.mode]) + ", a tone, Hold, Reverse and Mode switched: loudest click, dBFS").c_str(), db (worst), -300.0, -60.0);
    }
}

//==============================================================================
void testBounds()
{
    std::printf ("\nPieces within the recording\n");
    std::mt19937 dice (7);
    const auto any = [&] (double a, double b) { return std::uniform_real_distribution<double> (a, b) (dice); };
    const double rate = 48000.0;
    const auto in = plucks (rate, 25.0, 30.0);
    int64_t bad = 0, pieces = 0, dropped = 0;
    bool finite = true;

    for (int trial = 0; trial < 120; ++trial)
    {
        Controls c;
        const auto shake = [&]
        {
            c.mode = any (0.0, 1.0) < 0.8 ? trial % numModes : (int) any (0.0, 5.99);
            c.perNote = any (0.0, 1.0) > 0.5;
            c.muteDry = any (0.0, 1.0) > 0.5;
            c.timeSeconds = std::exp (any (std::log (0.03), std::log (4.0)));
            c.density = any (0.0, 1.0);
            c.repeats = any (0.0, 1.0);
            c.envelope = any (0.0, 1.0);
            c.speeds = (int) any (0.0, 16.0);
            c.slide = any (-1.0, 1.0);
            c.reverse = any (0.0, 1.0) > 0.5;
            c.hold = any (0.0, 1.0) > 0.7;
            c.order = (int) any (1.0, 99.9);
            c.crush = any (-0.5, 1.0);
            c.modDepth = any (0.0, 1.0);
            c.filterHz = any (100.0, 25000.0);
            c.resonance = any (0.0, 1.0);
        };
        shake();

        auto g = std::make_unique<Granular>();
        const auto out = run (*g, c, in, rate, { 512, 77, 4096 }, [&] (Granular&, Controls& k, double)
        {
            if (any (0.0, 1.0) < 0.02)
            {
                shake();
                k = c;
            }
        });
        for (auto x : out.left)
            finite = finite && std::isfinite (x);

        bad += g->badReads();
        pieces += g->piecesStarted();
        dropped += g->piecesDropped();
    }
    std::printf ("     %lld pieces, %lld without a voice\n", (long long) pieces, (long long) dropped);
    checkRange ("reads of what's not recorded yet, or written over", (double) bad, 0.0, 0.0);
    checkRange ("share of pieces without a voice", (double) dropped / (double) pieces, 0.0, 0.01);
    checkTrue ("finite throughout", finite);
}

//==============================================================================
void testLoops()
{
    std::printf ("\nLoops\n");
    const double rate = 48000.0;
    Controls c;
    c.timeSeconds = 0.5;
    c.density = 0.0;
    c.repeats = 0.2;        // four
    c.speeds = normalSpeed;
    c.mix = 1.0;

    // One pluck, then its loop, sample for sample where neither fades
    auto in = plucks (rate, 0.4, 4.0);
    auto g = std::make_unique<Granular>();
    Log log;
    g->observer = Log::add;
    g->observerContext = &log;
    auto out = run (*g, c, in, rate);
    checkTrue ("four repeats give four pieces", log.pieces.size() >= 4 && loopRepeats (c.repeats) == 4);
    if (log.pieces.size() >= 4)
    {
        bool onGrid = true;
        for (int k = 0; k < 4; ++k)
            onGrid = onGrid && log.pieces[(size_t) k].at == log.pieces[0].at + k * 24000;
        checkTrue ("each a Time after the last, to the sample", onGrid);
        const auto& p = log.pieces[1];
        double error = 0.0;
        for (int i = p.attack + 10; i < p.length - p.release - 10; ++i)
            error = std::max (error, (double) std::abs (out.left[(size_t) (p.at + i)] - p.left * in.left[(size_t) ((int64_t) p.position + i)]));
        checkRange ("the second time through against what was played: worst error", error, 0.0, 1.0e-6);
    }
    c.reverse = true;
    log.pieces.clear();
    out = run (*g, c, in, rate);
    if (log.pieces.size() > 1)
    {
        const auto& p = log.pieces[1];
        double error = 0.0;
        for (int i = p.attack + 10; i < p.length - p.release - 10; ++i)
            error = std::max (error, (double) std::abs (out.left[(size_t) (p.at + i)] - p.left * in.left[(size_t) ((int64_t) p.position - i)]));
        checkRange ("and in reverse", error, 0.0, 1.0e-6);
    }
    else
        checkTrue ("loops in reverse", false);
    c.reverse = false;

    // Four loops of seven repeats, all taken by a first note: a second is looped within two steps once
    // they're half way through
    {
        Controls k;
        k.timeSeconds = 0.5;
        k.density = 0.43;
        k.repeats = 0.4;
        k.speeds = normalSpeed;
        Stereo two = plucks (rate, 0.4, 8.0);
        for (size_t i = (size_t) (2.6 * rate); i < two.left.size(); ++i)
            two.left[i] += two.left[i - (size_t) (2.6 * rate)];
        two.right = two.left;
        log.pieces.clear();
        run (*g, k, two, rate);
        double heard = 100.0;
        for (const auto& p : log.pieces)
            if (p.position > 2.55 * rate && p.position < 2.65 * rate)
                heard = std::min (heard, (double) p.at / rate);
        checkRange ("a new note with all loops busy: looped after, s", heard - 2.6, 0.0, 1.0);
    }

    // In time with a song at 97 bpm that starts mid-block
    c.timeSeconds = 60.0 / 97.0 / 2.0;
    c.density = 0.6;
    c.speeds = normalSpeed | halfSpeed | doubleSpeed;
    log.pieces.clear();
    const double step = c.timeSeconds * rate, startAt = 1.2345;
    bool began = false;
    double origin = 0.0;
    run (*g, c, plucks (rate, 8.0, 10.0), rate, { 512, 64, 333 }, [&] (Granular& d, Controls&, double t)
    {
        if (t >= startAt && ! began)
        {
            began = true;
            origin = t;
            log.pieces.clear();
        }
        d.setSong (began, (t - origin) * 97.0 / 60.0, 97.0);
    });
    double worst = 0.0;
    int checked = 0;
    for (const auto& p : log.pieces)
        if ((double) p.at > (origin + 6.0) * rate)      // those begun before the song are gone
        {
            const double steps = ((double) p.at - origin * rate) / (step * 0.5);
            worst = std::max (worst, std::abs (steps - std::round (steps)) * step * 0.5);
            ++checked;
        }
    checkRange ("with a song: furthest off its steps (or half steps), samples", checked > 10 ? worst : 1.0e9, 0.0, 1.01);
    g->observer = nullptr;
    g->setSong (false);
}

//==============================================================================
void testSpeeds()
{
    std::printf ("\nSpeeds\n");
    const double rate = 48000.0;
    Stereo in;
    in.left.resize ((size_t) (6.0 * rate));
    for (size_t i = 0; i < in.left.size(); ++i)
        in.left[i] = (float) (0.2 * std::sin (2.0 * pi * 440.0 * (double) i / rate));
    in.right = in.left;

    const double hz[] { 220.0, 440.0, 880.0, 1760.0 };
    for (int mode = 0; mode < numModes; ++mode)
        for (int s = 0; s < 4; ++s)
        {
            Controls c;
            c.mode = mode;
            c.timeSeconds = 0.5;
            c.density = mode == loops ? 0.0 : 0.6;
            c.speeds = 1 << s;
            c.mix = 1.0;
            auto g = std::make_unique<Granular>();
            const auto out = run (*g, c, in, rate);
            // Narrow windows' worth, as each piece has its own phase and grains are a little detuned
            double best = 0.0, at = 0.0;
            for (double f : hz)
            {
                double power = 0.0;
                for (size_t from = (size_t) (3.0 * rate); from + 4800 < (size_t) (5.5 * rate); from += 4800)
                    power += std::pow (toneIn (out.left, from, from + 4800, f, rate), 2.0);
                if (power > best)
                {
                    best = power;
                    at = f;
                }
            }
            char what[80];
            std::snprintf (what, sizeof (what), "%s: 440 Hz comes out at, Hz", names[mode]);
            checkRange (what, at, hz[s] - 1.0, hz[s] + 1.0);
        }
}

//==============================================================================
/** Notes at their own pitch, so what a piece plays can be told: k-th at first + k * apart seconds. */
Stereo scale (double rate, int count, double first, double apart, double totalSeconds)
{
    Stereo s;
    s.left.assign ((size_t) (totalSeconds * rate), 0.0f);
    for (int k = 0; k < count; ++k)
        for (size_t i = 0; i < (size_t) (apart * rate); ++i)
        {
            const double t = (double) i / rate;
            const auto at = (size_t) ((first + k * apart) * rate) + i;
            if (at < s.left.size())
                s.left[at] = (float) (0.3 * std::min ({ 1.0, t / 0.002, (apart - t) / 0.01 }) * std::exp (-t * 7.0) * std::sin (2.0 * pi * 200.0 * (k + 1) * t));
        }
    s.right = s.left;
    return s;
}

/** Which of scale's notes a piece starts in. */
int noteOf (const Piece& p, double rate, double first, double apart)
{
    return (int) std::floor ((p.position / rate - first + 0.02) / apart);
}

void testModes()
{
    std::printf ("\nSequence, Trails, Drone, Stutter\n");
    const double rate = 48000.0;
    Log log;
    const auto pieces = [&] (const Controls& c, const Stereo& in, Change change = nullptr)
    {
        auto g = std::make_unique<Granular>();
        log.pieces.clear();
        g->observer = Log::add;
        g->observerContext = &log;
        return run (*g, c, in, rate, { 512, 64, 333 }, change);
    };

    // Slicer: on the steps, the same pattern each time through, of what was played
    for (const bool perNote : { false, true })
    {
        Controls c;
        c.mode = slicer;
        c.perNote = perNote;
        c.timeSeconds = 0.25;
        c.density = 6.0 / 14.0;        // 8 steps
        c.repeats = 0.2;                // 4 times
        c.speeds = normalSpeed;
        c.mix = 1.0;
        pieces (c, scale (rate, 8, 0.3, 0.25, 20.0));
        // The last pattern taken, after the last note
        std::vector<Piece> last;
        for (const auto& p : log.pieces)
            if ((double) p.at > 2.6 * rate)
                last.push_back (p);
        checkTrue ("Slicer: goes on after the playing, and ends", last.size() > 8 && (double) last.back().at < 16.0 * rate);
        bool onSteps = true, onNotes = true;
        std::vector<int> played ((size_t) 80, -1);
        for (const auto& p : last)
        {
            onSteps = onSteps && p.at % 12000 == 0;
            const double into = (p.position / rate - 0.3) / 0.25;
            onNotes = onNotes && (std::abs (into - std::round (into)) < 0.05 || into > 7.0);     // or in the last one's tail
            played[(size_t) (p.at / 12000)] = noteOf (p, rate, 0.3, 0.25);
        }
        checkTrue ("  each on a step, to the sample", onSteps);
        checkTrue ("  each from where a note starts", onNotes);
        // The last three times through, the same
        const auto end = last.back().at / 12000;
        int same = 0, compared = 0;
        for (auto i = end - 15; i <= end; ++i, ++compared)
            same += played[(size_t) i] == played[(size_t) (i - 8)] ? 1 : 0;
        checkRange ("  steps the same as the time before, of 16", same, compared, compared);
        std::vector<int> heard;
        for (int n : played)
            if (n >= 0 && std::find (heard.begin(), heard.end(), n) == heard.end())
                heard.push_back (n);
        checkRange ("  different notes in it", (double) heard.size(), 4.0, 8.0);
    }

    // Order: the same number the same pattern, on other playing too; others others
    {
        Controls c;
        c.mode = slicer;
        c.timeSeconds = 0.25;
        c.density = 6.0 / 14.0;
        c.repeats = 0.2;
        c.speeds = 7;
        const auto rhythm = [&] (int order, const Stereo& in)
        {
            c.order = order;
            pieces (c, in);
            // Its steps and speeds, in the last pattern, by when they come from the end of the playing
            std::string s;
            for (const auto& p : log.pieces)
                if (p.at >= (int64_t) (4.5 * rate) && p.at < (int64_t) (6.5 * rate))
                    s += std::to_string (p.at / 12000) + ":" + std::to_string ((int) std::round (p.speedLog)) + " ";
            return s;
        };
        const auto one = scale (rate, 8, 0.3, 0.25, 12.0);
        auto other = one;
        for (auto& x : other.left)
            x *= 0.5f;
        other.right = other.left;
        const auto first = rhythm (1, one);
        checkTrue ("Order: the same number, the same pattern, played softer too", ! first.empty() && rhythm (1, other) == first);
        std::vector<std::string> all;
        for (int order = 1; order <= maxOrders; ++order)
            all.push_back (rhythm (order, one));
        std::sort (all.begin(), all.end());
        checkRange ("  different ones among them all", (double) (std::unique (all.begin(), all.end()) - all.begin()), 90.0, maxOrders);
    }

    // Crush: rougher the more there is, no louder, and nothing at 0
    {
        Controls c;
        c.mode = drone;
        c.speeds = normalSpeed;
        c.mix = 1.0;
        Stereo tone;
        tone.left.resize ((size_t) (4.0 * rate));
        for (size_t i = 0; i < tone.left.size(); ++i)
            tone.left[i] = (float) (0.2 * std::sin (2.0 * pi * 250.0 * (double) i / rate));
        tone.right = tone.left;
        const auto clean = pieces (c, tone);
        const auto level = [&] (const Stereo& s) { return rmsOf (s.left, (size_t) (2.0 * rate), (size_t) (3.9 * rate)); };
        double before = -200.0;
        for (const double crush : { 0.2, 0.5, 1.0 })
        {
            c.crush = crush;
            const auto rough = pieces (c, tone);
            auto added = rough;
            for (size_t i = 0; i < added.left.size(); ++i)
                added.left[i] -= clean.left[i];
            const double noise = db (level (added) / level (clean));
            char what[80];
            std::snprintf (what, sizeof (what), "Crush %.0f%%: what it adds against the sound, dB", 100.0 * crush);
            checkRange (what, noise, before + 3.0, 0.0);
            checkRange ("  its level against without, dB", db (level (rough) / level (clean)), -1.5, 1.5);
            before = noise;
        }
    }

    // Hum doesn't start one, and a note after a long while of it is soon in it
    {
        Controls c;
        c.mode = slicer;
        c.timeSeconds = 0.25;
        auto in = scale (rate, 4, 6.0, 0.25, 12.0);
        for (size_t i = 0; i < in.left.size(); ++i)
            in.left[i] += (float) (0.003 * std::sin (2.0 * pi * 60.0 * (double) i / rate));
        in.right = in.left;
        pieces (c, in);
        checkRange ("Slicer: hum, then a note at 6 s: the first piece at, s", log.pieces.empty() ? -1.0 : (double) log.pieces[0].at / rate, 6.0, 6.8);
    }

    // Trails: a note sets off the last few, in order
    {
        Controls c;
        c.mode = trails;
        c.timeSeconds = 0.125;
        c.density = 3.0 / 7.0;         // 4 notes
        c.repeats = 1.0 / 15.0;         // twice
        c.speeds = normalSpeed | doubleSpeed;
        pieces (c, scale (rate, 6, 0.5, 0.5, 12.0));
        std::vector<Piece> last;
        for (const auto& p : log.pieces)
            if ((double) p.at > 3.0 * rate)
                last.push_back (p);
        // The last note's trail, from the step after it, among those of the notes before
        bool inOrder = true;
        for (int i = 0; i < 8; ++i)
            inOrder = inOrder && std::any_of (last.begin(), last.end(), [&] (const Piece& p)
            {
                return p.at == (int64_t) (3.125 * rate) + i * 6000 && noteOf (p, rate, 0.5, 0.5) == 2 + i % 4
                    && std::abs (p.speedLog - (i < 4 ? 0.0 : 1.0)) < 1e-9;
            });
        checkTrue ("Trails: the last four notes, in order, then an octave up", inOrder);
        double soonest = 100.0;
        for (const auto& p : log.pieces)
            soonest = std::min (soonest, (double) p.at / rate);
        checkRange ("  the first after a note at 0.5 s, at, s", soonest, 0.5, 0.75);
        checkRange ("  and it ends: the last at, s", (double) log.pieces.back().at / rate, 3.5, 5.0);
    }

    // Drone: level, for a low note that dies away, once it's under way; and without lining up it'd dip
    for (const double hz : { 82.4, 196.0, 330.0 })
    {
        Controls c;
        c.mode = drone;
        c.timeSeconds = 0.3;
        c.density = 0.3;
        c.repeats = 1.0;
        c.speeds = normalSpeed;
        c.mix = 1.0;
        Stereo in;
        in.left.assign ((size_t) (6.0 * rate), 0.0f);
        for (size_t i = (size_t) (0.5 * rate); i < in.left.size(); ++i)
        {
            const double t = (double) i / rate - 0.5;
            for (int k = 1; k < 7; ++k)
                in.left[i] += (float) (0.2 / k * std::exp (-t * (0.8 + 0.3 * k)) * std::sin (2.0 * pi * hz * k * t));
        }
        in.right = in.left;
        const auto out = pieces (c, in);
        double least = 1.0e9, most = 0.0;
        for (double t = 1.5; t < 3.4; t += 0.05)
        {
            const double level = std::hypot (rmsOf (out.left, (size_t) (t * rate), (size_t) ((t + 0.05) * rate)), rmsOf (out.right, (size_t) (t * rate), (size_t) ((t + 0.05) * rate)));
            least = std::min (least, level);
            most = std::max (most, level);
        }
        char what[80];
        std::snprintf (what, sizeof (what), "Drone: %.0f Hz sustained: loudest against quietest, dB", hz);
        checkRange (what, db (most / least), 0.0, 6.0);
    }

    // Stutter: Repeats is how often; Mute Dry silences what's played in a burst, and only then
    {
        Controls c;
        c.mode = stutter;
        c.timeSeconds = 0.25;
        c.density = 0.5;
        const auto in = plucks (rate, 38.0, 40.0);
        std::vector<double> share;
        for (const double repeats : { 0.0, 0.25, 1.0 })
        {
            c.repeats = repeats;
            pieces (c, in);
            std::vector<int64_t> bursts;
            for (const auto& p : log.pieces)
                bursts.push_back (p.at / 12000);
            bursts.erase (std::unique (bursts.begin(), bursts.end()), bursts.end());
            share.push_back ((double) bursts.size() / 152.0);
        }
        checkRange ("Stutter: Repeats 0: steps with a burst", share[0], 0.0, 0.0);
        checkRange ("  a quarter", share[1], 0.12, 0.38);
        checkRange ("  all, and the last few after it", share[2], 0.9, 1.06);

        c.repeats = 1.0;
        c.mix = 0.5;
        Stereo tone;
        tone.left.assign ((size_t) (3.0 * rate), 0.0f);
        // A chirp's steady end is told from its replays by its pitch
        double phase = 0.0;
        for (size_t i = 0; i < tone.left.size(); ++i)
        {
            const double t = (double) i / rate;
            phase += 2.0 * pi * (t < 2.0 ? 300.0 : 1000.0) / rate;
            tone.left[i] = (float) (0.2 * std::sin (phase));
        }
        tone.right = tone.left;
        c.speeds = normalSpeed;
        c.density = 0.0;
        const auto dryIn = [&] (const Stereo& s) { return db (toneIn (s.left, (size_t) (2.02 * rate), (size_t) (2.23 * rate), 1000.0, rate)); };
        c.muteDry = false;
        const double over = dryIn (pieces (c, tone));
        c.muteDry = true;
        const double instead = dryIn (pieces (c, tone));
        checkRange ("  Mute Dry: what's played, in a burst, against without, dB", instead - over, -300.0, -40.0);
        c.mix = 0.0;
        checkTrue ("  and at Mix 0, the input, bit for bit", pieces (c, tone).left == tone.left);
    }
}

//==============================================================================
void testHold()
{
    std::printf ("\nHold\n");
    const double rate = 48000.0;
    for (int mode = 0; mode < numModes; ++mode)
    {
        Controls c;
        c.mode = mode;
        c.timeSeconds = 0.4;
        c.mix = 1.0;
        c.speeds = normalSpeed;
        c.repeats = mode == stutter ? 1.0 : 0.2;
        c.density = mode == stutter ? 0.2 : 0.5;
        auto g = std::make_unique<Granular>();
        const auto out = run (*g, c, plucks (rate, 2.0, 45.0), rate, { 512 }, [] (Granular&, Controls& k, double t) { k.hold = t > 3.0 && t < 38.0; });
        const auto at = [&] (double a, double b) { return db (rmsOf (out.left, (size_t) (a * rate), (size_t) (b * rate))); };
        const double early = at (6.0, 10.0), late = at (32.0, 36.0);
        std::printf ("     %s: %.1f dB at 6 s, %.1f at 32 s\n", names[mode], early, late);
        checkRange ("held 30 s, longer than the memory: change in level, dB", late - early, mode == stutter || mode == slicer ? -3.0 : -1.5, mode == stutter || mode == slicer ? 3.0 : 1.5);
        checkRange ("and it sounds, dB", early, -50.0, 0.0);
        checkRange ("let go: dies out, dB", db (peakOf (out.left, (size_t) (44.0 * rate), out.left.size())), -300.0, -80.0);
    }

    // Held, it sounds as it did as it was played: as loud, and as bright
    for (int mode = 0; mode < numModes; ++mode)
        for (const bool early : { true, false })
        {
            Controls k;
            k.mode = mode;
            k.timeSeconds = 0.4;
            k.mix = 1.0;
            k.muteDry = false;
            if (mode == stutter)
            {
                k.repeats = 1.0;
                k.density = 0.2;
            }
            // In steps, and some of them left out
            const double off = mode >= slicer && mode != drone ? 10.0 : 4.0;
            auto g = std::make_unique<Granular>();
            // After a while of hum, as from a pickup, which isn't what's to be held
            auto in = plucks (rate, 0.4, 14.0);
            in.left.insert (in.left.begin(), (size_t) (5.0 * rate), 0.0f);
            for (size_t i = 0; i < in.left.size(); ++i)
                in.left[i] += (float) (0.002 * std::sin (2.0 * pi * 60.0 * (double) i / rate));
            in.right = in.left;
            const auto free = run (*g, k, in, rate);
            const auto held = run (*g, k, in, rate, { 512 }, [early] (Granular&, Controls& now, double t) { now.hold = early || t > 5.6; });
            const auto level = [&] (const Stereo& s, double a, double b) { return db (rmsOf (s.left, (size_t) (a * rate), (size_t) (b * rate))); };
            // How bright: the level of the slope against the level
            const auto bright = [&] (const Stereo& s, double a, double b)
            {
                std::vector<float> slope;
                for (auto i = (size_t) (a * rate); i < (size_t) (b * rate); ++i)
                    slope.push_back (s.left[i + 1] - s.left[i]);
                return db (rmsOf (slope, 0, slope.size())) - level (s, a, b);
            };
            // While the note, or its first loops, are at their fullest
            const double from = mode == texture || mode == drone ? 5.1 : 5.4, to = mode == texture || mode == drone ? 5.6 : mode == stutter ? 6.2 : 7.0;
            const char* name = names[mode];
            char what[90];
            std::snprintf (what, sizeof (what), "%s, %s: level held against as played, dB", name, early ? "armed first" : "pressed after");
            checkRange (what, level (held, 11.0, 18.0) - level (free, from, to), -off, mode == loops ? 8.0 : off);     // loops come in one by one, as played
            std::snprintf (what, sizeof (what), "%s, %s: brightness held against as played, dB", name, early ? "armed first" : "pressed after");
            checkRange (what, bright (held, 11.0, 18.0) - bright (free, from, to), -off, off);    // the start of a note, its brightest, is what's held
        }

    // Played over: what's held stays as it was
    for (int mode = 0; mode < numModes; ++mode)
    {
        Controls k;
        k.mode = mode;
        k.timeSeconds = 0.4;
        k.mix = 1.0;
        k.speeds = normalSpeed;
        Stereo in = plucks (rate, 0.4, 10.0);
        for (size_t i = (size_t) (4.0 * rate); i < in.left.size(); ++i)
            in.left[i] += (float) (0.3 * std::sin (2.0 * pi * 523.0 * (double) i / rate));
        in.right = in.left;
        auto g = std::make_unique<Granular>();
        const auto out = run (*g, k, in, rate, { 512 }, [] (Granular&, Controls& now, double t) { now.hold = t < 9.0; });
        checkRange ("a tone played over what's held doesn't get in, dB", db (toneIn (out.left, (size_t) (6.0 * rate), (size_t) (8.0 * rate), 523.0, rate)), -200.0, -60.0);
    }

    // Two notes close together are held as one phrase, not the scrap between them; and with hum alone, nothing is
    {
        Controls k;
        k.hold = true;
        auto in = plucks (rate, 0.4, 6.0);
        in.left.insert (in.left.begin(), (size_t) (3.0 * rate), 0.0f);
        for (size_t i = in.left.size() - 1; i > (size_t) (0.3 * rate); --i)
            in.left[i] += in.left[i - (size_t) (0.3 * rate)];
        for (size_t i = 0; i < in.left.size(); ++i)
            in.left[i] += (float) (0.003 * std::sin (2.0 * pi * 60.0 * (double) i / rate));
        in.right = in.left;
        auto g = std::make_unique<Granular>();
        double took = 100.0;
        run (*g, k, in, rate, { 64 }, [&] (Granular& d, Controls&, double t) { if (d.isHolding()) took = std::min (took, t); });
        checkRange ("hum, then two notes 0.3 s apart at 3 s: takes hold at, s", took, 3.7, 5.2);
    }

    // A choked note with one that rings close behind it: the one that rings is held
    {
        Controls k;
        k.hold = true;
        auto in = plucks (rate, 0.4, 6.0);
        in.left.resize ((size_t) (0.2 * rate));
        for (size_t i = 0; i < (size_t) (0.02 * rate); ++i)
            in.left[in.left.size() - 1 - i] *= (float) i / (float) (0.02 * rate);
        in.left.insert (in.left.begin(), (size_t) rate, 0.0f);
        in.left.resize ((size_t) (1.5 * rate), 0.0f);
        const auto next = plucks (rate, 0.4, 6.0);
        in.left.insert (in.left.end(), next.left.begin(), next.left.end());
        in.right = in.left;
        auto g = std::make_unique<Granular>();
        double took = 100.0;
        run (*g, k, in, rate, { 64 }, [&] (Granular& d, Controls&, double t) { if (d.isHolding()) took = std::min (took, t); });
        checkRange ("a choked note at 1 s, then one that rings at 1.5 s: takes hold at, s", took, 2.1, 2.8);
    }

    // Armed, one short note, a long wait, then another: the first is held, and heard, before the second comes
    for (int mode = 0; mode < numModes; ++mode)
        for (const double length : { 0.06, 0.1, 0.15, 0.25, 0.4, 0.6 })
        {
            Controls k;
            k.hold = true;
            k.mode = mode;
            k.mix = 1.0;
            if (mode == stutter)
            {
                k.repeats = 1.0;
                k.density = 0.2;
            }
            Stereo in;
            in.left.assign ((size_t) (12.0 * rate), 0.0f);
            const auto note = plucks (rate, 0.4, 6.0);
            for (const double at : { 1.0, 7.0 })
                for (size_t i = 0; i < (size_t) (length * rate); ++i)
                    in.left[(size_t) (at * rate) + i] = note.left[i] * (float) std::min (1.0, (length * rate - (double) i) / (0.03 * rate));
            // The string is stopped with a click, which isn't a note
            for (const double at : { 1.0, 7.0 })
                for (size_t i = 0; i < (size_t) (0.05 * rate); ++i)
                    in.left[(size_t) ((at + length) * rate) + i] += (float) (0.06 * std::exp (-(double) i / (0.008 * rate)) * std::sin (2.0 * pi * 1900.0 * (double) i / rate));
            for (size_t i = 0; i < in.left.size(); ++i)
                in.left[i] += (float) (0.001 * std::sin (2.0 * pi * 60.0 * (double) i / rate));
            in.right = in.left;
            auto g = std::make_unique<Granular>();
            double took = 100.0;
            const auto out = run (*g, k, in, rate, { 64 }, [&] (Granular& d, Controls&, double t) { if (d.isHolding()) took = std::min (took, t); });
            const auto level = [&] (double a, double b) { return db (rmsOf (out.left, (size_t) (a * rate), (size_t) (b * rate))); };
            char what[90];
            std::snprintf (what, sizeof (what), "%s, one %.2f s note at 1 s: takes hold at, s", names[mode], length);
            checkRange (what, took, 1.2, 2.2);
            checkRange ("  still sounding 4 s later, dB", level (5.0, 7.0), -45.0, 0.0);
            checkRange ("  and after the second note, against before, dB", level (9.0, 12.0) - level (4.0, 7.0), mode == stutter ? -7.0 : -5.0, mode == stutter ? 7.0 : 5.0);
        }

    // Held, let go, then armed again: the second time it's the next note, whole, and nothing of the first
    // or of what was played over it, even still ringing as it's let go
    for (int mode = 0; mode < numModes; ++mode)
        for (const bool over : { false, true })
        {
            Controls k;
            k.mode = mode;
            k.mix = 1.0;
            k.speeds = normalSpeed;
            Stereo in;
            in.left.assign ((size_t) (16.0 * rate), 0.0f);
            const auto add = [&] (double at, double freq, double fall)
            {
                for (size_t i = 0; (size_t) (at * rate) + i < in.left.size(); ++i)
                {
                    const double t = (double) i / rate;
                    in.left[(size_t) (at * rate) + i] += (float) (0.3 * std::min (1.0, t / 0.002) * std::exp (-t * fall) * std::sin (2.0 * pi * freq * t));
                }
            };
            add (1.0, 220.0, 1.5);
            if (over)
                add (4.5, 330.0, 2.5);     // rings on past 5 s, but is gone by 6.5 s
            add (6.5, 520.0, 1.5);
            in.right = in.left;
            auto g = std::make_unique<Granular>();
            double took = 100.0;
            const auto out = run (*g, k, in, rate, { 64 }, [&] (Granular& d, Controls& now, double t)
            {
                now.hold = (t > 0.5 && t < 5.0) || t > 5.3;
                if (t > 5.4 && d.isHolding())
                    took = std::min (took, t);
            });
            const auto tone = [&] (double freq) { return db (tonesIn (out.left, (size_t) (11.0 * rate), (size_t) (15.0 * rate), freq, rate)); };
            std::printf ("     %s, held a second time%s: %.1f dB\n", names[mode], over ? ", played over" : "", tone (520.0));
            checkRange ("held again: takes hold of a note at 6.5 s at, s", took, 7.0, 8.0);
            checkRange ("  and sounds, dB", db (rmsOf (out.left, (size_t) (11.0 * rate), (size_t) (15.0 * rate))), -35.0, 0.0);
            checkRange ("  the first note against it, dB", tone (220.0) - tone (520.0), -300.0, -35.0);
            checkRange ("  what was played over it against it, dB", tone (330.0) - tone (520.0), -300.0, -35.0);
        }

    // Pressed before anything is played, it waits
    Controls c;
    c.hold = true;
    c.mix = 1.0;
    auto g = std::make_unique<Granular>();
    Stereo in = plucks (rate, 0.4, 6.0);
    in.left.insert (in.left.begin(), (size_t) (2.0 * rate), 0.0f);
    in.right = in.left;
    bool early = false, late = false;
    run (*g, c, in, rate, { 512 }, [&] (Granular& d, Controls&, double t)
    {
        early = early || (t < 2.2 && d.isHolding());
        late = t > 4.5 && d.isHolding();
    });
    checkTrue ("on with nothing played: waits, then holds the first note", ! early && late);
}

//==============================================================================
void testOutput()
{
    std::printf ("\nOutput\n");
    const double rate = 48000.0;
    const auto in = plucks (rate, 4.0, 6.0);

    for (int mode = 0; mode < numModes; ++mode)
    {
        Controls c;
        c.mode = mode;
        c.timeSeconds = 0.27;
        c.density = 0.7;
        c.slide = 0.4;
        c.hold = true;
        c.modDepth = 0.5;
        c.filterHz = 3000.0;
        c.speeds = halfSpeed | normalSpeed | doubleSpeed;
        auto g = std::make_unique<Granular>();
        const auto a = run (*g, c, in, rate, { 4096 }), b = run (*g, c, in, rate, { 1, 17, 64, 480 });
        checkTrue ("the same in blocks of 4096 and of 1 to 480, bit for bit", a.left == b.left && a.right == b.right);

        c.mix = 0.0;
        c.reverb = 0.5;
        checkTrue ("Mix 0: the input, bit for bit", run (*g, c, in, rate).left == in.left);
    }

    // Dies out at the longest settings, Hold apart
    for (int mode = 0; mode < numModes; ++mode)
    {
        Controls c;
        c.mode = mode;
        c.timeSeconds = mode == slicer || mode == trails ? 0.08 : 0.5;     // 16 x 16 of them
        c.repeats = 1.0;
        c.density = 1.0;
        c.mix = 1.0;
        auto g = std::make_unique<Granular>();
        const auto out = run (*g, c, plucks (rate, 3.0, 32.0), rate);
        checkRange ("longest Repeats: silent in the end, dB", db (peakOf (out.left, (size_t) (30.0 * rate), out.left.size())), -300.0, -120.0);
    }

    // Switched off and on again: nothing from before
    for (int mode = 0; mode < numModes; ++mode)
    {
        Controls k;
        k.mode = mode;
        k.mix = 1.0;
        k.repeats = 1.0;
        auto stopped = plucks (rate, 2.0, 6.0);
        std::fill (stopped.left.begin() + (long) (2.0 * rate), stopped.left.end(), 0.0f);
        stopped.right = stopped.left;
        auto g = std::make_unique<Granular>();
        const auto quiet = run (*g, k, stopped, rate, { 480 }, [done = false] (Granular& d, Controls&, double t) mutable
        {
            if (t >= 2.0 && ! done)
            {
                done = true;
                d.restart();
            }
        });
        checkRange ("restarted: what was played before is gone, dB", db (peakOf (quiet.left, (size_t) (2.05 * rate), (size_t) (6.0 * rate))), -300.0, -80.0);
    }

    {
        const auto start = std::chrono::steady_clock::now();
        const auto p = preview ({});
        std::printf ("     picture: %d pieces, %.1f ms\n", (int) p.bars.size(), 1000.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
        checkTrue ("the picture has pieces, all after the first note", ! p.bars.empty() && p.bars.front().from >= Preview::notes[0]);
    }

    Controls c;
    c.mix = 1.0;
    c.reverb = 1.0;
    c.modDepth = 1.0;
    auto bad = in;
    bad.left[1000] = std::numeric_limits<float>::quiet_NaN();
    bad.right[2000] = std::numeric_limits<float>::infinity();
    auto g = std::make_unique<Granular>();
    const auto out = run (*g, c, bad, rate);
    bool finite = true;
    for (size_t i = 3000; i < out.left.size(); ++i)
        finite = finite && std::isfinite (out.left[i]) && std::isfinite (out.right[i]);
    checkTrue ("a NaN and an infinity in don't stay", finite);
}

//==============================================================================
void testCost()
{
    std::printf ("\nCost\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
      for (int mode = 0; mode < numModes; ++mode)
      {
        Controls c;
        c.mode = mode;
        c.repeats = 1.0;
        c.timeSeconds = mode == texture ? 1.0 : 0.1;
        c.density = 1.0;
        c.speeds = 15;
        c.reverb = 0.5;
        c.modDepth = 0.5;
        c.filterHz = 5000.0;
        auto g = std::make_unique<Granular>();
        g->setControls (c);
        g->prepare (rate);
        auto s = plucks (rate, 8.0, 10.0);
        int most = 0;
        double longest = 0.0;
        counting = true;
        const auto start = std::chrono::steady_clock::now();
        for (size_t at = 0; at + 128 <= s.left.size(); at += 128)
        {
            const auto before = std::chrono::steady_clock::now();
            g->process (s.left.data() + at, s.right.data() + at, false, 128);
            longest = std::max (longest, std::chrono::duration<double> (std::chrono::steady_clock::now() - before).count());
            most = std::max (most, g->voicesActive());
        }
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        counting = false;
        std::printf ("     %-8s %.0f Hz: %.2f%% of one core, %d voices at most, longest block %.0f us\n", names[mode], rate, seconds * 10.0, most, longest * 1.0e6);
      }
    }
    checkTrue ("no allocation while playing", allocations == 0);
}
} // namespace

void* operator new (std::size_t n)
{
    if (counting)
        ++allocations;
    if (auto* p = std::malloc (n))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

/** All of it, or one part: they can run side by side. */
int main (int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : "";
    const std::pair<const char*, std::function<void()>> parts[] {
        { "basics", [] { testMemory(); testNotes(); testLoops(); testSpeeds(); testModes(); } },
        { "reach", [] { testReach(); testStaleLevels(); testBadSong(); testReverbAndDry(); } },
        { "clicks", testClicks },
        { "bounds", testBounds },
        { "hold", testHold },
        { "output", testOutput },
        { "cost", testCost } };
    for (const auto& [name, test] : parts)
        if (part.empty() || part == name)
            test();
    std::printf ("\n%s (%d failed)\n", failures == 0 ? "All passed" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
