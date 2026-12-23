// Checks the Resonator node's processing: each resonator's tuning against its note across the
// range, Tone and sample rates; its decay against Decay; the level for a broadband input; Mix,
// Spread and a mono input; DC; gliding to a new note; stability at the extremes; sleeping; the
// Chord menu's notes; and the cost. Build and run: tests/resonator-dsp/run.sh

#include "../../Source/Plugins/ResonatorDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <vector>

using namespace ResonatorDsp;

namespace
{
int failures = 0;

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

Stereo noise (double rate, double seconds, float rms = 0.1f, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> d (0.0f, rms);
    auto s = silence (rate, seconds);
    for (size_t n = 0; n < s.left.size(); ++n)
        s.left[n] = s.right[n] = d (rng);
    return s;
}

/** Runs a signal through a fresh resonator in uneven blocks; change(r, c, t) may alter the controls. */
template <typename Change>
Stereo run (Controls c, Stereo s, double rate, bool mono, Change change)
{
    Resonator r;
    r.setControls (c);
    r.prepare (rate);
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t at = 0;
    for (int block = 0; at < s.left.size(); ++block)
    {
        const auto n = std::min<size_t> (s.left.size() - at, (size_t) sizes[block % 5]);
        change (r, c, (double) at / rate);
        r.process (s.left.data() + at, s.right.data() + at, mono, (int) n);
        at += n;
    }
    return s;
}

Stereo run (const Controls& c, Stereo s, double rate, bool mono = false)
{
    return run (c, std::move (s), rate, mono, [] (Resonator&, Controls&, double) {});
}

/** One resonator at a note (the others far out of the way, silent: their input is 0 since we
    measure only the one by giving all five the same note), wet only, no spread. */
Controls single (double note, double tone = 0.5, double decay = 3.0)
{
    Controls c;
    c.notes.fill (note);
    c.tone = tone;
    c.decaySeconds = decay;
    c.spread = 0.0;
    c.mix = 1.0;
    return c;
}

double power (const std::vector<float>& x, double rate, double from, double to)
{
    double sum = 0.0;
    const auto a = (size_t) (from * rate), b = std::min (x.size(), (size_t) (to * rate));
    for (size_t n = a; n < b; ++n)
        sum += (double) x[n] * x[n];
    return sum / (double) std::max<size_t> (1, b - a);
}

/** The frequency of the strongest component near hz, from a Hann-windowed DFT scanned finely and
    refined by a parabola. */
double peakHz (const std::vector<float>& x, double rate, double from, double seconds, double hz)
{
    const auto a = (size_t) (from * rate), n = (size_t) (seconds * rate);
    const auto level = [&] (double f)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) n);
            const double phase = 2.0 * pi * f * (double) i / rate;
            re += w * x[a + i] * std::cos (phase);
            im += w * x[a + i] * std::sin (phase);
        }
        return std::sqrt (re * re + im * im);
    };
    double best = hz, bestLevel = 0.0;
    const double step = hz * 0.0005;     // under a cent
    for (double f = hz * 0.97; f <= hz * 1.03; f += step)
    {
        const double l = level (f);
        if (l > bestLevel) { bestLevel = l; best = f; }
    }
    const double l0 = level (best - step), l2 = level (best + step);
    const double offset = 0.5 * (l0 - l2) / (l0 - 2.0 * bestLevel + l2);
    return best + offset * step;
}

double cents (double hz, double target) { return 1200.0 * std::log2 (hz / target); }

/** A narrow band-pass (two RBJ biquads), run over x. */
std::vector<float> bandPass (std::vector<float> x, double hz, double q, double rate)
{
    for (int pass = 0; pass < 2; ++pass)
    {
        const double w = 2.0 * pi * hz / rate, alpha = std::sin (w) / (2.0 * q), a0 = 1.0 + alpha;
        const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w) / a0, a2 = (1.0 - alpha) / a0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& v : x)
        {
            const double y = b0 * v + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = v; y2 = y1; y1 = y;
            v = (float) y;
        }
    }
    return x;
}

/** RT60 from Schroeder's backward integration, fitted between -5 and -35 dB. */
double rt60 (const std::vector<float>& x, double rate)
{
    std::vector<double> edc (x.size() + 1, 0.0);
    for (size_t n = x.size(); n-- > 0;)
        edc[n] = edc[n + 1] + (double) x[n] * x[n];
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int count = 0;
    for (size_t n = 0; n < x.size(); ++n)
    {
        const double level = db (edc[n] / edc[0]);
        if (level > -5.0 || level < -35.0)
            continue;
        const double t = (double) n / rate;
        sx += t; sy += level; sxx += t * t; sxy += t * level; ++count;
    }
    return -60.0 / ((count * sxy - sx * sy) / (count * sxx - sx * sx));
}

Stereo impulse (double rate, double seconds)
{
    auto s = silence (rate, seconds);
    s.left[0] = s.right[0] = 1.0f;
    return s;
}

bool finiteAndBelow (const Stereo& s, float limit)
{
    for (size_t n = 0; n < s.left.size(); ++n)
        if (! std::isfinite (s.left[n]) || ! std::isfinite (s.right[n]) || std::abs (s.left[n]) > limit || std::abs (s.right[n]) > limit)
            return false;
    return true;
}
}

int main()
{
    std::printf ("Tuning (cents from the note)\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (double note : { 24.0, 40.0, 57.0, 69.0, 84.0, 96.0 })
            for (double tone : { 0.0, 0.5, 1.0 })
            {
                if (rate != 48000.0 && tone == 0.5)
                    continue;
                const double hz = noteHz (note);
                const double seconds = std::max (0.4, 40.0 / hz);
                const auto out = run (single (note, tone, 8.0), impulse (rate, 0.3 + seconds), rate);
                char name[96];
                std::snprintf (name, sizeof name, "%.0f Hz, note %.0f, Tone %.1f, at %.0f kHz", hz, note, tone, rate / 1000.0);
                checkRange (name, cents (peakHz (out.left, rate, 0.2, seconds, hz), hz), -1.0, 1.0);
            }
    // The harmonics too: at a long Decay each rings in a band of a cent or so, and a played note's
    // harmonics only set it off if they land there (a filter in the loop could pull them off)
    for (double note : { 28.0, 40.0, 57.0 })
        for (double tone : { 0.5, 1.0 })
        {
            const double rate = 48000.0, hz = noteHz (note), seconds = 2.0;
            const auto out = run (single (note, tone, 8.0), impulse (rate, 0.3 + seconds), rate);
            for (int k : { 2, 3, 4 })
            {
                char name[96];
                std::snprintf (name, sizeof name, "Harmonic %d of note %.0f, Tone %.1f", k, note, tone);
                checkRange (name, cents (peakHz (out.left, rate, 0.2, seconds, hz * k), hz * k), -1.0, 1.0);
            }
        }
    {
        auto c = single (57.0);
        c.transpose = 7.0;
        const auto out = run (c, impulse (48000.0, 1.2), 48000.0);
        checkRange ("Transpose +7 from A3: E4 (cents)", cents (peakHz (out.left, 48000.0, 0.2, 0.4, noteHz (64.0)), noteHz (64.0)), -1.0, 1.0);
    }

    std::printf ("\nDecay (the note's RT60)\n");
    for (double decay : { 0.5, 2.0, 8.0 })
        for (double note : { 40.0, 64.0, 84.0 })
        {
            const double rate = 48000.0;
            const auto out = run (single (note, 0.5, decay), impulse (rate, decay * 1.2 + 0.5), rate);
            // The band-pass narrow enough to isolate the note, wide enough to ring out far sooner
            const auto band = bandPass (out.left, noteHz (note), std::min (20.0, noteHz (note) * decay / 6.0), rate);
            char name[96];
            std::snprintf (name, sizeof name, "Decay %.1f s at note %.0f (s)", decay, note);
            checkRange (name, rt60 (band, rate), 0.88 * decay, 1.12 * decay);
        }
    {
        // Dark: the upper harmonics die sooner than the note
        const double rate = 48000.0, note = 45.0;
        const auto out = run (single (note, 0.0, 4.0), impulse (rate, 5.0), rate);
        const double fifth = rt60 (bandPass (out.left, 5.0 * noteHz (note), 30.0, rate), rate);
        checkRange ("Tone 0: the 5th harmonic's RT60, re the note's (4 s)", fifth / 4.0, 0.0, 0.6);
        const auto bright = run (single (note, 1.0, 4.0), impulse (rate, 5.0), rate);
        checkRange ("Tone 100%: the 5th harmonic's RT60, re the note's", rt60 (bandPass (bright.left, 5.0 * noteHz (note), 30.0, rate), rate) / 4.0, 0.7, 1.2);
    }

    std::printf ("\nLevel and mix\n");
    for (double decay : { 0.3, 3.0, 20.0 })
    {
        // A broadband input, mostly between the resonators' pitches, comes out softer the longer Decay
        // is, as notes on those pitches build up more (below)
        const double rate = 48000.0;
        Controls c;
        c.decaySeconds = decay;
        c.mix = 1.0;
        c.spread = 0.0;
        const auto in = noise (rate, 6.0);
        const auto out = run (c, in, rate);
        char name[96];
        std::snprintf (name, sizeof name, "Noise in, Decay %.1f s: wet re input (dB)", decay);
        checkRange (name, db (power (out.left, rate, 4.0, 6.0) / power (in.left, rate, 4.0, 6.0)), decay < 1.0 ? -9.0 : decay < 10.0 ? -12.0 : -16.0, decay < 1.0 ? -4.0 : decay < 10.0 ? -7.0 : -11.0);
    }
    for (double decay : { 0.3, 3.0, 20.0 })
    {
        // A chord exactly on the resonators' own notes, the loudest they get: more the longer Decay is, but held
        // back to within 10 dB or so over its range
        const double rate = 48000.0;
        Controls c;
        c.decaySeconds = decay;
        auto in = silence (rate, 6.0);
        for (size_t n = 0; n < in.left.size(); ++n)
        {
            double sum = 0.0;
            const double t = std::fmod ((double) n / rate, 1.0);   // picked every second
            for (double note : c.notes)
            {
                const double f = 440.0 * std::pow (2.0, (note - 69.0) / 12.0);
                for (int h = 1; h <= 6; ++h)
                    sum += std::sin (2.0 * 3.14159265358979323846 * f * h * t) / h;
            }
            in.left[n] = in.right[n] = (float) (0.05 * sum * std::exp (-3.0 * t));
        }
        const auto out = run (c, in, rate);
        char name[96];
        std::snprintf (name, sizeof name, "Notes on its pitches, Decay %.1f s: out re input (dB)", decay);
        checkRange (name, db (power (out.left, rate, 4.0, 6.0) / power (in.left, rate, 4.0, 6.0)), decay < 1.0 ? 8.0 : decay < 10.0 ? 14.0 : 16.0, decay < 1.0 ? 13.0 : decay < 10.0 ? 18.0 : 21.0);
    }
    {
        const double rate = 48000.0;
        Controls c;
        c.mix = 0.0;
        const auto in = noise (rate, 1.0);
        const auto out = run (c, in, rate);
        double worst = 0.0;
        for (size_t n = 0; n < in.left.size(); ++n)
            worst = std::max (worst, (double) std::abs (out.left[n] - in.left[n]));
        checkRange ("Mix 0: the dry, unchanged (largest difference)", worst, 0.0, 1e-6);
    }
    {
        const double rate = 48000.0;
        Controls c;
        c.spread = 0.0;
        c.mix = 1.0;
        const auto out = run (c, noise (rate, 2.0), rate);
        double worst = 0.0;
        for (size_t n = 0; n < out.left.size(); ++n)
            worst = std::max (worst, (double) std::abs (out.left[n] - out.right[n]));
        checkRange ("Spread 0: left and right the same (largest difference)", worst, 0.0, 1e-6);

        c.spread = 1.0;
        const auto wide = run (c, noise (rate, 2.0), rate);
        double ab = 0, aa = 0, bb = 0;
        for (size_t n = (size_t) rate; n < wide.left.size(); ++n)
        {
            ab += (double) wide.left[n] * wide.right[n];
            aa += (double) wide.left[n] * wide.left[n];
            bb += (double) wide.right[n] * wide.right[n];
        }
        checkRange ("Spread 100%: left-right correlation (the chord's notes share harmonics)", ab / std::sqrt (aa * bb), -0.5, 0.95);
        checkRange ("Spread 100%: left re right level (dB)", db (aa / bb), -1.5, 1.5);
    }
    {
        // A mono input into left only rings both sides
        const double rate = 48000.0;
        Controls c;
        c.mix = 1.0;
        auto in = noise (rate, 1.0);
        std::fill (in.right.begin(), in.right.end(), 0.0f);
        const auto out = run (c, in, rate, true);
        checkRange ("Mono input: right re left (dB)", db (power (out.right, rate, 0.5, 1.0) / power (out.left, rate, 0.5, 1.0)), -1.5, 1.5);
    }
    {
        // DC in: none rings
        const double rate = 48000.0;
        Controls c;
        c.mix = 1.0;
        c.decaySeconds = 20.0;
        auto in = silence (rate, 4.0);
        std::fill (in.left.begin(), in.left.end(), 0.2f);
        std::fill (in.right.begin(), in.right.end(), 0.2f);
        const auto out = run (c, in, rate);
        double mean = 0.0;
        for (size_t n = (size_t) (3.0 * rate); n < out.left.size(); ++n)
            mean += out.left[n];
        // Only the input's own way through (each comb passes its input once): nothing builds up
        checkRange ("DC in, Decay 20 s: the wet's mean after 3 s, re the input's 0.2", std::abs (mean / rate) / 0.2, 0.0, 1.0);
    }

    std::printf ("\nGlide, stability and sleeping\n");
    {
        // A new note: the ring bends there, without a jump
        const double rate = 48000.0;
        const auto out = run (single (57.0, 0.5, 8.0), impulse (rate, 1.5), rate, false, [] (Resonator& r, Controls& k, double t)
        {
            if (t >= 0.5)
                k.notes.fill (60.0);
            r.setControls (k);
        });
        checkRange ("Glided from A3 to C4: the pitch after 1 s (cents from C4)", cents (peakHz (out.left, rate, 1.0, 0.45, noteHz (60.0)), noteHz (60.0)), -2.0, 2.0);
        double jump = 0.0, typical = 0.0;
        for (size_t n = (size_t) (0.45 * rate); n < (size_t) (0.6 * rate); ++n)
        {
            const double step = std::abs (out.left[n] - out.left[n - 1]);
            (n < (size_t) (0.5 * rate) ? typical : jump) = std::max (n < (size_t) (0.5 * rate) ? typical : jump, step);
        }
        checkRange ("Gliding: the largest sample step, re before (ratio)", jump / typical, 0.0, 2.0);
    }
    {
        // One NaN in, then sound: it mustn't stay in the loops
        const double rate = 48000.0;
        auto in = noise (rate, 1.0, 0.1f);
        in.left[100] = std::numeric_limits<float>::quiet_NaN();
        in.right[200] = std::numeric_limits<float>::infinity();
        const auto out = run (single (57.0, 0.5, 3.0), in, rate);
        checkTrue ("A NaN and an infinity in: the output after stays finite", finiteAndBelow (out, 8.0f) && power (out.left, rate, 0.5, 1.0) > 0.0);
    }
    {
        // Tone opened as a high note rings: the feedback glides down as the low-pass opens, and
        // the ring mustn't swell meanwhile
        const double rate = 48000.0;
        for (const double note : { 84.0, 96.0, 103.0 })
        {
            const auto out = run (single (note, 0.0, maxDecaySeconds), impulse (rate, 1.0), rate, false, [] (Resonator& r, Controls& k, double t)
            {
                if (t >= 0.5)
                    k.tone = 1.0;
                r.setControls (k);
            });
            const double before = power (out.left, rate, 0.45, 0.5);
            double after = 0.0;
            for (double from = 0.5; from < 0.6; from += 0.005)
                after = std::max (after, power (out.left, rate, from, from + 0.005));
            char name[96];
            std::snprintf (name, sizeof name, "Tone opened on note %.0f, long Decay: the swell (dB)", note);
            checkRange (name, db (after) - db (before), -60.0, 0.5);
        }
    }
    {
        const double rate = 48000.0;
        Controls c;
        c.mix = 1.0;
        c.decaySeconds = maxDecaySeconds;
        c.tone = 1.0;
        c.notes = { 24.0, 36.0, 84.0, 84.0, 60.0 };
        auto in = noise (rate, 20.0, 0.5f);
        const auto out = run (c, in, rate, false, [] (Resonator& r, Controls& k, double t)
        {
            k.transpose = std::fmod (t, 4.0) < 2.0 ? 12.0 : -12.0;
            k.tone = std::fmod (t, 3.0) / 3.0;
            r.setControls (k);
        });
        checkTrue ("Loud noise, longest Decay, Tone and Transpose moving: finite and within +-1", finiteAndBelow (out, 1.0001f));
    }
    {
        // A held note at the pitch of a long ring builds up: held under full scale
        const double rate = 48000.0;
        auto c = single (57.0, 1.0, maxDecaySeconds);
        auto in = silence (rate, 10.0);
        for (size_t n = 0; n < in.left.size(); ++n)
            in.left[n] = in.right[n] = (float) (0.5 * std::sin (2.0 * pi * noteHz (57.0) * (double) n / rate));
        const auto out = run (c, in, rate);
        checkTrue ("A loud sine at the note, Decay 30 s: within +-1", finiteAndBelow (out, 1.0001f));
    }
    {
        const double rate = 48000.0;
        Controls c;
        c.decaySeconds = 2.0;
        Resonator r;
        r.setControls (c);
        r.prepare (rate);
        auto in = impulse (rate, 12.0);
        for (size_t p = 0; p < in.left.size(); p += 512)
            r.process (in.left.data() + p, in.right.data() + p, false, (int) std::min<size_t> (512, in.left.size() - p));
        checkTrue ("Asleep 12 s after an impulse at Decay 2 s", r.isAsleep());
    }

    std::printf ("\nChords\n");
    {
        const auto eleven = chordNotes (40, 10);     // E2, the 11 chord
        checkTrue ("E 11: E2 B2 D3 F#3 A3", eleven == std::array<int, voices> { 40, 47, 50, 54, 57 });
        bool inRange = true;
        for (int root = 24; root <= 84; ++root)
            for (size_t chord = 0; chord < chords().size(); ++chord)
                for (int n : chordNotes (root, chord))
                    inRange = inRange && n >= lowestKnobNote && n <= highestKnobNote;
        checkTrue ("Every chord from every root: notes within C1 to C6", inRange);
    }

    std::printf ("\nCost\n");
    {
        const double rate = 48000.0, seconds = 20.0;
        Controls c;
        auto in = noise (rate, seconds);
        const auto start = std::chrono::steady_clock::now();
        const auto out = run (c, in, rate);
        const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("     stereo at 48 kHz: %.0fx real time (this build is sanitized)\n", seconds / elapsed);
        checkCost ("Real-time factor (sanitized build)", seconds / elapsed, 20.0, 1e9);
        (void) out;
    }

    std::printf ("\nThe window's picture (previewSpectrum)\n");
    {
        constexpr int points = 400;
        const auto bandAt = [] (double hz)
        {
            return (size_t) std::clamp ((int) std::lround (std::log2 (hz / PreviewSpectrum::lowHz) / std::log2 (PreviewSpectrum::highHz / PreviewSpectrum::lowHz) * points - 0.5),
                                        0, points - 1);
        };
        // The highest level within a semitone either side
        const auto peakNear = [&] (const std::vector<float>& s, double hz)
        {
            float p = PreviewSpectrum::emptyDb;
            for (size_t i = bandAt (hz / 1.06); i <= bandAt (hz * 1.06); ++i)
                p = std::max (p, s[i]);
            return (double) p;
        };
        Controls c;
        c.notes = { 48.0, 55.0, 62.0, 64.0, 67.0 };
        c.decaySeconds = 3.0;
        c.tone = 0.5;
        const auto s = previewSpectrum (c, points);
        for (double note : c.notes)
        {
            char name[96];
            std::snprintf (name, sizeof name, "note %.0f: a peak at its pitch, over the band a tritone off (dB)", note);
            checkRange (name, peakNear (s, noteHz (note)) - s[bandAt (noteHz (note) * std::pow (2.0, 6.0 / 12.0))], 6.0, 80.0);
        }

        c.transpose = 2.0;
        const auto up = previewSpectrum (c, points);
        checkRange ("Transpose +2: the lowest note's peak follows it (dB over the band it left)",
                    peakNear (up, noteHz (50.0)) - up[bandAt (noteHz (48.0))], 6.0, 80.0);
    }

    std::printf ("\n%s\n", failures == 0 ? "All resonator tests passed" : "Some resonator tests FAILED");
    return failures == 0 ? 0 : 1;
}
