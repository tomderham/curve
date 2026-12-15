// Tests for VolumeDsp: the pedal's taper, Min Volume and glide; the swell's rise, its restart on a
// new pick over a ringing note, falling back after silence, Sensitivity; linked channels; switching
// mode and bypass without clicks; sample rates.

#include "../../Source/Plugins/VolumeDsp.h"

#include <cstdio>
#include <functional>
#include <vector>

using namespace VolumeDsp;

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

double db (double x)    { return 20.0 * std::log10 (std::max (x, 1e-12)); }

struct Stereo { std::vector<float> left, right; };

using Change = std::function<void (Volume&, Controls&, double)>;

/** Through a fresh Volume in uneven blocks; change(v, c, t) may alter the controls per block. */
Stereo run (const Controls& c, Stereo in, double rate, Change change = nullptr)
{
    Volume v;
    v.setControls (c);
    v.prepare (rate);
    Controls k = c;
    const int sizes[] { 512, 64, 333, 1, 128 };
    size_t at = 0;
    for (int block = 0; at < in.left.size(); ++block)
    {
        const auto n = std::min<size_t> (in.left.size() - at, (size_t) sizes[block % 5]);
        if (change)
            change (v, k, (double) at / rate);
        float* channels[] { in.left.data() + at, in.right.data() + at };
        v.process (channels, 2, (int) n);
        at += n;
    }
    return in;
}

Stereo silence (double rate, double seconds)
{
    const auto n = (size_t) (rate * seconds);
    return { std::vector<float> (n, 0.0f), std::vector<float> (n, 0.0f) };
}

Stereo tone (double rate, double seconds, float level = 0.3f)
{
    auto s = silence (rate, seconds);
    for (size_t n = 0; n < s.left.size(); ++n)
        s.left[n] = s.right[n] = level * (float) std::sin (2.0 * pi * 220.0 * (double) n / rate);
    return s;
}

/** Plucks: each a sine at 220 Hz from `at`, starting at once at `level` and dying away by 60 dB in `decay` s. */
Stereo plucks (double rate, double seconds, std::vector<double> at, float level = 0.5f, double decay = 4.0)
{
    auto s = silence (rate, seconds);
    for (double start : at)
        for (size_t n = (size_t) (start * rate); n < s.left.size(); ++n)
        {
            const double t = (double) n / rate - start;
            const auto x = (float) (level * std::pow (10.0, -3.0 * t / decay) * std::sin (2.0 * pi * 220.0 * t));
            s.left[n] += x;
            s.right[n] += x;
        }
    return s;
}

/** The output's gain at time t: its RMS over 10 ms, against the input's. */
double gainAt (const std::vector<float>& out, const std::vector<float>& in, double rate, double t)
{
    double o = 0.0, i = 0.0;
    for (size_t n = (size_t) (t * rate); n < (size_t) ((t + 0.01) * rate) && n < out.size(); ++n)
    {
        o += (double) out[n] * out[n];
        i += (double) in[n] * in[n];
    }
    return i > 0.0 ? std::sqrt (o / i) : 0.0;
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
    std::printf ("Pedal\n");
    {
        const double rate = 48000.0;
        const auto in = tone (rate, 0.5);
        Controls c;
        checkTrue ("Toe down: the input exactly", run (c, in, rate).left == in.left);
        c.position = 0.5;
        checkRange ("Halfway (dB)", db (gainAt (run (c, in, rate).left, in.left, rate, 0.3)), -12.1, -11.9);
        c.position = 0.0;
        checkRange ("Heel down, Min Volume Off (dB)", db (gainAt (run (c, in, rate).left, in.left, rate, 0.3)), -400.0, -120.0);
        c.minVolumeDb = -20.0;
        checkRange ("Heel down, Min Volume -20 dB (dB)", db (gainAt (run (c, in, rate).left, in.left, rate, 0.3)), -20.1, -19.9);
        c.position = 0.5;
        checkRange ("Halfway, Min Volume -20 dB (dB)", db (gainAt (run (c, in, rate).left, in.left, rate, 0.3)), -9.8, -9.3);
    }
    {
        // Rocked from toe to heel: down within 100 ms, no steps
        const double rate = 48000.0;
        const auto in = tone (rate, 1.0);
        Controls c;
        const auto out = run (c, in, rate, [] (Volume& v, Controls& k, double t)
        {
            k.position = t < 0.5 ? 1.0 : 0.0;
            v.setControls (k);
        });
        checkRange ("Toe to heel: 100 ms on (dB)", db (gainAt (out.left, in.left, rate, 0.6)), -400.0, -40.0);
        checkRange ("Toe to heel: the largest step, re the tone's own", largestStep (out.left, rate, 0.45, 0.7) / largestStep (in.left, rate, 0.45, 0.7), 0.0, 1.01);
    }

    std::printf ("\nSwell\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (double rise : { 0.05, 0.6, 4.0 })
        {
            Controls c;
            c.mode = swell;
            c.riseSeconds = rise;
            const auto in = plucks (rate, rise + 1.5, { 0.5 }, 0.5f, 20.0);
            const auto out = run (c, in, rate);
            char name[96];
            std::snprintf (name, sizeof name, "%.0f Hz, Rise %.2f s: silent before the note", rate, rise);
            checkRange (name, db (gainAt (out.left, in.left, rate, 0.2) + 1e-9), -400.0, -100.0);
            std::snprintf (name, sizeof name, "%.0f Hz, Rise %.2f s: at a tenth of Rise (dB)", rate, rise);
            checkRange (name, db (gainAt (out.left, in.left, rate, 0.5 + 0.1 * rise - 0.005)), -40.0, -12.0);
            std::snprintf (name, sizeof name, "%.0f Hz, Rise %.2f s: at half of Rise (dB)", rate, rise);
            checkRange (name, db (gainAt (out.left, in.left, rate, 0.5 + 0.5 * rise - 0.005)), -7.5, -5.0);
            std::snprintf (name, sizeof name, "%.0f Hz, Rise %.2f s: full after Rise (dB)", rate, rise);
            checkRange (name, db (gainAt (out.left, in.left, rate, 0.5 + rise + 0.02)), -0.05, 0.05);
        }
    {
        // A second pick over the first, still ringing: it swells again, without a click
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.5;
        const auto in = plucks (rate, 3.0, { 0.2, 1.5 }, 0.5f, 6.0);
        const auto out = run (c, in, rate);
        checkRange ("Second pick over a ringing note: full just before it (dB)", db (gainAt (out.left, in.left, rate, 1.48)), -0.05, 0.05);
        checkRange ("and 50 ms after it, swelling again (dB)", db (gainAt (out.left, in.left, rate, 1.55)), -40.0, -12.0);
        checkRange ("and full again after Rise (dB)", db (gainAt (out.left, in.left, rate, 2.06)), -0.05, 0.05);
        checkRange ("the largest step at the restart, re the input's", largestStep (out.left, rate, 1.49, 1.52) / largestStep (in.left, rate, 1.49, 1.52), 0.0, 1.0);
    }
    for (double rise : { 0.05, 0.6, 2.0 })
    {
        // A slowly strummed chord: six strings 80 ms apart swell once, never dipping
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = rise;
        const auto in = plucks (rate, 3.0, { 0.5, 0.58, 0.66, 0.74, 0.82, 0.9 }, 0.15f, 12.0);
        const auto out = run (c, in, rate);
        double previous = 0.0, worst = 0.0;
        for (double t = 0.51; t < 0.5 + rise + 0.45; t += 0.005)
        {
            const double g = gainAt (out.left, in.left, rate, t);
            worst = std::max (worst, previous - g);
            previous = std::max (previous, g);
        }
        char name[96];
        std::snprintf (name, sizeof name, "Strummed chord, Rise %.2f s: largest drop in gain", rise);
        checkRange (name, worst, 0.0, 0.01);
        std::snprintf (name, sizeof name, "Strummed chord, Rise %.2f s: full after Rise (dB)", rise);
        checkRange (name, db (gainAt (out.left, in.left, rate, 0.5 + rise + 0.45)), -0.05, 0.05);
    }
    {
        // A note that fades in by itself, after silence, still swells from nothing
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 1.0;
        auto in = tone (rate, 3.0);
        for (size_t n = 0; n < in.left.size(); ++n)
        {
            const double t = (double) n / rate;
            const auto e = (float) (t < 0.5 ? 0.0 : std::min (1.0, (t - 0.5) / 0.3));
            in.left[n] *= e;
            in.right[n] *= e;
        }
        const auto out = run (c, in, rate);
        checkRange ("A note fading in by itself: 300 ms in (dB)", db (gainAt (out.left, in.left, rate, 0.8)), -20.0, -3.0);
        checkRange ("and full after Rise (dB)", db (gainAt (out.left, in.left, rate, 2.0)), -0.05, 0.05);
    }
    {
        // After the note dies under Sensitivity, it falls back, so the next swells from nothing
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.3;
        c.sensitivityDb = -40.0;
        const auto in = plucks (rate, 2.5, { 0.2 }, 0.5f, 0.5);   // under -40 dB after about 0.3 s
        auto later = plucks (rate, 2.5, { 1.5 }, 0.5f, 3.0);
        Stereo both = in;
        for (size_t n = 0; n < both.left.size(); ++n)
        {
            both.left[n] += later.left[n];
            both.right[n] += later.right[n];
        }
        const auto out = run (c, both, rate);
        checkRange ("A note after silence: 10 ms in (dB)", db (gainAt (out.left, both.left, rate, 1.5)), -400.0, -25.0);
        // Too quiet for Sensitivity: it stays silent
        Controls quiet = c;
        const auto soft = plucks (rate, 1.5, { 0.2 }, 0.005f, 20.0);    // -46 dB
        checkRange ("A note under Sensitivity stays silent (dB)", db (gainAt (run (quiet, soft, rate).left, soft.left, rate, 1.0) + 1e-9), -400.0, -100.0);
    }
    {
        // Position rides on the swell
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.2;
        c.position = 0.5;
        const auto in = plucks (rate, 1.5, { 0.2 }, 0.5f, 20.0);
        checkRange ("Swell at Position 50%: full after Rise (dB)", db (gainAt (run (c, in, rate).left, in.left, rate, 0.8)), -12.1, -11.9);
    }
    {
        // Linked: both sides get the same gain, whichever is louder
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.4;
        auto in = plucks (rate, 1.5, { 0.2 }, 0.5f, 20.0);
        for (auto& x : in.right)
            x *= 0.1f;
        const auto out = run (c, in, rate);
        bool same = true;
        for (size_t n = 0; n < out.left.size(); ++n)
            if (std::abs (in.left[n]) > 1e-3f)
                same = same && std::abs (out.left[n] / in.left[n] - out.right[n] / in.right[n]) < 1e-4f;
        checkTrue ("Both sides get the same gain", same);
    }

    std::printf ("\nSwitching\n");
    {
        const double rate = 48000.0;
        const auto in = tone (rate, 2.0);
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.3;
        const auto out = run (c, in, rate, [] (Volume& v, Controls& k, double t)
        {
            k.mode = t < 1.0 ? swell : pedal;
            k.active = t < 1.5;
            v.setControls (k);
        });
        checkRange ("Swell to Pedal: full (dB)", db (gainAt (out.left, in.left, rate, 1.3)), -0.05, 0.05);
        checkRange ("Switching: the largest step, re the tone's own", largestStep (out.left, rate, 0.5, 2.0) / largestStep (in.left, rate, 0.5, 2.0), 0.0, 1.01);
        Controls off;
        off.position = 0.2;
        off.active = false;
        checkTrue ("Bypassed: the input exactly", run (off, in, rate).left == in.left);
        const auto toggled = run (off, in, rate, [] (Volume& v, Controls& k, double t)
        {
            k.active = t >= 1.0;
            v.setControls (k);
        });
        checkRange ("Switched on: 20 ms after, at Position 20% (dB)", db (gainAt (toggled.left, in.left, rate, 1.03)), -28.5, -27.5);
        checkRange ("Switched on: the largest step, re the tone's own", largestStep (toggled.left, rate, 0.9, 1.2) / largestStep (in.left, rate, 0.9, 1.2), 0.0, 1.01);
    }

    std::printf (failures == 0 ? "\nAll volume tests passed\n" : "\nSome volume tests FAILED\n");
    return failures == 0 ? 0 : 1;
}
