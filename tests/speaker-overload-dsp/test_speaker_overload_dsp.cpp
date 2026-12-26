/*  The IR Loader's Overload: bit for bit its input when off; the harmonics the measured speaker has;
    nearly nothing when quiet or in the highs; no aliasing, steady part or clicks; and safe with
    anything. */

#include "../../Source/Plugins/SpeakerOverloadDsp.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

using namespace SpeakerOverloadDsp;
static int failures = 0;

static void check (const char* what, bool ok, double value = 0.0)
{
    std::printf ("%s %s (%.4g)\n", ok ? "  ok  " : "FAILED", what, value);
    failures += ok ? 0 : 1;
}

static double levelAt (const std::vector<float>& y, double hz, double rate)
{
    double re = 0.0, im = 0.0;
    for (size_t n = 0; n < y.size(); ++n)
    {
        re += y[n] * std::cos (2.0 * pi * hz * (double) n / rate);
        im += y[n] * std::sin (2.0 * pi * hz * (double) n / rate);
    }
    return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / (double) y.size() + 1.0e-12);
}

/** A second of a tone, once it's settled. */
static std::vector<float> tone (double hz, double level, double amount, double rate = 48000.0)
{
    Speaker s;
    s.prepare (rate);
    s.setAmount (amount);
    s.reset();
    std::vector<float> y;
    for (int n = 0; n < 2 * (int) rate; ++n)
    {
        const float v = s.process ((float) (level * std::sin (2.0 * pi * hz * n / rate)));
        if (n >= (int) rate)
            y.push_back (v);
    }
    return y;
}

int main()
{
    std::mt19937 random (1);
    std::uniform_real_distribution<float> uniform (-1.0f, 1.0f);
    {
        Speaker s;
        s.prepare (48000.0);
        bool same = true;
        for (int n = 0; n < 48000; ++n) { const float x = uniform (random); same = same && s.process (x) == x; }
        check ("off: its input, bit for bit", same && s.isOff());
        s.setAmount (1.0);
        for (int n = 0; n < 48000; ++n) s.process (uniform (random));
        s.setAmount (0.0);
        for (int n = 0; n < 48000; ++n) s.process (uniform (random));
        same = s.isOff();
        for (int n = 0; n < 4800; ++n) { const float x = uniform (random); same = same && s.process (x) == x; }
        check ("and again once it's turned off", same);
    }
    {
        // At its rated power, against the paper's table 1. What a cabinet does to each harmonic is added,
        // from its figure 15
        const auto cabinet = [] (double hz)
        {
            const double f[] = { 50, 70, 100, 140, 200, 300, 400, 600, 800 }, g[] = { 12, 22, 28, 33, 39, 39, 40, 41, 40 };
            int i = 0;
            while (i < 7 && hz > f[i + 1]) ++i;
            return g[i] + (g[i + 1] - g[i]) * std::log (hz / f[i]) / std::log (f[i + 1] / f[i]);
        };
        struct Row { double hz, second, third, within; };
        for (const auto& r : { Row { 70, -11, -13, 8 }, Row { 100, -27, -29, 7 }, Row { 140, -36, -47, 8 }, Row { 200, -40, -49, 8 } })
        {
            const auto y = tone (r.hz, 1.0, 0.25);
            const double first = levelAt (y, r.hz, 48000.0) + cabinet (r.hz);
            const double second = levelAt (y, 2 * r.hz, 48000.0) + cabinet (2 * r.hz) - first;
            const double third = levelAt (y, 3 * r.hz, 48000.0) + cabinet (3 * r.hz) - first;
            std::printf ("       %.0f Hz: 2nd %.1f dB, measured %.0f; 3rd %.1f dB, measured %.0f\n", r.hz, second, r.second, third, r.third);
            check ("as measured", std::abs (second - r.second) < r.within && std::abs (third - r.third) < r.within, second);
        }
    }
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        const double a = levelAt (tone (90.0, 1.0, 0.5, rate), 270.0, rate), b = levelAt (tone (90.0, 1.0, 0.5), 270.0, 48000.0);
        check ("the same at another sample rate (dB)", std::abs (a - b) < 0.3, a - b);
    }
    {
        const auto quiet = tone (100.0, 0.01, 0.25);
        check ("quiet: clean (dB)", levelAt (quiet, 200.0, 48000.0) + 40.0 < -60.0, levelAt (quiet, 200.0, 48000.0) + 40.0);
        const auto high = tone (2000.0, 1.0, 1.0);
        check ("highs: clean, at its most (dB)", levelAt (high, 4000.0, 48000.0) < -50.0, levelAt (high, 4000.0, 48000.0));
        const auto low = tone (82.0, 1.0, 1.0);
        double mean = 0.0;
        for (float v : low) mean += v / (double) low.size();
        check ("no steady part", std::abs (mean) < 1.0e-3, mean);
        check ("lows are held back at its most (dB)", levelAt (low, 82.0, 48000.0) < -3.0, levelAt (low, 82.0, 48000.0));
        // Between the harmonics of 997 Hz at its most is only what folded back
        const auto y = tone (997.0, 1.0, 1.0);
        double rest = -300.0;
        for (double hz = 40.0; hz < 20000.0; hz += 37.0)
            if (std::abs (std::remainder (hz, 997.0)) > 5.0)
                rest = std::max (rest, levelAt (y, hz, 48000.0));
        check ("nothing folds back (dB)", rest < -90.0, rest);
    }
    {
        // Turned from off to full and back during a low tone: no more in the highs than the tone at full has
        Speaker s;
        s.prepare (48000.0);
        double click = 0.0, steady = 0.0, p1 = 0.0, p2 = 0.0, p3 = 0.0;
        for (int n = 0; n < 48000 * 4; ++n)
        {
            if (n == 48000) s.setAmount (1.0);
            if (n == 144000) s.setAmount (0.0);
            const double v = s.process ((float) (0.5 * std::sin (2.0 * pi * 60.0 * n / 48000.0)));
            const double third = std::abs (v - 3.0 * p1 + 3.0 * p2 - p3);
            p3 = p2; p2 = p1; p1 = v;
            if (n > 100) (n > 72000 && n < 140000 ? steady : click) = std::max (n > 72000 && n < 140000 ? steady : click, third);
        }
        check ("turned up and down: no clicks", click < 1.5 * steady, click / steady);
    }
    {
        Speaker s;
        s.prepare (48000.0);
        s.setAmount (1.0);
        float most = 0.0f;
        for (int n = 0; n < 480000; ++n)
            most = std::max (most, std::abs (s.process ((n / 300) % 2 == 0 ? 10.0f : -10.0f)));
        for (int n = 0; n < 480000; ++n)
            s.process (0.0f);
        check ("far too loud: finite, and settles", std::isfinite (most) && std::abs (s.process (0.0f)) < 1.0e-6f, most);
        const auto from = std::chrono::steady_clock::now();
        float sum = 0.0f;
        for (int n = 0; n < 480000; ++n) sum += s.process (0.5f * uniform (random));
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count();
        check ("10 s takes little (ms, sanitized)", ms < 500.0 && std::isfinite (sum), ms);
    }
    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
