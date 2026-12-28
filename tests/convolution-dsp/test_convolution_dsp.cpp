/*  The IR Loader's DSP: the engine against plain convolution, at every IR length its stages
    split at and any host block size; no latency; mono, stereo and true stereo; Length; the level
    match; the resampler's response; the Player's handover, pass-through, Mix and pre-delay; and
    what a long IR costs per block, worst against average.
*/

#include "../../Source/Plugins/ConvolutionDsp.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <random>

using namespace ConvolutionDsp;

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static std::vector<float> noise (size_t n, unsigned seed, float decay = 0.0f)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    std::vector<float> v (n);
    for (size_t i = 0; i < n; ++i)
        v[i] = d (rng) * (decay > 0.0f ? std::exp (-decay * (float) i / (float) n) : 1.0f);
    return v;
}

static std::vector<float> convolve (const std::vector<float>& x, const std::vector<float>& h)
{
    std::vector<float> y (x.size(), 0.0f);
    for (size_t n = 0; n < x.size(); ++n)
    {
        double sum = 0.0;
        for (size_t m = 0; m < h.size() && m <= n; ++m)
            sum += (double) h[m] * x[n - m];
        y[n] = (float) sum;
    }
    return y;
}

/** Runs the engine over x in blocks of `block` (or varying sizes, if block is 0). */
static void run (Engine& e, const std::vector<float>& x0, const std::vector<float>& x1,
                 std::vector<float>& y0, std::vector<float>& y1, int block)
{
    y0.assign (x0.size(), 0.0f);
    y1.assign (x0.size(), 0.0f);
    std::mt19937 rng (7);
    for (size_t start = 0; start < x0.size();)
    {
        const int size = block > 0 ? block : 1 + (int) (rng() % 700);
        const int n = (int) std::min ((size_t) size, x0.size() - start);
        const float* in[2] = { x0.data() + start, x1.empty() ? nullptr : x1.data() + start };
        float* out[2] = { y0.data() + start, y1.data() + start };
        e.process (in, out, n);
        start += (size_t) n;
    }
}

static double maxError (const std::vector<float>& a, const std::vector<float>& b)
{
    double worst = 0.0;
    for (size_t n = 0; n < a.size(); ++n)
        worst = std::max (worst, (double) std::abs (a[n] - b[n]));
    return worst;
}

static double peak (const std::vector<float>& a)
{
    double p = 0.0;
    for (float v : a) p = std::max (p, (double) std::abs (v));
    return p;
}

/** |H(f)| of an IR at a sample rate. */
static double magnitudeAt (const std::vector<float>& h, double hz, double rate)
{
    double re = 0.0, im = 0.0;
    for (size_t n = 0; n < h.size(); ++n)
    {
        const double w = 2.0 * pi * hz * (double) n / rate;
        re += h[n] * std::cos (w);
        im -= h[n] * std::sin (w);
    }
    return std::sqrt (re * re + im * im);
}

int main()
{
    std::printf ("Engine against plain convolution\n");
    {
        const size_t lengths[] = { 1, 10, 64, 65, 511, 512, 513, 600, 4096, 4097, 5000, 20000 };
        const int blocks[] = { 1, 7, 32, 64, 100, 512, 4099, 0 };
        const auto x = noise (30000, 1);
        bool allGood = true;
        for (size_t length : lengths)
        {
            const auto h = noise (length, 2 + (unsigned) length, 3.0f);
            const auto expected = convolve (x, h);
            const double scale = std::max (1.0, peak (expected));
            for (int block : blocks)
            {
                Matrix m;
                m[0][0] = h;
                Engine e (m, 1, true, 48000.0, 1.0);
                std::vector<float> y0, y1;
                run (e, x, {}, y0, y1, block);
                const double err = maxError (y0, expected) / scale;
                if (err > 2.0e-5 || maxError (y0, y1) > 0.0)
                {
                    std::printf ("        length %zu, block %d: error %.2g\n", length, block, err);
                    allGood = false;
                }
            }
        }
        check ("matches at lengths 1 to 20000 and blocks of 1 to 4099 (and varying), within -94 dB", allGood);
    }

    std::printf ("IRs of different lengths together\n");
    {
        const auto x0 = noise (30000, 21), x1 = noise (30000, 22);
        const std::vector<Path> paths { { 0, 0, noise (600, 23) }, { 0, 1, noise (20000, 24, 3.0f) }, { 1, 0, noise (5000, 25, 3.0f) }, { 1, 1, noise (70, 26) } };
        auto left = convolve (x0, paths[0].ir), right = convolve (x0, paths[1].ir);
        const auto left1 = convolve (x1, paths[2].ir), right1 = convolve (x1, paths[3].ir);
        for (size_t n = 0; n < left.size(); ++n) { left[n] += left1[n]; right[n] += right1[n]; }
        bool good = true;
        for (int block : { 1, 64, 512, 4099, 0 })
        {
            Engine e (paths, 2, 2, 48000.0);
            std::vector<float> y0, y1;
            run (e, x0, x1, y0, y1, block);
            good = good && maxError (y0, left) < 2.0e-5 * peak (left) && maxError (y1, right) < 2.0e-5 * peak (right);
        }
        check ("each is what it is by itself, at any block size", good);

        // One of 10 s among many just into the last stage: each takes what its own length needs
        std::vector<Path> many { { 0, 0, std::vector<float> (480000, 0.001f) } };
        for (int o = 1; o < 16; ++o) for (int i = 0; i < 16; ++i) many.push_back ({ i, o, std::vector<float> (4200, 0.001f) });
        size_t samples = 0;
        for (const auto& p : many) samples += p.ir.size();
        const Engine e (many, 16, 16, 48000.0);
        std::printf ("        %zu samples, %zu values\n", samples, e.spectraSize());
        check ("one long IR doesn't make short ones take its memory", e.spectraSize() < 5 * samples);
    }

    std::printf ("No latency\n");
    {
        const auto h = noise (9000, 3, 2.0f);
        Matrix m;
        m[0][0] = h;
        Engine e (m, 1, true, 48000.0, 1.0);
        std::vector<float> x (9000, 0.0f), y0, y1;
        x[0] = 1.0f;
        run (e, x, {}, y0, y1, 32);
        check ("an impulse gives the IR from the first sample", maxError (y0, h) < 1.0e-5);

        // After loud noise, reset: the next impulse gives the IR alone, with nothing of the noise
        const auto loud = noise (20000, 4);
        run (e, loud, {}, y0, y1, 32);
        e.reset();
        run (e, x, {}, y0, y1, 32);
        check ("reset leaves nothing of what came before", maxError (y0, h) < 1.0e-5);
    }

    std::printf ("Stereo and true stereo\n");
    {
        const auto ll = noise (6000, 10, 3.0f), lr = noise (6000, 11, 3.0f), rl = noise (5000, 12, 3.0f), rr = noise (7000, 13, 3.0f);
        const auto xl = noise (20000, 14), xr = noise (20000, 15);

        auto e = makeEngine ({ ll, lr, rl, rr }, 48000.0, 2, 1.0);
        std::vector<float> y0, y1;
        run (*e, xl, xr, y0, y1, 128);
        auto el = convolve (xl, ll), er = convolve (xl, lr);
        const auto el2 = convolve (xr, rl), er2 = convolve (xr, rr);
        for (size_t n = 0; n < el.size(); ++n) { el[n] += el2[n]; er[n] += er2[n]; }
        check ("true stereo: L to L and R, R to L and R", maxError (y0, el) / peak (el) < 2.0e-5 && maxError (y1, er) / peak (er) < 2.0e-5);

        auto mono = makeEngine ({ ll, lr, rl, rr }, 48000.0, 1, 1.0);
        run (*mono, xl, {}, y0, y1, 128);
        auto ml = convolve (xl, ll), mr = convolve (xl, lr);
        const auto ml2 = convolve (xl, rl), mr2 = convolve (xl, rr);
        for (size_t n = 0; n < ml.size(); ++n) { ml[n] += ml2[n]; mr[n] += mr2[n]; }
        check ("true stereo from a mono input: both of the IR's inputs", maxError (y0, ml) / peak (ml) < 2.0e-5 && maxError (y1, mr) / peak (mr) < 2.0e-5);

        auto stereo = makeEngine ({ ll, rr }, 48000.0, 2, 1.0);
        run (*stereo, xl, xr, y0, y1, 128);
        const auto sl = convolve (xl, ll), sr = convolve (xr, rr);
        check ("stereo: L to L, R to R", maxError (y0, sl) / peak (sl) < 2.0e-5 && maxError (y1, sr) / peak (sr) < 2.0e-5);

        auto monoIr = makeEngine ({ ll }, 48000.0, 2, 1.0);
        run (*monoIr, xl, xr, y0, y1, 128);
        const auto ml1 = convolve (xl, ll), mr1 = convolve (xr, ll);
        check ("mono IR, stereo input: each side through it", maxError (y0, ml1) / peak (ml1) < 2.0e-5 && maxError (y1, mr1) / peak (mr1) < 2.0e-5);

        check ("no channels: an empty engine", makeEngine ({}, 48000.0, 2, 1.0)->isEmpty());
    }

    std::printf ("Length\n");
    {
        auto h = noise (10000, 20, 1.0f);
        auto full = makeEngine ({ h }, 48000.0, 1, 1.0);
        auto half = makeEngine ({ h }, 48000.0, 1, 0.5);
        check ("Length 100% keeps it all", full->length() == 10000);
        check ("Length 50% keeps half", half->length() == 5000);
        check ("the level match is the whole IR's, at any Length", std::abs (full->autoGain() - half->autoGain()) < 1.0e-12);

        std::vector<float> x (12000, 0.0f), y0, y1;
        x[0] = 1.0f;
        run (*half, x, {}, y0, y1, 64);
        check ("fades out to the end", std::abs (y0[4999]) < 0.01f * std::abs (h[4999]) + 1.0e-6f && std::abs (y0[3000] - h[3000]) < 1.0e-5f && std::abs (y0[5000]) < 1.0e-6f);

        auto padded = h;
        padded.resize (30000, 0.0f);
        check ("trailing silence is left off", makeEngine ({ padded }, 48000.0, 1, 1.0)->length() == 10000);
    }

    std::printf ("Level match\n");
    {
        const auto h = noise (3000, 30, 4.0f);
        auto e = makeEngine ({ h }, 48000.0, 1, 1.0);
        const auto x = noise (96000, 31);
        std::vector<float> y0, y1;
        run (*e, x, {}, y0, y1, 256);
        double px = 0.0, py = 0.0;
        for (size_t n = 4000; n < x.size(); ++n) { px += (double) x[n] * x[n]; py += (double) y0[n] * y0[n]; }
        const double db = 10.0 * std::log10 (py * e->autoGain() * e->autoGain() / px);
        std::printf ("        noise through it, matched: %+.2f dB\n", db);
        check ("noise comes out within 0.5 dB of its level", std::abs (db) < 0.5);
    }

    std::printf ("Resampling\n");
    {
        // A low-pass IR at 44.1 kHz: its response must be the same at 48 and 96 kHz, and back
        std::vector<float> h (400);
        for (size_t n = 0; n < h.size(); ++n)
        {
            const double t = (double) n - 200.0;
            const double fc = 5000.0 / 44100.0;
            const double sinc = t == 0.0 ? 2.0 * fc : std::sin (2.0 * pi * fc * t) / (pi * t);
            h[n] = (float) (sinc * (0.5 - 0.5 * std::cos (2.0 * pi * (double) n / 399.0)));
        }
        bool ok = true;
        for (double to : { 48000.0, 96000.0, 22050.0 })
        {
            const auto r = resample (h, 44100.0, to);
            for (double hz : { 100.0, 1000.0, 3000.0 })
            {
                const double a = 20.0 * std::log10 (magnitudeAt (h, hz, 44100.0));
                const double b = 20.0 * std::log10 (magnitudeAt (r, hz, to));
                if (std::abs (a - b) > 0.05)
                {
                    std::printf ("        to %.0f Hz at %.0f Hz: %.3f against %.3f dB\n", to, hz, b, a);
                    ok = false;
                }
            }
        }
        check ("an IR's response is kept within 0.05 dB at 22.05, 48 and 96 kHz", ok);
        check ("the same rate leaves it alone", resample (h, 48000.0, 48000.0) == h);
    }

    std::printf ("Player\n");
    {
        Player player;
        player.prepare (48000.0, 2, 256);
        Settings s;
        s.autoLevel = false;
        player.setSettings (s);

        auto l = noise (4800, 40), r = noise (4800, 41);
        auto pl = l, pr = r;
        player.process (pl.data(), pr.data(), false, (int) pl.size());
        check ("no IR: the input passes through", pl == l && pr == r);

        player.setExpecting (true);
        pl = l; pr = r;
        player.process (pl.data(), pr.data(), false, (int) pl.size());
        check ("an IR on its way, at Mix 100%: silent, after fading", peak (std::vector<float> (pl.begin() + 2400, pl.end())) < 1.0e-6);

        const auto h = noise (2000, 42, 3.0f);
        player.offer (makeEngine ({ h }, 48000.0, 2, 1.0));
        player.setExpecting (false);
        const auto x = noise (48000, 43);
        auto yl = x, yr = x;
        player.process (yl.data(), yr.data(), false, (int) yl.size());
        const auto expected = convolve (x, h);
        std::vector<float> tail (yl.begin() + 24000, yl.end()), expectedTail (expected.begin() + 24000, expected.end());
        check ("once faded in, it's the convolution", maxError (tail, expectedTail) < 1.0e-4);
        check ("it says it has an IR", player.hasIr());

        // A second IR: the first goes to the slot once faded out
        player.offer (makeEngine ({ noise (1000, 44, 3.0f) }, 48000.0, 2, 1.0));
        yl = x; yr = x;
        player.process (yl.data(), yr.data(), false, 4800);
        check ("the old engine waits to be deleted, after the fade", player.takeRetired() != nullptr);
        check ("only once", player.takeRetired() == nullptr);

        // Made for another rate: not used
        player.offer (makeEngine ({ h }, 44100.0, 2, 1.0));
        yl = x; yr = x;
        player.process (yl.data(), yr.data(), false, 256);
        check ("an engine for another rate is set aside", player.takeRetired() != nullptr);

        s.mix = 0.0;
        player.setSettings (s);
        yl = x; yr = x;
        player.process (yl.data(), yr.data(), false, 48000);
        check ("Mix 0%: the input, once Mix has settled", maxError (std::vector<float> (yl.begin() + 24000, yl.end()),
                                                                     std::vector<float> (x.begin() + 24000, x.end())) < 1.0e-5);

        // Pre-delay: an impulse comes out that much later
        // One bad sample in, whatever the Mix: none out
        Player bad;
        Settings mixed;
        mixed.mix = 0.5;
        bad.setSettings (mixed);
        bad.prepare (48000.0, 2, 64);
        std::vector<float> badL (64, 0.1f), badR (64, 0.1f);
        badL[10] = std::numeric_limits<float>::quiet_NaN();
        badR[11] = std::numeric_limits<float>::infinity();
        bad.process (badL.data(), badR.data(), false, 64);
        const auto finite = [] (const std::vector<float>& v) { return std::all_of (v.begin(), v.end(), [] (float s) { return std::isfinite (s); }); };
        check ("a sample that isn't a number isn't passed on", finite (badL) && finite (badR));

        Player delayed;
        delayed.prepare (48000.0, 1, 512);
        Settings d;
        d.autoLevel = false;
        d.preDelayMs = 10.0;
        delayed.setSettings (d);
        std::vector<float> unit { 1.0f };
        delayed.offer (makeEngine ({ unit }, 48000.0, 1, 1.0));
        std::vector<float> settle (48000, 0.0f), settleR (48000, 0.0f);
        delayed.process (settle.data(), settleR.data(), true, 48000);
        std::vector<float> impulse (2000, 0.0f), impulseR (2000, 0.0f);
        impulse[0] = 1.0f;
        delayed.process (impulse.data(), impulseR.data(), true, 2000);
        check ("Pre-delay 10 ms: 480 samples later, on both sides", std::abs (impulse[480] - 1.0f) < 1.0e-5 && std::abs (impulseR[480] - 1.0f) < 1.0e-5
                                                                        && std::abs (impulse[0]) < 1.0e-6);
    }

    std::printf ("Cost per block\n");
    {
        // A 10 s true-stereo IR at 96 kHz, 32-sample blocks: the worst block against the average
        const size_t length = 960000;
        auto e = makeEngine ({ noise (length, 50, 6.0f), noise (length, 51, 6.0f), noise (length, 52, 6.0f), noise (length, 53, 6.0f) },
                             96000.0, 2, 1.0);
        // Timed over the last second, once the IR's whole length has been filled
        const auto xl = noise (length + 96000, 54), xr = noise (length + 96000, 55);
        std::vector<float> yl (32), yr (32);
        std::vector<double> times;
        for (size_t start = 0; start + 32 <= xl.size(); start += 32)
        {
            if (start < length)
            {
                const float* in[2] = { xl.data() + start, xr.data() + start };
                float* out[2] = { yl.data(), yr.data() };
                e->process (in, out, 32);
                continue;
            }

            const float* in[2] = { xl.data() + start, xr.data() + start };
            float* out[2] = { yl.data(), yr.data() };
            const auto t0 = std::chrono::steady_clock::now();
            e->process (in, out, 32);
            const double us = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count();
            times.push_back (us);
        }
        // Against the average, not the clock, and the 99.9th percentile, not the worst, so a slower
        // or busier machine (CI's runners) measures the same: a few blocks may be preempted
        const double average = std::accumulate (times.begin(), times.end(), 0.0) / (double) times.size();
        std::sort (times.begin(), times.end());
        const double high = times[times.size() * 999 / 1000], worst = times.back();
        std::printf ("        average %.1f us, 99.9th percentile %.1f us, worst %.1f us, of a 333 us block (%.1f%% of a core)\n",
                     average, high, worst, 100.0 * average / 333.3);
        check ("the average is under a third of the block", average < 111.0);
        check ("the 99.9th percentile is under 12 times the average", high < 12.0 * average);
    }

    std::printf ("A cabinet's picture\n");
    {
        // An impulse is flat; a low-pass's own impulse response shows its slope (the bands average it, which
        // near half the rate, where it's steepest, comes to half a dB)
        std::vector<float> impulse (2000, 0.0f);
        impulse[0] = 0.5f;
        const auto flat = responseDb ({ impulse }, 48000.0, 1.0, 160, 50.0, 20000.0);
        check ("an impulse: flat at 0 dB", std::all_of (flat.begin(), flat.end(), [] (float v) { return std::abs (v) < 0.01f; }));

        Biquad f;
        f.set (false, 2000.0, 48000.0);
        auto low = impulse;
        for (auto& v : low) v = f.process (v);
        const auto response = responseDb ({ low }, 48000.0, 1.0, 160, 50.0, 20000.0);
        double worst = 0.0;
        for (size_t i = 0; i < response.size(); ++i)
            worst = std::max (worst, std::abs (response[i] - f.gainDb (50.0 * std::pow (400.0, ((double) i + 0.5) / 160.0), 48000.0)));
        std::printf ("        a low-pass's response against its gain: within %.2f dB\n", worst);
        check ("a low-pass at 2 kHz: its response, within 1 dB", worst < 1.0);
        check ("a filter's gain: 3 dB down at its corner", std::abs (f.gainDb (2000.0, 48000.0) + 3.01) < 0.02);
        check ("past half the file's rate: nothing", responseDb ({ impulse }, 22050.0, 1.0, 160, 50.0, 20000.0).back() <= -120.0f);

        // A cabinet rings for tens of milliseconds, a room for longer, whatever silence follows
        auto cabinet = noise (4800, 60, 0.0f), room = noise (48000, 61, 0.0f);
        for (size_t n = 0; n < cabinet.size(); ++n) cabinet[n] *= (float) std::exp (-(double) n / 480.0);
        for (size_t n = 0; n < room.size(); ++n)    room[n] *= (float) std::exp (-(double) n / 4800.0);
        cabinet.resize (48000, 0.0f);
        check ("a cabinet's ring is short, a room's isn't", ringSeconds ({ cabinet }, 48000.0) < 0.06 && ringSeconds ({ room }, 48000.0) > 0.3);
        check ("silence has none", ringSeconds ({ std::vector<float> (100, 0.0f) }, 48000.0) == 0.0);
    }

    std::printf (failures == 0 ? "\nAll passed\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
