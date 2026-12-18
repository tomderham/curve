// Tests for LoopRender, the Loop Player's renderers: a loop's cycle in beats; onsets found just before
// each hit's attack; slices at the same tempo give the loop back; slower and faster, each hit lands at
// its new time with its transient intact, cut slices fade and gaps fill with the slice's tail; the
// cycle wraps; Stretch keeps a tone's pitch and loops without a seam; retuning by slices (varispeed)
// and by Stretch; the choice between them.

#include "../../Source/Loops/LoopRender.h"

#include <chrono>
#include <cstdio>
#include <random>

using namespace LoopRender;

namespace
{
int failures = 0;

void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-72s %10.4f (expected %.4f to %.4f)\n", ok ? "ok  " : "FAIL", what, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkTrue (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

constexpr double rate = 48000.0;

/** A drum-like loop: a decaying burst of noise and a low thump at each hit, silent between. */
Channels drums (size_t length, const std::vector<size_t>& hits, double decaySeconds = 0.03, float noiseFloor = 0.0f)
{
    Channels audio (2, std::vector<float> (length, 0.0f));
    std::mt19937 random (7);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);

    for (size_t i = 0; i < length; ++i)
        audio[0][i] = audio[1][i] = noiseFloor * noise (random);

    for (auto h : hits)
    {
        for (size_t i = 0; h + i < length && i < (size_t) (rate * decaySeconds * 8); ++i)
        {
            const auto t = (double) i / rate;
            const auto envelope = (float) std::exp (-t / decaySeconds);
            const auto x = envelope * (0.5f * noise (random) + 0.4f * (float) std::sin (2.0 * M_PI * 60.0 * t));
            audio[0][h + i] += x;
            audio[1][h + i] += x * 0.8f;
        }
    }

    return audio;
}

Channels sine (size_t length, double hz, float level = 0.5f)
{
    Channels audio (2, std::vector<float> (length));
    for (size_t i = 0; i < length; ++i)
        audio[0][i] = audio[1][i] = level * (float) std::sin (2.0 * M_PI * hz * (double) i / rate);
    return audio;
}

float peakIn (const std::vector<float>& x, size_t from, size_t to)
{
    float peak = 0;
    for (size_t i = from; i < std::min (to, x.size()); ++i)
        peak = std::max (peak, std::abs (x[i]));
    return peak;
}

double rmsIn (const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0;
    to = std::min (to, x.size());
    for (size_t i = from; i < to; ++i)
        sum += (double) x[i] * x[i];
    return std::sqrt (sum / (double) std::max<size_t> (1, to - from));
}

/** The largest step between neighbors, round the cycle's end too. */
float largestStep (const std::vector<float>& x, size_t from, size_t to)
{
    float step = 0;
    for (size_t i = from + 1; i < to; ++i)
        step = std::max (step, std::abs (x[i] - x[i - 1]));
    return step;
}

double crossingsPerSecond (const std::vector<float>& x, size_t from, size_t to)
{
    int crossings = 0;
    for (size_t i = from + 1; i < to; ++i)
        if ((x[i - 1] < 0) != (x[i] < 0))
            ++crossings;
    return crossings / ((double) (to - from) / rate);
}
} // namespace

int main()
{
    // Cycle lengths
    checkRange ("cycle: 8 s at 120 BPM is 16 beats", cycleBeats (8.0, 120.0), 16, 16);
    checkRange ("cycle: trimmed a little short (7.9 s) is still 16", cycleBeats (7.9, 120.0), 16, 16);
    checkRange ("cycle: a bar and a half (3 s at 120) keeps its 6 beats", cycleBeats (3.0, 120.0), 6, 6);
    checkRange ("cycle: one beat (0.5 s at 120)", cycleBeats (0.5, 120.0), 1, 1);
    checkRange ("cycle: 3/4, two bars (3 s at 120)", cycleBeats (3.0, 120.0, 3), 6, 6);
    checkRange ("cycle: no tempo, none", cycleBeats (4.0, 0.0), 0, 0);

    // Onsets: eight hits in two seconds, with one close to the start
    const size_t length = (size_t) (2.0 * rate);
    const std::vector<size_t> hits { 240, 12000, 24000, 30000, 48000, 60000, 72000, 84000 };
    const auto loop = drums (length, hits, 0.03, 0.0005f);
    const auto onsets = detectOnsets (loop, rate);

    checkRange ("onsets: one for each hit", (double) onsets.size(), (double) hits.size(), (double) hits.size());

    double worstEarly = 0, worstLate = 0;
    for (size_t i = 0; i < std::min (onsets.size(), hits.size()); ++i)
    {
        const auto difference = ((double) onsets[i] - (double) hits[i]) / rate * 1000.0;
        worstEarly = std::min (worstEarly, difference);
        worstLate = std::max (worstLate, difference);
    }
    checkRange ("onsets: at most 3 ms before the attack (ms)", -worstEarly, 0.0, 3.0);
    checkRange ("onsets: never after the attack (ms)", worstLate, -1.0, 0.0);

    checkTrue ("onsets: none in silence", detectOnsets (Channels (2, std::vector<float> (length, 0.0f)), rate).empty());
    checkRange ("onsets: a steady tone has one, at its start, at most", (double) detectOnsets (sine (length, 220.0), rate).size(), 0, 1);

    // Slices at the same length: the loop itself
    {
        const auto same = renderSlices (loop, (double) length, onsets, length, rate);
        float worst = 0;
        for (size_t c = 0; c < 2; ++c)
            for (size_t i = 0; i < length; ++i)
                worst = std::max (worst, std::abs (same[c][i] - loop[c][i]));
        checkRange ("slices, same tempo: the loop unchanged", worst, 0.0, 1.0e-6);
    }

    // Slower (100 to 80 BPM: 1.25 times as long): each hit at its new time, as loud
    for (const double scale : { 1.25, 0.8, 0.6 })
    {
        const auto outLength = (size_t) std::llround ((double) length * scale);
        const auto out = renderSlices (loop, (double) length, onsets, outLength, rate);
        const auto found = detectOnsets (out, rate);
        char what[160];

        checkTrue (scale > 1 ? "slices, slower: the cycle is the new length" : "slices, faster: the cycle is the new length",
                   out[0].size() == outLength && out[1].size() == outLength);

        std::snprintf (what, sizeof (what), "slices x%.2f: a hit for each hit", scale);
        checkRange (what, (double) found.size(), (double) hits.size(), (double) hits.size());

        double worstPlace = 0, worstPeak = 0;
        for (size_t i = 0; i < std::min (found.size(), onsets.size()); ++i)
        {
            // The hit (its slice's start, less the pre-roll) at its new time
            const auto preRoll = std::round (0.0015 * rate);
            const auto expected = onsets[i] == 0 ? 0.0 : ((double) onsets[i] + preRoll) * scale - preRoll;
            worstPlace = std::max (worstPlace, std::abs ((double) found[i] - expected) / rate * 1000.0);

            const auto window = (size_t) (0.01 * rate);
            const auto before = peakIn (loop[0], onsets[i], onsets[i] + window);
            const auto after = peakIn (out[0], (size_t) expected, (size_t) expected + window);
            worstPeak = std::max (worstPeak, std::abs ((double) after / before - 1.0));
        }

        std::snprintf (what, sizeof (what), "slices x%.2f: each hit at its new time (ms off)", scale);
        checkRange (what, worstPlace, 0.0, 1.0);
        std::snprintf (what, sizeof (what), "slices x%.2f: transients intact (peak change)", scale);
        checkRange (what, worstPeak, 0.0, 0.02);

        // No clicks where slices meet: no step bigger than the hits' own attacks
        std::snprintf (what, sizeof (what), "slices x%.2f: no step bigger than an attack's", scale);
        checkRange (what, largestStep (out[0], 0, outLength) / largestStep (loop[0], 0, length), 0.0, 1.05);
    }

    // A gap filled: a sustained slice (a slowly decaying tone, hit twice), slowed by half: the gap
    // after it keeps sounding, rather than going silent
    {
        Channels tone (2, std::vector<float> (length, 0.0f));
        for (size_t i = 0; i < length; ++i)
        {
            const auto t = (double) (i % (length / 2)) / rate;
            tone[0][i] = tone[1][i] = (float) (std::exp (-t / 2.0) * std::sin (2.0 * M_PI * 200.0 * t)) * (t < 0.002 ? (float) (t / 0.002) : 1.0f);
        }

        const std::vector<size_t> toneOnsets { 0, length / 2 };
        const auto outLength = (size_t) (length * 1.5);
        const auto out = renderSlices (tone, (double) length, toneOnsets, outLength, rate);
        const auto slice = length / 2;
        const auto gapStart = slice, gapEnd = (size_t) (slice * 1.5);

        const auto beforeGap = rmsIn (out[0], slice - 4800, slice);
        const auto inGap = rmsIn (out[0], gapStart + 480, gapEnd - 480);
        checkRange ("slices, slower: the gap is filled by the slice's tail (level kept)", inGap / beforeGap, 0.7, 1.3);
        checkRange ("slices, slower: the filled gap has no clicks", largestStep (out[0], gapStart - 100, gapEnd - 200)
                                                                     / largestStep (tone[0], 1000, slice - 1000), 0.0, 1.5);
        checkRange ("slices, slower: the tail fades out before the next slice", std::abs (out[0][gapEnd - 1]), 0.0, 0.05);
    }

    // A slice ringing past the end wraps round to the start
    {
        Channels one (1, std::vector<float> (1000, 0.0f));
        for (size_t i = 900; i < 1000; ++i)
            one[0][i] = 1.0f;
        const auto out = renderSlices (one, 950.0, std::vector<size_t> { 900 }, 950, rate);
        checkTrue ("slices: the cycle's own length", out[0].size() == 950);
        checkRange ("slices: what rings past the end is heard at the start", out[0][10], 0.5, 1.0);
    }

    // Stretch: a tone keeps its pitch, at the new length, and loops without a seam
    {
        const auto toneLength = (size_t) rate;  // a second of 250 Hz: whole periods
        const auto tone = sine (toneLength, 250.0);
        const auto start = std::chrono::steady_clock::now();
        const auto out = renderStretch (tone, (double) toneLength, (size_t) (toneLength * 1.2), rate);
        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        const auto outLength = out[0].size();

        checkTrue ("stretch: the new length", outLength == (size_t) (toneLength * 1.2));
        checkRange ("stretch: the tone's pitch kept (crossings per second / 500)",
                    crossingsPerSecond (out[0], 0, outLength) / 500.0, 0.98, 1.02);
        checkRange ("stretch: the level kept", rmsIn (out[0], 0, outLength) / rmsIn (tone[0], 0, toneLength), 0.8, 1.2);

        const auto seamStep = std::abs (out[0][0] - out[0][outLength - 1]);
        checkRange ("stretch: no seam where it loops (step / largest step in it)", seamStep / largestStep (out[0], 0, outLength), 0.0, 1.2);
        checkRange ("stretch: a second of stereo renders in well under a second (ms)", ms, 0.0, 800.0);

        const auto same = renderStretch (tone, (double) toneLength, toneLength, rate);
        float worst = 0;
        for (size_t i = 0; i < toneLength; ++i)
            worst = std::max (worst, std::abs (same[0][i] - tone[0][i]));
        checkRange ("stretch, same length: the loop unchanged", worst, 0.0, 1.0e-6);
    }

    // Pitch, by slices: each hit is retuned (played faster) and stays on its time
    {
        Channels tones (2, std::vector<float> (length, 0.0f));
        const std::vector<size_t> toneHits { 0, 24000, 48000, 72000 };
        for (auto h : toneHits)
            for (size_t i = 0; i < 20000 && h + i < length; ++i)
            {
                const auto t = (double) i / rate;
                tones[0][h + i] = tones[1][h + i] = (float) (std::exp (-t / 0.06) * std::sin (2.0 * M_PI * 200.0 * t));
            }

        const auto up = ratioOf (3.0);
        const auto out = renderSlices (tones, (double) length, detectOnsets (tones, rate), (size_t) (length * 1.1), rate, {}, up);
        const auto found = detectOnsets (out, rate);
        checkRange ("pitch, slices: a hit for each hit", (double) found.size(), 4, 4);
        checkRange ("pitch, slices: the third hit on its new time (ms off)",
                    found.size() >= 3 ? std::abs ((double) found[2] - 48000.0 * 1.1) / rate * 1000.0 : 99.0, 0.0, 2.0);
        const auto start = (size_t) (24000 * 1.1) + 200;
        checkRange ("pitch, slices: up 3 semitones (crossings / expected)",
                    crossingsPerSecond (out[0], start, start + 2400) / (400.0 * up), 0.97, 1.03);
        checkRange ("pitch, slices: the hit's attack intact (peak / original)",
                    peakIn (out[0], start - 400, start + 2000) / peakIn (tones[0], 24000, 26000), 0.9, 1.1);
    }

    // Pitch, by Stretch: a tone up 2 semitones at the same length
    {
        const auto toneLength = (size_t) rate;
        const auto tone = sine (toneLength, 250.0);
        const auto out = renderStretch (tone, (double) toneLength, toneLength, rate, ratioOf (2.0));
        checkTrue ("pitch, stretch: the same length", out[0].size() == toneLength);
        checkRange ("pitch, stretch: up 2 semitones (crossings / expected)",
                    crossingsPerSecond (out[0], 0, toneLength) / (500.0 * ratioOf (2.0)), 0.98, 1.02);
        const auto down = renderStretch (tone, (double) toneLength, (size_t) (toneLength * 0.9), rate, ratioOf (-5.0));
        checkRange ("pitch, stretch: down 5 and faster (crossings / expected)",
                    crossingsPerSecond (down[0], 0, down[0].size()) / (500.0 * ratioOf (-5.0)), 0.98, 1.02);
    }

    // Choosing
    {
        const auto stats = measureSlices (loop, onsets, 4.0);   // two seconds at 120 BPM
        checkRange ("stats: hits per beat", stats.hitsPerBeat, 2.0, 2.0);
        checkRange ("stats: drums decay (dB)", stats.sustainDb, -200.0, -12.0);

        const auto tone = sine (length, 220.0);
        const auto toneStats = measureSlices (tone, std::vector<size_t> { 0, length / 4, length / 2, 3 * length / 4 }, 4.0);
        checkRange ("stats: a steady tone doesn't decay (dB)", toneStats.sustainDb, -3.0, 3.0);

        checkTrue ("choose: pitched loops stretch", chooseMethod (true, false, stats) == Method::stretch);
        checkTrue ("choose: drums slice", chooseMethod (false, true, stats) == Method::slices);
        checkTrue ("choose: drums with too few hits stretch", chooseMethod (false, true, SliceStats { 0.25, -20.0 }) == Method::stretch);
        checkTrue ("choose: unknown, with hits that decay: slices", chooseMethod (false, false, stats) == Method::slices);
        checkTrue ("choose: unknown, sustained: stretch", chooseMethod (false, false, toneStats) == Method::stretch);
    }

    // Speed: an eight-second stereo drum loop, sliced
    {
        const auto longLength = (size_t) (8.0 * rate);
        std::vector<size_t> many;
        for (size_t at = 0; at < longLength; at += (size_t) (rate / 4))
            many.push_back (at);
        const auto big = drums (longLength, many);

        const auto start = std::chrono::steady_clock::now();
        const auto found = detectOnsets (big, rate);
        const auto out = renderSlices (big, (double) longLength, found, (size_t) (longLength * 1.1), rate);
        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        checkRange ("speed: 8 s of drums, onsets and slices (ms)", ms, 0.0, 400.0);
    }

    if (failures == 0)
        std::printf ("All passed\n");
    else
        std::printf ("%d failed\n", failures);

    return failures == 0 ? 0 : 1;
}
