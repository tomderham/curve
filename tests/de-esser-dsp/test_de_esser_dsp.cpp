// Checks the de-esser on a made-up voice, vowels (a buzz under 3 kHz) with bursts of "s" (noise above
// 5 kHz): the "s" turned down and the vowels left alone; by the same amount however loud the voice;
// never by more than Reduction; Split and Wide; how fast it moves; nothing changed with nothing to
// turn down, or bypassed; both channels together; no clicks; the same output whatever the block size;
// finite at the extremes; and its cost.
// Build and run: tests/de-esser-dsp/run.sh

#include "../../Source/Plugins/DeEsserDsp.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <vector>

using namespace DeEsserDsp;

namespace
{
int failures = 0;
constexpr double rate = 48000.0;
using Mono = std::vector<float>;
using Change = std::function<void (Controls&, double)>;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

Mono run (Controls c, Mono x, int block = 256, const Change& change = {}, double sampleRate = rate, double* most = nullptr)
{
    DeEsser d;
    d.setControls (c);
    d.prepare (sampleRate, 1);
    for (size_t start = 0; start < x.size(); start += (size_t) block)
    {
        if (change)
        {
            change (c, (double) start / sampleRate);
            d.setControls (c);
        }
        float* data[] = { x.data() + start };
        d.process (data, 1, (int) std::min ((size_t) block, x.size() - start));
        if (most != nullptr)
            *most = std::max (*most, d.gainReductionDb());
    }
    return x;
}

/** Vowels of 0.4 s and an "s" of 0.12 s after each, by turns; either can be left out. */
constexpr double cycleSeconds = 0.52, vowelSeconds = 0.4;

Mono voice (double seconds, double level, double essLevel, bool vowels = true)
{
    std::mt19937 random (11);
    std::normal_distribution<double> white (0.0, 1.0);
    Biquad high1, high2;
    high1.setHighPass (5500.0, 0.707, rate);
    high2 = high1;
    Mono x ((size_t) (seconds * rate));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / rate, at = std::fmod (t, cycleSeconds);
        double buzz = 0.0;
        for (int h = 1; h * 180.0 < 3000.0; ++h)
            buzz += std::sin (2.0 * pi * 180.0 * h * t) / h;
        const double ess = high2.process (high1.process (white (random)));
        const auto window = [] (double from, double length) { return from < 0.0 || from > length ? 0.0 : std::min ({ 1.0, from / 0.01, (length - from) / 0.01 }); };
        x[i] = (float) (level * ((vowels ? 0.8 * buzz * window (at, vowelSeconds) : 0.0) + essLevel * ess * window (at - vowelSeconds, cycleSeconds - vowelSeconds)));
    }
    return x;
}

/** The level in dB over the middle of every vowel, or every "s", from the third on. */
double levelOf (const Mono& x, bool ess)
{
    double sum = 0.0;
    size_t n = 0;
    for (size_t i = (size_t) (2.0 * cycleSeconds * rate); i < x.size(); ++i)
    {
        const double at = std::fmod ((double) i / rate, cycleSeconds);
        if (ess ? at > vowelSeconds + 0.03 && at < cycleSeconds - 0.03 : at > 0.15 && at < vowelSeconds - 0.05)
        {
            sum += (double) x[i] * x[i];
            ++n;
        }
    }
    return 10.0 * std::log10 (std::max (sum / (double) std::max<size_t> (n, 1), 1e-20));
}
}

int main()
{
    std::printf ("A voice\n");
    const auto sung = voice (5.0, 0.1, 0.8);
    {
        const auto out = run ({}, sung);
        checkRange ("Defaults: the \"s\" (dB)", levelOf (out, true) - levelOf (sung, true), -8.0, -4.5);
        checkRange ("Defaults: the vowels (dB)", levelOf (out, false) - levelOf (sung, false), -0.15, 0.02);

        const double reference = levelOf (out, true) - levelOf (sung, true);
        for (double level : { 0.02, 0.5 })
        {
            const auto in = voice (5.0, level, 0.8);
            char name[80];
            std::snprintf (name, sizeof name, "The same voice %+.0f dB: the \"s\", re before (dB)", 20.0 * std::log10 (level / 0.1));
            checkRange (name, levelOf (run ({}, in), true) - levelOf (in, true) - reference, -0.1, 0.1);
        }

        const auto soft = voice (5.0, 0.1, 0.06);
        checkRange ("A soft \"s\" is left alone (dB)", levelOf (run ({}, soft), true) - levelOf (soft, true), -0.5, 0.01);

        double most = 0.0;
        Controls c;
        c.sensitivity = 1.0;
        run (c, voice (3.0, 0.1, 3.0), 256, {}, rate, &most);
        checkRange ("Sensitivity 100%, a fierce \"s\": the most reduction (dB)", most, 7.5, 8.0);
        c = {};
        c.sensitivity = 0.0;
        checkRange ("Sensitivity 0: the \"s\" (dB)", levelOf (run (c, sung), true) - levelOf (sung, true), -7.0, -2.0);
        c = {};
        c.reductionDb = 16.0;
        c.sensitivity = 0.8;
        checkRange ("Reduction 16 dB, Sensitivity 80%: the \"s\" (dB)", levelOf (run (c, sung), true) - levelOf (sung, true), -16.0, -11.0);
    }

    std::printf ("\nBright vowels, and Listen\n");
    {
        // Vowels with highs 16 dB under them, which are over the limit from the voice's level at 75%
        auto bright = voice (5.0, 0.1, 0.0);
        const auto s = voice (5.0, 0.1, 0.8, false);
        const double lift = gainFor (levelOf (bright, false) - levelOf (s, true) - 16.0);
        const size_t shift = (size_t) (vowelSeconds * rate);
        const auto plain = bright;
        for (int part = 0; part < 4; ++part)
            for (size_t i = shift; i < bright.size(); ++i)
            {
                const size_t to = i - shift + (size_t) (part * 0.1 * rate);
                if (std::fmod ((double) i / rate, cycleSeconds) > vowelSeconds && to < bright.size())
                    bright[to] += (float) (lift * s[i]);
            }
        for (size_t i = 0; i < bright.size(); ++i)
            bright[i] += s[i];
        Controls c;
        c.sensitivity = 0.75;
        c.mode = wide;
        const auto out = run (c, bright);
        checkRange ("Sensitivity 75%: bright vowels (dB)", levelOf (out, false) - levelOf (bright, false), -0.6, 0.05);
        checkRange ("Sensitivity 75%: the \"s\" between them (dB)", levelOf (out, true) - levelOf (bright, true), -8.1, -6.0);

        c = {};
        const auto done = run (c, sung);
        c.listen = true;
        const auto heard = run (c, sung);
        double off = 0.0;
        for (size_t i = 0; i < sung.size(); ++i)
            off = std::max (off, (double) std::abs (sung[i] - done[i] - heard[i]));
        checkRange ("Listen: what's taken away, the largest difference", off, 0.0, 1e-6);
        checkRange ("Listen: the vowels, re the \"s\" (dB)", levelOf (heard, false) - levelOf (heard, true), -300.0, -35.0);
    }

    std::printf ("\nSplit and Wide\n");
    {
        // A 1 kHz tone held under the "s": Split leaves it, Wide turns it down too. The tone is part
        // of the voice's level, so the "s" is fierce
        auto in = voice (4.0, 0.1, 4.0, false);
        Mono tone (in.size());
        for (size_t i = 0; i < tone.size(); ++i)
        {
            tone[i] = (float) (0.05 * std::sin (2.0 * pi * 1000.0 * (double) i / rate));
            in[i] += tone[i];
        }
        const auto toneIn = [&] (const Mono& x)
        {
            Biquad p1, p2;
            p1.setLowPass (1500.0, 0.707, rate);
            p2 = p1;
            auto y = x;
            for (auto& v : y)
                v = (float) p2.process (p1.process (v));
            return levelOf (y, true);
        };
        Controls c;
        c.sensitivity = 0.8;
        const double before = toneIn (in), splitDb = toneIn (run (c, in)) - before;
        c.mode = wide;
        const double wideDb = toneIn (run (c, in)) - before;
        checkRange ("Split: 1 kHz during an \"s\" (dB)", splitDb, -0.6, 0.3);
        checkRange ("Wide: 1 kHz during an \"s\" (dB)", wideDb, -8.5, -6.5);
        checkRange ("The picture's shelf: far above (dB)", shelfDb (20000.0, 5500.0, -8.0), -8.1, -7.7);
        checkRange ("The picture's shelf: at Frequency (dB)", shelfDb (5500.0, 5500.0, -8.0), -7.0, -5.0);
        checkRange ("The picture's shelf: 1 kHz (dB)", shelfDb (1000.0, 5500.0, -8.0), -0.2, 0.1);

        // The shelf itself, held at 8 dB down, against the picture
        for (double hz : { 1000.0, 4125.0, 5500.0, 9000.0 })
        {
            Shelf shelf;
            const double g0 = std::tan (pi * shelfHz (5500.0) / rate), root = std::sqrt (gainFor (-8.0));
            double peak = 0.0;
            for (int i = 0; i < 24000; ++i)
            {
                const double y = shelf.process (std::sin (2.0 * pi * hz * i / rate), g0, root);
                if (i > 12000)
                    peak = std::max (peak, std::abs (y));
            }
            char name[80];
            std::snprintf (name, sizeof name, "The shelf at %.0f Hz, re its picture (dB)", hz);
            checkRange (name, dbOf (peak) - shelfDb (hz, 5500.0, -8.0), -0.3, 0.3);
        }
    }

    std::printf ("\nIn use\n");
    {
        const auto vowels = voice (3.0, 0.2, 0.0);
        const auto out = run ({}, vowels);
        checkRange ("Vowels alone: the same, to the bit", out == vowels ? 1.0 : 0.0, 1.0, 1.0);
        Controls off;
        off.active = false;
        checkRange ("Bypassed: the same, to the bit", run (off, sung) == sung ? 1.0 : 0.0, 1.0, 1.0);
        checkRange ("Silence stays silent", levelOf (run ({}, Mono (96000)), false), -300.0, -190.0);

        const auto a = run ({}, sung, 64), b = run ({}, sung, 511);
        checkRange ("The same whatever the block size", a == b ? 1.0 : 0.0, 1.0, 1.0);

        // Both sides move together: an "s" on the left alone turns the right down by as much
        DeEsser d;
        d.prepare (rate, 2);
        Controls c;
        c.mode = wide;
        d.setControls (c);
        d.reset();
        auto left = sung;
        Mono right (sung.size());
        for (size_t i = 0; i < right.size(); ++i)
            right[i] = (float) (0.05 * std::sin (2.0 * pi * 500.0 * (double) i / rate));
        const auto before = right;
        float* data[] = { left.data(), right.data() };
        d.process (data, 2, (int) left.size());
        checkRange ("Stereo: the right during the left's \"s\", less the left's (dB)",
                    (levelOf (right, true) - levelOf (before, true)) - (levelOf (left, true) - levelOf (sung, true)), -0.5, 0.5);

        // How quickly: the time to 63% of the most reduction as an "s" starts, and back after it
        DeEsser timed;
        timed.prepare (rate, 1);
        c = {};
        timed.setControls (c);
        timed.reset();
        const auto fierce = voice (2.2, 0.1, 3.0);
        double down = -1.0, back = -1.0;
        const double start = 3.0 * cycleSeconds + vowelSeconds, end = 4.0 * cycleSeconds - 0.005;
        for (size_t i = 0; i + 24 <= fierce.size(); i += 24)
        {
            float piece[24];
            std::copy (fierce.begin() + (long) i, fierce.begin() + (long) i + 24, piece);
            float* p[] = { piece };
            timed.process (p, 1, 24);
            const double t = (double) (i + 24) / rate;
            if (t > start && down < 0.0 && timed.gainReductionDb() > 0.63 * 8.0) down = 1000.0 * (t - start);
            if (t > end && back < 0.0 && timed.gainReductionDb() < 0.37 * 8.0)   back = 1000.0 * (t - end);
        }
        checkRange ("An \"s\" that fades in over 10 ms: down after (ms)", down, 0.2, 5.0);
        checkRange ("Back up after it (ms)", back, 25.0, 80.0);

        Mono tone ((size_t) (3.0 * rate));
        for (size_t i = 0; i < tone.size(); ++i)
            tone[i] = (float) (0.3 * std::sin (2.0 * pi * 300.0 * (double) i / rate));
        const auto switched = run ({}, tone, 256, [] (Controls& k, double t)
        {
            const bool odd = (int) (t * 10.0) % 2 != 0;
            k.active = ! odd;
            k.mode = (int) (t * 7.0) % 2;
            k.frequencyHz = odd ? 2000.0 : 12000.0;
            k.sensitivity = odd ? 1.0 : 0.0;
        });
        double step = 0.0;
        for (size_t i = 1; i < tone.size(); ++i)
            step = std::max (step, (double) std::abs (switched[i] - switched[i - 1]));
        checkRange ("Every control switched on a 300 Hz tone: biggest step, re its own", step / (0.3 * 2.0 * pi * 300.0 / rate), 0.9, 1.1);

        for (double sampleRate : { 16000.0, 44100.0, 192000.0 })
        {
            std::mt19937 random (3);
            std::uniform_real_distribution<float> any (-8.0f, 8.0f);
            Mono wild ((size_t) sampleRate);
            for (auto& v : wild)
                v = any (random);
            wild[50] = std::numeric_limits<float>::quiet_NaN();
            wild[90] = std::numeric_limits<float>::infinity();
            Controls e;
            e.sensitivity = 1.0;
            e.reductionDb = 20.0;
            e.frequencyHz = 12000.0;
            double biggest = 0.0;
            for (float v : run (e, wild, 512, {}, sampleRate))
                biggest = std::isfinite (v) ? std::max (biggest, (double) std::abs (v)) : 1.0e9;
            char name[80];
            std::snprintf (name, sizeof name, "Loud noise at %.1f kHz: finite, biggest sample", sampleRate / 1000.0);
            checkRange (name, biggest, 0.0, 16.0);
        }

        const auto longer = voice (10.0, 0.1, 0.8);
        const auto begin = std::chrono::steady_clock::now();
        run ({}, longer);
        std::printf ("     %-66s %10.4f\n", "Cost, sanitized (% of a core at 48 kHz, one channel)",
                     10.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count());
    }

    std::printf (failures == 0 ? "\nAll de-esser tests passed\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
