// Checks the Interface Loopback (In) FIFO levels: the tap writes in its own chunks,
// Curve reads in its own blocks, on two threads with scheduling jitter.
// Build and run: tests/loopback-fifo/run.sh

#include "../../Source/Plugins/LoopbackFifo.h"
#include "../../Source/Plugins/LoopbackRing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace
{
constexpr int capacity = 32768;
constexpr int sampleRate = 48000;
int failures = 0;

struct Result
{
    double discarded = 0.0; // fraction of the tap's audio thrown away
    double silenced = 0.0;  // fraction of Curve's output that was silence
    double troublePerSecond = 0.0;
};

// Tap delivers tapChunk frames every tapChunk frames, Curve reads block frames every block
// frames, each event up to jitter frames late. Skips the first second (priming).
Result simulate (int tapChunk, int block, double jitter, bool oldLevels, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> late (0.0, jitter);

    struct Event { double time; bool isPush; };
    std::vector<Event> events;
    const long total = 10L * sampleRate;

    for (long t = 37; t < total; t += tapChunk)
        events.push_back ({ (double) t + late (rng), true });
    for (long t = 0; t < total; t += block)
        events.push_back ({ (double) t + late (rng), false });

    std::sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });

    int ready = 0;
    bool primed = false;
    long discarded = 0, silenced = 0, counted = 0, trouble = 0;

    for (const auto& e : events)
    {
        if (e.isPush)
        {
            ready = std::min (capacity - 1, ready + tapChunk);
            continue;
        }

        // The levels before this change: in Curve blocks only
        const auto p = LoopbackFifo::plan (ready, primed, block, oldLevels ? block : tapChunk, capacity);
        ready -= p.drop + p.read;
        primed = p.primed;

        if (e.time < sampleRate)
            continue;

        counted += block;
        discarded += p.drop;
        silenced += block - p.read;
        trouble += (p.drop > 0 ? 1 : 0) + (p.underrun ? 1 : 0);
    }

    const double seconds = (double) counted / sampleRate;
    return { (double) discarded / (double) counted, (double) silenced / (double) counted, (double) trouble / seconds };
}

void check (const char* name, bool ok, const Result& r)
{
    std::printf ("%-4s %-44s discarded %6.2f%%  silenced %6.2f%%  trouble %6.1f/s\n",
                 ok ? "ok" : "FAIL", name, 100.0 * r.discarded, 100.0 * r.silenced, r.troublePerSecond);
    failures += ok ? 0 : 1;
}

bool clean (const Result& r) { return r.discarded == 0.0 && r.silenced == 0.0 && r.troublePerSecond == 0.0; }
}

static int testTapTrouble()
{
    using namespace LoopbackFifo;
    const double block = 256.0 / 96000.0;
    int failures = 0;
    const auto expect = [&failures] (const char* what, bool ok)
    {
        std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what);
        failures += ok ? 0 : 1;
    };

    expect ("callbacks on time, or jittering, miss no blocks", missedBlocks (block, block) == 0 && missedBlocks (1.5 * block, block) == 0);
    expect ("starting two or three blocks apart, they miss one or two", missedBlocks (2.0 * block, block) == 1 && missedBlocks (3.0 * block, block) == 2);
    expect ("drops with no blocks missed are the tap's trouble", isTapTrouble (150, 0, 2500));
    expect ("and with only a few missed", isTapTrouble (150, 20, 2500));
    expect ("but not while Curve misses every other block", ! isTapTrouble (157, 470, 2500));
    expect ("nor is a drop now and then", ! isTapTrouble (9, 0, 1000) && ! isTapTrouble (12, 0, 10000));
    return failures;
}

// However far behind the node gets, what the ring gives it at once fits: the FIFO never fills, so
// nothing is lost without the crossfade of a drop. The ring gives half its frames at most, or else
// starts again from the newest (LoopbackRing::Reader)
int testNeverFull()
{
    std::mt19937 rng (3);
    const int sizes[] { 16, 32, 64, 100, 128, 256, 480, 512, 1024, 2048, 4096 };
    const auto oneOf = [&] { return sizes[rng() % std::size (sizes)]; };
    int fullest = 0, ready = 0;
    bool primed = false;

    for (int i = 0; i < 4000000; ++i)
    {
        const int block = oneOf(), chunk = oneOf();
        const int limit = LoopbackRing::capacity / 2;
        ready += rng() % 3 == 0 ? limit : std::min (limit, (int) (rng() % 4) * chunk);
        fullest = std::max (fullest, ready);

        const int minCushion = rng() % 2 == 0 ? 240 : 960;     // 5 ms at 48 and 192 kHz
        const auto p = LoopbackFifo::plan (ready, primed, block, chunk, capacity, minCushion);
        ready -= p.drop + p.read;
        primed = p.primed;
    }

    const bool ok = fullest <= capacity - 1;    // a FIFO holds one less than its size
    std::printf ("%-4s %-44s at most %d of %d\n", ok ? "ok" : "FAIL", "never full, with sizes up to 4096", fullest, capacity - 1);
    return ok ? 0 : 1;
}

// The node's channels as its layout changes: each cleared once, before it can be used, and never
// again, as the audio thread may be using it
int testPreparedChannels()
{
    LoopbackFifo::PreparedChannels channels;
    std::vector<int> cleared;
    bool usableTooSoon = false;

    const auto prepare = [&] (int n)
    {
        channels.prepare (n, [&] (int ch)
        {
            usableTooSoon |= ch < channels.get();
            cleared.push_back (ch);
        });
        return channels.get();
    };

    const bool ok = channels.get() == 0 && prepare (0) == 0 && prepare (2) == 2 && prepare (2) == 2
                    && prepare (6) == 6 && prepare (1) == 6 && prepare (6) == 6
                    && cleared == std::vector<int> { 0, 1, 2, 3, 4, 5 } && ! usableTooSoon;
    std::printf ("%-4s %-44s\n", ok ? "ok" : "FAIL", "channels cleared once, before they're used");
    return ok ? 0 : 1;
}

int main()
{
    constexpr double jitter = 48.0; // 1 ms at 48 kHz on each thread

    // Equal sizes keep the levels they always had: 2 blocks to start, up to 4 buffered
    {
        const auto lv = LoopbackFifo::levels (128, 128, capacity);
        const bool ok = lv.prime == 256 && lv.maxCushion == 512 && lv.dropTo == 256;
        std::printf ("%-4s %-44s prime %d  max %d  dropTo %d\n", ok ? "ok" : "FAIL", "levels unchanged for equal sizes", lv.prime, lv.maxCushion, lv.dropTo);
        failures += ok ? 0 : 1;
    }

    // The bug: the old levels fail once the tap's chunks are much larger than Curve's block
    {
        const auto r = simulate (1024, 128, jitter, true);
        check ("old levels, tap 1024 / Curve 128 (reproduces)", r.discarded > 0.5, r);
    }
    {
        const auto r = simulate (512, 64, jitter, true);
        check ("old levels, tap 512 / Curve 64 (reproduces)", r.discarded > 0.5, r);
    }

    // The new levels play every frame for any combination, larger or smaller tap chunks
    const int sizes[] = { 32, 64, 128, 256, 512, 1024 };
    for (int tapChunk : sizes)
    {
        for (int block : sizes)
        {
            char name[64];
            std::snprintf (name, sizeof (name), "tap %4d / Curve %4d", tapChunk, block);
            const auto r = simulate (tapChunk, block, jitter, false);
            check (name, clean (r), r);
        }
    }

    // A driver that delivers uneven chunks around the requested size
    {
        std::mt19937 rng (7);
        int ready = 0, maxReady = 0;
        bool primed = false;
        long silenced = 0, discarded = 0;
        int lastChunk = 0;
        double nextPush = 0.0, nextRead = 0.0;

        for (int i = 0; i < 200000; ++i)
        {
            if (nextPush <= nextRead)
            {
                lastChunk = 480 + (int) (rng() % 65); // 480..544, averaging 512
                ready += lastChunk;
                maxReady = std::max (maxReady, ready);
                nextPush += lastChunk;
            }
            else
            {
                const auto p = LoopbackFifo::plan (ready, primed, 128, lastChunk, capacity);
                ready -= p.drop + p.read;
                primed = p.primed;
                if (nextRead > sampleRate)
                {
                    silenced += 128 - p.read;
                    discarded += p.drop;
                }
                nextRead += 128;
            }
        }

        const bool ok = silenced == 0 && discarded == 0;
        std::printf ("%-4s %-44s discarded %ld  silenced %ld frames\n", ok ? "ok" : "FAIL", "uneven tap chunks / Curve 128", discarded, silenced);
        failures += ok ? 0 : 1;
    }

    // Missed callbacks, as in a log at 64 samples / 96 kHz: Curve overloaded after a restart and
    // CoreAudio skipped 20 of its cycles within 2 s. Each leaves a block more in the FIFO.
    {
        auto missedCallbacks = [] (int minCushion, int& firstDropAfterMiss)
        {
            constexpr int block = 64, rate = 96000;
            int ready = 0, drops = 0, misses = 0, maxReady = 0;
            bool primed = false;
            firstDropAfterMiss = 0;

            for (long cycle = 0; cycle < 5L * rate / block; ++cycle)
            {
                ready += block; // the tap, every cycle

                const bool inBurst = cycle >= rate / block && cycle < 3L * rate / block;
                if (inBurst && cycle % 150 == 0)
                {
                    ++misses;
                    continue; // Curve's callback skipped
                }

                const auto p = LoopbackFifo::plan (ready, primed, block, block, capacity, minCushion);
                ready -= p.drop + p.read;
                primed = p.primed;
                maxReady = std::max (maxReady, ready + p.read);

                if (p.drop > 0 && ++drops == 1)
                    firstDropAfterMiss = misses;
            }

            return drops;
        };

        int oldFirst = 0, newFirst = 0;
        const int oldDrops = missedCallbacks (0, oldFirst);
        const int newDrops = missedCallbacks (480, newFirst); // 5 ms at 96 kHz
        // Room for about 5 extra blocks after each drop, instead of 2
        const bool ok = oldDrops >= 5 && newDrops <= oldDrops / 2 && newFirst >= 5;
        std::printf ("%-4s %-44s drops %d -> %d (first after %d -> %d misses)\n", ok ? "ok" : "FAIL",
                     "20 missed callbacks, 5 ms headroom", oldDrops, newDrops, oldFirst, newFirst);
        failures += ok ? 0 : 1;
    }

    // The 5 ms headroom changes nothing at larger blocks, where the levels already exceed it
    {
        const auto lv = LoopbackFifo::levels (256, 256, capacity, 480);
        const bool ok = lv.prime == 512 && lv.maxCushion == 1024;
        std::printf ("%-4s %-44s prime %d  max %d\n", ok ? "ok" : "FAIL", "headroom unchanged at 256 samples", lv.prime, lv.maxCushion);
        failures += ok ? 0 : 1;
    }

    // A drop over a 440 Hz sine, read in 64-frame blocks: a hard cut steps the waveform, the
    // crossfade (2 ms, spanning several blocks) doesn't
    {
        constexpr int rate = 96000, block = 64, drop = 192, fadeLength = 192;
        std::vector<float> ring ((size_t) capacity);
        for (int i = 0; i < capacity; ++i)
            ring[(size_t) i] = (float) std::sin (2.0 * 3.14159265358979323846 * 440.0 * i / rate);

        auto largestStep = [&] (bool crossfade)
        {
            LoopbackFifo::Crossfade fade;
            int position = 1000;
            float previous = ring[(size_t) position - 1], largest = 0.0f;
            std::vector<float> out (block);

            for (int b = 0; b < 20; ++b)
            {
                if (b == 5)
                {
                    if (crossfade)
                        fade.start (position, fadeLength);
                    position += drop;
                }

                for (int i = 0; i < block; ++i)
                    out[(size_t) i] = ring[(size_t) ((position + i) % capacity)];

                if (fade.isActive())
                {
                    fade.apply (out.data(), ring.data(), capacity, block);
                    fade.advance (block);
                }

                for (float s : out)
                {
                    largest = std::max (largest, std::abs (s - previous));
                    previous = s;
                }
                position += block;
            }

            return largest;
        };

        const float natural = (float) (2.0 * 3.14159265358979323846 * 440.0 / rate);
        const float cut = largestStep (false), faded = largestStep (true);
        const bool ok = cut > 10.0f * natural && faded < 2.0f * natural;
        std::printf ("%-4s %-44s largest step: cut %.4f, crossfaded %.4f (sine alone %.4f)\n",
                     ok ? "ok" : "FAIL", "crossfade removes the step at a drop", cut, faded, natural);
        failures += ok ? 0 : 1;
    }

    // A real backlog (e.g. Curve's thread stalled) is still trimmed back down
    {
        const auto p = LoopbackFifo::plan (8000, true, 128, 128, capacity);
        const bool ok = p.drop == 8000 - 256 && p.read == 128 && ! p.underrun;
        std::printf ("%-4s %-44s drop %d  read %d\n", ok ? "ok" : "FAIL", "backlog trimmed to 2 blocks", p.drop, p.read);
        failures += ok ? 0 : 1;
    }

    failures += testTapTrouble();
    failures += testNeverFull();
    failures += testPreparedChannels();

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
