// Checks the Tuner's pitch detection on signals whose pitch is known exactly: sines across the
// range, with and without noise; plucked stiff strings (partials sharp of harmonic, a pitch glide
// on the attack) on guitar and bass strings, for octave errors and the reading's accuracy; a
// fundamental 30 dB down; hum and noise with no note; how soon it locks; vibrato; the reading's
// jitter; every sample rate; the strobe; holding; targets, temperaments and note names; the cost.
// Build and run: tests/tuner-dsp/run.sh

#include "../../Source/Plugins/TunerDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <tuple>
#include <vector>
#include <limits>

using namespace TunerDsp;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

void check (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

// Speed depends on the machine. CI's shared runners vary too much to hold to a limit, so there the
// cost is only reported.
void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-68s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

//==============================================================================
std::mt19937 rng (1234);

double gaussian()
{
    static std::normal_distribution<double> d (0.0, 1.0);
    return d (rng);
}

double uniform (double low, double high)
{
    return std::uniform_real_distribution<double> (low, high) (rng);
}

/** A plucked stiff string: partials at k f0 sqrt(1 + B k^2), each decaying at its own rate, with
    the pitch starting `glideCents` sharp and settling over `glideSeconds`. */
struct Pluck
{
    double f0 = 82.41, inharmonicity = 1.0e-4, glideCents = 8.0, glideSeconds = 0.15;
    double amplitude = 0.3, decaySeconds = 2.0, fundamentalDb = 0.0;
    int partials = 12;
    std::vector<double> gains;   // Each partial's level from the first, if given

    /** The first partial, after the glide: what the tuner should read. */
    double firstPartial() const { return f0 * std::sqrt (1.0 + inharmonicity); }

    /** The first partial `seconds` after the pluck, with what's left of the glide. */
    double firstPartialAt (double seconds) const
    {
        return firstPartial() * std::pow (2.0, glideCents * std::exp (-seconds / glideSeconds) / 1200.0);
    }

    std::vector<float> render (double seconds, double rate, double startSeconds = 0.0) const
    {
        std::vector<float> out ((size_t) (seconds * rate), 0.0f);
        std::vector<double> phases ((size_t) partials + 1);
        std::vector<double> gains ((size_t) partials + 1);
        for (int k = 1; k <= partials; ++k)
        {
            phases[(size_t) k] = uniform (0.0, 2.0 * pi);
            // Plucked a fifth of the way along: sin(k pi / 5) / k, with some variety
            gains[(size_t) k] = std::abs (std::sin (k * pi * 0.21)) / k * uniform (0.6, 1.0);
        }
        gains[1] *= std::pow (10.0, fundamentalDb / 20.0);
        for (size_t k = 0; k < this->gains.size() && k + 1 < gains.size(); ++k)
            gains[k + 1] = this->gains[k];

        for (size_t n = (size_t) (startSeconds * rate); n < out.size(); ++n)
        {
            const double t = n / rate - startSeconds;
            const double bend = std::pow (2.0, glideCents * std::exp (-t / glideSeconds) / 1200.0);
            double sum = 0.0;
            for (int k = 1; k <= partials; ++k)
            {
                const double fk = k * f0 * std::sqrt (1.0 + inharmonicity * k * k) * bend;
                if (fk > 0.45 * rate) continue;
                phases[(size_t) k] += 2.0 * pi * fk / rate;
                sum += gains[(size_t) k] * std::exp (-t * (1.0 + 0.25 * k) / decaySeconds) * std::sin (phases[(size_t) k]);
            }
            out[n] = (float) (amplitude * sum * std::min (1.0, t * rate / 8.0));   // an 8-sample attack
        }
        return out;
    }
};

std::vector<float> sine (double hz, double seconds, double rate, double amplitude = 0.3, double snrDb = 200.0)
{
    std::vector<float> out ((size_t) (seconds * rate));
    const double noise = amplitude / std::sqrt (2.0) * std::pow (10.0, -snrDb / 20.0);
    double phase = uniform (0.0, 2.0 * pi);
    for (auto& s : out)
    {
        s = (float) (amplitude * std::sin (phase) + noise * gaussian());
        phase += 2.0 * pi * hz / rate;
    }
    return out;
}

void addNoise (std::vector<float>& signal, double rms)
{
    for (auto& s : signal)
        s += (float) (rms * gaussian());
}

/** Runs the tuner over a signal, calling back after every 5 ms of it with the time and reading. */
void run (Tuner& tuner, const std::vector<float>& signal, double rate,
          const std::function<void (double, const Reading&)>& each = {})
{
    const int chunk = (int) std::lround (rate * 0.005);
    for (size_t start = 0; start < signal.size(); start += (size_t) chunk)
    {
        const int n = (int) std::min ((size_t) chunk, signal.size() - start);
        tuner.process (signal.data() + start, n);
        if (each)
            each ((double) (start + (size_t) n) / rate, tuner.getReading());
    }
}

Tuner makeTuner (double rate)
{
    Tuner t;
    t.prepare (rate);
    return t;
}

//==============================================================================
void testNames()
{
    int midi = 0;
    double cents = 0.0;
    check ("E2 parses as 40",            parseNote ("E2", midi, cents) && midi == 40 && cents == 0.0);
    check ("F#3 parses as 54",           parseNote ("F#3", midi, cents) && midi == 54);
    check ("Bb1 parses as 34",           parseNote ("Bb1", midi, cents) && midi == 34);
    check ("G3-2 parses with -2 cents",  parseNote ("G3-2", midi, cents) && midi == 55 && cents == -2.0);
    check ("E2+1.5 parses with +1.5",    parseNote ("E2+1.5", midi, cents) && midi == 40 && cents == 1.5);
    check ("C-1 parses as 0",            parseNote ("C-1", midi, cents) && midi == 0);
    check ("H2 doesn't parse",           ! parseNote ("H2", midi, cents));
    check ("E doesn't parse",            ! parseNote ("E", midi, cents));
    check ("E2+inf doesn't parse",       ! parseNote ("E2+inf", midi, cents));
    check ("E2+nan doesn't parse",       ! parseNote ("E2+nan", midi, cents));
    check ("E2+5000 doesn't parse",      ! parseNote ("E2+5000", midi, cents));
    check ("A huge octave doesn't parse", ! parseNote ("E999999999999", midi, cents));
    check ("E2--5 doesn't parse",        ! parseNote ("E2--5", midi, cents));
    check ("E2+-5 doesn't parse",        ! parseNote ("E2+-5", midi, cents));
    check ("E2+ 5 doesn't parse",        ! parseNote ("E2+ 5", midi, cents));
    check ("E2+1e2 doesn't parse",       ! parseNote ("E2+1e2", midi, cents));
    check ("E2+1.2.3 doesn't parse",     ! parseNote ("E2+1.2.3", midi, cents));
    check ("E2+. doesn't parse",         ! parseNote ("E2+.", midi, cents));
    check ("E2+.5 parses with +0.5",     parseNote ("E2+.5", midi, cents) && midi == 40 && cents == 0.5);
    check ("A4 is named A, octave 4",    noteName (69) == "A" && noteOctave (69) == 4);
    check ("B0 is octave 0",             noteOctave (23) == 0);
    check ("61 is C# or Db",             noteName (61) == "C#" && noteName (61, true) == "Db");

    Targets t;
    checkRange ("A4 at 440",                       t.noteHz (69), 439.9999, 440.0001);
    t.a4 = 432.0;
    checkRange ("A4 at 432",                       t.noteHz (69), 431.9999, 432.0001);
    t.a4 = 440.0;
    checkRange ("E2 in equal temperament (Hz)",    t.noteHz (40), 82.4068, 82.4070);

    t.setTemperament (1, 0);   // Just, on C
    checkRange ("Just on C: E is 5/4 of C",        t.noteHz (64) / t.noteHz (60), 1.24999, 1.25001);
    checkRange ("Just on C: G is 3/2 of C",        t.noteHz (67) / t.noteHz (60), 1.49999, 1.50001);
    t.setTemperament (1, 7);   // Just, on G
    checkRange ("Just on G: B is 5/4 of G",        t.noteHz (71) / t.noteHz (67), 1.24999, 1.25001);
    t.setTemperament (2, 0);   // Meantone
    checkRange ("Meantone: C-E is a pure third",   t.noteHz (64) / t.noteHz (60), 1.24999, 1.25001);
    t.setTemperament (5, 0);   // Pythagorean
    checkRange ("Pythagorean: C-G is 3/2",         t.noteHz (67) / t.noteHz (60), 1.49999, 1.50001);
    t.setTemperament (0, 0);

    for (const auto& temperament : temperaments())
        check ((std::string ("Temperament has C at 0: ") + temperament.name).c_str(), temperament.cents[0] == 0.0);

    bool stringsOrdered = true;
    for (const auto& i : instruments())
        stringsOrdered = stringsOrdered && ! i.strings.empty();
    check ("Every instrument has strings", stringsOrdered);
}

//==============================================================================
/** The steady reading's error in cents at the end of a signal, or 999 if there's none. */
double finalError (Tuner& tuner, const std::vector<float>& signal, double rate, double trueHz)
{
    run (tuner, signal, rate);
    const auto& r = tuner.getReading();
    return r.state == Reading::State::steady ? std::abs (centsBetween (r.hz, trueHz)) : 999.0;
}

void testSines()
{
    const double rate = 48000.0;
    double worstClean = 0.0, worstNoisy = 0.0;
    int wrongNotes = 0, notes = 0;

    for (int midi = 21; midi <= 108; midi += 3)
    {
        const double hz = midiToHz (midi + uniform (-0.4, 0.4), 440.0);

        auto clean = makeTuner (rate);
        worstClean = std::max (worstClean, finalError (clean, sine (hz, 0.8, rate), rate, hz));
        wrongNotes += clean.getReading().note == midi ? 0 : 1;
        ++notes;

        auto noisy = makeTuner (rate);
        worstNoisy = std::max (worstNoisy, finalError (noisy, sine (hz, 1.0, rate, 0.3, 20.0), rate, hz));
    }

    checkRange ("Sines A0-C8: worst error, clean (cents)",          worstClean, 0.0, 0.02);
    checkRange ("Sines A0-C8: worst error, 20 dB SNR (cents)",      worstNoisy, 0.0, 0.3);
    checkRange ("Sines A0-C8: notes named wrongly",                 wrongNotes, 0, 0);
    (void) notes;
}

//==============================================================================
// A wrong note while only the coarse estimate is in (its first ~100 ms, sigma 10 cents) is counted
// apart: a string well off its note, on a boundary, can show its neighbour until the partials settle
struct PluckResult { int octaveErrors = 0, wrongNotes = 0, wrongCoarse = 0, plucks = 0, unread = 0; double worstCents = 0.0; };

PluckResult pluckMany (const std::vector<int>& strings, int perString, double bLow, double bHigh, double fundamentalDb = 0.0,
                       const std::vector<double>& gains = {})
{
    const double rate = 48000.0;
    PluckResult result;

    for (const int midi : strings)
    {
        for (int i = 0; i < perString; ++i)
        {
            Pluck p;
            p.f0 = midiToHz (midi + uniform (-0.3, 0.3), 440.0);
            p.inharmonicity = std::exp (uniform (std::log (bLow), std::log (bHigh)));
            p.glideCents = uniform (0.0, 12.0);
            p.glideSeconds = uniform (0.08, 0.25);
            p.amplitude = uniform (0.05, 0.5);
            p.decaySeconds = uniform (1.0, 4.0);
            p.fundamentalDb = fundamentalDb;
            p.gains = gains;
            auto signal = p.render (1.4, rate, 0.1);
            addNoise (signal, p.amplitude * 0.001);

            auto tuner = makeTuner (rate);
            bool octave = false, wrong = false, wrongCoarse = false;
            run (tuner, signal, rate, [&] (double, const Reading& r)
            {
                if (! r.isActive()) return;
                const double c = centsBetween (r.hz, p.firstPartial());
                if (std::abs (c) > 600.0) octave = true;
                if (r.note != midi) (r.sigmaCents >= 10.0 ? wrongCoarse : wrong) = true;
            });

            // Against the pitch halfway through the reading's last half second, which may hold
            // the last of the glide
            const auto& r = tuner.getReading();
            ++result.plucks;
            result.octaveErrors += octave ? 1 : 0;
            result.wrongNotes += wrong ? 1 : 0;
            result.wrongCoarse += wrongCoarse ? 1 : 0;
            if (r.state != Reading::State::steady)
                ++result.unread;
            else
                result.worstCents = std::max (result.worstCents, std::abs (centsBetween (r.hz, p.firstPartialAt (1.3 - 0.25))));
        }
    }
    return result;
}

void testPlucks()
{
    const int perString = std::getenv ("TUNER_PLUCKS") != nullptr ? std::atoi (std::getenv ("TUNER_PLUCKS")) : 40;

    const auto guitar = pluckMany ({ 40, 45, 50, 55, 59, 64 }, perString, 1.0e-5, 1.5e-4);
    std::printf ("     guitar: %d plucks\n", guitar.plucks);
    checkRange ("Guitar plucks: octave errors",                     guitar.octaveErrors, 0, 0);
    checkRange ("Guitar plucks: another note shown",                guitar.wrongNotes, 0, 0);
    checkRange ("Guitar plucks: another note, coarse only (%)",     100.0 * guitar.wrongCoarse / guitar.plucks, 0.0, 1.0);
    checkRange ("Guitar plucks: no steady reading after 1.3 s",     guitar.unread, 0, 0);
    checkRange ("Guitar plucks: worst steady error (cents)",        guitar.worstCents, 0.0, 0.2);

    const auto bass = pluckMany ({ 21, 23, 28, 33, 38, 43 }, perString, 5.0e-5, 5.0e-4);
    std::printf ("     bass: %d plucks\n", bass.plucks);
    checkRange ("Bass plucks (A0 to G2): octave errors",            bass.octaveErrors, 0, 0);
    checkRange ("Bass plucks: another note shown",                  bass.wrongNotes, 0, 0);
    checkRange ("Bass plucks: another note, coarse only (%)",       100.0 * bass.wrongCoarse / bass.plucks, 0.0, 1.0);
    checkRange ("Bass plucks: no steady reading after 1.3 s",       bass.unread, 0, 0);
    checkRange ("Bass plucks: worst steady error (cents)",          bass.worstCents, 0.0, 0.2);

    const auto weak = pluckMany ({ 23, 28, 33, 38 }, perString / 2, 5.0e-5, 5.0e-4, -30.0);
    std::printf ("     weak fundamental: %d plucks\n", weak.plucks);
    checkRange ("Bass, fundamental -30 dB: octave errors",          weak.octaveErrors, 0, 0);
    checkRange ("Bass, fundamental -30 dB: another note shown",     weak.wrongNotes, 0, 0);
    checkRange ("Bass, fundamental -30 dB: worst error (cents)",    weak.worstCents, 0.0, 0.5);

    // An electric bass's low string as a sampled one measured: the second partial far the
    // strongest, the fundamental 20 dB under it and the third 15 dB, the rest weak
    const auto second = pluckMany ({ 26, 28, 29, 31 }, perString / 2, 5.0e-5, 3.0e-4, 0.0,
                                   { 0.1, 1.0, 0.18, 0.09, 0.07, 0.05, 0.04, 0.03 });
    std::printf ("     second partial strongest: %d plucks\n", second.plucks);
    checkRange ("Bass, 2nd partial strongest: octave errors",       second.octaveErrors, 0, 0);
    checkRange ("Bass, 2nd partial strongest: another note shown",  second.wrongNotes, 0, 0);
    checkRange ("Bass, 2nd partial strongest: worst error (cents)", second.worstCents, 0.0, 0.5);
}

//==============================================================================
void testNoNote()
{
    const double rate = 48000.0;

    // A NaN and an infinity in the input, then a steady A2: read as if they were silence
    {
        std::vector<float> note ((size_t) (3.0 * rate));
        for (size_t n = 0; n < note.size(); ++n)
            note[n] = (float) (0.3 * std::sin (2.0 * pi * 110.0 * n / rate));
        note[1000] = std::numeric_limits<float>::quiet_NaN();
        note[2000] = std::numeric_limits<float>::infinity();
        auto tuner = makeTuner (rate);
        Reading last;
        run (tuner, note, rate, [&] (double, const Reading& r) { last = r; });
        check ("NaN and infinity in the input: A2 still read afterwards", last.isShown() && std::abs (last.cents) < 1.0);
    }

    // Mains hum, 50 Hz and its harmonics at -50 dBFS, with a little noise
    for (const double mains : { 50.0, 60.0 })
    {
        std::vector<float> hum ((size_t) (5.0 * rate));
        for (size_t n = 0; n < hum.size(); ++n)
        {
            const double t = n / rate;
            double s = 0.0;
            for (int k = 1; k <= 5; ++k)
                s += std::sin (2.0 * pi * k * mains * t) / k;
            hum[n] = (float) (0.00316 * s);
        }
        addNoise (hum, 0.0003);

        auto tuner = makeTuner (rate);
        int shown = 0;
        run (tuner, hum, rate, [&] (double, const Reading& r) { shown += r.isShown() ? 1 : 0; });
        checkRange (mains == 50.0 ? "50 Hz hum alone: frames with a reading" : "60 Hz hum alone: frames with a reading", shown, 0, 0);

        // A note over the hum still reads
        Pluck p;
        p.f0 = midiToHz (45, 440.0);
        auto note = p.render (1.5, rate);
        for (size_t n = 0; n < note.size(); ++n)
            hum[n + (size_t) (2.0 * rate)] += note[n];
        auto again = makeTuner (rate);
        bool read = false;
        run (again, hum, rate, [&] (double t, const Reading& r)
        {
            if (t > 3.0 && t < 3.4 && r.state == Reading::State::steady && std::abs (centsBetween (r.hz, p.firstPartial())) < 0.3)
                read = true;
        });
        check (mains == 50.0 ? "A2 over 50 Hz hum reads within 0.3 cents" : "A2 over 60 Hz hum reads within 0.3 cents", read);
    }

    // White noise, and silence
    std::vector<float> noise ((size_t) (5.0 * rate), 0.0f);
    addNoise (noise, 0.05);
    auto tuner = makeTuner (rate);
    int shown = 0;
    run (tuner, noise, rate, [&] (double, const Reading& r) { shown += r.isShown() ? 1 : 0; });
    checkRange ("White noise at -26 dBFS: frames with a reading", shown, 0, 0);

    std::vector<float> silence ((size_t) (2.0 * rate), 0.0f);
    auto quiet = makeTuner (rate);
    shown = 0;
    run (quiet, silence, rate, [&] (double, const Reading& r) { shown += r.isShown() ? 1 : 0; });
    checkRange ("Silence: frames with a reading", shown, 0, 0);
}

/** A pluck over steady noise at -70 dBFS: how far above the noise it was when it greyed, in dB,
    and the reading's worst error in its last half second, in cents. */
std::pair<double, double> fadeOut (int midi, double startDb, double decaySeconds)
{
    const double rate = 48000.0, noiseDb = -70.0, lead = 0.5;
    Pluck p;
    p.f0 = midiToHz (midi, 440.0);
    p.amplitude = std::pow (10.0, startDb / 20.0);
    p.decaySeconds = decaySeconds;
    const auto clean = p.render (lead + decaySeconds * 8.0, rate, lead);
    auto signal = clean;
    addNoise (signal, std::pow (10.0, noiseDb / 20.0));

    auto tuner = makeTuner (rate);
    double end = -1.0;
    std::vector<std::pair<double, double>> errors;
    run (tuner, signal, rate, [&] (double t, const Reading& r)
    {
        if (r.state == Reading::State::steady)
            errors.push_back ({ t, std::abs (centsBetween (r.hz, p.firstPartialAt (t - lead))) });
        else if (r.state == Reading::State::held && end < 0.0)
            end = t;
    });
    if (end < 0.0)
        return { 99.0, 99.0 };

    double worst = 0.0;
    for (const auto& e : errors)
        if (e.first > end - 0.5 && e.first < end)
            worst = std::max (worst, e.second);

    // The note's level over the 40 ms before it greyed
    const auto from = (size_t) ((end - 0.04) * rate), to = (size_t) (end * rate);
    double sum = 0.0;
    for (size_t n = from; n < to; ++n)
        sum += (double) clean[n] * clean[n];
    return { 10.0 * std::log10 (sum / (double) (to - from)) - noiseDb, worst };
}

void testFadeOut()
{
    // A note shows while its pitch can be read, not until it falls some way below where it
    // started: a loud one that rings long ends as close to the noise as a quiet, short one
    double low = 99.0, high = -99.0, worst = 0.0;
    for (const auto& [midi, startDb, decay] : { std::tuple { 40, -16.0, 6.0 }, std::tuple { 40, -45.0, 1.0 },
                                                std::tuple { 64, -16.0, 6.0 }, std::tuple { 64, -30.0, 2.0 } })
    {
        const auto [snr, error] = fadeOut (midi, startDb, decay);
        low = std::min (low, snr);
        high = std::max (high, snr);
        worst = std::max (worst, error);
    }
    checkRange ("Fading plucks: lowest level above the noise when they grey (dB)", low, 5.0, 12.0);
    checkRange ("Fading plucks: highest level above the noise when they grey (dB)", high, 5.0, 12.0);
    checkRange ("Fading plucks: worst error in their last half second (cents)", worst, 0.0, 1.0);
}

//==============================================================================
/** Seconds from a note's start until the right note shows, or 9 if it doesn't. */
double lockTime (int midi, double startSeconds = 0.2)
{
    const double rate = 48000.0;
    Pluck p;
    p.f0 = midiToHz (midi, 440.0);
    p.inharmonicity = midi < 35 ? 2.0e-4 : 5.0e-5;
    auto signal = p.render (startSeconds + 0.6, rate, startSeconds);
    addNoise (signal, 0.0003);

    auto tuner = makeTuner (rate);
    double locked = 9.0;
    run (tuner, signal, rate, [&] (double t, const Reading& r)
    {
        if (locked > 8.0 && r.isActive() && r.note == midi)
            locked = t - startSeconds;
    });
    return locked;
}

void testLock()
{
    checkRange ("Lock from silence: E4 (s)",      lockTime (64), 0.0, 0.05);
    checkRange ("Lock from silence: A2 (s)",      lockTime (45), 0.0, 0.07);
    checkRange ("Lock from silence: E2 (s)",      lockTime (40), 0.0, 0.07);
    checkRange ("Lock from silence: E1 (s)",      lockTime (28), 0.0, 0.12);
    checkRange ("Lock from silence: B0 (s)",      lockTime (23), 0.0, 0.15);

    // Legato, E2 then A2 at once, with no gap
    const double rate = 48000.0;
    Pluck first, second;
    first.f0 = midiToHz (40, 440.0);
    second.f0 = midiToHz (45, 440.0);
    auto signal = first.render (1.5, rate);
    const auto next = second.render (1.5, rate, 0.8);
    for (size_t n = 0; n < signal.size(); ++n)
        signal[n] = n < (size_t) (0.8 * rate) ? signal[n] : next[n];

    auto tuner = makeTuner (rate);
    double changed = 9.0;
    run (tuner, signal, rate, [&] (double t, const Reading& r)
    {
        if (t > 0.8 && changed > 8.0 && r.isActive() && r.note == 45)
            changed = t - 0.8;
    });
    checkRange ("Legato E2 to A2: A2 shown after (s)", changed, 0.0, 0.07);
}

//==============================================================================
void testVibratoAndJitter()
{
    const double rate = 48000.0;

    // A3 with harmonics, vibrato at 5.5 Hz, +-30 cents
    std::vector<float> signal ((size_t) (3.0 * rate));
    double phase = 0.0;
    const double centre = midiToHz (57.0, 440.0);
    for (size_t n = 0; n < signal.size(); ++n)
    {
        const double t = n / rate;
        const double hz = centre * std::pow (2.0, 30.0 * std::sin (2.0 * pi * 5.5 * t) / 1200.0);
        phase += 2.0 * pi * hz / rate;
        signal[n] = (float) (0.2 * (std::sin (phase) + 0.5 * std::sin (2.0 * phase) + 0.25 * std::sin (3.0 * phase)));
    }

    // The note holds through it, and the reading swings around A3, centred on it
    auto tuner = makeTuner (rate);
    int wrong = 0, shown = 0;
    double sum = 0.0, low = 0.0, high = 0.0;
    run (tuner, signal, rate, [&] (double t, const Reading& r)
    {
        if (t < 1.0)
            return;
        if (! r.isShown() || r.note != 57)
        {
            ++wrong;
            return;
        }
        ++shown;
        sum += r.cents;
        low = std::min (low, r.cents);
        high = std::max (high, r.cents);
    });
    checkRange ("Vibrato +-30 cents: frames not A3",          wrong, 0.0, 0.0);
    checkRange ("Vibrato +-30 cents: mean reading (cents)",   shown > 0 ? sum / shown : 99.0, -2.0, 2.0);
    checkRange ("Vibrato +-30 cents: swing of the reading",   high - low, 30.0, 70.0);

    // A held string at 30 dB SNR: how much the reading moves while it's steady
    Pluck p;
    p.f0 = midiToHz (50, 440.0);
    p.decaySeconds = 6.0;
    p.glideCents = 0.0;
    auto held = p.render (2.0, rate);
    addNoise (held, 0.3 * 0.03);
    auto jitter = makeTuner (rate);
    std::vector<double> readings;
    run (jitter, held, rate, [&] (double t, const Reading& r)
    {
        if (t > 0.6 && r.state == Reading::State::steady)
            readings.push_back (r.cents);
    });
    double m = 0.0, s = 0.0;
    for (auto c : readings) m += c;
    m /= std::max ((size_t) 1, readings.size());
    for (auto c : readings) s += (c - m) * (c - m);
    s = std::sqrt (s / std::max ((size_t) 1, readings.size()));
    checkRange ("Held D3 at 30 dB SNR: steady frames after 0.6 s", (double) readings.size(), 270.0, 300.0);
    checkRange ("Held D3 at 30 dB SNR: the reading's s.d. (cents)", s, 0.0, 0.1);
}

//==============================================================================
void testRates()
{
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        double worst = 0.0;
        for (const int midi : { 28, 45, 64, 88 })
        {
            const double hz = midiToHz (midi + 0.13, 440.0);
            auto tuner = makeTuner (rate);
            worst = std::max (worst, finalError (tuner, sine (hz, 0.8, rate, 0.3, 50.0), rate, hz));
        }
        char name[96];
        std::snprintf (name, sizeof (name), "At %.1f kHz: worst error, E1 A2 E4 E6 (cents)", rate / 1000.0);
        checkRange (name, worst, 0.0, 0.05);
    }
}

//==============================================================================
void testStrobeHoldAndTargets()
{
    const double rate = 48000.0;

    // One cent sharp of A3: the strobe turns at its speed for a cent; in tune it stands still
    for (const double offset : { 1.0, 0.0 })
    {
        const double hz = midiToHz (57.0 + offset / 100.0, 440.0);
        auto tuner = makeTuner (rate);
        std::vector<std::pair<double, double>> turns;
        run (tuner, sine (hz, 3.0, rate), rate, [&] (double t, const Reading& r)
        {
            if (t > 1.0 && r.state == Reading::State::steady)
                turns.emplace_back (t, r.strobeTurns);
        });
        double unwrapped = 0.0;
        for (size_t i = 1; i < turns.size(); ++i)
        {
            double d = turns[i].second - turns[i - 1].second;
            d -= std::round (d);
            unwrapped += d;
        }
        const double speed = turns.size() > 1 ? unwrapped / (turns.back().first - turns.front().first) : 99.0;
        checkRange (offset > 0.0 ? "Strobe, 1 cent sharp: turns a second" : "Strobe, in tune: turns a second",
                    speed, offset * strobeTurnsPerSecondPerCent - 0.01, offset * strobeTurnsPerSecondPerCent + 0.01);
    }

    // A noisy low E half a cent off: the strobe turns only the way the needle leans, never
    // stepping back, at half the speed for a cent
    for (const double offset : { 0.5, -0.5 })
    {
        Pluck p;
        p.f0 = midiToHz (40.0 + offset / 100.0, 440.0);
        p.decaySeconds = 6.0;
        p.glideCents = 0.0;
        auto signal = p.render (3.0, rate);
        addNoise (signal, 0.3 * 0.03);

        auto tuner = makeTuner (rate);
        int backwards = 0, steps = 0;
        double previous = -1.0, first = 0.0, last = 0.0, unwrapped = 0.0;
        run (tuner, signal, rate, [&] (double t, const Reading& r)
        {
            if (t < 1.0 || r.state != Reading::State::steady)
                return;
            if (previous >= 0.0)
            {
                double d = r.strobeTurns - previous;
                d -= std::round (d);
                unwrapped += d;
                if (d * offset < 0.0)
                    ++backwards;
                ++steps;
                last = t;
            }
            else
            {
                first = t;
            }
            previous = r.strobeTurns;
        });
        const auto name = [offset] (const char* what) { return std::string ("Strobe, noisy E2 ") + (offset > 0.0 ? "+" : "-") + "0.5 cent: " + what; };
        checkRange (name ("steps against the needle").c_str(), backwards, 0.0, 0.0);
        checkRange (name ("turns a second").c_str(), steps > 0 ? unwrapped / (last - first) : 99.0,
                    offset * strobeTurnsPerSecondPerCent - 0.1, offset * strobeTurnsPerSecondPerCent + 0.1);
    }

    // Held for 3 seconds after the note, then gone
    {
        auto signal = sine (midiToHz (57.0, 440.0), 1.0, rate);
        signal.resize ((size_t) (5.0 * rate), 0.0f);
        auto tuner = makeTuner (rate);
        bool heldAt3 = false, goneAt4_5 = false;
        run (tuner, signal, rate, [&] (double t, const Reading& r)
        {
            if (std::abs (t - 3.0) < 0.003) heldAt3 = r.state == Reading::State::held && r.note == 57;
            if (std::abs (t - 4.5) < 0.003) goneAt4_5 = r.state == Reading::State::none;
        });
        check ("Held 2 s after the note", heldAt3);
        check ("Gone 3.5 s after the note", goneAt4_5);
    }

    // A guitar's strings: named by string, and pinned to one
    {
        Targets t;
        for (const int m : instruments()[0].strings)
            t.strings.push_back ({ m, 0.0 });

        auto tuner = makeTuner (rate);
        tuner.setTargets (t);
        run (tuner, sine (midiToHz (45.3, 440.0), 0.8, rate), rate);   // A2, 30 cents sharp
        const auto& r = tuner.getReading();
        check ("Guitar: A2 +30 reads as string 2 (A)", r.string == 1 && r.note == 45);
        checkRange ("Guitar: A2 +30 reads +30 cents", r.cents, 29.95, 30.05);

        t.pinnedString = 0;
        tuner.setTargets (t);
        run (tuner, sine (midiToHz (45.3, 440.0), 0.8, rate), rate);
        check ("Pinned to low E, A2 still reads against E", tuner.getReading().string == 0);
        checkRange ("Pinned to low E: A2 +30 reads +530 cents", tuner.getReading().cents, 529.9, 530.1);
    }

    // Learn: a steady reading's average, once it's held
    {
        auto tuner = makeTuner (rate);
        SteadyCapture capture;
        double learned = 0.0;
        run (tuner, sine (442.0, 1.5, rate), rate, [&] (double, const Reading& r)
        {
            if (learned <= 0.0)
                learned = capture.feed (r, 0.005);
        });
        checkRange ("Learn from 442 Hz (Hz)", learned, 441.99, 442.01);
    }
}

//==============================================================================
void testCost()
{
    const double rate = 48000.0;
    Pluck p;
    p.f0 = midiToHz (40, 440.0);
    p.decaySeconds = 8.0;
    const auto signal = p.render (10.0, rate);

    auto tuner = makeTuner (rate);
    const auto start = std::chrono::steady_clock::now();
    run (tuner, signal, rate);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    checkCost ("E2 with 8 partials at 48 kHz, x real time (sanitized build)", 10.0 / seconds, 10.0, 1e9);
}
}

//==============================================================================
void testIntonationCheck()
{
    const double e2 = midiToHz (40, 440.0), e3 = midiToHz (52, 440.0), a2 = midiToHz (45, 440.0);
    const auto sharp = [] (double hz, double cents) { return hz * std::pow (2.0, cents / 1200.0); };

    IntonationCheck c;
    c.take (e2);
    check ("Intonation: the open string, then waits for the fretted note", c.step == 1);
    c.take (sharp (e3, 6.0));
    check ("Intonation: the 12th fret an octave up is the fretted note", c.step == 2);
    checkRange ("Intonation: 12th fret 6 cents sharp (cents)", c.offsetCents(), 5.99, 6.01);

    c.take (sharp (e3, 1.0));
    checkRange ("Intonation: fretted again, after moving the saddle (cents)", c.offsetCents(), 0.99, 1.01);

    c.take (a2);
    check ("Intonation: another open string starts again with it", c.step == 1 && std::abs (c.openHz - a2) < 1e-9);

    c.take (sharp (a2, -3.0));
    check ("Intonation: the open string again replaces it", c.step == 1 && std::abs (c.openHz - sharp (a2, -3.0)) < 1e-9);
}

int main()
{
    testNames();
    testSines();
    testPlucks();
    testNoNote();
    testFadeOut();
    testLock();
    testVibratoAndJitter();
    testRates();
    testStrobeHoldAndTargets();
    testIntonationCheck();
    testCost();

    if (failures > 0)
    {
        std::printf ("\n%d failed\n", failures);
        return 1;
    }

    std::printf ("\nAll Tuner DSP tests passed\n");
    return 0;
}
