// Tests for LoopAnalysis, the Loop Player's own detection: tempo from whole bars and the onsets,
// including half or double; a tempo from elsewhere checked against the length; key from chords;
// the kick's note; drums, drums without a kick, or pitched; swing and hits a beat.

#include "../../Source/Loops/LoopAnalysis.h"
#include "../../Source/Loops/LoopRender.h"

#include <cstdio>
#include <random>

using namespace LoopAnalysis;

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

constexpr double rate = 44100.0;

/** A drum loop: a kick (a falling sine settling on `kickHz`) on beats 1 and 3, a snare (noise) on 2
    and 4, and hats on eighths, the off-beat ones at `swing` of the beat. */
std::vector<float> groove (double bpm, int bars, double kickHz = 55.0, bool kick = true, double swing = 0.5)
{
    const double beat = 60.0 / bpm * rate;
    const auto length = (size_t) std::llround (beat * 4 * bars);
    std::vector<float> x (length, 0.0f);
    std::mt19937 random (3);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);

    auto add = [&] (double at, double seconds, auto sample)
    {
        const auto start = (size_t) at;
        for (size_t i = 0; start + i < length && i < (size_t) (seconds * rate); ++i)
            x[start + i] += sample ((double) i / rate);
    };

    for (int b = 0; b < 4 * bars; ++b)
    {
        const double at = b * beat;

        if (kick && b % 2 == 0)
        {
            double phase = 0;
            add (at, 0.35, [&] (double t)
            {
                const double hz = kickHz * (1.0 + 2.0 * std::exp (-t / 0.012));
                phase += 2.0 * M_PI * hz / rate;
                return (float) (0.9 * std::exp (-t / 0.12) * std::sin (phase));
            });
        }

        if (b % 2 == 1)
            add (at, 0.2, [&] (double t) { return 0.5f * (float) std::exp (-t / 0.05) * noise (random); });

        add (at, 0.05, [&] (double t) { return 0.2f * (float) std::exp (-t / 0.01) * noise (random); });
        add (at + swing * beat, 0.05, [&] (double t) { return 0.15f * (float) std::exp (-t / 0.01) * noise (random); });
    }

    return x;
}

/** Chords, each `seconds` long: MIDI notes with a few harmonics. */
std::vector<float> chords (const std::vector<std::vector<int>>& progression, double seconds)
{
    const auto each = (size_t) (seconds * rate);
    std::vector<float> x (each * progression.size(), 0.0f);

    for (size_t c = 0; c < progression.size(); ++c)
        for (auto note : progression[c])
            for (int h = 1; h <= 3; ++h)
            {
                const double hz = 440.0 * std::pow (2.0, (note - 69) / 12.0) * h;
                for (size_t i = 0; i < each; ++i)
                    x[c * each + i] += (float) (0.1 / h * std::sin (2.0 * M_PI * hz * (double) i / rate));
            }

    return x;
}

std::vector<size_t> onsetsOf (const std::vector<float>& mono)
{
    return LoopRender::detectOnsets ({ mono }, rate);
}
} // namespace

int main()
{
    // Tempo
    {
        const auto a = estimateTempo (groove (95.0, 2), rate);
        checkRange ("tempo: 2 bars at 95", a.bpm, 94.99, 95.01);
        const auto b = estimateTempo (groove (140.0, 4), rate);
        checkRange ("tempo: 4 bars at 140", b.bpm, 139.99, 140.01);
        const auto c = estimateTempo (groove (90.0, 1), rate);
        checkRange ("tempo: 1 bar at 90", c.bpm, 89.99, 90.01);
        const auto swung = estimateTempo (groove (100.0, 2, 55.0, true, 0.667), rate);
        checkRange ("tempo: swung, 2 bars at 100", swung.bpm, 99.99, 100.01);

        std::mt19937 random (5);
        std::normal_distribution<float> noise (0.0f, 0.1f);
        std::vector<float> hiss ((size_t) (4.0 * rate));
        for (auto& v : hiss)
            v = noise (random);
        const auto n = estimateTempo (hiss, rate);
        checkRange ("tempo: steady noise has none", n.bpm, 0.0, 0.0);
    }

    // Checked against the length
    checkRange ("bar check: 120 on 8 s (4 bars) kept", barCheckedTempo (120.0, 8.0), 120.0, 120.0);
    checkRange ("bar check: 119.6 on 8 s, made whole", barCheckedTempo (119.6, 8.0), 120.0, 120.0);
    checkRange ("bar check: 2/3 (80 on a 120 loop) refused", barCheckedTempo (80.0, 8.0), 0.0, 0.0);
    checkRange ("bar check: double a short one", barCheckedTempo (45.0, 8.0), 90.0, 90.0);
    checkRange ("bar check: 3/4", barCheckedTempo (90.0, 4.0, 3), 90.0, 90.0);

    // Key
    {
        // A minor: Am, Dm, Em, Am
        const auto am = chords ({ { 57, 60, 64 }, { 62, 65, 69 }, { 64, 67, 71 }, { 57, 60, 64 } }, 1.0);
        const auto k1 = estimateKey (am, rate);
        checkTrue ("key: A minor", k1.root == 9 && k1.minor);

        // E-flat major: Eb, Ab, Bb, Eb
        const auto eb = chords ({ { 63, 67, 70 }, { 56, 60, 63 }, { 58, 62, 65 }, { 63, 67, 70 } }, 1.0);
        const auto k2 = estimateKey (eb, rate);
        checkTrue ("key: E-flat major", k2.root == 3 && ! k2.minor);

        checkTrue ("key: none in drums without pitch", estimateKey (groove (100.0, 2, 55.0, false), rate).root < 0);
    }

    // The kick's note
    {
        const auto g = groove (100.0, 2, 55.0);
        checkRange ("kick: 55 Hz is A1 (MIDI 33)", estimateKickNote (g, rate, onsetsOf (g)), 32.7, 33.3);
        const auto low = groove (100.0, 2, 43.65);
        checkRange ("kick: 43.65 Hz is F1 (MIDI 29)", estimateKickNote (low, rate, onsetsOf (low)), 28.7, 29.3);
        const auto none = groove (100.0, 2, 55.0, false);
        checkRange ("kick: none without one", estimateKickNote (none, rate, onsetsOf (none)), 0.0, 0.0);
    }

    // What it is
    {
        auto contentOf = [] (const std::vector<float>& x, double beats)
        {
            const auto onsets = onsetsOf (x);
            const auto stats = LoopRender::measureSlices ({ x }, onsets, beats);
            return classify (x, rate, stats.hitsPerBeat, stats.sustainDb, estimateKey (x, rate));
        };

        checkTrue ("kind: drums", contentOf (groove (100.0, 2), 8.0) == Content::drums);
        checkTrue ("kind: drums without a kick", contentOf (groove (100.0, 2, 55.0, false), 8.0) == Content::drumsNoLowEnd);
        checkTrue ("kind: chords are pitched",
                   contentOf (chords ({ { 57, 60, 64 }, { 62, 65, 69 }, { 64, 67, 71 }, { 57, 60, 64 } }, 1.0), 8.0) == Content::pitched);
    }

    // Feel
    {
        const auto straight = groove (100.0, 2);
        const auto f1 = measureFeel (onsetsOf (straight), rate, 100.0, (double) straight.size() / rate);
        checkRange ("feel: straight eighths (0.5)", f1.swing, 0.47, 0.53);
        checkRange ("feel: hits a beat", f1.hitsPerBeat, 1.9, 2.1);

        const auto swung = groove (100.0, 2, 55.0, true, 0.667);
        const auto f2 = measureFeel (onsetsOf (swung), rate, 100.0, (double) swung.size() / rate);
        checkRange ("feel: swung eighths (0.67)", f2.swing, 0.64, 0.69);
    }

    if (failures == 0)
        std::printf ("All passed\n");
    else
        std::printf ("%d failed\n", failures);

    return failures == 0 ? 0 : 1;
}
