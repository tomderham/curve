// Checks the exciter: nothing added at Mix 0; harmonics and none of the band itself, richer as
// Harmonics goes up; the same proportion whatever the level, and more at a note's start; what's
// under Tune left alone; what folds back past Nyquist kept down; the same output whatever the block
// size; finite at the extremes; its picture; and its cost.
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

/** The amplitude at hz over a stretch, or the last half second (whole cycles of 2 Hz). */
double amplitudeAt (const std::vector<float>& x, double hz, size_t start, size_t length)
{
    double re = 0.0, im = 0.0;
    for (size_t i = start; i < start + length; ++i)
    {
        re += x[i] * std::cos (2.0 * pi * hz * (double) i / rate);
        im += x[i] * std::sin (2.0 * pi * hz * (double) i / rate);
    }
    return 2.0 * std::hypot (re, im) / (double) length;
}

double amplitudeAt (const std::vector<float>& x, double hz) { return amplitudeAt (x, hz, x.size() - 24000, 24000); }

//==============================================================================
void testNothingAdded()
{
    Controls c;
    c.mix = 0.0;
    c.harmonics = 1.0;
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

Controls soloed (double harmonics, double tune = 2000.0)
{
    Controls c;
    c.tuneHz = tune;
    c.harmonics = harmonics;
    c.mix = 1.0;
    c.solo = true;
    return c;
}

void testHarmonics()
{
    // A 3 kHz tone, Solo, Mix full: each harmonic against the dry tone
    std::array<double, 7> subtle {}, rich {};
    for (size_t k = 1; k <= 6; ++k)
    {
        subtle[k] = dbOf (amplitudeAt (run (soloed (0.0), sine (3000.0, 0.25, 48000)), 3000.0 * (double) k) / 0.25);
        rich[k] = dbOf (amplitudeAt (run (soloed (1.0), sine (3000.0, 0.25, 48000)), 3000.0 * (double) k) / 0.25);
    }
    checkRange ("Harmonics 0%: the tone itself isn't in what's added (dB)", subtle[1], -400.0, -100.0);
    checkRange ("Harmonics 0%: the octave (dB)", subtle[2], -6.0, 0.0);
    checkRange ("Harmonics 0%: the 3rd (dB)", subtle[3], -400.0, -100.0);
    checkRange ("Harmonics 0%: the 4th (dB)", subtle[4], -40.0, -24.0);
    checkRange ("Harmonics 100%: the tone itself, still not (dB)", rich[1], -400.0, -35.0);
    checkRange ("Harmonics 100%: the octave, about as at 0% (dB)", rich[2] - subtle[2], -2.0, 2.0);
    checkRange ("Harmonics 100%: the 3rd (dB)", rich[3], -10.0, -3.0);
    checkRange ("Harmonics 100%: the 4th, over 0%'s (dB)", rich[4] - subtle[4], 8.0, 25.0);
    checkRange ("Harmonics 100%: the 5th (dB)", rich[5], -20.0, -8.0);
}

void testLevelTracking()
{
    for (double h : { 0.0, 0.5, 1.0 })
    {
        const auto octave = [h] (double amp) { return dbOf (amplitudeAt (run (soloed (h), sine (3000.0, amp, 48000)), 6000.0) / amp); };
        char label[96];
        std::snprintf (label, sizeof label, "Harmonics %.0f%%: proportion added, 40 dB quieter against loud (dB)", h * 100.0);
        checkRange (label, octave (0.005) - octave (0.5), -0.1, 0.1);
        std::snprintf (label, sizeof label, "Harmonics %.0f%%: at -100 dBFS, noise, far less (dB)", h * 100.0);
        checkRange (label, octave (1e-5) - octave (0.5), -200.0, -10.0);

        // A note from silence: the octave over its first 5 ms against once it's settled
        std::vector<float> note (48000, 0.0f);
        const auto tone = sine (3000.0, 0.25, 24000);
        std::copy (tone.begin(), tone.end(), note.begin() + 24000);
        const auto out = run (soloed (h), note);
        std::snprintf (label, sizeof label, "Harmonics %.0f%%: a note's start against the rest (dB)", h * 100.0);
        checkRange (label, dbOf (amplitudeAt (out, 6000.0, 24000 + latencySamples + 48, 240) / amplitudeAt (out, 6000.0, 36000, 9600)), 3.0, 8.0);
    }
}

void testDrive()
{
    // Lower: fewer harmonics, the higher ones going first; higher: more of those; at any level alike
    const auto partial = [] (double driveDb, double h, int k, double amp)
    {
        auto c = soloed (h);
        c.driveDb = driveDb;
        return dbOf (amplitudeAt (run (c, sine (3000.0, amp, 48000)), 3000.0 * k) / amp);
    };
    for (double h : { 0.0, 0.3, 1.0 })
    {
        char label[96];
        const auto check = [&] (const char* what, double value, double low, double high)
        {
            std::snprintf (label, sizeof label, "Harmonics %.0f%%, %s (dB)", h * 100.0, what);
            checkRange (label, value, low, high);
        };
        for (double drive : { -24.0, -12.5, 12.0 })
        {
            std::printf ("     Drive %+.1f dB: harmonics 2 to 6 at %.1f, %.1f, %.1f, %.1f, %.1f dB\n", drive, partial (drive, h, 2, 0.25),
                         partial (drive, h, 3, 0.25), partial (drive, h, 4, 0.25), partial (drive, h, 5, 0.25), partial (drive, h, 6, 0.25));
            check ("the tone itself still isn't in what's added", partial (drive, h, 1, 0.25), -400.0, -34.0);
            check ("the same 40 dB quieter", partial (drive, h, 2, 0.005) - partial (drive, h, 2, 0.5), -0.1, 0.1);
        }
        check ("Drive -12 dB: less of the octave", partial (-12.0, h, 2, 0.25) - partial (0.0, h, 2, 0.25), -14.0, -1.0);
        check ("Drive -12 dB: the 4th falls further than the octave",
               (partial (-12.0, h, 4, 0.25) - partial (0.0, h, 4, 0.25)) - (partial (-12.0, h, 2, 0.25) - partial (0.0, h, 2, 0.25)), -40.0, -3.0);
        check ("Drive +12 dB: more of the 4th", partial (12.0, h, 4, 0.25) - partial (0.0, h, 4, 0.25), 0.5, 30.0);
        if (h > 0.0)
            for (int k : { 3, 5 })
                check (k == 3 ? "Drive +12 dB: more of the 3rd" : "Drive +12 dB: more of the 5th", partial (12.0, h, k, 0.25) - partial (0.0, h, k, 0.25), 1.0, 20.0);
    }
}

void testTune()
{
    // Far under Tune, next to nothing is added; over it, the full amount
    const auto octave = [] (double tune, double hz) { return dbOf (amplitudeAt (run (soloed (0.3, tune), sine (hz, 0.25, 48000)), 2.0 * hz) / 0.25); };
    checkRange ("Tune 6 kHz, a 500 Hz tone: its octave (dB)", octave (6000.0, 500.0), -200.0, -50.0);
    checkRange ("Tune 6 kHz, a 9 kHz tone: its octave (dB)", octave (6000.0, 9000.0), -10.0, 0.0);
    checkRange ("Tune 800 Hz, a 1.5 kHz tone: its octave (dB)", octave (800.0, 1500.0), -10.0, 0.0);
}

void testAliasing()
{
    // A 7 kHz tone, rich: its 4th to 7th harmonics, at 28 to 49 kHz, would fold back to 20, 13, 6 and
    // 1 kHz. Against the octave, and against the same shaper run plainly at the host rate
    const auto out = run (soloed (1.0), sine (7000.0, 0.25, 48000));
    Shaper shaper;
    shaper.set (1.0, 0.0);
    std::vector<float> plain = sine (7000.0, 1.0, 48000);
    for (auto& v : plain)
        v = (float) shaper.value (v);
    const auto folded = [] (const std::vector<float>& x)
    {
        return dbOf (std::max ({ amplitudeAt (x, 13000.0), amplitudeAt (x, 6000.0), amplitudeAt (x, 1000.0) }) / amplitudeAt (x, 14000.0));
    };
    checkRange ("7 kHz, Harmonics 100%: folded 5th to 7th against the octave (dB)", folded (out), -400.0, -40.0);
    checkRange ("the same against a plain host-rate shaper's (dB)", folded (out) - folded (plain), -400.0, -25.0);
}

void testBlockSizes()
{
    Controls c;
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
    for (double drive : { minDriveDb, maxDriveDb })
        for (double h : { 0.0, 1.0 })
        {
            Exciter e;
            Controls c;
            c.driveDb = drive;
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
                c.tuneHz = start % 128 == 0 ? 800.0 : 10000.0;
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
    checkRange ("loud noise, jumps, Tune swept: output peak", peak, 0.5, 40.0);
}

void testCost()
{
    Exciter e;
    Controls c;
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

// The window's picture: a tone's harmonics, as the exciter makes them, each control changing it its own way
void testPicture()
{
    std::printf ("\nThe window's picture (previewHarmonics)\n");
    Controls c;   // Tune 3 kHz: the 2nd to 6th, up to 18 kHz
    c.harmonics = 0.5;
    const auto picture = previewHarmonics (c);
    checkRange ("Tune 3 kHz: harmonics shown", (double) picture.size(), 5.0, 5.0);
    auto solo = c;
    solo.solo = true;
    const auto out = run (solo, sine (3000.0, 0.4, 48000));
    for (size_t i = 0; i < picture.size(); ++i)
        checkRange ("a harmonic, against a louder tone's measured (dB)", picture[i] - dbOf (amplitudeAt (out, 3000.0 * (double) (i + 2)) / 0.4), -0.1, 0.1);

    auto changed = c;
    changed.mix = 2.0 * c.mix;
    checkRange ("Mix doubled: every one 6 dB up, the 2nd (dB)", previewHarmonics (changed)[0] - picture[0], 5.9, 6.1);
    checkRange ("Mix doubled: every one 6 dB up, the 6th (dB)", previewHarmonics (changed)[4] - picture[4], 5.9, 6.1);
    changed = c;
    changed.driveDb = -12.0;
    checkRange ("Drive down: the 5th falls further than the 2nd (dB)",
                (previewHarmonics (changed)[3] - picture[3]) - (previewHarmonics (changed)[0] - picture[0]), -60.0, -6.0);
    changed = c;
    changed.tuneHz = maxTuneHz;
    checkRange ("Tune 10 kHz: only the octave shown", (double) previewHarmonics (changed).size(), 1.0, 1.0);
    changed.tuneHz = minTuneHz;
    checkRange ("Tune 800 Hz: the 2nd to the 12th shown", (double) previewHarmonics (changed).size(), 11.0, 11.0);
    changed.mix = 0.0;
    checkRange ("Mix 0: none added, off the bottom (dB)", previewHarmonics (changed)[0], -400.0, -100.0);
}
} // namespace

int main()
{
    testPicture();
    testNothingAdded();
    testHarmonics();
    testLevelTracking();
    testDrive();
    testTune();
    testAliasing();
    testBlockSizes();
    testExtremes();
    testCost();
    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
