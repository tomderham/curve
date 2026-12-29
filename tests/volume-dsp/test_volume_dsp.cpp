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

/** The output without the lookahead's delay, to measure against the input. */
std::vector<float> aligned (std::vector<float> out, double rate, const Controls& c)
{
    out.erase (out.begin(), out.begin() + latencySamples (rate, c));
    out.resize (out.size() + (size_t) latencySamples (rate, c), 0.0f);
    return out;
}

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
        c.curve = linear;
        checkRange ("Halfway, Linear (dB)", db (gainAt (run (c, in, rate).left, in.left, rate, 0.3)), -6.1, -5.9);
        c.curve = steep;
        checkRange ("Halfway, Steep (dB)", db (gainAt (run (c, in, rate).left, in.left, rate, 0.3)), -24.2, -24.0);
        c.curve = audio;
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
            checkRange (name, db (gainAt (out.left, in.left, rate, 0.5 + 0.1 * rise - 0.005)), -80.0, -24.0);
            std::snprintf (name, sizeof name, "%.0f Hz, Rise %.2f s: at half of Rise (dB)", rate, rise);
            checkRange (name, db (gainAt (out.left, in.left, rate, 0.5 + 0.5 * rise - 0.005)), -15.0, -10.0);
            std::snprintf (name, sizeof name, "%.0f Hz, Rise %.2f s: full after Rise (dB)", rate, rise);
            checkRange (name, db (gainAt (out.left, in.left, rate, 0.5 + rise + 0.02)), -0.05, 0.05);
        }
    {
        // A second pick over the first, still ringing: it swells again, without a click
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.5;
        c.restart = everyNote;
        const auto in = plucks (rate, 3.0, { 0.2, 1.5 }, 0.5f, 6.0);
        auto out = run (c, in, rate);
        out.left = aligned (out.left, rate, c);
        checkRange ("Second pick over a ringing note: full just before it (dB)", db (gainAt (out.left, in.left, rate, 1.48)), -0.05, 0.05);
        checkRange ("and 50 ms after it, swelling again (dB)", db (gainAt (out.left, in.left, rate, 1.55)), -20.1, -12.0);
        double lowest = 1.0;
        for (double t = 1.49; t < 1.7; t += 0.001)
            lowest = std::min (lowest, gainAt (out.left, in.left, rate, t));
        checkRange ("The restart dips to 20 dB down, not to silence (dB)", db (lowest), -20.1, -18.0);
        checkRange ("and full again after Rise (dB)", db (gainAt (out.left, in.left, rate, 2.06)), -0.05, 0.05);
        checkRange ("the largest step at the restart, re the input's", largestStep (out.left, rate, 1.49, 1.52) / largestStep (in.left, rate, 1.49, 1.52), 0.0, 1.0);
    }
    for (double gap : { 0.0, 0.04, 0.5 })
    {
        // Restart After Pause: playing again over a ringing note, or after a brief mute, stays at
        // full level; after half a second's silence it swells again
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.5;
        auto in = plucks (rate, 3.0, { 0.2 }, 0.5f, 6.0);
        const auto second = plucks (rate, 3.0, { 1.5 }, 0.5f, 6.0);
        for (size_t n = 0; n < in.left.size(); ++n)
        {
            const double t = (double) n / rate;
            const bool muted = gap > 0.0 && t >= 1.5 - gap && t < 1.5;
            const float first = muted || (gap > 0.0 && t >= 1.5) ? 0.0f : in.left[n];
            in.left[n] = in.right[n] = first + second.left[n];
        }
        const auto out = run (c, in, rate);
        char name[96];
        std::snprintf (name, sizeof name, "After Pause, %.0f ms mute: 30 ms after the second note (dB)", gap * 1000.0);
        const bool swellsAgain = gap > 0.2;
        checkRange (name, db (gainAt (out.left, in.left, rate, 1.53) + 1e-9), swellsAgain ? -200.0 : -0.05, swellsAgain ? -30.0 : 0.05);
    }
    {
        // Every Note: a note played while the last is still swelling restarts it
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 2.0;
        c.restart = everyNote;
        const auto in = plucks (rate, 3.5, { 0.2, 1.4 }, 0.5f, 2.0);
        auto out = run (c, in, rate);
        out.left = aligned (out.left, rate, c);
        checkRange ("Every Note, part way up: just before the next note (dB)", db (gainAt (out.left, in.left, rate, 1.38)), -12.0, -3.0);
        checkRange ("and 100 ms after it, swelling again (dB)", db (gainAt (out.left, in.left, rate, 1.5)), -20.1, -15.0);
    }
    {
        // ...but one in the first half of Rise joins it
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 2.0;
        c.restart = everyNote;
        const auto in = plucks (rate, 3.0, { 0.2, 1.0 }, 0.5f, 2.0);
        auto out = run (c, in, rate);
        out.left = aligned (out.left, rate, c);
        // Joined it's about -5.5 dB at 1.5 s; restarted it would be about -16 dB
        checkRange ("Every Note, a note 40% into Rise joins: 65% of the way up (dB)", db (gainAt (out.left, in.left, rate, 1.5)), -7.0, -4.0);
    }
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        // The lookahead: the old note is down before the new one's attack comes out
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.3;
        c.restart = everyNote;
        const auto delay = (size_t) latencySamples (rate, c);
        const auto in = plucks (rate, 2.5, { 0.2, 1.5 }, 0.5f, 6.0);
        const auto out = run (c, in, rate);
        const auto lined = aligned (out.left, rate, c);
        checkRange ("Lookahead: the delay (ms)", 1000.0 * (double) delay / rate, 9.9, 10.1);
        checkRange ("Lookahead: full before the second note (dB)", db (gainAt (lined, in.left, rate, 1.47)), -0.05, 0.05);
        checkRange ("Lookahead: the second note's first 10 ms (dB)", db (gainAt (lined, in.left, rate, 1.5)), -20.1, -18.0);
        checkRange ("Lookahead: the largest step, re the input's", largestStep (lined, rate, 1.45, 1.55) / largestStep (in.left, rate, 1.45, 1.55), 0.0, 1.0);
        c.restart = afterPause;
        checkTrue ("No delay with After Pause", latencySamples (rate, c) == 0);
    }
    for (double rise : { 0.05, 0.6, 2.0 })
    {
        // A slowly strummed chord: six strings 80 ms apart swell once, never dipping
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = rise;
        c.restart = everyNote;
        auto in = silence (rate, 3.0);
        const double strings[] { 82.4, 110.0, 146.8, 196.0, 246.9, 329.6 };
        for (size_t n = 0; n < in.left.size(); ++n)
            for (int s = 0; s < 6; ++s)
                if (const double t = (double) n / rate - 0.5 - 0.08 * s; t >= 0.0)
                    in.left[n] = in.right[n] += (float) (0.15 * std::pow (10.0, -3.0 * t / 12.0) * std::sin (2.0 * pi * strings[s] * t));
        auto out = run (c, in, rate);
        out.left = aligned (out.left, rate, c);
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
        checkRange ("A note fading in by itself: 300 ms in (dB)", db (gainAt (out.left, in.left, rate, 0.8)), -40.0, -6.0);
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
    for (int curve : { linear, audio, steep })
    {
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.curve = curve;
        c.riseSeconds = 1.0;
        const auto in = plucks (rate, 2.0, { 0.2 }, 0.5f, 20.0);
        const double half = curve == linear ? -6.0 : curve == audio ? -12.0 : -24.1;
        char name[96];
        std::snprintf (name, sizeof name, "Curve %d: at half of Rise (dB)", curve);
        checkRange (name, db (gainAt (run (c, in, rate).left, in.left, rate, 0.695)), half - 1.0, half + 1.0);
    }
    {
        // A dying note: held 10 dB under Sensitivity (-45 dB), then faded over 200 ms.
        // From -6 dB at 15 dB/s it's at -45 dB after 2.6 s and at -55 dB after 3.27 s.
        const double rate = 48000.0;
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.3;
        const auto in = plucks (rate, 4.5, { 0.2 }, 0.5f, 4.0);
        const auto out = run (c, in, rate);
        checkRange ("A dying note under Sensitivity is still open (dB)", db (gainAt (out.left, in.left, rate, 3.2)), -0.05, 0.05);
        checkRange ("and part way down its fade (dB)", db (gainAt (out.left, in.left, rate, 3.65)), -20.0, -1.0);
        checkRange ("and silent after it (dB)", db (gainAt (out.left, in.left, rate, 4.0) + 1e-9), -400.0, -100.0);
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
    {
        // Every Note's delay goes while it's bypassed, and comes back, dipping rather than clicking
        const double rate = 48000.0;
        const auto in = tone (rate, 3.0);
        Controls c;
        c.mode = swell;
        c.riseSeconds = 0.1;
        c.restart = everyNote;
        const auto out = run (c, in, rate, [] (Volume& v, Controls& k, double t)
        {
            k.active = t < 1.0 || t >= 2.0;
            v.setControls (k);
        });
        const auto delay = (size_t) latencySamples (rate, c);
        const auto differs = [&] (double from, double to, size_t late)
        {
            float largest = 0.0f;
            for (auto n = (size_t) (from * rate); n < (size_t) (to * rate); ++n)
                largest = std::max (largest, std::abs (out.left[n] - in.left[n - late]));
            return (double) largest;
        };
        checkRange ("Every Note: late by the delay", differs (0.6, 0.95, delay), 0.0, 0.001);
        checkRange ("bypassed: not late", differs (1.1, 1.95, 0), 0.0, 0.0);
        checkRange ("on again: late again", differs (2.5, 2.95, delay), 0.0, 0.001);
        checkRange ("Its bypass: the largest step, re the tone's own", largestStep (out.left, rate, 0.5, 2.9) / largestStep (in.left, rate, 0.5, 2.9), 0.0, 1.3);
        c.active = false;
        checkTrue ("No latency bypassed", latencySamples (rate, c) == 0);
    }

    std::printf (failures == 0 ? "\nAll volume tests passed\n" : "\nSome volume tests FAILED\n");
    return failures == 0 ? 0 : 1;
}
