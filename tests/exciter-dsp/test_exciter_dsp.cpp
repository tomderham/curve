// Checks the exciter: nothing added at Mix 0; the added band's small-signal response against the
// two high-passes; odd and even harmonics as Harmonics says, more with Drive; what folds back past
// Nyquist kept down by the ADAA; the same output whatever the block size; finite at the extremes;
// and its cost.
// Build and run: tests/exciter-dsp/run.sh

#include "../../Source/Plugins/ExciterDsp.h"

#include <array>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace ExciterDsp;

namespace
{
int failures = 0;
constexpr double rate = 48000.0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-66s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

double dbOf (double x) { return 20.0 * std::log10 (std::max (x, 1e-30)); }

std::vector<float> sine (double hz, double amp, size_t length)
{
    std::vector<float> x (length);
    for (size_t i = 0; i < length; ++i)
        x[i] = (float) (amp * std::sin (2.0 * pi * hz * (double) i / rate));
    return x;
}

std::vector<float> run (const Controls& c, std::vector<float> x, int block = 512)
{
    Exciter e;
    e.setControls (c);
    e.prepare (rate, 1);
    for (size_t start = 0; start < x.size(); start += (size_t) block)
    {
        float* channels[] = { x.data() + start };
        e.process (channels, 1, (int) std::min ((size_t) block, x.size() - start));
    }
    return x;
}

/** The amplitude at hz over the second half (whole cycles of 1 Hz: 24000 samples). */
double amplitudeAt (const std::vector<float>& x, double hz)
{
    const size_t start = x.size() - 24000;
    double re = 0.0, im = 0.0;
    for (size_t i = start; i < x.size(); ++i)
    {
        re += x[i] * std::cos (2.0 * pi * hz * (double) i / rate);
        im += x[i] * std::sin (2.0 * pi * hz * (double) i / rate);
    }
    return 2.0 * std::hypot (re, im) / 24000.0;
}

double rmsOf (const std::vector<float>& x)
{
    double sum = 0.0;
    for (size_t i = x.size() - 24000; i < x.size(); ++i)
        sum += (double) x[i] * x[i];
    return std::sqrt (sum / 24000.0);
}

//==============================================================================
void testNothingAdded()
{
    Controls c;
    c.mix = 0.0;
    c.drive = 1.0;
    const auto in = sine (5000.0, 0.5, 4800);
    const auto out = run (c, in);
    double worst = 0.0;
    for (size_t i = 0; i < in.size(); ++i)
        worst = std::max (worst, (double) std::abs (out[i] - (i >= (size_t) latencySamples ? in[i - latencySamples] : 0.0f)));
    checkRange ("Mix 0: output is the input, latencySamples later (max diff)", worst, 0.0, 0.0);

    // Bypassed: the same, once faded (from the start here), and nothing runs
    Controls off;
    off.active = false;
    off.mix = 1.0;
    off.solo = true;
    const auto bypassed = run (off, in);
    worst = 0.0;
    for (size_t i = 0; i < in.size(); ++i)
        worst = std::max (worst, (double) std::abs (bypassed[i] - (i >= (size_t) latencySamples ? in[i - latencySamples] : 0.0f)));
    checkRange ("bypassed, even with Solo: the input, latencySamples later (max diff)", worst, 0.0, 0.0);
}

void testAlignment()
{
    // The added band's linear part lines up with the dry: a quiet sine comes out at
    // |1 + mix (1 - h) HP(jw)^2|, the complex sum, as the filters give it
    for (double hz : { 2000.0, 6000.0, 12000.0, 18000.0 })
    {
        Controls c;
        c.tuneHz = 3000.0;
        c.mix = 1.0;
        c.harmonics = 0.0;
        c.drive = 0.0;
        const double w = std::tan (pi * hz / rate) / std::tan (pi * c.tuneHz / rate);
        const std::complex<double> s (0.0, w);
        const auto hp = s * s / (s * s + std::sqrt (2.0) * s + 1.0);
        const double expected = std::abs (1.0 + hp * hp);
        const auto out = run (c, sine (hz, 1e-4, 48000));
        char label[96];
        std::snprintf (label, sizeof label, "dry plus band at %.0f Hz, against the complex sum (dB)", hz);
        checkRange (label, dbOf (amplitudeAt (out, hz) / 1e-4) - dbOf (expected), -0.1, 0.1);
    }
}

void testSmallSignal()
{
    // Solo: only what's added. A quiet sine through it, against the two high-passes' response
    for (double tune : { 1000.0, 3000.0, 8000.0 })
        for (double hz : { 300.0, 1000.0, 3000.0, 6000.0, 12000.0 })
        {
            Controls c;
            c.tuneHz = tune;
            c.mix = 0.8;
            c.harmonics = 0.25;
            c.drive = 0.5;
            c.solo = true;
            const double expected = Exciter::smallSignalGain (c, hz, rate);
            const auto out = run (c, sine (hz, 1e-4, 48000));
            char label[96];
            std::snprintf (label, sizeof label, "small-signal gain, Tune %.0f Hz, at %.0f Hz, against the filters (dB)", tune, hz);
            if (expected > 1e-3)
                checkRange (label, dbOf (amplitudeAt (out, hz) / 1e-4) - dbOf (expected), -0.2, 0.2);
            else
                checkRange (label, dbOf (amplitudeAt (out, hz) / 1e-4), -200.0, -55.0);
        }
}

void testHarmonics()
{
    // A 4 kHz tone at -12 dBFS, Tune 2 kHz, Drive full, Solo: odd only, even only, and a blend
    const auto partials = [] (double harmonics, double drive)
    {
        Controls c;
        c.tuneHz = 2000.0;
        c.drive = drive;
        c.harmonics = harmonics;
        c.mix = 1.0;
        c.solo = true;
        const auto out = run (c, sine (4000.0, 0.25, 48000));
        return std::array<double, 4> { amplitudeAt (out, 4000.0), amplitudeAt (out, 8000.0), amplitudeAt (out, 12000.0), rmsOf (out) };
    };
    const auto odd = partials (0.0, 1.0), even = partials (1.0, 1.0), light = partials (0.0, 0.2);
    checkRange ("odd: 3rd harmonic against the fundamental (dB)", dbOf (odd[2] / odd[0]), -30.0, -3.0);
    checkRange ("odd: 2nd harmonic against the 3rd (dB)", dbOf (odd[1] / odd[2]), -400.0, -60.0);
    checkRange ("even: 2nd harmonic against the 3rd (dB)", dbOf (even[1] / std::max (even[2], 1e-12)), 20.0, 400.0);
    checkRange ("even: fundamental against the 2nd (no linear part, dB)", dbOf (even[0] / even[1]), -400.0, -40.0);
    checkRange ("odd: Drive 100% against 20%, 3rd over fundamental (dB)",
                dbOf (odd[2] / odd[0]) - dbOf (light[2] / light[0]), 10.0, 60.0);
}

void testAliasing()
{
    // A 7 kHz tone into the odd shaper: harmonics at 21, 35, 49 kHz..., which at the host rate
    // would fold back to 13 and 1 kHz. Their level against the 3rd harmonic: at a typical setting,
    // and hard, against the same shaper run plainly at the host rate
    for (auto [amp, drive, limit] : { std::array<double, 3> { 0.1, 0.7, -70.0 }, std::array<double, 3> { 0.5, 1.0, -55.0 } })
    {
        Controls c;
        c.tuneHz = 2000.0;
        c.drive = drive;
        c.harmonics = 0.0;
        c.mix = 1.0;
        c.solo = true;
        const auto out = run (c, sine (7000.0, amp, 48000));
        const double third = amplitudeAt (out, 21000.0);
        const double folded = std::max (amplitudeAt (out, 13000.0), amplitudeAt (out, 1000.0));

        HighPass hp;
        hp.set (2000.0, rate);
        HighPass::State a, b;
        const double g = driveGain (drive);
        std::vector<float> plain (48000);
        const auto in = sine (7000.0, amp, 48000);
        for (size_t i = 0; i < in.size(); ++i)
            plain[i] = (float) (hp.process (std::tanh (g * hp.process (in[i], a)), b) / g);
        const double plainFolded = std::max (amplitudeAt (plain, 13000.0), amplitudeAt (plain, 1000.0)) / amplitudeAt (plain, 21000.0);

        char label[96];
        std::snprintf (label, sizeof label, "7 kHz at %.1f, Drive %.0f%%: folded 5th/7th against the 3rd (dB)", amp, drive * 100.0);
        checkRange (label, dbOf (folded / third), -400.0, limit);
        std::snprintf (label, sizeof label, "7 kHz at %.1f, Drive %.0f%%: plain host-rate shaper, the same (dB)", amp, drive * 100.0);
        checkRange (label, dbOf (plainFolded), -400.0, 0.0);
    }
}

void testBlockSizes()
{
    Controls c;
    c.drive = 0.8;
    c.harmonics = 0.5;
    c.mix = 0.6;
    const auto in = sine (3300.0, 0.4, 24000);
    const auto a = run (c, in, 24000), b = run (c, in, 37), d = run (c, in, 1);
    double worst = 0.0;
    for (size_t i = 0; i < in.size(); ++i)
        worst = std::max ({ worst, (double) std::abs (a[i] - b[i]), (double) std::abs (a[i] - d[i]) });
    checkRange ("same output in blocks of 24000, 37 and 1 (max diff)", worst, 0.0, 0.0);
}

void testExtremes()
{
    // Loud noise and jumps, every corner of the controls, Tune swept while it plays
    std::mt19937 random (3);
    std::uniform_real_distribution<float> noise (-4.0f, 4.0f);
    bool finite = true;
    double peak = 0.0;
    for (double drive : { 0.0, 1.0 })
        for (double h : { 0.0, 1.0 })
        {
            Exciter e;
            Controls c;
            c.drive = drive;
            c.harmonics = h;
            c.mix = 1.0;
            e.setControls (c);
            e.prepare (rate, 2);
            std::vector<float> x (9600), y (9600);
            for (size_t i = 0; i < x.size(); ++i)
            {
                x[i] = (i / 800) % 2 == 0 ? noise (random) : 1e-30f;
                y[i] = (float) ((i / 300) % 2 == 0 ? 1.0 : -1.0);
            }
            for (size_t start = 0; start < x.size(); start += 64)
            {
                c.tuneHz = start % 128 == 0 ? 1000.0 : 10000.0;
                e.setControls (c);
                float* channels[] = { x.data() + start, y.data() + start };
                e.process (channels, 2, 64);
            }
            for (size_t i = 0; i < x.size(); ++i)
            {
                finite = finite && std::isfinite (x[i]) && std::isfinite (y[i]);
                peak = std::max ({ peak, (double) std::abs (x[i] - 0.0f), (double) std::abs (y[i]) });
            }
        }
    checkRange ("loud noise, jumps, Tune swept: finite (1 = yes)", finite ? 1.0 : 0.0, 1.0, 1.0);
    checkRange ("loud noise, jumps, Tune swept: output peak", peak, 0.5, 12.0);
}

void testCost()
{
    Exciter e;
    Controls c;
    c.drive = 0.7;
    c.harmonics = 0.4;
    c.mix = 0.5;
    e.setControls (c);
    e.prepare (rate, 2);
    auto a = sine (440.0, 0.3, 48000), b = sine (660.0, 0.3, 48000);
    const auto start = std::chrono::steady_clock::now();
    for (size_t s = 0; s < a.size(); s += 512)
    {
        float* channels[] = { a.data() + s, b.data() + s };
        e.process (channels, 2, (int) std::min ((size_t) 512, a.size() - s));
    }
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    checkCost ("ns per sample per channel (sanitized build)", seconds / 96000.0 * 1e9, 0.0, 2000.0);
}

// The window's picture: pink noise reads flat, and what's added sits above Tune, Mix up raising it
void testPicture()
{
    std::printf ("\nThe window's picture (previewSpectrum)\n");
    constexpr int points = 160;
    const auto bandAt = [] (double hz)
    {
        return (size_t) std::clamp ((int) (std::log2 (hz / PreviewSpectrum::lowHz) / std::log2 (PreviewSpectrum::highHz / PreviewSpectrum::lowHz) * points), 0, points - 1);
    };
    ExciterDsp::Controls c;
    c.tuneHz = 3000.0;
    c.mix = 0.3;
    c.solo = false;     // the picture solos it itself
    const auto s = ExciterDsp::previewSpectrum (c, points);
    float spread = 0.0f;
    for (size_t i = bandAt (100.0); i <= bandAt (15000.0); ++i)
        spread = std::max (spread, std::abs (s.in[i]));
    checkRange ("pink noise reads flat, 100 Hz to 15 kHz (largest step from 0, dB)", spread, 0.0, 2.0);
    checkRange ("an octave under Tune, far less added: the band's high-passes (dB)", s.added[bandAt (1500.0)], -200.0, -32.0);
    checkRange ("added an octave over Tune (dB under the noise)", s.added[bandAt (6000.0)], -30.0, -6.0);

    c.mix = 0.6;
    const auto louder = ExciterDsp::previewSpectrum (c, points);
    checkRange ("Mix doubled: 6 dB more added (dB)", louder.added[bandAt (6000.0)] - s.added[bandAt (6000.0)], 5.5, 6.5);

    c.mix = 0.3;
    c.tuneHz = 6000.0;
    const auto higher = ExciterDsp::previewSpectrum (c, points);
    checkRange ("Tune up an octave: less added at 6 kHz (dB)", higher.added[bandAt (6000.0)] - s.added[bandAt (6000.0)], -30.0, -2.0);
}
} // namespace

int main()
{
    testPicture();
    testNothingAdded();
    testAlignment();
    testSmallSignal();
    testHarmonics();
    testAliasing();
    testBlockSizes();
    testExtremes();
    testCost();
    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
