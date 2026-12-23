// Checks the Widener's processing. Micro-Pitch: the voices' tuning, level and steps through splices, their
// delays, Mix 0% bit for bit, block sizes. Studio: its latency, the double early and late, never too close.
// Double: the dry side untouched, the mono sum at Complementary, one lag per
// note within the feel's range, the detuning, no clicks, the vocal sibilant duck, block sizes, seeds, silence.
// Width: bit for bit at 100%, the mono sum, the correlation guard overall and
// per band, Bass Mono, block sizes. Spread: the mono sum is the input's, for a mono and a stereo input; the
// coherence between the sides in each third-octave band follows Amount; each side's spectrum, smoothed as
// the ear hears it, is flat; nothing is added below Bass Mono; the decorrelator's design at each sample rate;
// how far an attack is smeared, and the transient guard; block sizes don't change the result; Amount glides;
// silence, sleep and denormals; and the cost. Build and run: tests/widener-dsp/run.sh

#include "../../Source/Plugins/WidenerDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace WidenerDsp;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-70s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-70s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

void checkTrue (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

double db (double power) { return 10.0 * std::log10 (std::max (power, 1e-30)); }

struct Stereo { std::vector<float> left, right; };

Stereo silence (double rate, double seconds)
{
    const auto n = (size_t) (seconds * rate);
    return { std::vector<float> (n, 0.0f), std::vector<float> (n, 0.0f) };
}

/** White noise, the same on both sides (mono), or independent on the two (stereo). */
Stereo noise (double rate, double seconds, float rms = 0.1f, unsigned seed = 1, bool stereo = false)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> d (0.0f, rms);
    auto s = silence (rate, seconds);
    for (size_t n = 0; n < s.left.size(); ++n)
    {
        s.left[n] = d (rng);
        s.right[n] = stereo ? d (rng) : s.left[n];
    }
    return s;
}

/** Runs a signal through a fresh Spread in uneven blocks (or the given block size). */
Stereo run (const SpreadControls& c, Stereo s, double rate, bool mono, int block = 0)
{
    Spread spread;
    spread.setControls (c);
    spread.prepare (rate);
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t at = 0;
    for (int b = 0; at < s.left.size(); ++b)
    {
        const auto n = std::min<size_t> (s.left.size() - at, (size_t) (block > 0 ? block : sizes[b % 5]));
        spread.process (s.left.data() + at, s.right.data() + at, mono, (int) n);
        at += n;
    }
    return s;
}

//==============================================================================
void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto w = std::polar (1.0, -2.0 * pi / (double) len);
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> v (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto x = a[i + k], y = a[i + k + len / 2] * v;
                a[i + k] = x + y;
                a[i + k + len / 2] = x - y;
                v *= w;
            }
        }
    }
}

/** Welch-averaged auto and cross spectra of two signals. */
struct Spectra
{
    std::vector<double> xx, yy;
    std::vector<std::complex<double>> xy;
    double binHz = 0.0;

    Spectra (const std::vector<float>& x, const std::vector<float>& y, double rate, size_t size = 8192, size_t skip = 0)
        : xx (size / 2), yy (size / 2), xy (size / 2), binHz (rate / (double) size)
    {
        std::vector<double> window (size);
        for (size_t i = 0; i < size; ++i) window[i] = 0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) size);
        for (size_t at = skip; at + size <= x.size(); at += size / 2)
        {
            std::vector<std::complex<double>> a (size), b (size);
            for (size_t i = 0; i < size; ++i) { a[i] = window[i] * x[at + i]; b[i] = window[i] * y[at + i]; }
            fft (a);
            fft (b);
            for (size_t k = 0; k < size / 2; ++k)
            {
                xx[k] += std::norm (a[k]);
                yy[k] += std::norm (b[k]);
                xy[k] += a[k] * std::conj (b[k]);
            }
        }
    }

    /** Over the bins from lo to hi Hz. */
    double coherence (double lo, double hi) const
    {
        double px = 0.0, py = 0.0;
        std::complex<double> c;
        for (size_t k = (size_t) (lo / binHz); k <= (size_t) (hi / binHz) && k < xx.size(); ++k)
        {
            px += xx[k];
            py += yy[k];
            c += xy[k];
        }
        return std::abs (c) / std::sqrt (std::max (px * py, 1e-300));
    }

    /** x's power against y's, in dB. */
    double ratioDb (double lo, double hi) const
    {
        double px = 0.0, py = 0.0;
        for (size_t k = (size_t) (lo / binHz); k <= (size_t) (hi / binHz) && k < xx.size(); ++k)
        {
            px += xx[k];
            py += yy[k];
        }
        return db (px) - db (py);
    }
};

template <typename Band>
void thirdOctaves (double from, double to, Band band)
{
    for (double centre = from; centre <= to * 1.01; centre *= std::pow (2.0, 1.0 / 3.0))
        band (centre / 1.1225, centre * 1.1225);
}

std::vector<float> side (const Stereo& s)
{
    std::vector<float> m (s.left.size());
    for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (s.left[i] - s.right[i]);
    return m;
}

//==============================================================================
void testMonoSum()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        SpreadControls c;
        c.amount = 1.0;
        c.guard = 0.5;
        const auto in = noise (rate, 2.0, 0.3f);
        const auto out = run (c, in, rate, true);
        double worst = 0.0;
        for (size_t i = 0; i < in.left.size(); ++i)
            worst = std::max (worst, (double) std::abs (0.5f * (out.left[i] + out.right[i]) - in.left[i]));
        char name[96];
        std::snprintf (name, sizeof name, "mono input: mono sum minus input, dBFS (%.0f Hz)", rate);
        checkRange (name, 20.0 * std::log10 (std::max (worst, 1e-30)), -400.0, -130.0);

        const auto stereoIn = noise (rate, 2.0, 0.3f, 7, true);
        const auto stereoOut = run (c, stereoIn, rate, false);
        worst = 0.0;
        for (size_t i = 0; i < stereoIn.left.size(); ++i)
            worst = std::max (worst, (double) std::abs ((stereoOut.left[i] + stereoOut.right[i]) - (stereoIn.left[i] + stereoIn.right[i])));
        std::snprintf (name, sizeof name, "stereo input: mono sum minus input's, dBFS (%.0f Hz)", rate);
        checkRange (name, 20.0 * std::log10 (std::max (worst, 1e-30)), -400.0, -125.0);
    }
}

void testCoherence()
{
    const double rate = 48000.0;
    for (double amount : { 0.4, 0.7, 1.0 })
    {
        SpreadControls c;
        c.amount = amount;
        c.guard = 0.0;
        c.bassMonoHz = 20.0;
        const auto out = run (c, noise (rate, 20.0), rate, true);
        const Spectra s (out.left, out.right, rate);
        const double expected = (1.0 - amount * amount) / (1.0 + amount * amount);
        // The design allows a band more correlation at the bottom, where a third octave spans only a couple
        // of the response's ripples: up to 0.25 below 400 Hz and 0.15 below 800 Hz, against 0.1 above.
        double worstLow = 0.0, worstHigh = 0.0;
        thirdOctaves (250.0, 16000.0, [&] (double lo, double hi)
        {
            const double error = std::abs (s.coherence (lo, hi) - expected);
            (lo < 800.0 / 1.1225 ? worstLow : worstHigh) = std::max (lo < 800.0 / 1.1225 ? worstLow : worstHigh, error);
        });
        char name[96];
        std::snprintf (name, sizeof name, "Amount %.0f%%: worst band coherence error, 250-630 Hz (expected %.2f)", amount * 100.0, expected);
        checkRange (name, worstLow, 0.0, 0.25);
        std::snprintf (name, sizeof name, "Amount %.0f%%: worst band coherence error, 800 Hz-16 kHz (expected %.2f)", amount * 100.0, expected);
        checkRange (name, worstHigh, 0.0, 0.12);
    }
}

void testColoration()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        SpreadControls c;
        c.amount = 0.7;
        c.guard = 0.0;
        c.bassMonoHz = 20.0;
        const auto in = noise (rate, 20.0);
        const auto out = run (c, in, rate, true);
        const double expected = db (1.0 + c.amount * c.amount);
        for (int sideIndex = 0; sideIndex < 2; ++sideIndex)
        {
            const Spectra s (sideIndex == 0 ? out.left : out.right, in.left, rate);
            double worst = 0.0;
            thirdOctaves (250.0, 16000.0, [&] (double lo, double hi) { worst = std::max (worst, std::abs (s.ratioDb (lo, hi) - expected)); });
            char name[96];
            std::snprintf (name, sizeof name, "%s alone, Amount 70%%: worst third-octave deviation, dB (%.0f Hz)", sideIndex == 0 ? "left" : "right", rate);
            checkRange (name, worst, 0.0, 1.0);
        }
    }
}

void testBassMono()
{
    const double rate = 48000.0;
    SpreadControls c;
    c.amount = 1.0;
    c.guard = 0.0;
    c.bassMonoHz = 200.0;
    const auto in = noise (rate, 10.0);
    const auto out = run (c, in, rate, true);
    const Spectra s (side (out), in.left, rate);
    checkRange ("Bass Mono 200 Hz: side against input, 40-100 Hz, dB", s.ratioDb (40.0, 100.0), -200.0, -22.0);
    checkRange ("Bass Mono 200 Hz: side against input, 600 Hz-10 kHz, dB", s.ratioDb (600.0, 10000.0), -0.7, 0.5);
}

void testDesign()
{
    for (double rate : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        Decorrelator d;
        d.design (rate);
        double energy = 0.0;
        for (const auto& t : d.getTaps()[2]) energy += (double) t.gain * t.gain;
        char name[96];
        std::snprintf (name, sizeof name, "decorrelator design score, under 1 is within targets (%.0f Hz)", rate);
        checkRange (name, d.getDesignScore(), 0.0, 1.2);
        std::snprintf (name, sizeof name, "decorrelator energy of the high band's sequence (%.0f Hz)", rate);
        checkRange (name, energy, 0.999, 1.001);
        std::snprintf (name, sizeof name, "decorrelator length, ms (%.0f Hz)", rate);
        checkRange (name, d.getTailSamples() / rate * 1000.0, 45.0, 51.0);
    }
}

/** A pick-like attack: a burst of noise with a 1 ms rise and a 300 ms decay, after silence. */
Stereo pluck (double rate)
{
    auto s = silence (rate, 1.0);
    std::mt19937 rng (3);
    std::normal_distribution<float> d (0.0f, 0.3f);
    const auto start = (size_t) (0.1 * rate);
    for (size_t i = start; i < s.left.size(); ++i)
    {
        const double t = (double) (i - start) / rate;
        s.left[i] = s.right[i] = d (rng) * (float) (std::min (1.0, t / 0.001) * std::exp (-t / 0.3));
    }
    return s;
}

void testTransients()
{
    const double rate = 48000.0;

    // An impulse: how long until the side has 90% of its energy.
    {
        SpreadControls c;
        c.amount = 1.0;
        c.guard = 0.0;
        c.bassMonoHz = 20.0;
        auto in = silence (rate, 0.5);
        in.left[100] = 1.0f;
        const auto s = side (run (c, in, rate, true));
        double total = 0.0;
        for (float v : s) total += (double) v * v;
        double sum = 0.0;
        size_t i = 0;
        for (; i < s.size() && sum < 0.9 * total; ++i) sum += (double) s[i] * s[i];
        checkRange ("impulse: side reaches 90% of its energy within, ms", (double) (i - 100) / rate * 1000.0, 0.0, 20.0);
    }

    // The transient guard: the side's energy in the first 10 ms of an attack, against the next 40 ms.
    double firstLevel[2] {};
    for (int g = 0; g < 2; ++g)
    {
        SpreadControls c;
        c.amount = 1.0;
        c.guard = g == 0 ? 0.0 : SpreadControls().guard;
        c.bassMonoHz = 20.0;
        const auto s = side (run (c, pluck (rate), rate, true));
        const auto start = (size_t) (0.1 * rate), early = (size_t) (0.010 * rate), late = (size_t) (0.050 * rate);
        double first = 0.0, rest = 0.0;
        for (size_t i = start; i < start + early; ++i) first += (double) s[i] * s[i];
        for (size_t i = start + early; i < start + late; ++i) rest += (double) s[i] * s[i];
        firstLevel[g] = db (first / (double) early) - db (rest / (double) (late - early));
    }
    checkRange ("default guard: side's first 10 ms of an attack, lower than with no guard, dB", firstLevel[0] - firstLevel[1], 4.0, 40.0);

    // With the guard full on, a steady sound's side is barely changed.
    {
        SpreadControls c;
        c.amount = 1.0;
        c.bassMonoHz = 20.0;
        c.guard = 0.0;
        const auto open = side (run (c, noise (48000.0, 3.0), rate, true));
        c.guard = 1.0;
        const auto guarded = side (run (c, noise (48000.0, 3.0), rate, true));
        double a = 0.0, b = 0.0;
        for (size_t i = (size_t) rate; i < open.size(); ++i) { a += (double) open[i] * open[i]; b += (double) guarded[i] * guarded[i]; }
        checkRange ("guard 100%: steady noise's side level change, dB", db (b) - db (a), -3.0, 0.1);
    }
}

void testBlocks()
{
    const double rate = 48000.0;
    SpreadControls c;
    const auto in = noise (rate, 1.0);
    const auto a = run (c, in, rate, true, 1);
    const auto b = run (c, in, rate, true, 4096);
    const auto u = run (c, in, rate, true);
    bool same = true;
    for (size_t i = 0; i < in.left.size(); ++i)
        same = same && a.left[i] == b.left[i] && a.right[i] == b.right[i] && a.left[i] == u.left[i] && a.right[i] == u.right[i];
    checkTrue ("block sizes 1, 4096 and uneven give the same output", same);
}

void testGlide()
{
    // Amount from 0 to 100% on steady noise: the side's level ramps up over tens of milliseconds, not at once.
    const double rate = 48000.0;
    Spread spread;
    SpreadControls c;
    c.amount = 0.0;
    c.guard = 0.0;
    spread.setControls (c);
    spread.prepare (rate);
    auto s = noise (rate, 1.0);
    const size_t change = 24000;
    spread.process (s.left.data(), s.right.data(), true, (int) change);
    c.amount = 1.0;
    spread.setControls (c);
    spread.process (s.left.data() + change, s.right.data() + change, true, (int) (s.left.size() - change));

    const auto sideRms = [&] (double from, double to)
    {
        double sum = 0.0;
        const auto a = change + (size_t) (from * rate), b = change + (size_t) (to * rate);
        for (size_t i = a; i < b; ++i) { const double v = 0.5 * (s.left[i] - s.right[i]); sum += v * v; }
        return std::sqrt (sum / (double) (b - a));
    };
    const double steady = sideRms (0.3, 0.5);
    checkRange ("Amount 0 to 100%: side in the first 2 ms, against steady", sideRms (0.0, 0.002) / steady, 0.0, 0.15);
    checkRange ("Amount 0 to 100%: side from 150 to 250 ms, against steady", sideRms (0.15, 0.25) / steady, 0.9, 1.1);
}

void testSilence()
{
    const double rate = 48000.0;
    Spread spread;
    spread.setControls ({});
    spread.prepare (rate);
    auto s = noise (rate, 0.5);
    spread.process (s.left.data(), s.right.data(), true, (int) s.left.size());
    checkTrue ("awake while there's sound", ! spread.isAsleep());

    auto quiet = silence (rate, 1.0);
    quiet.left[0] = 1e-30f;   // a denormal-range input
    bool finite = true, quietTail = true, zeroTail = true;
    for (size_t at = 0; at < quiet.left.size(); at += 256)
        spread.process (quiet.left.data() + at, quiet.right.data() + at, true, (int) std::min<size_t> (256, quiet.left.size() - at));
    for (size_t i = 0; i < quiet.left.size(); ++i)
    {
        finite = finite && std::isfinite (quiet.left[i]) && std::isfinite (quiet.right[i]);
        if (i > (size_t) (0.1 * rate))
            quietTail = quietTail && std::abs (quiet.left[i]) < 1e-10f && std::abs (quiet.right[i]) < 1e-10f;
        if (i > (size_t) (0.3 * rate))
            zeroTail = zeroTail && quiet.left[i] == 0.0f && quiet.right[i] == 0.0f;
    }
    checkTrue ("silence after sound: finite", finite);
    checkTrue ("silence after sound: below -200 dBFS within 100 ms", quietTail);
    checkTrue ("silence after sound: exactly zero after 300 ms", zeroTail);
    checkTrue ("silence after sound: asleep", spread.isAsleep());

    auto again = noise (rate, 0.1);
    const auto copy = again;
    spread.process (again.left.data(), again.right.data(), true, (int) again.left.size());
    double sum = 0.0, ref = 0.0;
    for (size_t i = 0; i < again.left.size(); ++i) { sum += std::abs (0.5f * (again.left[i] + again.right[i]) - copy.left[i]); ref += std::abs (copy.left[i]); }
    checkTrue ("wakes on sound, mono sum still the input", sum < ref * 1e-5);
}

void testCost()
{
    const double rate = 48000.0;
    SpreadControls c;
    auto in = noise (rate, 10.0);
    Spread spread;
    spread.setControls (c);
    spread.prepare (rate);
    const auto start = std::chrono::steady_clock::now();
    for (size_t at = 0; at < in.left.size(); at += 256)
        spread.process (in.left.data() + at, in.right.data() + at, true, 256);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    checkCost ("Spread at 48 kHz: share of one core, %", seconds / 10.0 * 100.0, 0.0, 1.5);

    const auto designStart = std::chrono::steady_clock::now();
    Decorrelator d;
    d.design (96000.0, 99);   // a seed no other test uses, so it isn't a copy from the cache
    const double designSeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - designStart).count();
    checkCost ("decorrelator design at 96 kHz, ms", designSeconds * 1000.0, 0.0, 150.0);

    const auto copyStart = std::chrono::steady_clock::now();
    Decorrelator again;
    again.design (96000.0, 99);
    const double copySeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - copyStart).count();
    checkCost ("the same design again, from the cache, ms", copySeconds * 1000.0, 0.0, 2.0);
    checkTrue ("the cached design is the same", again.getDesignScore() == d.getDesignScore());
}
//==============================================================================
/** A stereo input whose sides have a set correlation: mid noise at 'midRms' and independent side noise at
    'sideRms', so the correlation is (Pm - Ps) / (Pm + Ps). */
Stereo correlated (double rate, double seconds, float midRms, float sideRms, unsigned seed = 11)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> m (0.0f, midRms), sd (0.0f, sideRms);
    auto s = silence (rate, seconds);
    for (size_t n = 0; n < s.left.size(); ++n)
    {
        const float a = m (rng), b = sd (rng);
        s.left[n] = a + b;
        s.right[n] = a - b;
    }
    return s;
}

Stereo runWidth (const WidthControls& c, Stereo s, double rate, int block = 0)
{
    Width w;
    w.setControls (c);
    w.prepare (rate);
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t at = 0;
    for (int b = 0; at < s.left.size(); ++b)
    {
        const auto n = std::min<size_t> (s.left.size() - at, (size_t) (block > 0 ? block : sizes[b % 5]));
        w.process (s.left.data() + at, s.right.data() + at, (int) n);
        at += n;
    }
    return s;
}

double correlation (const Stereo& s, size_t from)
{
    double lr = 0.0, ll = 0.0, rr = 0.0;
    for (size_t i = from; i < s.left.size(); ++i)
    {
        lr += (double) s.left[i] * s.right[i];
        ll += (double) s.left[i] * s.left[i];
        rr += (double) s.right[i] * s.right[i];
    }
    return lr / std::sqrt (ll * rr);
}

void testWidth()
{
    const double rate = 48000.0;
    const auto in = correlated (rate, 4.0, 0.1f, 0.0577f);   // correlation 0.5

    for (bool guard : { false, true })
    {
        WidthControls c;
        c.guard = guard;
        const auto out = runWidth (c, in, rate);
        checkTrue (guard ? "Width 100%, guard on: output is the input, bit for bit" : "Width 100%, guard off: output is the input, bit for bit",
                   out.left == in.left && out.right == in.right);
    }

    // An input already out of phase is left alone at 100%, guard or not.
    {
        const auto wide = correlated (rate, 2.0, 0.05f, 0.1f);
        const auto out = runWidth ({}, wide, rate);
        checkTrue ("Width 100%: an out-of-phase input passes bit for bit", out.left == wide.left && out.right == wide.right);
    }

    {
        WidthControls c;
        c.width = 0.0;
        const auto out = runWidth (c, in, rate);
        double worst = 0.0;
        for (size_t i = (size_t) (0.2 * rate); i < out.left.size(); ++i)
            worst = std::max (worst, (double) std::abs (out.left[i] - out.right[i]));
        checkRange ("Width 0%: largest difference between the sides", worst, 0.0, 1e-6);
    }

    for (double width : { 0.5, 1.5, 2.0 })
        for (bool guard : { false, true })
        {
            WidthControls c;
            c.width = width;
            c.guard = guard;
            c.bassMonoHz = guard ? 120.0 : 0.0;
            const auto out = runWidth (c, in, rate);
            double worst = 0.0;
            for (size_t i = 0; i < out.left.size(); ++i)
                worst = std::max (worst, (double) std::abs ((out.left[i] + out.right[i]) - (in.left[i] + in.right[i])));
            char name[96];
            std::snprintf (name, sizeof name, "Width %.0f%%%s: mono sum minus input's, dBFS", width * 100.0, guard ? ", guard, Bass Mono" : "");
            checkRange (name, 20.0 * std::log10 (std::max (worst, 1e-30)), -400.0, -125.0);
        }

    // Correlation 0.5 in: at 150% it falls to 0.14 (the guard leaves it alone, the limit is sqrt 3 = 173%);
    // at 200% it would go to -0.14, which the guard stops at 0.
    const size_t settled = (size_t) (1.0 * rate);
    for (double width : { 1.5, 2.0 })
        for (bool guard : { false, true })
        {
            WidthControls c;
            c.width = width;
            c.guard = guard;
            const double expected = std::max (guard ? 0.0 : -1.0, (3.0 - width * width) / (3.0 + width * width));
            char name[96];
            std::snprintf (name, sizeof name, "Width %.0f%%, guard %s: correlation (expected %.2f)", width * 100.0, guard ? "on" : "off", expected);
            checkRange (name, correlation (runWidth (c, in, rate), settled), expected - 0.03, expected + 0.03);
        }

    // The guard works per band: a side that's strong only in the highs is held back there, and widened below.
    {
        auto mixed = correlated (rate, 4.0, 0.1f, 0.0f);
        auto highSide = noise (rate, 4.0, 0.15f, 21);
        Biquad hp = Biquad::highPass (6000.0, std::sqrt (0.5), rate), hp2 = hp;
        auto lowSide = noise (rate, 4.0, 0.03f, 22);
        Biquad lp = Biquad::lowPass (400.0, std::sqrt (0.5), rate), lp2 = lp;
        for (size_t i = 0; i < mixed.left.size(); ++i)
        {
            const auto sd = (float) (hp2.process (hp.process (highSide.left[i])) + lp2.process (lp.process (lowSide.left[i])));
            mixed.left[i] += sd;
            mixed.right[i] -= sd;
        }
        WidthControls c;
        c.width = 2.0;
        Width w;
        w.setControls (c);
        w.prepare (rate);
        w.process (mixed.left.data(), mixed.right.data(), (int) mixed.left.size());
        checkRange ("guard, side strong in the highs: low band's width", w.getBandWidths()[0], 1.95, 2.0);
        checkRange ("guard, side strong in the highs: high band's width", w.getBandWidths()[2], 1.0, 1.3);
    }

    {
        WidthControls c;
        c.bassMonoHz = 200.0;
        const auto out = runWidth (c, in, rate);
        Stereo inSide { side (in), side (in) }, outSide { side (out), side (out) };
        const Spectra s (outSide.left, inSide.left, rate);
        checkRange ("Width Bass Mono 200 Hz: side, 40-100 Hz, against input's, dB", s.ratioDb (40.0, 100.0), -200.0, -22.0);
        checkRange ("Width Bass Mono 200 Hz: side, 600 Hz-10 kHz, against input's, dB", s.ratioDb (600.0, 10000.0), -0.3, 0.3);
    }

    {
        WidthControls c;
        c.width = 1.8;
        c.bassMonoHz = 100.0;
        const auto a = runWidth (c, in, rate, 1), b = runWidth (c, in, rate, 4096), u = runWidth (c, in, rate);
        checkTrue ("Width: block sizes 1, 4096 and uneven give the same output", a.left == b.left && a.left == u.left && a.right == b.right && a.right == u.right);
    }
}
//==============================================================================
/** Plucked notes: every 'spacing' seconds, a noisy attack and a decaying tone, alternating two pitches. */
Stereo plucks (double rate, int count, double spacing, unsigned seed = 5)
{
    auto s = silence (rate, count * spacing + 0.5);
    std::mt19937 rng (seed);
    std::normal_distribution<float> d (0.0f, 1.0f);
    for (int k = 0; k < count; ++k)
    {
        const auto start = (size_t) (k * spacing * rate);
        const double hz = k % 2 == 0 ? 196.0 : 247.0;
        for (size_t i = start; i < s.left.size(); ++i)
        {
            const double t = (double) (i - start) / rate;
            const double tone = 0.3 * std::exp (-t / 0.4) * (std::sin (2.0 * pi * hz * t) + 0.5 * std::sin (4.0 * pi * hz * t));
            const double attack = 0.2 * std::exp (-t / 0.004) * d (rng);
            s.left[i] += (float) (tone + attack);
        }
    }
    s.right = s.left;
    return s;
}

Stereo runDouble (const DoubleControls& c, Stereo s, double rate, bool mono, int block = 0, uint32_t seed = 1,
                  std::vector<double>* lags = nullptr)
{
    Double d;
    d.setSeed (seed);
    d.setControls (c);
    d.prepare (rate);
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t at = 0;
    double last = -1.0;
    for (int b = 0; at < s.left.size(); ++b)
    {
        const auto n = std::min<size_t> (s.left.size() - at, (size_t) (lags != nullptr ? 1 : block > 0 ? block : sizes[b % 5]));
        d.process (s.left.data() + at, s.right.data() + at, mono, (int) n);
        if (lags != nullptr)
        {
            const double lag = d.getVoice (0).currentDelay();
            if (std::abs (lag - last) > 1.0)
                lags->push_back (lag / rate * 1000.0);
            last = lag;
        }
        at += n;
    }
    return s;
}

/** Strings plucked together once and held, each with 12 slightly stretched, decaying partials; 'drive' over 0
    distorts them. */
Stereo heldChord (double rate, double seconds, const std::vector<double>& strings, double drive, unsigned seed)
{
    auto s = silence (rate, seconds);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> phase (0.0, 2.0 * pi);
    std::uniform_real_distribution<float> hiss (-2e-4f, 2e-4f);
    for (double hz : strings)
        for (int h = 1; h <= 12; ++h)
        {
            const double partial = hz * h * std::sqrt (1.0 + 1e-4 * h * h), start = phase (rng);
            for (size_t i = 0; i < s.left.size(); ++i)
            {
                const double t = (double) i / rate;
                s.left[i] += (float) (0.1 / h * std::sin (2.0 * pi * partial * t + start) * std::min (1.0, t / 0.001)
                                      * (std::exp (-t * (0.25 + 0.18 * h)) + 0.8 * std::exp (-t * 40.0)));
            }
        }
    for (auto& x : s.left)
        x = (drive > 0.0 ? (float) (0.25 * std::tanh (drive * x)) : x) + hiss (rng);
    s.right = s.left;
    return s;
}

double standardDeviation (const std::vector<double>& v)
{
    double mean = 0.0, sq = 0.0;
    for (double x : v) mean += x;
    mean /= (double) v.size();
    for (double x : v) sq += (x - mean) * (x - mean);
    return std::sqrt (sq / (double) v.size());
}

void testDouble()
{
    const double rate = 48000.0;
    const auto in = plucks (rate, 24, 0.25);

    {
        const auto out = runDouble ({}, in, rate, true);
        checkTrue ("Double, Side, Natural: the left is the dry sound, bit for bit", out.left == in.left);
    }

    for (auto layout : { Layout::side, Layout::center })
    {
        DoubleControls c;
        c.layout = layout;
        c.monoFold = 1.0;
        c.bassMonoHz = 100.0;
        const auto out = runDouble (c, in, rate, true);
        double worst = 0.0;
        for (size_t i = 0; i < in.left.size(); ++i)
            worst = std::max (worst, (double) std::abs (0.5f * (out.left[i] + out.right[i]) - in.left[i]));
        checkRange (layout == Layout::side ? "Double, Side, Complementary: mono sum minus input, dBFS" : "Double, Center, Complementary: mono sum minus input, dBFS",
                    20.0 * std::log10 (std::max (worst, 1e-30)), -400.0, -125.0);
    }

    // One new lag per note, within the feel's range; a loose take strays further than a tight one.
    std::array<double, 2> spread {};
    for (int t = 0; t < 2; ++t)
    {
        DoubleControls c;
        c.tightness = t == 0 ? 0.0 : 1.0;
        std::vector<double> lags;
        runDouble (c, in, rate, true, 0, 1, &lags);
        lags.erase (lags.begin());   // the starting lag
        const auto& feel = feelOf (Source::guitar);
        const double top = t == 0 ? feel.maxDelayMsLoose : feel.maxDelayMsTight;
        char name[96];
        std::snprintf (name, sizeof name, "Double, guitar, Tightness %d%%: notes found, of 24", t * 100);
        checkRange (name, (double) lags.size(), 23.0, 25.0);
        const auto [lo, hi] = std::minmax_element (lags.begin(), lags.end());
        std::snprintf (name, sizeof name, "Double, guitar, Tightness %d%%: shortest lag, ms", t * 100);
        checkRange (name, *lo, feel.minDelayMs, top + 0.1);   // + 0.1: the lag has crept a sample's worth when read
        std::snprintf (name, sizeof name, "Double, guitar, Tightness %d%%: longest lag, ms", t * 100);
        checkRange (name, *hi, feel.minDelayMs, top + 0.1);
        spread[(size_t) t] = standardDeviation (lags);
    }
    checkRange ("Double: loose lags' spread over tight lags', ratio", spread[0] / spread[1], 1.8, 10.0);

    // A held chord is one note: its strings beating together, clean or distorted, don't make the double jump.
    {
        struct Held { const char* name; std::vector<double> strings; double drive; };
        const std::vector<double> openE { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 };
        for (const auto& held : { Held { "clean E chord", openE, 0.0 }, Held { "crunchy E chord", openE, 3.0 },
                                  Held { "distorted power chord", { 82.4, 123.5, 164.8 }, 20.0 },
                                  Held { "crunchy bent double stop", { 246.9, 293.7, 297.0 }, 4.0 } })
        {
            // How the strings beat depends on their phases: the worst of several
            size_t most = 0;
            for (unsigned seed = 1; seed <= 5; ++seed)
            {
                std::vector<double> lags;
                runDouble ({}, heldChord (rate, 4.0, held.strings, held.drive, seed), rate, true, 0, 1, &lags);
                most = std::max (most, lags.size());
            }
            char name[96];
            std::snprintf (name, sizeof name, "Double, guitar, %s held for 4 s: lags", held.name);
            checkRange (name, (double) most, 1.0, 4.0);   // the starting lag, the chord's, and at most two more
        }
    }

    // The double's tuning: the lag's slope during a note, in cents, stays within the feel's range.
    {
        DoubleControls c;
        c.tightness = 0.0;
        Double d;
        d.setControls (c);
        d.prepare (rate);
        auto s = in;
        double worst = 0.0, previous = 0.0;
        for (size_t i = 0; i < s.left.size(); ++i)
        {
            d.process (s.left.data() + i, s.right.data() + i, true, 1);
            const double lag = d.getVoice (0).currentDelay();
            if (i > 0 && std::abs (lag - previous) < 0.5)
                worst = std::max (worst, std::abs (1200.0 * std::log2 (1.0 + (previous - lag))));
            previous = lag;
        }
        checkRange ("Double, loosest guitar: largest detuning, cents (3 sigma is 15)", worst, 0.5, 15.5);
    }

    // No clicks: the double's largest step is no bigger than the dry sound's.
    {
        auto steady = plucks (rate, 24, 0.25);
        for (size_t i = 0; i < steady.left.size(); ++i)   // a steady tone under the notes, so a jump has something to break
            steady.left[i] = steady.right[i] = steady.left[i] + 0.2f * (float) std::sin (2.0 * pi * 330.0 * (double) i / rate);
        const auto out = runDouble ({}, steady, rate, true);
        double dryStep = 0.0, doubleStep = 0.0;
        for (size_t i = 1; i < steady.left.size(); ++i)
        {
            dryStep = std::max (dryStep, (double) std::abs (steady.left[i] - steady.left[i - 1]));
            doubleStep = std::max (doubleStep, (double) std::abs (out.right[i] - out.right[i - 1]));
        }
        checkRange ("Double: largest step, against the dry sound's", doubleStep / dryStep, 0.0, 1.05);
    }

    // Vocal: the double's sibilants are turned down; its vowels aren't.
    {
        auto voice = silence (rate, 2.0);
        std::mt19937 rng (9);
        std::normal_distribution<float> d (0.0f, 0.1f);
        Biquad hp = Biquad::highPass (6000.0, std::sqrt (0.5), rate), hp2 = hp;
        for (size_t i = 0; i < voice.left.size(); ++i)
        {
            const double t = (double) i / rate;
            const bool hiss = t >= 1.0 && t < 1.3;
            const double vowel = hiss ? 0.0 : 0.2 * (std::sin (2.0 * pi * 220.0 * t) + 0.5 * std::sin (2.0 * pi * 440.0 * t) + 0.25 * std::sin (2.0 * pi * 660.0 * t));
            const double s = hp2.process (hp.process (d (rng)));
            voice.left[i] = voice.right[i] = (float) (vowel + (hiss ? s : 0.0));
        }
        DoubleControls c;
        c.source = Source::vocal;
        const auto out = runDouble (c, voice, rate, true);
        const auto levelDb = [&] (const std::vector<float>& x, double from, double to)
        {
            double sum = 0.0;
            for (auto i = (size_t) (from * rate); i < (size_t) (to * rate); ++i) sum += (double) x[i] * x[i];
            return db (sum);
        };
        checkRange ("Double, vocal: the double's sibilant against the dry one's, dB", levelDb (out.right, 1.1, 1.3) - levelDb (voice.left, 1.07, 1.27), -14.0, -6.0);
        checkRange ("Double, vocal: the double's vowel against the dry one's, dB", levelDb (out.right, 0.4, 0.9) - levelDb (voice.left, 0.4, 0.9), -2.5, 2.5);
    }

    {
        DoubleControls c;
        c.layout = Layout::center;
        const auto a = runDouble (c, in, rate, true, 1), b = runDouble (c, in, rate, true, 4096), u = runDouble (c, in, rate, true);
        checkTrue ("Double: block sizes 1, 4096 and uneven give the same output", a.right == b.right && a.right == u.right && a.left == b.left && a.left == u.left);
        const auto other = runDouble (c, in, rate, true, 0, 2);
        checkTrue ("Double: another seed gives another take", other.right != u.right);
    }

    {
        auto quiet = silence (rate, 1.0);
        quiet.left[0] = 1e-30f;
        auto s = in;
        s.left.insert (s.left.end(), quiet.left.begin(), quiet.left.end());
        s.right = s.left;
        DoubleControls c;
        c.layout = Layout::center;
        c.source = Source::vocal;
        c.bassMonoHz = 80.0;
        const auto out = runDouble (c, s, rate, true);
        bool finite = true;
        for (size_t i = 0; i < out.left.size(); ++i) finite = finite && std::isfinite (out.left[i]) && std::isfinite (out.right[i]);
        checkTrue ("Double: finite throughout, into silence", finite);
        double tail = 0.0;
        for (size_t i = out.left.size() - (size_t) (0.5 * rate); i < out.left.size(); ++i)
            tail = std::max (tail, (double) std::max (std::abs (out.left[i]), std::abs (out.right[i])));
        checkRange ("Double: largest sample in the last 0.5 s of silence, dBFS", 20.0 * std::log10 (std::max (tail, 1e-30)), -1000.0, -150.0);
    }

    {
        DoubleControls c;
        c.layout = Layout::center;
        c.source = Source::vocal;
        auto s = noise (rate, 10.0);
        Double d;
        d.setControls (c);
        d.prepare (rate);
        const auto start = std::chrono::steady_clock::now();
        for (size_t at = 0; at < s.left.size(); at += 256)
            d.process (s.left.data() + at, s.right.data() + at, true, 256);
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        checkCost ("Double, Center, vocal, at 48 kHz: share of one core, % (sanitized; about 0.4 at -O2)", seconds / 10.0 * 100.0, 0.0, 3.0);
    }
}
//==============================================================================
Stereo runMicro (const MicroPitchControls& c, Stereo s, double rate, bool mono, int block = 0)
{
    MicroPitch m;
    m.setControls (c);
    m.prepare (rate);
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t at = 0;
    for (int b = 0; at < s.left.size(); ++b)
    {
        const auto n = std::min<size_t> (s.left.size() - at, (size_t) (block > 0 ? block : sizes[b % 5]));
        m.process (s.left.data() + at, s.right.data() + at, mono, (int) n);
        at += n;
    }
    return s;
}

/** A tone with a few harmonics, as a held note. */
Stereo tone (double rate, double seconds, double hz)
{
    auto s = silence (rate, seconds);
    for (size_t i = 0; i < s.left.size(); ++i)
    {
        const double t = (double) i / rate;
        s.left[i] = s.right[i] = (float) (0.3 * std::sin (2.0 * pi * hz * t) + 0.15 * std::sin (4.0 * pi * hz * t + 0.5)
                                          + 0.08 * std::sin (6.0 * pi * hz * t + 1.0));
    }
    return s;
}

/** Frequency from upward zero crossings, interpolated, between two times. */
double frequency (const std::vector<float>& x, double rate, double from, double to)
{
    double first = -1.0, last = -1.0;
    int count = 0;
    for (auto i = (size_t) (from * rate); i + 1 < (size_t) (to * rate); ++i)
        if (x[i] <= 0.0f && x[i + 1] > 0.0f)
        {
            const double at = (double) i + x[i] / (x[i] - x[i + 1]);
            if (first < 0.0) first = at; else ++count;
            last = at;
        }
    return count * rate / (last - first);
}

void testMicroPitch()
{
    const double rate = 48000.0;

    {
        MicroPitchControls c;
        c.mix = 0.0;
        const auto in = noise (rate, 1.0, 0.1f, 3, true);
        const auto out = runMicro (c, in, rate, false);
        checkTrue ("Micro-Pitch, Mix 0%: a stereo input passes bit for bit", out.left == in.left && out.right == in.right);
    }

    // The voices' tuning: a held note, the voices alone (Mix 100%), over 8 s and several splices
    const double hz = 220.0;
    for (double cents : { 5.0, 9.0, 25.0 })
    {
        MicroPitchControls c;
        c.detuneCents = cents;
        c.mix = 1.0;
        const auto out = runMicro (c, tone (rate, 8.0, hz), rate, true);
        char name[96];
        std::snprintf (name, sizeof name, "Micro-Pitch %.0f cents: left voice's tuning, cents", cents);
        checkRange (name, 1200.0 * std::log2 (frequency (out.left, rate, 0.5, 8.0) / hz), cents - 0.3, cents + 0.3);
        std::snprintf (name, sizeof name, "Micro-Pitch %.0f cents: right voice's tuning, cents", cents);
        checkRange (name, 1200.0 * std::log2 (frequency (out.right, rate, 0.5, 8.0) / hz), -cents - 0.3, -cents + 0.3);
    }

    // Splices: on a held note the voice's level holds through them (5 ms windows), and its steps are no
    // larger than the dry note's
    {
        MicroPitchControls c;
        c.detuneCents = 25.0;   // a splice every 0.3 s
        c.mix = 1.0;
        const auto in = tone (rate, 6.0, hz);
        const auto out = runMicro (c, in, rate, true);
        // 5 ms windows: not a whole number of the note's periods, so even the dry note's level wobbles a little
        const auto levelRange = [&] (const std::vector<float>& x)
        {
            const auto window = (size_t) (0.005 * rate);
            double lowest = 1e9, highest = -1e9;
            for (auto at = (size_t) (0.5 * rate); at + window < x.size(); at += window)
            {
                double sum = 0.0;
                for (size_t i = at; i < at + window; ++i) sum += (double) x[i] * x[i];
                lowest = std::min (lowest, db (sum / (double) window));
                highest = std::max (highest, db (sum / (double) window));
            }
            return highest - lowest;
        };
        checkRange ("Micro-Pitch 25 cents, held note: the voice's level range, over the dry note's, dB", levelRange (out.left) - levelRange (in.left), -0.5, 0.5);
        double dryStep = 0.0, voiceStep = 0.0;
        for (auto i = (size_t) (0.5 * rate); i < in.left.size(); ++i)   // after the note's start has reached the voice
        {
            dryStep = std::max (dryStep, (double) std::abs (in.left[i] - in.left[i - 1]));
            voiceStep = std::max (voiceStep, (double) std::abs (out.left[i] - out.left[i - 1]));
        }
        checkRange ("Micro-Pitch 25 cents: the voice's largest step, against the dry note's", voiceStep / dryStep, 0.0, 1.1);
    }

    // The delays: each voice stays within its range around its delay
    {
        MicroPitchControls c;
        c.detuneCents = 25.0;
        c.leftDelayMs = 11.0;
        c.rightDelayMs = 30.0;
        MicroPitch m;
        m.setControls (c);
        m.prepare (rate);
        auto s = noise (rate, 3.0);
        double lo[2] = { 1e9, 1e9 }, hi[2] = { 0.0, 0.0 };
        for (size_t at = 0; at < s.left.size(); at += 64)
        {
            m.process (s.left.data() + at, s.right.data() + at, true, 64);
            if (at > (size_t) rate / 10)
                for (size_t v = 0; v < 2; ++v)
                {
                    const double ms = m.getVoice (v).currentDelay() / rate * 1000.0;
                    lo[v] = std::min (lo[v], ms);
                    hi[v] = std::max (hi[v], ms);
                }
        }
        checkRange ("Micro-Pitch, Delay L 11 ms: shortest lag, ms", lo[0], 11.0 - 7.1, 11.0);
        checkRange ("Micro-Pitch, Delay L 11 ms: longest lag, ms", hi[0], 11.0, 11.0 + 7.1);
        checkRange ("Micro-Pitch, Delay R 30 ms: shortest lag, ms", lo[1], 30.0 - 7.1, 30.0);
        checkRange ("Micro-Pitch, Delay R 30 ms: longest lag, ms", hi[1], 30.0, 30.0 + 7.1);
    }

    {
        MicroPitchControls c;
        c.bassMonoHz = 120.0;
        const auto in = tone (rate, 1.0, hz);
        const auto a = runMicro (c, in, rate, true, 1), b = runMicro (c, in, rate, true, 4096), u = runMicro (c, in, rate, true);
        checkTrue ("Micro-Pitch: block sizes 1, 4096 and uneven give the same output", a.left == b.left && a.left == u.left && a.right == b.right && a.right == u.right);
    }
}

void testStudio()
{
    // Studio: the dry sound is the input 30 ms late; the double comes both before and after it
    const double rate = 48000.0;
    const auto in = plucks (rate, 40, 0.25);
    DoubleControls c;
    c.quality = Quality::studio;
    Double d;
    d.setControls (c);
    d.prepare (rate);
    const int latency = d.latencySamples();
    checkRange ("Studio: latency, ms", latency / rate * 1000.0, 29.9, 30.1);

    auto s = in;
    int early = 0, late = 0, near = 0;
    double last = -1.0;
    for (size_t i = 0; i < s.left.size(); ++i)
    {
        d.process (s.left.data() + i, s.right.data() + i, true, 1);
        const double lag = d.getVoice (0).currentDelay();
        if (std::abs (lag - last) > 1.0 && last >= 0.0)
        {
            const double offsetMs = (lag - latency) / rate * 1000.0;
            (offsetMs < 0.0 ? early : late) += 1;
            near += std::abs (offsetMs) < 3.9 ? 1 : 0;
        }
        last = lag;
    }
    // Both sides are up by what Live's lift of the double adds to the two together
    const double lift = std::pow (10.0, feelOf (Source::guitar).sideBalanceDb / 10.0);
    const auto both = (float) std::sqrt (0.5 * (1.0 + lift));
    bool dryLate = true;
    for (size_t i = (size_t) latency + (size_t) (0.006 * rate); i < s.left.size(); ++i)   // after its 5 ms fade-in from the start
        dryLate = dryLate && std::abs (s.left[i] - both * in.left[i - (size_t) latency]) < 1e-6f;
    checkTrue ("Studio, Side, Natural: the left is the input 30 ms late, up by its share of the lift", dryLate);

    // As loud as Live, both sides together, at any Level; at Mono Fold 100% the mono sum is still the dry sound
    for (const double levelDb : { 0.0, -10.0 })
    {
        double power[2] {};
        for (int q = 0; q < 2; ++q)
            for (uint32_t seed = 1; seed <= 4; ++seed)
            {
                DoubleControls k;
                k.quality = q == 0 ? Quality::live : Quality::studio;
                k.levelDb = levelDb;
                const auto out = runDouble (k, in, rate, true, 0, seed);
                for (size_t i = 0; i < out.left.size(); ++i)
                    power[q] += (double) out.left[i] * out.left[i] + (double) out.right[i] * out.right[i];
            }
        char name[96];
        std::snprintf (name, sizeof name, "Studio against Live, Side, Level %.0f dB: both sides' level, dB", levelDb);
        checkRange (name, 10.0 * std::log10 (power[1] / power[0]), -0.4, 0.4);
    }
    {
        DoubleControls k;
        k.quality = Quality::studio;
        k.monoFold = 1.0;
        const auto out = runDouble (k, in, rate, true);
        double worst = 0.0;
        for (size_t i = (size_t) latency + (size_t) (0.006 * rate); i < out.left.size(); ++i)
            worst = std::max (worst, (double) std::abs (0.5f * (out.left[i] + out.right[i]) - in.left[i - (size_t) latency]));
        checkRange ("Studio, Side, Mono Fold 100%: the mono sum against the late input", worst, 0.0, 1e-6);
    }

    // Starting mid-note (a sine at its peak), the dry sound fades in rather than jumping in
    {
        Double fresh;
        fresh.setControls (c);
        fresh.prepare (rate);
        auto held = silence (rate, 0.1);
        for (size_t i = 0; i < held.left.size(); ++i)
            held.left[i] = held.right[i] = 0.3f * (float) std::cos (2.0 * pi * 220.0 * (double) i / rate);
        fresh.process (held.left.data(), held.right.data(), true, (int) held.left.size());
        double startStep = 0.0;
        for (size_t i = 1; i < held.left.size(); ++i)
            startStep = std::max (startStep, (double) std::abs (held.left[i] - held.left[i - 1]));
        checkRange ("Studio, starting mid-note: the dry side's largest step (the sine's own is 0.0086)", startStep, 0.0, 0.015);
    }
    checkRange ("Studio: notes where the double comes early, of 40", (double) early, 10.0, 30.0);
    checkRange ("Studio: notes where the double comes late, of 40", (double) late, 10.0, 30.0);
    checkRange ("Studio: notes where the double is within 3.9 ms of the dry sound", (double) near, 0.0, 0.0);

    DoubleControls live;
    Double l;
    l.setControls (live);
    l.prepare (rate);
    checkRange ("Live: latency, samples", (double) l.latencySamples(), 0.0, 0.0);
}
} // namespace

// Mono Fold turned up long after the sound stopped doesn't bring back what was in it when it was turned down
void testFoldForgets()
{
    const double rate = 48000.0;
    Double d;
    DoubleControls c;
    c.monoFold = 1.0;
    d.setControls (c);
    d.prepare (rate);
    std::mt19937 random (7);
    std::uniform_real_distribution<float> noise (-0.3f, 0.3f);
    const auto play = [&] (double seconds, bool sounding)
    {
        float loudest = 0.0f;
        std::vector<float> l (64), r (64);
        for (int b = 0; b < (int) (seconds * rate / 64.0); ++b)
        {
            for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = sounding ? noise (random) : 0.0f;
            d.process (l.data(), r.data(), true, (int) l.size());
            for (size_t i = 0; i < l.size(); ++i) loudest = std::max ({ loudest, std::abs (l[i]), std::abs (r[i]) });
        }
        return loudest;
    };
    play (1.0, true);
    c.monoFold = 0.0;
    d.setControls (c);
    play (1.5, true);
    play (6.0, false);
    c.monoFold = 1.0;
    d.setControls (c);
    checkRange ("Double: Mono Fold turned up in silence: loudest", play (0.5, false), 0.0, 1.0e-3);
}

int main()
{
    testMonoSum();
    testCoherence();
    testColoration();
    testBassMono();
    testDesign();
    testTransients();
    testBlocks();
    testGlide();
    testSilence();
    testWidth();
    testDouble();
    testFoldForgets();
    testStudio();
    testMicroPitch();
    testCost();

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
