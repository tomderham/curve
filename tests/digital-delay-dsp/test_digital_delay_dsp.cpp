// Tests for DigitalDelayDsp: echo times for each model and rate; levels, with Drive; each model's
// band and noise; feedback, and the repeats darkening; Stereo, Ping-Pong and Multi-Tap; Hold;
// changing Time (a glide for 12-bit, a crossfade otherwise) without clicks; Mix; stability;
// sleeping; switching Model; Reverse; Filter Sweep; cost.

#include "../../Source/Plugins/DigitalDelayDsp.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

using namespace DigitalDelayDsp;

namespace
{
int failures = 0;

void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-70s %10.4f (expected %.4f to %.4f)\n", ok ? "ok  " : "FAIL", what, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkTrue (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

struct Stereo { std::vector<float> left, right; };

using Change = std::function<void (Delay&, Controls&, double)>;

/** Runs a signal through a fresh delay in uneven blocks; change(d, c, t) may alter the controls. */
Stereo run (const Controls& c, const Stereo& in, double rate, bool monoInput = true, Change change = nullptr)
{
    Delay d;
    d.setControls (c);
    d.prepare (rate);
    Stereo s = in;
    Controls k = c;
    const int sizes[] { 512, 64, 333, 1, 128 };
    size_t at = 0;
    for (int block = 0; at < s.left.size(); ++block)
    {
        const auto n = std::min<size_t> (s.left.size() - at, (size_t) sizes[block % 5]);
        if (change)
            change (d, k, (double) at / rate);
        d.process (s.left.data() + at, s.right.data() + at, monoInput, (int) n);
        at += n;
    }
    return s;
}

Stereo silenceOf (double rate, double seconds)
{
    const auto n = (size_t) (rate * seconds);
    return { std::vector<float> (n, 0.0f), std::vector<float> (n, 0.0f) };
}

Stereo impulse (double rate, double seconds, float level = 0.5f)
{
    auto s = silenceOf (rate, seconds);
    s.left[(size_t) (0.01 * rate)] = level;
    return s;
}

Stereo tone (double rate, double seconds, double hz, float level, double until = 1e9)
{
    auto s = silenceOf (rate, seconds);
    for (size_t n = 0; n < s.left.size() && (double) n / rate < until; ++n)
        s.left[n] = level * (float) std::sin (2.0 * pi * hz * (double) n / rate);
    return s;
}

Controls wetOnly (int model, double time = 0.1)
{
    Controls c;
    c.model = model;
    c.timeSeconds = time;
    c.feedback = 0.0;
    c.mix = 1.0;
    return c;
}

double rms (const std::vector<float>& x, double rate, double from, double to)
{
    double sum = 0.0;
    const auto a = (size_t) (from * rate), b = std::min (x.size(), (size_t) (to * rate));
    for (size_t n = a; n < b; ++n)
        sum += (double) x[n] * x[n];
    return std::sqrt (sum / (double) std::max<size_t> (1, b - a));
}

double db (double x)    { return 20.0 * std::log10 (std::max (x, 1e-12)); }

/** Where the energy of what comes out between from and to is centered, in seconds. */
double centroid (const std::vector<float>& x, double rate, double from, double to)
{
    double sum = 0.0, weighted = 0.0;
    for (size_t n = (size_t) (from * rate); n < std::min (x.size(), (size_t) (to * rate)); ++n)
    {
        const double e = (double) x[n] * x[n];
        sum += e;
        weighted += e * (double) n / rate;
    }
    return sum > 0.0 ? weighted / sum : -1.0;
}

/** The level of one frequency in a stretch (Hann-windowed DFT), re a full-scale sine. */
double levelAt (const std::vector<float>& x, double rate, double from, double seconds, double hz)
{
    const auto a = (size_t) (from * rate), n = (size_t) (seconds * rate);
    double re = 0.0, im = 0.0, wsum = 0.0;
    for (size_t i = 0; i < n && a + i < x.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) n);
        const double p = 2.0 * pi * hz * (double) (a + i) / rate;
        re += w * x[a + i] * std::cos (p);
        im += w * x[a + i] * std::sin (p);
        wsum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

/** The worst of a tone's harmonics to fold back under 16 kHz, re the tone, in the last second. hz is
    whole, so that they land on whole Hz. */
double foldedBack (const std::vector<float>& x, int rate, int hz)
{
    const auto level = [&] (int at)
    {
        double re = 0.0, im = 0.0;
        for (int n = 0; n < rate; ++n)
        {
            const double p = 2.0 * pi * (double) ((long long) n * at % rate) / rate;
            const double v = (double) x[x.size() - (size_t) rate + (size_t) n];
            re += v * std::cos (p);
            im += v * std::sin (p);
        }
        return std::sqrt (re * re + im * im);
    };
    double worst = 0.0;
    for (int h = 2; h <= 60; ++h)
    {
        const int at = std::min (h * hz % rate, rate - h * hz % rate);
        if (h * hz > rate / 2 && at > 20 && at < 16000 && at % hz != 0)
            worst = std::max (worst, level (at));
    }
    return db (worst / level (hz));
}

const char* modelName (int m)    { return m == twelveBit ? "12-bit" : m == sixteenBit ? "16-bit" : "Clean"; }

bool finiteAndBelow (const Stereo& s, float limit)
{
    for (size_t n = 0; n < s.left.size(); ++n)
        if (! std::isfinite (s.left[n]) || ! std::isfinite (s.right[n]) || std::abs (s.left[n]) > limit || std::abs (s.right[n]) > limit)
            return false;
    return true;
}

double largestStep (const std::vector<float>& x, double rate, double from, double to)
{
    double step = 0.0;
    for (size_t n = (size_t) (from * rate) + 1; n < std::min (x.size(), (size_t) (to * rate)); ++n)
        step = std::max (step, (double) std::abs (x[n] - x[n - 1]));
    return step;
}
}

int main()
{
    std::printf ("Echo time (ms from the set time)\n");
    for (int model : { twelveBit, sixteenBit, clean })
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (double time : { 0.005, 0.1, 0.9, 3.0 })
            {
                const auto out = run (wetOnly (model, time), impulse (rate, time + 0.2), rate);
                const double at = centroid (out.left, rate, 0.01 + time - 0.004, 0.01 + time + 0.004) - 0.01;
                char name[96];
                std::snprintf (name, sizeof name, "%s at %.0f kHz, %.0f ms", modelName (model), rate / 1000.0, time * 1000.0);
                checkRange (name, (at - time) * 1000.0, -0.1, 0.1);
            }

    std::printf ("\nLevel (a 1 kHz tone's echo, dB)\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        char name[96];
        const auto out = run (wetOnly (model, 0.1), tone (48000.0, 1.0, 1000.0, 0.1f), 48000.0);
        std::snprintf (name, sizeof name, "%s, -20 dBFS", modelName (model));
        checkRange (name, db (rms (out.left, 48000.0, 0.5, 0.9) / (0.1 / std::sqrt (2.0))), -0.3, 0.3);
        checkRange ("  the same on the right", db (rms (out.right, 48000.0, 0.5, 0.9) / (0.1 / std::sqrt (2.0))), -0.3, 0.3);

        const auto harmonic = [] (const Stereo& o, int k)
        {
            return db (levelAt (o.left, 48000.0, 0.5, 0.4, 1000.0 * k) / levelAt (o.left, 48000.0, 0.5, 0.4, 1000.0));
        };
        auto c = wetOnly (model, 0.1);
        const auto clean0 = run (c, tone (48000.0, 1.0, 1000.0, 0.5f), 48000.0);
        std::snprintf (name, sizeof name, "%s, Drive 0, -6 dBFS: 2nd harmonic (dB)", modelName (model));
        checkRange (name, harmonic (clean0, 2), -300.0, -80.0);

        c.driveDb = 12.0;
        const auto some = run (c, tone (48000.0, 1.0, 1000.0, 0.25f), 48000.0);
        std::snprintf (name, sizeof name, "%s, Drive +12 dB, -12 dBFS: 2nd harmonic (dB)", modelName (model));
        checkRange (name, harmonic (some, 2), -40.0, -12.0);
        std::snprintf (name, sizeof name, "%s, Drive +12 dB, -12 dBFS: 3rd harmonic (dB)", modelName (model));
        checkRange (name, harmonic (some, 3), -40.0, -8.0);
        std::snprintf (name, sizeof name, "%s, Drive +12 dB, -12 dBFS: about as loud (dB)", modelName (model));
        checkRange (name, db (rms (some.left, 48000.0, 0.5, 0.9) / (0.25 / std::sqrt (2.0))), -3.0, 3.0);

        c.driveDb = maxDriveDb;
        const auto quiet = run (c, tone (48000.0, 1.0, 1000.0, 0.01f), 48000.0);
        std::snprintf (name, sizeof name, "%s, Drive +30 dB, -40 dBFS: brought up (dB)", modelName (model));
        checkRange (name, db (rms (quiet.left, 48000.0, 0.5, 0.9) / (0.01 / std::sqrt (2.0))), 3.0, 7.0);
        const auto loud = run (c, tone (48000.0, 1.0, 1000.0, 0.5f), 48000.0);
        std::snprintf (name, sizeof name, "%s, Drive +30 dB, -6 dBFS: no louder (dB)", modelName (model));
        checkRange (name, db (rms (loud.left, 48000.0, 0.5, 0.9) / (0.5 / std::sqrt (2.0))), -22.0, 0.0);
        std::snprintf (name, sizeof name, "%s, Drive +30 dB, -6 dBFS: 3rd harmonic (dB)", modelName (model));
        checkRange (name, harmonic (loud, 3), -20.0, -3.0);
    }

    {
        const double rate = 48000.0;
        auto c = wetOnly (clean, 0.1);
        c.driveDb = 12.0;
        checkRange ("Drive +12 dB, 4999 Hz at 0 dBFS: folded back (dB)", foldedBack (run (c, tone (rate, 1.3, 4999.0, 1.0f), rate).left, 48000, 4999), -300.0, -65.0);
        c.driveDb = maxDriveDb;
        checkRange ("Drive +30 dB, 4999 Hz at -12 dBFS: folded back (dB)", foldedBack (run (c, tone (rate, 1.3, 4999.0, 0.25f), rate).left, 48000, 4999), -300.0, -45.0);
        checkRange ("Drive +30 dB, 1249 Hz at 0 dBFS: folded back (dB)", foldedBack (run (c, tone (rate, 1.3, 1249.0, 1.0f), rate).left, 48000, 1249), -300.0, -55.0);
    }
    for (int model : { twelveBit, sixteenBit, clean })
    {
        // The driven stage's delay comes off every repeat, not only the first
        const double rate = 48000.0;
        auto c = wetOnly (model, 0.1);
        c.feedback = 0.8;
        c.driveDb = 12.0;
        const auto out = run (c, impulse (rate, 0.6, 0.02f), rate);
        for (int k : { 1, 4 })
        {
            char name[96];
            std::snprintf (name, sizeof name, "%s, Drive +12 dB: repeat %d late by (ms)", modelName (model), k);
            checkRange (name, 1000.0 * (centroid (out.left, rate, 0.1 * k + 0.005, 0.1 * k + 0.015) - 0.1 * k - 0.01), -0.1,
                        0.15 + (model == twelveBit ? 0.025 * k : 0.0));   // read at whole steps of its 20 kHz clock
        }
    }

    std::printf ("\nBand (an echo's level re a 1 kHz one, dB)\n");
    {
        const auto band = [] (int model, double time, double hz)
        {
            const double rate = 48000.0;
            const auto ref = run (wetOnly (model, time), tone (rate, time + 0.6, 1000.0, 0.1f), rate);
            const auto out = run (wetOnly (model, time), tone (rate, time + 0.6, hz, 0.1f), rate);
            return db (levelAt (out.left, rate, time + 0.2, 0.3, hz) / levelAt (ref.left, rate, time + 0.2, 0.3, 1000.0));
        };
        checkRange ("12-bit, 0.5 s: 5 kHz (an 8 kHz band)", band (twelveBit, 0.5, 5000.0), -0.5, 0.5);
        checkRange ("12-bit, 0.5 s: 8 kHz", band (twelveBit, 0.5, 8000.0), -7.0, -5.0);
        checkRange ("12-bit, 1.5 s: 8 kHz, the same", band (twelveBit, 1.5, 8000.0), -7.0, -5.0);
        checkRange ("12-bit, 2 s: 5 kHz (a 6.5 kHz band)", band (twelveBit, 2.0, 5000.0), -2.0, 0.5);
        checkRange ("12-bit, 2 s: 10 kHz, above the clock's Nyquist: none", band (twelveBit, 2.0, 10000.0), -300.0, -60.0);
        checkRange ("12-bit, 4 s: 3 kHz (a 3.3 kHz band)", band (twelveBit, 4.0, 3000.0), -4.0, -1.0);
        checkRange ("12-bit, 4 s: 5 kHz, above the clock's Nyquist: none", band (twelveBit, 4.0, 5000.0), -300.0, -60.0);
        checkRange ("16-bit: 12 kHz (a 14 kHz band)", band (sixteenBit, 0.5, 12000.0), -1.0, 0.5);
        checkRange ("16-bit: 18 kHz", band (sixteenBit, 0.5, 18000.0), -200.0, -20.0);
        checkRange ("Clean: 18 kHz", band (clean, 0.5, 18000.0), -0.1, 0.1);
    }

    std::printf ("\nAliasing (dB re the tone in)\n");
    {
        // At 2 s the 12-bit clock is 16.4 kHz, and its 4th-order filter is at 6.6 kHz: 10 kHz gets
        // through it at about -15 dB, and folds to 6.4 kHz
        const double rate = 48000.0;
        auto out = run (wetOnly (twelveBit, 2.0), tone (rate, 2.6, 10000.0, 0.3f), rate);
        const double clock = 32768.0 / 2.0;
        checkRange ("12-bit at 2 s: 10 kHz folds to the clock - 10 kHz", db (levelAt (out.left, rate, 2.2, 0.3, clock - 10000.0) / 0.3), -30.0, -10.0);
        out = run (wetOnly (sixteenBit, 0.5), tone (rate, 1.1, 19000.0, 0.3f), rate);
        checkRange ("16-bit: 19 kHz folds to 13 kHz", db (levelAt (out.left, rate, 0.7, 0.3, 13000.0) / 0.3), -200.0, -40.0);
    }

    std::printf ("\nNoise (a -30 dBFS 1 kHz tone's echo: everything else, dB re the tone)\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        const double rate = 48000.0;
        const auto out = run (wetOnly (model, 0.1), tone (rate, 1.0, 1000.0, 0.0316f), rate);
        // Take the tone out with a narrow notch (subtract its fitted sine)
        const double from = 0.5, seconds = 0.4;
        double re = 0.0, im = 0.0;
        const auto a = (size_t) (from * rate), n = (size_t) (seconds * rate);
        for (size_t i = 0; i < n; ++i)
        {
            const double p = 2.0 * pi * 1000.0 * (double) (a + i) / rate;
            re += out.left[a + i] * std::cos (p);
            im += out.left[a + i] * std::sin (p);
        }
        re *= 2.0 / (double) n; im *= 2.0 / (double) n;
        double rest = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double p = 2.0 * pi * 1000.0 * (double) (a + i) / rate;
            const double r = out.left[a + i] - (re * std::cos (p) + im * std::sin (p));
            rest += r * r;
        }
        const double restDb = db (std::sqrt (rest / (double) n) / (0.0316 / std::sqrt (2.0)));
        char name[96];
        std::snprintf (name, sizeof name, "%s", modelName (model));
        if (model == twelveBit)       checkRange (name, restDb, -70.0, -45.0);
        else if (model == sixteenBit) checkRange (name, restDb, -90.0, -60.0);
        else                          checkRange (name, restDb, -300.0, -110.0);
    }

    {
        // The compander mustn't distort low notes: its expander undoes its compressor exactly, so
        // only the rounding is left (a gain riding each cycle would compound with every repeat)
        const double rate = 48000.0, hz = 82.4;
        auto c = wetOnly (twelveBit, 0.3);
        c.feedback = 0.7;
        const auto out = run (c, tone (rate, 2.0, hz, 0.316f, 0.3), rate);
        const auto distortion = [&] (double from)
        {
            double fund = 0.0, rest = 0.0;
            for (int k = 1; k <= 10; ++k)
            {
                const double l = levelAt (out.left, rate, from, 0.25, hz * k);
                (k == 1 ? fund : rest) += l * l;
            }
            return 10.0 * std::log10 (rest / fund);
        };
        checkRange ("12-bit: an 82 Hz note at -10 dBFS, the first repeat's harmonics (dB)", distortion (0.32), -300.0, -55.0);
        checkRange ("12-bit: the fourth repeat's (dB)", distortion (1.22), -300.0, -50.0);
    }

    std::printf ("\nFeedback\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        const double rate = 48000.0, time = 0.2;
        auto c = wetOnly (model, time);
        c.feedback = 0.5;
        const auto out = run (c, tone (rate, 1.0, 500.0, 0.1f, 0.1), rate);
        const double first = rms (out.left, rate, time + 0.02, time + 0.08);
        const double second = rms (out.left, rate, 2 * time + 0.02, 2 * time + 0.08);
        char name[96];
        std::snprintf (name, sizeof name, "%s: the second repeat re the first, Feedback 50%% (dB)", modelName (model));
        checkRange (name, db (second / first), -6.6, -5.4);
    }
    {
        // The repeats darken: each goes back through the filters
        const double rate = 48000.0, time = 0.2;
        auto c = wetOnly (twelveBit, 2.0);
        c.feedback = 0.9;
        const auto out = run (c, tone (rate, 6.5, 5000.0, 0.1f, 0.5), rate);
        const double first = levelAt (out.left, rate, 2.1, 0.3, 5000.0), third = levelAt (out.left, rate, 6.1, 0.3, 5000.0);
        checkRange ("12-bit at 2 s: 5 kHz, the third repeat re the first (Feedback 90%, dB)", db (third / first), -30.0, -2.0);
        (void) time;
    }

    std::printf ("\nModes\n");
    {
        const double rate = 48000.0, time = 0.2;
        auto c = wetOnly (clean, time);
        c.mode = stereo;
        c.right = 0.5;
        auto in = impulse (rate, 0.6);
        in.right[(size_t) (0.01 * rate)] = 0.5f;
        auto out = run (c, in, rate, false);
        checkRange ("Stereo: the left at Time (ms)", (centroid (out.left, rate, 0.15, 0.25) - 0.01) * 1000.0, 199.9, 200.1);
        checkRange ("Stereo: the right at Right x Time (ms)", (centroid (out.right, rate, 0.05, 0.15) - 0.01) * 1000.0, 99.9, 100.1);

        c.mode = pingPong;
        c.feedback = 0.5;
        out = run (c, impulse (rate, 0.8), rate);
        checkRange ("Ping-Pong: the first repeat on the left (ms)", (centroid (out.left, rate, 0.15, 0.25) - 0.01) * 1000.0, 199.9, 200.1);
        checkRange ("Ping-Pong: none on the right then (dB re the left)", db (rms (out.right, rate, 0.15, 0.25) / rms (out.left, rate, 0.15, 0.25)), -300.0, -100.0);
        checkRange ("Ping-Pong: the second on the right (ms)", (centroid (out.right, rate, 0.35, 0.45) - 0.01) * 1000.0, 399.9, 400.1);
        checkRange ("Ping-Pong: at Feedback's level (dB)", db (rms (out.right, rate, 0.35, 0.45) / rms (out.left, rate, 0.15, 0.25)), -6.1, -5.9);
        checkRange ("Ping-Pong: the third on the left (ms)", (centroid (out.left, rate, 0.55, 0.65) - 0.01) * 1000.0, 599.9, 600.1);

        c.mode = multiTap;
        c.taps = 4;
        c.feedback = 0.5;
        out = run (c, impulse (rate, 0.6), rate);
        for (int t = 1; t <= 4; ++t)
        {
            const double at = time * t / 4.0;
            char name[96];
            std::snprintf (name, sizeof name, "Multi-Tap, 4 taps: tap %d (ms)", t);
            const auto& side = t == 2 ? out.right : out.left;    // tap 1 left, tap 2 right
            checkRange (name, (centroid (side, rate, 0.01 + at - 0.01, 0.01 + at + 0.01) - 0.01) * 1000.0, at * 1000.0 - 0.1, at * 1000.0 + 0.1);
        }
        checkRange ("Multi-Tap: tap 1 mostly left (right re left, dB)", db (rms (out.right, rate, 0.05, 0.07) / rms (out.left, rate, 0.05, 0.07)), -30.0, -10.0);
        checkRange ("Multi-Tap: the last tap in the center (right re left, dB)", db (rms (out.right, rate, 0.2, 0.22) / rms (out.left, rate, 0.2, 0.22)), -0.01, 0.01);
        checkRange ("Multi-Tap: the last tap feeds back: tap 1 again at Time + Time/4 (dB re tap 1)",
                    db (rms (out.left, rate, 0.25, 0.27) / rms (out.left, rate, 0.05, 0.07)), -6.1, -5.9);

        // However many taps, as loud as Mono's one: noise-like, so the taps don't line up
        {
            auto noise = silenceOf (rate, 1.5);
            std::uint32_t z = 1;
            for (auto& v : noise.left)
            {
                z = z * 1664525u + 1013904223u;
                v = 0.1f * ((float) (z >> 8) / 8388608.0f - 1.0f);
            }
            const auto loudness = [&] (int mode, int taps)
            {
                auto k = wetOnly (clean, 0.2);
                k.mode = mode;
                k.taps = taps;
                const auto o = run (k, noise, rate);
                return std::hypot (rms (o.left, rate, 0.5, 1.5), rms (o.right, rate, 0.5, 1.5));
            };
            for (int taps = minTaps; taps <= maxTaps; ++taps)
            {
                char name[96];
                std::snprintf (name, sizeof name, "Multi-Tap, %d taps: as loud as Mono (dB)", taps);
                checkRange (name, db (loudness (multiTap, taps) / loudness (mono, 1)), -0.3, 0.3);
            }
        }

        c.mode = mono;
        auto stereoIn = impulse (rate, 0.4);
        stereoIn.right[(size_t) (0.01 * rate)] = 0.5f;
        out = run (c, stereoIn, rate, false);
        checkRange ("Mono, a stereo input: both summed, the echo on both sides (dB re 0.5)",
                    db (std::abs (out.left[(size_t) (0.21 * rate)]) / 0.5), -0.1, 0.1);
    }

    std::printf ("\nHold\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        const double rate = 48000.0, time = 0.25;
        auto c = wetOnly (model, time);
        c.feedback = 0.3;
        // A tone for 1 s, then Hold, while a louder tone at another pitch keeps playing
        auto in = tone (rate, 12.0, 440.0, 0.1f);
        for (size_t n = (size_t) (1.0 * rate); n < in.left.size(); ++n)
            in.left[n] = 0.3f * (float) std::sin (2.0 * pi * 1500.0 * (double) n / rate);
        const auto out = run (c, in, rate, true, [] (Delay& d, Controls& k, double t)
        {
            k.hold = t >= 0.9;
            if (t >= 2.0)
                k.timeSeconds = 0.6;    // ignored while held
            d.setControls (k);
        });
        const double early = levelAt (out.left, rate, 2.0, 1.0, 440.0), late = levelAt (out.left, rate, 10.5, 1.0, 440.0);
        char name[96];
        std::snprintf (name, sizeof name, "%s: held 9 s, the loop's level re after 1 s (dB)", modelName (model));
        checkRange (name, db (late / early), -0.2, 0.2);
        std::snprintf (name, sizeof name, "%s: the input played while held stays out (dB re the loop)", modelName (model));
        checkRange (name, db (levelAt (out.left, rate, 10.5, 1.0, 1500.0) / late), -300.0, -60.0);
    }

    for (int model : { twelveBit, sixteenBit, clean })
    {
        // Hold on before anything's played: the first note goes in, and what follows it for Time; then
        // the loop holds, and the input's shut out. Again after Model is switched while held.
        const double rate = 48000.0;
        auto c = wetOnly (model, 0.4);
        c.hold = true;
        auto in = silenceOf (rate, 8.0);
        const auto play = [&] (double from, double to, double hz)
        {
            for (auto n = (size_t) (from * rate); n < (size_t) (to * rate); ++n)
                in.left[n] = 0.1f * (float) std::sin (2.0 * pi * hz * (double) n / rate);
        };
        play (1.0, 1.2, 440.0);
        play (2.0, 3.0, 1500.0);    // shut out
        play (5.0, 5.2, 700.0);     // after the switch
        const auto out = run (c, in, rate, true, [&] (Delay& d, Controls& k, double t)
        {
            k.model = t < 4.0 ? model : (model + 1) % 3;
            d.setControls (k);
        });
        char name[96];
        std::snprintf (name, sizeof name, "%s: Hold on first, the note played then loops (dBFS)", modelName (model));
        checkRange (name, db (rms (out.left, rate, 3.2, 3.6)), -30.0, -20.0);
        std::snprintf (name, sizeof name, "%s: and what's played later stays out (dB re the loop)", modelName (model));
        checkRange (name, db (levelAt (out.left, rate, 3.2, 0.4, 1500.0) / levelAt (out.left, rate, 3.2, 0.4, 440.0)), -300.0, -40.0);
        std::snprintf (name, sizeof name, "%s: Model switched while held, the next note loops (dBFS)", modelName (model));
        checkRange (name, db (rms (out.left, rate, 7.2, 7.6)), -30.0, -20.0);
    }

    std::printf ("\nChanging Time\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        const double rate = 48000.0;
        auto c = wetOnly (model, 0.3);
        c.feedback = 0.4;
        const auto out = run (c, tone (rate, 3.0, 300.0, 0.3f), rate, true, [] (Delay& d, Controls& k, double t)
        {
            k.timeSeconds = t < 1.5 ? 0.3 : 0.41;
            d.setControls (k);
        });
        char name[96];
        std::snprintf (name, sizeof name, "%s: the largest sample step after, re before", modelName (model));
        checkRange (name, largestStep (out.left, rate, 1.5, 2.5) / largestStep (out.left, rate, 1.0, 1.5), 0.0, 1.6);
    }
    {
        // 12-bit: the clock glides, so the pitch bends while it does
        const double rate = 48000.0;
        auto c = wetOnly (twelveBit, 1.0);
        const auto out = run (c, tone (rate, 4.5, 1000.0, 0.2f), rate, true, [] (Delay& d, Controls& k, double t)
        {
            k.timeSeconds = t < 1.5 ? 1.0 : 1.2;
            d.setControls (k);
        });
        const double during = levelAt (out.left, rate, 1.55, 0.1, 1000.0), steady = levelAt (out.left, rate, 1.2, 0.1, 1000.0);
        checkRange ("12-bit: while Time glides, the echo leaves 1 kHz (dB)", db (during / steady), -100.0, -6.0);
        checkRange ("12-bit: and comes back to it, once what was recorded after the glide plays (dB)", db (levelAt (out.left, rate, 4.0, 0.3, 1000.0) / steady), -0.5, 0.5);
    }

    std::printf ("\nModulation\n");
    {
        const double rate = 48000.0;
        auto c = wetOnly (clean, 0.1);
        c.modDepthMs = 2.0;
        c.modRateHz = 1.0;
        const auto out = run (c, tone (rate, 2.0, 1000.0, 0.2f), rate);
        // A 2 ms sine sweep at 1 Hz bends a 1 kHz tone by up to 2 pi 1 x 0.002 x 1000 = 12.6 Hz
        checkRange ("Depth 2 ms: the echo leaves 1 kHz (dB)", db (levelAt (out.left, rate, 0.5, 1.0, 1000.0) / 0.2), -100.0, -3.0);
    }

    std::printf ("\nMix, stability, sleeping\n");
    {
        const double rate = 48000.0;
        auto c = wetOnly (sixteenBit, 0.1);
        c.mix = 0.0;
        const auto in = tone (rate, 0.5, 440.0, 0.3f);
        const auto out = run (c, in, rate);
        bool exact = true;
        for (size_t n = 0; n < in.left.size(); ++n)
            exact = exact && out.left[n] == in.left[n] && out.right[n] == in.left[n];
        checkTrue ("Mix 0: the input, exactly, to both sides", exact);
    }
    for (int model : { twelveBit, sixteenBit, clean })
        for (int mode : { mono, stereo, pingPong, multiTap })
        {
            const double rate = 48000.0;
            Controls c;
            c.model = model;
            c.mode = mode;
            c.feedback = 1.0;
            c.driveDb = maxDriveDb;
            c.mix = 1.0;
            c.timeSeconds = 0.05;
            c.modDepthMs = maxDepthMs;
            c.modRateHz = 7.0;
            c.taps = maxTaps;
            Stereo in = silenceOf (rate, 4.0);
            std::mt19937 random (1);
            std::uniform_real_distribution<float> u (-1.0f, 1.0f);
            for (size_t n = 0; n < in.left.size(); ++n) { in.left[n] = u (random); in.right[n] = u (random); }
            const auto out = run (c, in, rate, false, [] (Delay& d, Controls& k, double t)
            {
                k.timeSeconds = 0.01 + 0.5 * std::fmod (t, 1.0);
                k.hold = std::fmod (t, 1.3) > 1.0;
                d.setControls (k);
            });
            char name[96];
            std::snprintf (name, sizeof name, "%s, %s: loud noise, Feedback 100%%, Drive, Time and Hold moving: finite, within +-8",
                           modelName (model), mode == mono ? "Mono" : mode == stereo ? "Stereo" : mode == pingPong ? "Ping-Pong" : "Multi-Tap");
            checkTrue (name, finiteAndBelow (out, 8.0f));
        }
    {
        const double rate = 48000.0;
        auto c = wetOnly (twelveBit, 0.375);
        c.feedback = 0.35;
        Delay d;
        d.setControls (c);
        d.prepare (rate);
        auto in = impulse (rate, 8.0);
        for (size_t at = 0; at < in.left.size(); at += 256)
            d.process (in.left.data() + at, in.right.data() + at, true, 256);
        checkTrue ("Asleep 8 s after an impulse at Feedback 35%", d.isAsleep());
        c.hold = true;
        d.setControls (c);
        auto more = silenceOf (rate, 0.1);
        d.process (more.left.data(), more.right.data(), true, (int) more.left.size());
        checkTrue ("Hold on, with nothing to loop: still asleep", d.isAsleep());
    }
    {
        const double rate = 48000.0;
        auto c = wetOnly (sixteenBit, 0.2);
        c.feedback = 0.6;
        const auto out = run (c, tone (rate, 2.0, 440.0, 0.3f), rate, true, [] (Delay& d, Controls& k, double t)
        {
            k.model = t < 1.0 ? sixteenBit : twelveBit;
            d.setControls (k);
        });
        checkRange ("Switching Model: the largest sample step after, re before", largestStep (out.left, rate, 1.0, 1.5) / largestStep (out.left, rate, 0.5, 1.0), 0.0, 1.6);
        checkRange ("Switching Model clears the repeats: the wet just after (dB re before)",
                    db (rms (out.left, rate, 1.02, 1.03) / rms (out.left, rate, 0.8, 0.9)), -300.0, -40.0);
    }

    {
        // Asleep, the memory reads as empty, though it isn't cleared: a tone left all round it,
        // beyond a shortened Time, isn't heard when Time's made long again
        const double rate = 48000.0;
        auto c = wetOnly (clean, 1.5);
        c.feedback = 0.0;
        auto in = tone (rate, 16.0, 440.0, 0.5f, 12.0);   // long enough to fill the memory, at the host's rate
        in.left[(size_t) (14.0 * rate)] = 0.5f;          // to wake it
        bool slept = false;
        const auto out = run (c, in, rate, true, [&slept] (Delay& d, Controls& k, double t)
        {
            k.timeSeconds = t >= 12.0 && t < 13.95 ? 0.1 : 1.5;
            slept = slept || (t > 13.5 && t < 13.95 && d.isAsleep());
            d.setControls (k);
        });
        checkTrue ("Time shortened: asleep before it's woken", slept);
        double old = 0.0, woken = 0.0;
        for (size_t n = (size_t) (14.05 * rate); n < (size_t) (15.4 * rate); ++n)
            old = std::max (old, (double) std::abs (out.left[n]));
        for (size_t n = (size_t) (15.4 * rate); n < (size_t) (15.6 * rate); ++n)
            woken = std::max (woken, (double) std::abs (out.left[n]));
        checkRange ("Woken with Time long again: the old tone (dB re the wake's repeat)", 20.0 * std::log10 (std::max (old, 1e-15) / std::max (woken, 1e-15)), -300.0, -60.0);
    }

    std::printf ("\nReverse\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        // Time cut short mid-stretch: the stretch fades out before the next starts, never a jump
        const double rate = 48000.0;
        auto c = wetOnly (model, 1.0);
        c.reverse = true;
        const auto out = run (c, tone (rate, 4.0, 220.0, 0.3f), rate, true, [] (Delay& d, Controls& k, double t)
        {
            k.timeSeconds = t < 2.5 ? 1.0 : 0.1;
            d.setControls (k);
        });
        char name[96];
        std::snprintf (name, sizeof name, "%s: Time cut short mid-stretch: the largest step, re before", modelName (model));
        checkRange (name, largestStep (out.left, rate, 2.5, 3.5) / largestStep (out.left, rate, 1.0, 2.5), 0.0, 1.6);
    }
    for (int model : { twelveBit, sixteenBit, clean })
    {
        // An impulse 10 ms into the first stretch of 0.5 s is heard 10 ms before the end of the next
        const double rate = 48000.0;
        auto c = wetOnly (model, 0.5);
        c.reverse = true;
        const auto out = run (c, impulse (rate, 1.5), rate);
        char name[96];
        std::snprintf (name, sizeof name, "%s: an impulse at 10 ms, reversed in 0.5 s stretches: heard at (s)", modelName (model));
        checkRange (name, centroid (out.left, rate, 0.5, 1.1), 0.985, 0.995);
    }
    {
        // A tone swelling over the first stretch fades over the next
        const double rate = 48000.0;
        auto c = wetOnly (clean, 0.5);
        c.reverse = true;
        auto in = silenceOf (rate, 1.2);
        for (size_t n = 0; n < (size_t) (0.5 * rate); ++n)
            in.left[n] = (float) ((double) n / (0.5 * rate) * 0.5 * std::sin (2.0 * pi * 330.0 * (double) n / rate));
        const auto out = run (c, in, rate);
        checkRange ("A swell reversed: early in the next stretch re late in it (dB)",
                    db (rms (out.left, rate, 0.55, 0.65) / rms (out.left, rate, 0.85, 0.95)), 9.0, 40.0);
    }
    for (int model : { sixteenBit, clean })
    {
        // A held tone: as loud as it went in, and no clicks where the stretches join
        const double rate = 48000.0;
        auto c = wetOnly (model, 0.3);
        c.reverse = true;
        const auto out = run (c, tone (rate, 3.0, 220.0, 0.3f), rate);
        char name[96];
        std::snprintf (name, sizeof name, "%s: a held tone reversed: its level re the input (dB)", modelName (model));
        checkRange (name, db (rms (out.left, rate, 1.0, 2.8) / (0.3 / std::sqrt (2.0))), -1.5, 0.3);
        std::snprintf (name, sizeof name, "%s: and no clicks at the joins: the largest step", modelName (model));
        checkRange (name, largestStep (out.left, rate, 1.0, 2.8), 0.0, 0.012);
    }
    {
        // At the longest Time the memory holds the two stretches the read spans. The stretches
        // start when sound wakes it: here, in the block 50 samples before the impulse
        const double rate = 96000.0;
        auto c = wetOnly (clean, maxSeconds);
        c.reverse = true;
        const auto out = run (c, impulse (rate, 8.3), rate);
        checkRange ("4 s at 96 kHz: an impulse at 10 ms heard at (s)", centroid (out.left, rate, 4.0, 8.3), 7.997, 8.0);
    }
    {
        const double rate = 48000.0;
        auto c = wetOnly (sixteenBit, 0.4);
        c.mode = multiTap;
        auto r = c;
        r.reverse = true;
        const auto in = tone (rate, 1.5, 440.0, 0.3f, 0.5);
        const auto plain = run (c, in, rate), reversed = run (r, in, rate);
        checkTrue ("Multi-Tap: Reverse does nothing", plain.left == reversed.left && plain.right == reversed.right);
    }
    {
        const double rate = 48000.0;
        auto c = wetOnly (clean, 0.2);
        c.feedback = 0.6;
        const auto out = run (c, tone (rate, 2.0, 440.0, 0.3f), rate, true, [] (Delay& d, Controls& k, double t)
        {
            k.reverse = t >= 1.0;
            d.setControls (k);
        });
        checkRange ("Switching Reverse: the largest sample step after, re before", largestStep (out.left, rate, 1.0, 1.5) / largestStep (out.left, rate, 0.5, 1.0), 0.0, 1.6);
    }

    std::printf ("\nFilter Sweep\n");
    {
        // Still (Depth 0): a band around 1 kHz on the repeats
        const double rate = 48000.0;
        auto c = wetOnly (clean, 0.1);
        c.filterSweep = true;
        const auto at = [&] (double hz)
        {
            const auto out = run (c, tone (rate, 1.0, hz, 0.3f), rate);
            return db (levelAt (out.left, rate, 0.4, 0.5, hz) / 0.3);
        };
        checkRange ("Depth 0: 1 kHz through the band, 6 dB up (dB)", at (1000.0), 5.5, 6.2);
        checkRange ("Depth 0: 4 kHz (dB)", at (4000.0), -12.0, -6.0);
        checkRange ("Depth 0: 250 Hz (dB)", at (250.0), -12.0, -6.0);
    }
    {
        // Full Depth: 4 kHz comes and goes as the band sweeps, and the delay stays still
        const double rate = 48000.0;
        auto c = wetOnly (clean, 0.1);
        c.filterSweep = true;
        c.modDepthMs = maxDepthMs;
        c.modRateHz = 0.5;
        const auto out = run (c, tone (rate, 4.5, 4000.0, 0.3f), rate);
        double loudest = -300.0, quietest = 300.0;
        for (double t = 0.2; t < 4.2; t += 0.1)
        {
            const double level = db (levelAt (out.left, rate, t, 0.05, 4000.0) / 0.3);
            loudest = std::max (loudest, level);
            quietest = std::min (quietest, level);
        }
        checkRange ("Full Depth: 4 kHz at its loudest (dB)", loudest, 4.5, 6.2);
        checkRange ("Full Depth: and its quietest (dB)", quietest, -54.0, -14.0);
        const auto echo = run (c, impulse (rate, 0.5), rate);
        checkRange ("Full Depth: the repeat still lands on Time (s)", centroid (echo.left, rate, 0.05, 0.5), 0.105, 0.125);
    }
    {
        const double rate = 48000.0;
        auto c = wetOnly (sixteenBit, 0.2);
        c.feedback = 0.5;
        c.modDepthMs = 3.0;
        const auto out = run (c, tone (rate, 2.0, 440.0, 0.3f), rate, true, [] (Delay& d, Controls& k, double t)
        {
            k.filterSweep = t >= 1.0;
            d.setControls (k);
        });
        // The sweep makes the tone louder as it passes: against the louder of before and settled after
        checkRange ("Switching Filter Sweep: the largest sample step at the switch, re either side",
                    largestStep (out.left, rate, 1.0, 1.2) / std::max (largestStep (out.left, rate, 0.5, 1.0), largestStep (out.left, rate, 1.2, 2.0)), 0.0, 1.1);
    }

    std::printf ("\nCost\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        const double rate = 48000.0;
        auto c = wetOnly (model, 0.4);
        c.mode = multiTap;
        c.taps = maxTaps;
        c.feedback = 0.5;
        c.modDepthMs = 1.0;
        auto in = tone (rate, 10.0, 440.0, 0.2f);
        const auto start = std::chrono::steady_clock::now();
        run (c, in, rate);
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        char name[96];
        std::snprintf (name, sizeof name, "%s, Multi-Tap with 6 taps: real-time factor (sanitized build)", modelName (model));
        checkRange (name, 10.0 / seconds, 4.0, 1e9);
    }

    std::printf ("\nThe window's picture (previewEchoes)\n");
    for (int model : { twelveBit, sixteenBit, clean })
    {
        Controls c;
        c.model = model;
        c.timeSeconds = 0.5;
        c.feedback = 0.5;
        c.mix = 0.5;
        c.hold = true;      // and not held
        const auto echoes = previewEchoes (c);
        char name[96];
        std::snprintf (name, sizeof name, "%s, 0.5 s, over 2 s: three repeats", modelName (model));
        checkTrue (name, echoes.seconds == 2.0 && echoes.repeats.size() == 3);
        if (echoes.repeats.size() != 3)
            continue;
        for (int k = 0; k < 3; ++k)
        {
            const auto& e = echoes.repeats[(size_t) k];
            std::snprintf (name, sizeof name, "%s: repeat %d's time (s)", modelName (model), k + 1);
            checkRange (name, e.at, 0.5 * (k + 1) - 0.006, 0.5 * (k + 1) + 0.006);
            std::snprintf (name, sizeof name, "%s: and level, at Mix 50%%, re what's played (dB)", modelName (model));
            checkRange (name, db (e.left / echoes.played), -6.02 * k - (model == twelveBit ? 7.0 : 1.5), -6.02 * k + 0.2);
            std::snprintf (name, sizeof name, "%s: the same on the right (dB)", modelName (model));
            checkRange (name, db (e.right / e.left), -0.01, 0.01);
        }

        c.highCutHz = 3000.0;
        const auto dull = previewEchoes (c);
        std::snprintf (name, sizeof name, "%s: High Cut dulls the first repeat's shade", modelName (model));
        checkRange (name, dull.repeats.at (0).bright - echoes.repeats[0].bright, -1.0, -0.1);

        c.mode = pingPong;
        const auto sides = previewEchoes (c).repeats;
        std::snprintf (name, sizeof name, "%s, Ping-Pong: left, right, left", modelName (model));
        checkTrue (name, sides.size() == 3 && sides[0].right < 0.001f && sides[1].left < 0.001f && sides[2].right < 0.001f
                             && sides[0].left > 0.01f && sides[1].right > 0.01f);
    }
    {
        Controls c;
        c.mode = multiTap;
        c.timeSeconds = 1.0;
        c.feedback = 0.0;
        for (int taps = minTaps; taps <= maxTaps; ++taps)
        {
            c.taps = taps;
            char name[96];
            std::snprintf (name, sizeof name, "Multi-Tap, %d taps: as many repeats", taps);
            checkTrue (name, (int) previewEchoes (c).repeats.size() == taps);
        }
    }
    for (double time : { 0.02, 0.11, 0.25, 0.26, 1.0, 2.0, maxSeconds })
        for (bool reverse : { false, true })
        {
            // No more than one for each Time: nothing made of the filters' ringing
            Controls c;
            c.timeSeconds = time;
            c.reverse = reverse;
            const auto echoes = previewEchoes (c);
            char name[96];
            std::snprintf (name, sizeof name, "Time %.2f s%s, over %.0f s: %d repeats", time, reverse ? ", Reverse" : "",
                           echoes.seconds, (int) echoes.repeats.size());
            checkTrue (name, (! echoes.repeats.empty() || (reverse && time == maxSeconds))
                                 && (double) echoes.repeats.size() <= echoes.seconds / time + 0.5);
        }

    std::printf ("\nDuck (the ducker alone)\n");
    {
        // The wet's gain in dB, from an input given by its level over time
        const auto gains = [] (double rate, double seconds, double amount, auto inputAt)
        {
            DuckerDsp::Ducker ducker;
            ducker.prepare (rate);
            ducker.setAmount (amount);
            std::vector<double> g ((size_t) (seconds * rate));
            for (size_t n = 0; n < g.size(); ++n)
                g[n] = 20.0 * std::log10 ((double) ducker.next ((float) std::abs (inputAt ((double) n / rate))));
            return g;
        };
        // Four plucks half a second apart, dying away, then a rest
        const auto plucks = [] (double level)
        {
            return [level] (double t)
            {
                double x = 0.0;
                for (int k = 0; k < 4; ++k)
                    if (const double s = t - 0.5 * k; s >= 0.0)
                        x += level * std::exp (-s / 0.6) * std::sin (2.0 * 3.14159265358979 * 220.0 * s);
                return x;
            };
        };
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            const auto g = gains (rate, 4.0, 12.0, plucks (0.5));
            const auto at = [&] (double t) { return g[(size_t) (t * rate)]; };
            char name[96];
            std::snprintf (name, sizeof name, "%.1f kHz: down after 50 ms", rate / 1000.0);
            checkRange (name, at (0.05), -12.1, -11.5);
            checkRange ("  down between plucks", at (0.95), -12.1, -11.0);
            checkRange ("  coming back 1.5 s after the last", at (3.0), -7.5, -4.5);
            checkRange ("  nearly back after 2.4 s", at (3.9), -1.5, 0.0);
            double steepest = 0.0;
            for (size_t n = 1; n < g.size(); ++n)
                steepest = std::max (steepest, std::abs (g[n] - g[n - 1]));
            checkRange ("  largest step from sample to sample (dB)", steepest, 0.0, 0.05);
        }
        const auto loud = gains (48000.0, 4.0, 12.0, plucks (0.5)), quiet = gains (48000.0, 4.0, 12.0, plucks (0.05));
        double apart = 0.0;
        for (size_t n = 0; n < loud.size(); ++n)
            apart = std::max (apart, std::abs (loud[n] - quiet[n]));
        checkRange ("20 dB quieter ducks the same (largest difference, dB)", apart, 0.0, 0.3);
        checkRange ("a held note stays down", gains (48000.0, 10.0, 12.0, [] (double) { return 0.3; }).back(), -12.1, -11.9);
        checkRange ("noise under -60 dBFS doesn't duck", gains (48000.0, 1.0, 12.0, [] (double) { return 0.0009; }).back(), -0.001, 0.001);
        checkRange ("off is exactly 1", gains (48000.0, 1.0, 0.0, [] (double) { return 0.5; }).back(), 0.0, 0.0);

        DuckerDsp::Ducker ducker;
        ducker.prepare (48000.0);
        ducker.setAmount (24.0);
        for (int n = 0; n < 48000; ++n)
            ducker.next (0.5f);
        checkRange ("24 dB down", 20.0 * std::log10 ((double) ducker.next (0.5f)), -24.1, -23.9);
        ducker.setAmount (0.0);
        const float straightAfter = ducker.next (0.5f);
        for (int n = 0; n < 48000 * 5; ++n)
            ducker.next (0.5f);
        checkTrue ("turned off while down: no jump, then exactly 1", straightAfter < 0.1f && ducker.next (0.5f) >= 1.0f);
    }

    std::printf ("\nDuck (in the delay)\n");
    {
        // A 1 s tone, then silence: the repeats under it and after it, with and without Duck
        auto c = wetOnly (clean, 0.4);
        c.feedback = 0.7;
        auto in = tone (48000.0, 1.0, 1000.0, 0.25f);
        in.left.resize (48000 * 4, 0.0f);
        in.right.resize (48000 * 4, 0.0f);
        const auto plain = run (c, in, 48000.0);
        c.duckDb = 12.0;
        const auto ducked = run (c, in, 48000.0);
        const auto change = [&] (double from, double to) { return db (rms (ducked.left, 48000.0, from, to) / rms (plain.left, 48000.0, from, to)); };
        checkRange ("repeats while playing (dB)", change (0.5, 0.95), -12.1, -11.9);
        checkRange ("repeats 1.5 s after (dB)", change (2.4, 2.8), -0.6, 0.0);

        c.mix = 0.0;
        const auto dry = run (c, in, 48000.0);
        double difference = 0.0;
        for (size_t n = 0; n < in.left.size(); ++n)
            difference = std::max (difference, (double) std::abs (dry.left[n] - in.left[n]));
        checkRange ("the dry sound isn't ducked", difference, 0.0, 1.0e-6);

        Controls p;
        const auto before = previewEchoes (p);
        p.duckDb = 24.0;
        const auto after = previewEchoes (p);
        checkTrue ("the picture is as without it", ! before.repeats.empty() && before.repeats.size() == after.repeats.size()
                       && std::abs (before.repeats[0].left - after.repeats[0].left) < 1.0e-9f);
    }

    std::printf (failures == 0 ? "\nAll digital delay tests passed\n" : "\nSome digital delay tests FAILED\n");
    return failures == 0 ? 0 : 1;
}
