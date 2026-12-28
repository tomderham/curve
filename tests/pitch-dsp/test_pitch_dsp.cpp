// Checks the Pitch plug-in's engines: the pitch each one gives across small and large shifts; that no shift
// is the input delayed by exactly the reported latency; that the latency is what's reported; that a held
// chord isn't modulated (the warble a low-delay shifter is prone to); no clicks on treadle sweeps; the Classic
// engine's period tracking; the tuning estimate on detuned chords; stereo; robustness; the cost. Live is
// checked at all three of its latencies. Bass: Live at 20 ms, the bass tracker and Classic at 20 ms on low
// notes; Blend; the octave divider.
// Build and run: tests/pitch-dsp/run.sh

#include "../../Source/Plugins/PitchHighEngine.h"
#include "../../Source/Plugins/PitchOctave.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <random>
#include <vector>

using namespace PitchDsp;

namespace
{
int failures = 0;

using Delay = LowDelayShifter::Delay;
constexpr Delay delays[] = { Delay::short5, Delay::long10, Delay::long20 };

const char* nameOf (Delay d) { return d == Delay::short5 ? "Live 5 ms" : d == Delay::long10 ? "Live 10 ms" : "Live 20 ms"; }

/** Prepares a Live shifter at a ratio, already there (no glide). */
void prepareLive (LowDelayShifter& g, double rate, int channels, double ratio, Delay d = Delay::long10)
{
    g.prepare (rate, channels, d);
    g.setRatio (ratio);
    g.reset();
}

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

void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-68s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

std::mt19937 rng (1234);

//==============================================================================
using Signal = std::vector<float>;

Signal sine (double hz, double seconds, double rate, double amplitude = 0.5)
{
    Signal s ((size_t) (seconds * rate));
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) i / rate));
    return s;
}

/** A note with harmonics falling as 1/k. */
Signal harmonicTone (double hz, double seconds, double rate, double amplitude, int harmonics = 8)
{
    Signal s ((size_t) (seconds * rate));
    for (int k = 1; k <= harmonics; ++k)
    {
        if (k * hz > 0.45 * rate) break;
        const double phase = std::uniform_real_distribution<double> (0.0, 2.0 * pi) (rng);
        for (size_t i = 0; i < s.size(); ++i)
            s[i] += (float) (amplitude / k * std::sin (2.0 * pi * k * hz * (double) i / rate + phase));
    }
    return s;
}

void add (Signal& a, const Signal& b)
{
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) a[i] += b[i];
}

/** Runs a mono signal through a processor in blocks. */
template <typename Processor>
Signal run (Processor& p, const Signal& in, int block = 256)
{
    Signal out (in.size());
    for (size_t i = 0; i < in.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, in.size() - i);
        const float* ip[] = { in.data() + i };
        float* op[] = { out.data() + i };
        p.process (ip, op, 1, n);
    }
    return out;
}

/** The frequency of a near-sine from its upward zero crossings between two times. */
double frequencyOf (const Signal& s, double rate, double from, double to)
{
    const auto a = (size_t) (from * rate), b = std::min (s.size() - 1, (size_t) (to * rate));
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (size_t i = a; i < b; ++i)
        if (s[i] <= 0.0f && s[i + 1] > 0.0f)
        {
            const double t = (double) i + s[i] / (double) (s[i] - s[i + 1]);
            if (first < 0.0) first = t;
            last = t;
            ++crossings;
        }
    return crossings > 1 ? (crossings - 1) * rate / (last - first) : 0.0;
}

double centsBetween (double a, double b) { return 1200.0 * std::log2 (a / b); }

/** The ratio of RMS above a frequency (a 4th-order high-pass) to the whole, in dB, between two times. */
double highBandDb (const Signal& s, double rate, double hz, double from, double to)
{
    Biquad a, b;
    // A high-pass as the input minus a low-pass is not steep enough; build it from RBJ directly
    const double w = 2.0 * pi * hz / rate, cw = std::cos (w);
    for (auto* f : { &a, &b })
    {
        const double q = f == &a ? 0.5412 : 1.3066, alpha = std::sin (w) / (2.0 * q), a0 = 1.0 + alpha;
        f->b0 = 0.5 * (1.0 + cw) / a0; f->b1 = -(1.0 + cw) / a0; f->b2 = f->b0;
        f->a1 = -2.0 * cw / a0; f->a2 = (1.0 - alpha) / a0;
    }
    double high = 0.0, all = 0.0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        const double y = b.process (a.process (s[i]));
        if (i >= (size_t) (from * rate) && i < (size_t) (to * rate))
        {
            high += y * y;
            all += (double) s[i] * s[i];
        }
    }
    return 10.0 * std::log10 ((high + 1.0e-30) / (all + 1.0e-30));
}

/** Envelope modulation: the RMS in 10 ms windows, as standard deviation over mean, between two times. */
double envelopeModulation (const Signal& s, double rate, double from, double to)
{
    const int w = (int) (0.01 * rate);
    std::vector<double> rms;
    for (size_t i = (size_t) (from * rate); i + (size_t) w < (size_t) (to * rate); i += (size_t) w)
    {
        double e = 0.0;
        for (int k = 0; k < w; ++k) e += (double) s[i + (size_t) k] * s[i + (size_t) k];
        rms.push_back (std::sqrt (e / w));
    }
    double mean = 0.0, var = 0.0;
    for (double r : rms) mean += r;
    mean /= (double) rms.size();
    for (double r : rms) var += (r - mean) * (r - mean);
    return std::sqrt (var / (double) rms.size()) / mean;
}

/** When a burst's envelope first reaches half its peak. */
double onsetTime (const Signal& s, double rate)
{
    float peak = 0.0f;
    for (float x : s) peak = std::max (peak, std::abs (x));
    for (size_t i = 0; i < s.size(); ++i)
        if (std::abs (s[i]) >= 0.5f * peak)
            return (double) i / rate;
    return -1.0;
}

bool finite (const Signal& s)
{
    for (float x : s)
        if (! std::isfinite (x) || std::abs (x) > 100.0f) return false;
    return true;
}

//==============================================================================
void testLivePitch (double rate)
{
    std::printf ("\nLive (low-delay spectral) at %.0f Hz\n", rate);
    for (auto d : delays)
        for (double shift : { 0.05, 0.2, -0.2, 0.5, 1.0, -1.0, 7.0, -7.0, 12.0, -12.0, 24.0, -24.0 })
        {
            LowDelayShifter g;
            prepareLive (g, rate, 1, semitonesToRatio (shift), d);
            const double hz = shift > 12.0 ? 110.0 : 220.0;
            const auto out = run (g, sine (hz, 2.0, rate), 256);
            const double measured = frequencyOf (out, rate, 0.5, 1.9);
            char name[128];
            std::snprintf (name, sizeof name, "%s %+.2f semitones: pitch error in cents", nameOf (d), shift);
            checkRange (name, centsBetween (measured, hz) - 100.0 * shift, -0.1, 0.1);
        }
}

void testIdentity()
{
    std::printf ("\nNo shift is the input delayed by the latency, bit-exact\n");
    const double rate = 48000.0;
    Signal in ((size_t) rate);
    std::normal_distribution<float> noise (0.0f, 0.2f);
    for (auto& x : in) x = noise (rng);

    auto exactlyDelayed = [&] (const Signal& out, int latency, size_t from)
    {
        for (size_t i = std::max (from, (size_t) latency); i < out.size(); ++i)
            if (out[i] != in[i - (size_t) latency]) return false;
        return true;
    };

    for (auto d : delays)
    {
        char name[128];
        {
            LowDelayShifter g;
            prepareLive (g, rate, 1, 1.0, d);
            const auto out = run (g, in, 128);
            std::snprintf (name, sizeof name, "%s at no shift", nameOf (d));
            check (name, exactlyDelayed (out, g.latencySamples(), 0));
        }
        {
            LowDelayShifter g;
            prepareLive (g, rate, 1, semitonesToRatio (0.3), d);
            Signal out (in.size());
            for (size_t i = 0; i < in.size(); i += 128)
            {
                if (i == 12032) g.setRatio (1.0);
                const float* ip[] = { in.data() + i };
                float* op[] = { out.data() + i };
                g.process (ip, op, 1, 128);
            }
            std::snprintf (name, sizeof name, "%s back at no shift after +30 cents (from 0.5 s)", nameOf (d));
            check (name, exactlyDelayed (out, g.latencySamples(), 24000));
        }
    }
    {
        HighShifter h;
        h.prepare (rate, 1, 256);
        const auto out = run (h, in, 256);
        check ("High at no shift", exactlyDelayed (out, h.latencySamples(), 0));
    }
    {
        Bend b;
        b.prepare (rate, 1, 256);
        b.setSetting (1);
        b.setTreadle (0.0);
        b.reset();
        const auto out = run (b, in, 256);
        check ("Bend, 1 Oct Up, treadle at the heel", exactlyDelayed (out, b.latencySamples(), 0));
    }
}

void testHighBass()
{
    std::printf ("\nHigh: low bass notes (harmonics a few bins apart)\n");
    const double rate = 48000.0;
    for (double hz : { 41.2, 55.0 })
        for (double shift : { -0.3, 2.0, -12.0 })
        {
            const auto in = harmonicTone (hz, 4.0, rate, 0.4, 12);
            HighShifter h;
            h.prepare (rate, 1, 256);
            h.setSemitones (shift);
            h.reset();
            const auto out = run (h, in);
            // The fundamental through a steep low-pass, by its zero crossings
            const double target = hz * semitonesToRatio (shift);
            Biquad a, b, c;
            a.setLowPass (target * 1.4, 0.5412, rate);
            b.setLowPass (target * 1.4, 1.3066, rate);
            c.setLowPass (target * 1.4, 0.7071, rate);
            Signal f (out.size());
            for (size_t i = 0; i < out.size(); ++i) f[i] = (float) c.process (b.process (a.process (out[i])));
            char name[128];
            std::snprintf (name, sizeof name, "High %+.1f semitones on a %.1f Hz note: pitch error in cents", shift, hz);
            checkRange (name, centsBetween (frequencyOf (f, rate, 1.0, 3.8), target), -0.3, 0.3);
        }
}

void testLatency()
{
    std::printf ("\nLatency: a burst's onset arrives the reported latency later\n");
    const double rate = 48000.0;
    Signal burst ((size_t) rate, 0.0f);
    const auto tone = sine (440.0, 0.3, rate, 0.5);
    std::copy (tone.begin(), tone.end(), burst.begin() + (size_t) (0.25 * rate));
    const double inOnset = onsetTime (burst, rate);

    for (auto d : delays)
        for (double shift : { 0.2, 5.0, -5.0, 12.0 })
        {
            LowDelayShifter g;
            prepareLive (g, rate, 1, semitonesToRatio (shift), d);
            const auto out = run (g, burst);
            char name[128];
            // The window ends at the newest sample and only its end is heard, so an onset comes through at about
            // the reported latency; its frame's rise can bring it a little early
            std::snprintf (name, sizeof name, "%s %+.1f: onset delay minus reported, ms", nameOf (d), shift);
            checkRange (name, (onsetTime (out, rate) - inOnset - g.latencySamples() / rate) * 1000.0, -3.0, 3.0);
        }
    for (double shift : { 0.2, 5.0, -12.0 })
    {
        HighShifter h;
        h.prepare (rate, 1, 256);
        h.setSemitones (shift);
        h.reset();
        const auto out = run (h, burst);
        char name[128];
        std::snprintf (name, sizeof name, "High %+.1f: onset delay minus reported, ms", shift);
        checkRange (name, (onsetTime (out, rate) - inOnset - h.latencySamples() / rate) * 1000.0, -12.0, 12.0);
    }

    LowDelayShifter g5, g10;
    g5.prepare (rate, 1, Delay::short5);
    g10.prepare (rate, 1, Delay::long10);
    HighShifter h;
    h.prepare (rate, 1, 256);
    Bend b;
    b.prepare (rate, 1, 256);
    checkRange ("Live 5 ms latency, ms", g5.latencySamples() / rate * 1000.0, 5.0, 5.5);
    checkRange ("Live 10 ms latency, ms", g10.latencySamples() / rate * 1000.0, 10.5, 11.0);
    checkRange ("High latency, ms", h.latencySamples() / rate * 1000.0, 50.0, 250.0);
    b.setEngine (Bend::Engine::classic);
    checkRange ("Bend Classic latency, ms", b.latencySamples() / rate * 1000.0, 5.0, 12.0);
    b.setEngine (Bend::Engine::chords);
    checkRange ("Bend Chords latency (10 ms), ms", b.latencySamples() / rate * 1000.0, 10.5, 11.0);
    b.setDelay (Delay::short5);
    checkRange ("Bend Chords latency (5 ms), ms", b.latencySamples() / rate * 1000.0, 5.0, 5.5);
    b.setDelay (Delay::long20);
    checkRange ("Bend Chords latency (20 ms), ms", b.latencySamples() / rate * 1000.0, 21.0, 21.5);
    b.setEngine (Bend::Engine::classic);
    checkRange ("Bend Classic latency (20 ms), ms", b.latencySamples() / rate * 1000.0, 19.5, 20.5);
    b.setDelay (Delay::short5);
    checkRange ("Bend Classic latency (5 ms is 10 ms), ms", b.latencySamples() / rate * 1000.0, 9.5, 10.5);
}

void testHighPitch()
{
    std::printf ("\nHigh (spectral)\n");
    const double rate = 48000.0;
    for (double shift : { 0.05, 0.2, -0.3, 1.0, 7.0, -12.0, 12.0 })
    {
        HighShifter h;
        h.prepare (rate, 1, 512);
        h.setSemitones (shift);
        h.reset();
        const auto out = run (h, sine (220.0, 2.0, rate), 512);
        char name[128];
        std::snprintf (name, sizeof name, "High %+.2f semitones: pitch error in cents", shift);
        checkRange (name, centsBetween (frequencyOf (out, rate, 0.6, 1.9), 220.0) - 100.0 * shift, -0.1, 0.1);
    }
}

void testMicroTransparency()
{
    std::printf ("\nShifts of a held chord don't modulate the level\n");
    const double rate = 48000.0;
    Signal chord = harmonicTone (196.0, 3.0, rate, 0.15);
    add (chord, harmonicTone (246.94, 3.0, rate, 0.15));
    add (chord, harmonicTone (293.66, 3.0, rate, 0.15));
    add (chord, harmonicTone (392.0, 3.0, rate, 0.15));
    const double dry = envelopeModulation (chord, rate, 0.5, 2.9);

    // Not far down: the chord's notes beat with each other, and shifted down a fifth or more those beats slow
    // into the 10 ms envelope's range, so even a perfect shift (High too) reads as modulated
    for (double cents : { 10.0, 20.0, -20.0, 50.0, 200.0, -200.0, 700.0 })
    {
        char name[128];
        for (auto d : delays)
        {
            LowDelayShifter g;
            prepareLive (g, rate, 1, semitonesToRatio (cents / 100.0), d);
            const auto out = run (g, chord);
            std::snprintf (name, sizeof name, "%s %+.0f cents: envelope modulation minus the dry chord's", nameOf (d), cents);
            checkRange (name, envelopeModulation (out, rate, 0.5, 2.9) - dry, -0.08, 0.03);   // below zero: steadier than the dry
        }

        HighShifter h;
        h.prepare (rate, 1, 256);
        h.setSemitones (cents / 100.0);
        h.reset();
        const auto high = run (h, chord);
        std::snprintf (name, sizeof name, "High %+.0f cents: envelope modulation minus the dry chord's", cents);
        checkRange (name, envelopeModulation (high, rate, 0.5, 2.9) - dry, -0.05, 0.03);
    }
}

void testBendSweeps()
{
    std::printf ("\nBend: treadle sweeps follow the pitch and don't click\n");
    const double rate = 48000.0;
    for (auto engine : { Bend::Engine::classic, Bend::Engine::chords })
        for (double sweepSeconds : { 0.2, 2.0 })
        {
            Bend b;
            b.prepare (rate, 1, 256);
            b.setEngine (engine);
            b.setSetting (1);   // 1 Oct Up
            b.setTreadle (0.0);
            b.reset();
            const auto in = sine (220.0, 4.0, rate, 0.5);
            Signal out (in.size());
            for (size_t i = 0; i < in.size(); i += 256)
            {
                const double t = (double) i / rate;
                // Heel to toe and back, starting at 1 s
                double p = 0.0;
                if (t > 1.0 && t < 1.0 + sweepSeconds) p = (t - 1.0) / sweepSeconds;
                else if (t >= 1.0 + sweepSeconds && t < 2.0 + sweepSeconds) p = 1.0;
                else if (t >= 2.0 + sweepSeconds && t < 2.0 + 2.0 * sweepSeconds) p = 1.0 - (t - 2.0 - sweepSeconds) / sweepSeconds;
                b.setTreadle (p);
                const float* ip[] = { in.data() + i };
                float* op[] = { out.data() + i };
                b.process (ip, op, 1, (int) std::min ((size_t) 256, in.size() - i));
            }
            const char* e = engine == Bend::Engine::classic ? "Classic" : "Chords";
            char name[128];
            const double toeFrom = 1.2 + sweepSeconds, toeTo = 1.9 + sweepSeconds;
            std::snprintf (name, sizeof name, "%s, %.1f s sweep: at the toe, pitch error in cents", e, sweepSeconds);
            checkRange (name, centsBetween (frequencyOf (out, rate, toeFrom, toeTo), 440.0), -0.5, 0.5);
            std::snprintf (name, sizeof name, "%s, %.1f s sweep: energy above 6 kHz, dB", e, sweepSeconds);
            checkRange (name, highBandDb (out, rate, 6000.0, 0.5, 3.9), -200.0, -45.0);
        }
}

void testHarmonyAndDetune()
{
    std::printf ("\nBend: harmony and detune keep the dry note\n");
    const double rate = 48000.0;
    Bend b;
    b.prepare (rate, 1, 256);
    b.setEngine (Bend::Engine::chords);
    b.setSetting (Bend::detuneDeep);
    b.reset();
    const auto in = sine (440.0, 2.0, rate, 0.5);
    const auto out = run (b, in);
    // Dry plus a copy 25 cents flat beats at 440 * (1 - 2^(-0.25/12)) = 6.3 Hz: a deep envelope modulation
    checkRange ("Detune Deep: beating (envelope modulation)", envelopeModulation (out, rate, 0.5, 1.9), 0.3, 1.0);

    Bend h;
    h.prepare (rate, 1, 256);
    h.setEngine (Bend::Engine::classic);
    h.setSetting (8);   // 4th to 5th up
    h.setTreadle (1.0);
    h.reset();
    const auto harmony = run (h, sine (220.0, 2.0, rate, 0.5));
    check ("Harmony output is finite and not silent", finite (harmony) && envelopeModulation (harmony, rate, 0.5, 1.9) < 1.0);
}

void testPeriodTracker()
{
    std::printf ("\nClassic's period tracking\n");
    const double rate = 48000.0;
    for (double hz : { 82.41, 110.0, 196.0, 329.6, 659.3, 1318.5 })
    {
        PeriodTracker t;
        t.prepare (rate);
        const auto tone = harmonicTone (hz, 0.5, rate, 0.4, 6);
        t.push (tone.data(), (int) tone.size());
        char name[128];
        std::snprintf (name, sizeof name, "%.1f Hz: period error in cents", hz);
        const double p = t.getPeriod();
        checkRange (name, p > 0.0 ? centsBetween (rate / p, hz) : 9999.0, -10.0, 10.0);
    }
    PeriodTracker t;
    t.prepare (rate);
    Signal noise ((size_t) (0.5 * rate));
    std::normal_distribution<float> d (0.0f, 0.2f);
    for (auto& x : noise) x = d (rng);
    t.push (noise.data(), (int) noise.size());
    check ("Noise has no period", t.getPeriod() == 0.0);
}

/** Noise has a dip in the bass tracker's difference function at nearly every third lag, hundreds of
    them: there's room for all, so the audio thread never allocates for more. */
void testPeriodTrackerRoom()
{
    std::mt19937 random (1);
    std::normal_distribution<double> noise (0.0, 0.3);

    for (const double rate : { 22050.0, 24000.0 })   // the rates it runs at
    {
        const int maxLag = (int) std::ceil (rate / PitchDsp::PeriodTracker::bassHz);
        TunerDsp::Yin yin;
        yin.prepare (maxLag, (int) (rate / PitchDsp::PeriodTracker::maxHz), maxLag);
        const auto room = yin.dips.capacity();
        std::vector<double> frame ((size_t) yin.span());
        size_t most = 0;

        for (int i = 0; i < 100; ++i)
        {
            for (auto& x : frame)
                x = noise (random);
            yin.analyse (frame.data());
            most = std::max (most, yin.dips.size());
        }

        check ("the bass tracker has room for all of noise's dips", most > 256 && yin.dips.capacity() == room);
    }
}

void testClassicPitch()
{
    std::printf ("\nClassic: single notes\n");
    const double rate = 48000.0;
    for (double shift : { 12.0, -12.0, 7.0, 24.0, -24.0 })
    {
        Bend b;
        b.prepare (rate, 1, 256);
        b.setEngine (Bend::Engine::classic);
        b.setSetting (shift == 12.0 ? 1 : shift == -12.0 ? 2 : shift == 24.0 ? 0 : shift == -24.0 ? 3 : 9);
        b.setTreadle (1.0);
        b.reset();
        const double hz = shift == 24.0 ? 110.0 : 196.0;
        // A harmonic tone low-passed by its shape; the measure reads its fundamental through a low-pass
        const auto out = run (b, harmonicTone (hz, 2.0, rate, 0.5, 3));
        Biquad lp;
        const double target = hz * semitonesToRatio (shift == 7.0 ? 7.0 : shift);
        lp.setLowPass (target * 1.3, 0.7071, rate);
        Signal f (out.size());
        Biquad lp2 = lp;
        for (size_t i = 0; i < out.size(); ++i) f[i] = (float) lp2.process (lp.process (out[i]));
        char name[128];
        std::snprintf (name, sizeof name, "Classic %+.0f semitones (from %.0f Hz): pitch error in cents", shift, hz);
        if (shift == 7.0)
        {
            // 5th to 6th up at the toe is +9 with the dry note: measure only that it's finite
            check ("Classic, a harmony setting, is finite", finite (out));
            continue;
        }
        checkRange (name, centsBetween (frequencyOf (f, rate, 0.5, 1.9), target), -0.5, 0.5);
    }
}

/** The fundamental of a shifted low note, through a steep low-pass, by its zero crossings. */
double lowPitchOf (const Signal& out, double target, double rate, double from, double to)
{
    Biquad a, b, c;
    a.setLowPass (target * 1.4, 0.5412, rate);
    b.setLowPass (target * 1.4, 1.3066, rate);
    c.setLowPass (target * 1.4, 0.7071, rate);
    Signal f (out.size());
    for (size_t i = 0; i < out.size(); ++i) f[i] = (float) c.process (b.process (a.process (out[i])));
    return frequencyOf (f, rate, from, to);
}

/** How much of a shifted note is off its harmonics, in dB against the whole: an FFT-free measure, the residual
    after the best fit of the target's first harmonics (least squares, sine and cosine per harmonic). */
double offHarmonicDb (const Signal& s, double hz, double rate, double from, double to, int harmonics)
{
    const auto a = (size_t) (from * rate), b = std::min (s.size(), (size_t) (to * rate));
    Signal residual (s.begin() + (long) a, s.begin() + (long) b);
    double total = 0.0;
    for (auto x : residual) total += (double) x * x;
    for (int k = 1; k <= harmonics; ++k)
    {
        if (k * hz > 0.45 * rate) break;
        // Over a whole number of the harmonic's periods, sine and cosine are orthogonal
        const double w = 2.0 * pi * k * hz / rate;
        const auto n = (size_t) (std::floor ((double) residual.size() * k * hz / rate) * rate / (k * hz));
        double cs = 0.0, sn = 0.0;
        for (size_t i = 0; i < n; ++i) { cs += residual[i] * std::cos (w * (double) i); sn += residual[i] * std::sin (w * (double) i); }
        cs *= 2.0 / (double) n;
        sn *= 2.0 / (double) n;
        for (size_t i = 0; i < residual.size(); ++i)
            residual[i] -= (float) (cs * std::cos (w * (double) i) + sn * std::sin (w * (double) i));
    }
    double left = 0.0;
    for (auto x : residual) left += (double) x * x;
    return 10.0 * std::log10 (std::max (1.0e-30, left / std::max (1.0e-30, total)));
}

void testBass()
{
    std::printf ("\nBass: Live at each latency, the bass tracker, Classic at 20 ms\n");
    const double rate = 48000.0;
    // Live at 20 ms: pitch right to a cent at 10 and 20 ms, and at 20 ms far less off the harmonics (10 ms
    // measures about -3 to -13 dB here). A low B an octave either way is still rough: Classic is for that
    for (double hz : { 30.87, 41.2, 55.0 })
        for (double shift : { -12.0, 12.0, 2.0 })
        {
            double off[2] {};
            for (auto d : { Delay::long10, Delay::long20 })
            {
                LowDelayShifter g;
                prepareLive (g, rate, 1, semitonesToRatio (shift), d);
                const auto out = run (g, harmonicTone (hz, 3.0, rate, 0.4, 12));
                const double target = hz * semitonesToRatio (shift);
                char name[128];
                std::snprintf (name, sizeof name, "%s %+.0f st on %.2f Hz: pitch error, cents", nameOf (d), shift, hz);
                checkRange (name, centsBetween (lowPitchOf (out, target, rate, 1.0, 2.9), target), d == Delay::long20 ? -1.0 : -10.0, d == Delay::long20 ? 1.0 : 10.0);
                off[d == Delay::long20 ? 1 : 0] = offHarmonicDb (out, target, rate, 1.0, 2.9, 24);
            }
            char name[128];
            std::snprintf (name, sizeof name, "Live 20 ms %+.0f st on %.2f Hz: off the harmonics, dB", shift, hz);
            checkRange (name, off[1], -200.0, hz < 35.0 ? -6.0 : -10.0);
            std::snprintf (name, sizeof name, "... cleaner than 10 ms by, dB");
            checkRange (name, off[0] - off[1], 3.0, 100.0);
        }

    for (double hz : { 30.87, 41.2, 55.0, 98.0, 659.3 })
    {
        PeriodTracker t;
        t.prepare (rate, PeriodTracker::bassHz);
        const auto tone = harmonicTone (hz, 0.5, rate, 0.4, 6);
        t.push (tone.data(), (int) tone.size());
        char name[128];
        std::snprintf (name, sizeof name, "Bass tracker, %.2f Hz: period error in cents", hz);
        const double p = t.getPeriod();
        checkRange (name, p > 0.0 ? centsBetween (rate / p, hz) : 9999.0, -10.0, 10.0);
    }

    for (double hz : { 30.87, 41.2, 55.0 })
        for (double shift : { 12.0, -12.0 })
        {
            Bend b;
            b.prepare (rate, 1, 256);
            b.setEngine (Bend::Engine::classic);
            b.setDelay (Delay::long20);
            b.setSetting (shift > 0.0 ? 1 : 2);
            b.setTreadle (1.0);
            b.reset();
            const auto out = run (b, harmonicTone (hz, 3.0, rate, 0.5, 6));
            const double target = hz * semitonesToRatio (shift);
            char name[128];
            std::snprintf (name, sizeof name, "Classic 20 ms %+.0f st on %.2f Hz: pitch error, cents", shift, hz);
            checkRange (name, centsBetween (lowPitchOf (out, target, rate, 1.0, 2.9), target), -1.0, 1.0);
            std::snprintf (name, sizeof name, "Classic 20 ms %+.0f st on %.2f Hz: off the harmonics, dB", shift, hz);
            checkRange (name, offHarmonicDb (out, target, rate, 1.0, 2.9, 24), -200.0, -10.0);
        }
}

void testBlend()
{
    std::printf ("\nBlend: a bend setting with the dry under it\n");
    const double rate = 48000.0;
    Signal in ((size_t) rate);
    std::normal_distribution<float> d (0.0f, 0.2f);
    for (auto& x : in) x = d (rng);

    // At the heel the bend is no shift: the wet is the dry, so the blend's two gains add
    for (double blend : { 0.0, 0.5, 1.0 })
    {
        Bend b;
        b.prepare (rate, 1, 256);
        b.setSetting (1);
        b.setTreadle (0.0);
        b.setBlend (blend);
        b.reset();
        const auto out = run (b, in, 256);
        const int latency = b.latencySamples();
        const double gain = std::cos (0.5 * pi * blend) + std::sin (0.5 * pi * blend);
        double worst = 0.0;
        for (size_t i = (size_t) latency; i < out.size(); ++i)
            worst = std::max (worst, std::abs (out[i] - gain * in[i - (size_t) latency]));
        char name[96];
        std::snprintf (name, sizeof name, "Blend %.0f%% at the heel: the delayed input times %.3f, worst error", blend * 100.0, gain);
        checkRange (name, worst, 0.0, 1.0e-6);
    }

    // Harmony settings keep half and half, whatever Blend says
    Bend a, b;
    for (auto* x : { &a, &b })
    {
        x->prepare (rate, 1, 256);
        x->setSetting (6);
        x->setTreadle (0.5);
        x->reset();
    }
    b.setBlend (0.2);
    const auto outA = run (a, in, 256), outB = run (b, in, 256);
    check ("A harmony setting ignores Blend", outA == outB);
}

void testOctave()
{
    std::printf ("\nOctave: the analog divider\n");
    const double rate = 48000.0;
    using Range = OctaveDivider::Range;

    // One and two octaves down, on guitar and bass notes, each voice alone
    struct Case { double hz; Range range; };
    for (auto c : { Case { 82.41, Range::guitar }, Case { 196.0, Range::guitar }, Case { 41.2, Range::bass }, Case { 30.87, Range::bass },
                    Case { 98.0, Range::bass } })
        for (int voice = 1; voice <= 2; ++voice)
        {
            OctaveDivider o;
            o.prepare (rate, 1);
            o.setRange (c.range);
            o.setLevels (0.0, voice == 1 ? 1.0 : 0.0, voice == 2 ? 1.0 : 0.0);
            o.reset();
            const auto in = harmonicTone (c.hz, 3.0, rate, 0.4, 10);
            const auto out = run (o, in);
            const double target = c.hz / (voice == 1 ? 2.0 : 4.0);
            char name[128];
            std::snprintf (name, sizeof name, "%s range, %.2f Hz, Oct %d: pitch error, cents", c.range == Range::bass ? "Bass" : "Guitar", c.hz, voice);
            checkRange (name, centsBetween (lowPitchOf (out, target, rate, 1.0, 2.9), target), -1.0, 1.0);

            // About the input's level
            double inPower = 0.0, outPower = 0.0;
            for (size_t i = (size_t) rate; i < in.size(); ++i) { inPower += (double) in[i] * in[i]; outPower += (double) out[i] * out[i]; }
            std::snprintf (name, sizeof name, "... its level against the input's, dB");
            checkRange (name, 10.0 * std::log10 (outPower / inPower), -9.0, 3.0);
        }

    // Low bass notes whatever their harmonics' phases (a fixed filter alone counted twice on some)
    for (double hz : { 30.87, 41.2 })
    {
        int right = 0;
        for (int trial = 0; trial < 8; ++trial)
        {
            OctaveDivider o;
            o.prepare (rate, 1);
            o.setRange (Range::bass);
            o.setLevels (0.0, 1.0, 0.0);
            o.reset();
            const auto out = run (o, harmonicTone (hz, 2.0, rate, 0.4, 10));
            right += std::abs (centsBetween (lowPitchOf (out, hz / 2.0, rate, 1.0, 1.9), hz / 2.0)) < 1.0 ? 1 : 0;
        }
        char name[128];
        std::snprintf (name, sizeof name, "%.2f Hz, 8 random phases of its harmonics: Oct 1 right in", hz);
        checkRange (name, right, 8.0, 8.0);
    }

    // From a high note straight to a low one: the tracking filter comes down with it
    {
        OctaveDivider o;
        o.prepare (rate, 1);
        o.setRange (Range::bass);
        o.setLevels (0.0, 1.0, 0.0);
        o.reset();
        auto in = harmonicTone (196.0, 1.0, rate, 0.4, 10);
        const auto low = harmonicTone (41.2, 2.0, rate, 0.4, 10);
        in.insert (in.end(), low.begin(), low.end());
        const auto out = run (o, in);
        checkRange ("196 Hz, then 41.20 Hz: Oct 1 of the low note, pitch error, cents",
                    centsBetween (lowPitchOf (out, 20.6, rate, 1.5, 2.9), 20.6), -1.0, 1.0);
    }

    // Direct alone: the input, bit-exact, with no latency
    {
        OctaveDivider o;
        o.prepare (rate, 2);
        o.setLevels (1.0, 0.0, 0.0);
        o.reset();
        const auto in = harmonicTone (110.0, 1.0, rate, 0.4);
        check ("Direct alone is the input, bit-exact", run (o, in) == in);
    }

    // Silence stays silent (no comparator chatter), and a note that stops lets the voices die away
    {
        OctaveDivider o;
        o.prepare (rate, 1);
        o.setLevels (0.0, 1.0, 1.0);
        o.reset();
        Signal in = harmonicTone (82.41, 1.0, rate, 0.4);
        in.resize ((size_t) (2.0 * rate), 0.0f);
        std::normal_distribution<float> d (0.0f, 1.0e-5f);   // a quiet noise floor, -100 dBFS
        for (auto& x : in) x += d (rng);
        const auto out = run (o, in);
        double peak = 0.0;
        for (size_t i = (size_t) (1.5 * rate); i < out.size(); ++i) peak = std::max (peak, (double) std::abs (out[i]));
        checkRange ("Half a second after the note: the voices' peak, dBFS", 20.0 * std::log10 (std::max (peak, 1.0e-12)), -240.0, -80.0);
    }

    // No clicks when the levels move at once
    {
        OctaveDivider o;
        o.prepare (rate, 1);
        o.setLevels (1.0, 0.0, 0.0);
        o.reset();
        const auto in = sine (110.0, 1.0, rate, 0.4);
        Signal out (in.size());
        for (size_t i = 0; i < in.size(); i += 256)
        {
            if (i == 24000) o.setLevels (0.0, 1.0, 1.0);
            const float* ip[] = { in.data() + i };
            float* op[] = { out.data() + i };
            o.process (ip, op, 1, (int) std::min ((size_t) 256, in.size() - i));
        }
        double step = 0.0;
        for (size_t i = 24000; i < 26000; ++i) step = std::max (step, (double) std::abs (out[i] - out[i - 1]));
        checkRange ("Levels switched at once: largest step between samples", step, 0.0, 0.05);
        check ("Finite", finite (out));
    }
}

void testTuningEstimator()
{
    std::printf ("\nMatch: a recording's tuning\n");
    const double rate = 48000.0;
    const double chordHz[][4] = { { 110.0, 164.81, 220.0, 277.18 }, { 146.83, 220.0, 293.66, 369.99 },
                                  { 98.0, 146.83, 196.0, 246.94 }, { 130.81, 196.0, 261.63, 329.63 } };
    for (double offset : { -40.0, -15.0, 0.0, 7.0, 33.0 })
    {
        Signal music;
        for (int c = 0; c < 8; ++c)
        {
            Signal part = Signal ((size_t) (1.5 * rate), 0.0f);
            for (double hz : chordHz[c % 4])
                add (part, harmonicTone (hz * std::exp2 (offset / 1200.0), 1.5, rate, 0.12, 10));
            music.insert (music.end(), part.begin(), part.end());
        }
        std::normal_distribution<float> d (0.0f, 0.003f);
        for (auto& x : music) x += d (rng);

        TuningEstimator e;
        e.prepare (rate);
        e.push (music.data(), (int) music.size());
        const auto r = e.result();
        char name[128];
        std::snprintf (name, sizeof name, "Chords %+.0f cents: estimate error", offset);
        checkRange (name, r.cents - offset, -1.0, 1.0);
        std::snprintf (name, sizeof name, "Chords %+.0f cents: confidence", offset);
        checkRange (name, r.confidence, 0.5, 1.0);
    }

    TuningEstimator e;
    e.prepare (rate);
    Signal noise ((size_t) (8.0 * rate));
    std::normal_distribution<float> d (0.0f, 0.2f);
    for (auto& x : noise) x = d (rng);
    e.push (noise.data(), (int) noise.size());
    checkRange ("Noise: confidence (low)", e.result().confidence, 0.0, 0.4);
}

void testShiftOnChords()
{
    // On a chord, a time-domain shifter's splices can undo a small shift (a jump back the size of the drift
    // correlates well): sines don't show it, so the shift is measured here by the tuning estimate
    std::printf ("\nShift on chords, measured by the tuning estimate\n");
    const double rate = 48000.0;
    const double chordHz[][4] = { { 110.0, 164.81, 220.0, 277.18 }, { 146.83, 220.0, 293.66, 369.99 },
                                  { 98.0, 146.83, 196.0, 246.94 }, { 130.81, 196.0, 261.63, 329.63 } };
    Signal music;
    for (int c = 0; c < 8; ++c)
    {
        Signal part ((size_t) (1.5 * rate), 0.0f);
        for (double hz : chordHz[c % 4])
            add (part, harmonicTone (hz, 1.5, rate, 0.12, 10));
        music.insert (music.end(), part.begin(), part.end());
    }
    auto estimate = [&] (const Signal& s) { TuningEstimator e; e.prepare (rate); e.push (s.data(), (int) s.size()); return e.result().cents; };
    const double dry = estimate (music);

    for (double cents : { 5.0, 15.0, -30.0, 200.0, -200.0, -700.0, 700.0, -1200.0, 1200.0 })
    {
        HighShifter h;
        h.prepare (rate, 1, 256);
        h.setSemitones (cents / 100.0);
        h.reset();
        double expected = dry + cents;
        expected -= 100.0 * std::round (expected / 100.0);
        char name[128];
        for (auto d : delays)
        {
            LowDelayShifter g;
            prepareLive (g, rate, 1, semitonesToRatio (cents / 100.0), d);
            std::snprintf (name, sizeof name, "%s %+.0f cents on chords: error in cents", nameOf (d), cents);
            checkRange (name, estimate (run (g, music)) - expected, -1.0, 1.0);
        }
        std::snprintf (name, sizeof name, "High %+.0f cents on chords: error in cents", cents);
        checkRange (name, estimate (run (h, music)) - expected, -1.0, 1.0);
    }
}

void testStereo()
{
    std::printf ("\nStereo: both sides shifted alike\n");
    const double rate = 48000.0;
    const auto left = harmonicTone (220.0, 2.0, rate, 0.4);
    Signal right (left.size());
    for (size_t i = 0; i < left.size(); ++i) right[i] = 0.5f * left[i];

    LowDelayShifter g;
    prepareLive (g, rate, 2, semitonesToRatio (3.0));
    Signal outL (left.size()), outR (left.size());
    for (size_t i = 0; i < left.size(); i += 256)
    {
        const float* ip[] = { left.data() + i, right.data() + i };
        float* op[] = { outL.data() + i, outR.data() + i };
        g.process (ip, op, 2, 256);
    }
    double worst = 0.0;
    for (size_t i = (size_t) (0.5 * rate); i < outL.size(); ++i)
        worst = std::max (worst, (double) std::abs (outR[i] - 0.5f * outL[i]));
    checkRange ("Live: right minus half the left (a panned source keeps its place)", worst, 0.0, 1.0e-5);

    HighShifter h;
    h.prepare (rate, 2, 256);
    h.setSemitones (3.0);
    h.reset();
    for (size_t i = 0; i < left.size(); i += 256)
    {
        const float* ip[] = { left.data() + i, right.data() + i };
        float* op[] = { outL.data() + i, outR.data() + i };
        h.process (ip, op, 2, 256);
    }
    worst = 0.0;
    for (size_t i = (size_t) (0.5 * rate); i < outL.size(); ++i)
        worst = std::max (worst, (double) std::abs (outR[i] - 0.5f * outL[i]));
    checkRange ("High: right minus half the left", worst, 0.0, 0.01);
}

void testMoreChannels()
{
    std::printf ("\nMore than two channels: each pair shifted as the first\n");
    const double rate = 48000.0;
    const auto left = harmonicTone (220.0, 2.0, rate, 0.4);
    Signal right (left.size());
    for (size_t i = 0; i < left.size(); ++i) right[i] = 0.5f * left[i];

    for (int channels : { 3, 4 })
    {
        LowDelayShifter g;
        prepareLive (g, rate, channels, semitonesToRatio (3.0));
        std::vector<Signal> out ((size_t) channels, Signal (left.size()));
        for (size_t i = 0; i < left.size(); i += 256)
        {
            const float* ip[] = { left.data() + i, right.data() + i, left.data() + i, right.data() + i };
            float* op[] = { out[0].data() + i, out[1].data() + i, out[2].data() + i, out[3 % (size_t) channels].data() + i };
            g.process (ip, op, channels, 256);
        }
        double worst = 0.0, level = 0.0;
        for (size_t i = (size_t) (0.5 * rate); i < left.size(); ++i)
        {
            worst = std::max (worst, (double) std::abs (out[2][i] - out[0][i]));
            if (channels == 4)
                worst = std::max (worst, (double) std::abs (out[3][i] - out[1][i]));
            level = std::max (level, (double) std::abs (out[2][i]));
        }
        char label[96];
        std::snprintf (label, sizeof label, "Live, %d channels: the third as the first (max diff)", channels);
        checkRange (label, worst, 0.0, channels == 4 ? 1.0e-6 : 0.05);
        std::snprintf (label, sizeof label, "Live, %d channels: the third's level", channels);
        checkRange (label, level, 0.1, 1.0);
    }
}

void testInPlace()
{
    std::printf ("\nIn place gives the same as out of place\n");
    const double rate = 48000.0;
    const auto in = harmonicTone (180.0, 1.0, rate, 0.4);

    // The engines aren't copyable (they own FFT setups), so each is made twice by a function that prepares it
    auto compare = [&] (auto make, const char* name)
    {
        auto a = make();
        auto b = make();
        const auto separate = run (*a, in);
        Signal inPlace = in;
        for (size_t i = 0; i < inPlace.size(); i += 256)
        {
            float* p[] = { inPlace.data() + i };
            b->process (p, p, 1, (int) std::min ((size_t) 256, inPlace.size() - i));
        }
        check (name, separate == inPlace);
    };

    compare ([&] { auto g = std::make_unique<LowDelayShifter>(); prepareLive (*g, rate, 1, 1.3); return g; }, "Live");
    compare ([&] { auto h = std::make_unique<HighShifter>(); h->prepare (rate, 1, 256); h->setSemitones (4.0); h->reset(); return h; }, "High");
    compare ([&] { auto b = std::make_unique<Bend>(); b->prepare (rate, 1, 256); b->setSetting (8); b->setTreadle (0.5); b->reset(); return b; }, "Bend Classic");
    compare ([&] { auto b = std::make_unique<Bend>(); b->prepare (rate, 1, 256); b->setEngine (Bend::Engine::chords); b->setSetting (8); b->setTreadle (0.5); b->reset(); return b; }, "Bend Chords");
}

void testRobustness()
{
    std::printf ("\nRobustness\n");
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const auto n = (size_t) rate;
        std::vector<Signal> inputs;
        inputs.push_back (Signal (n, 0.0f));
        inputs.push_back (Signal (n, 0.5f));
        Signal impulses (n, 0.0f);
        for (size_t i = 0; i < n; i += 4801) impulses[i] = 1.0f;
        inputs.push_back (impulses);
        Signal loud (n);
        std::normal_distribution<float> d (0.0f, 16.0f);
        for (auto& x : loud) x = d (rng);
        inputs.push_back (loud);

        bool ok = true;
        for (const auto& in : inputs)
        {
            for (double shift : { -36.0, -0.3, 13.0, 24.0 })
            {
                LowDelayShifter g;
                g.prepare (rate, 1, shift > 0.0 ? Delay::short5 : Delay::long10);
                g.setRatio (semitonesToRatio (shift));
                auto out = run (g, in, 97);
                for (auto& x : out) x /= 20.0f;
                ok = ok && finite (out);
            }
            Bend b;
            b.prepare (rate, 1, 1024);
            b.setSetting (4);
            b.setTreadle (1.0);
            auto out = run (b, in, 1024);
            for (auto& x : out) x /= 20.0f;
            ok = ok && finite (out);

            HighShifter h;
            h.prepare (rate, 1, 333);
            h.setSemitones (-7.0);
            out = run (h, in, 333);
            for (auto& x : out) x /= 20.0f;
            ok = ok && finite (out);
        }
        char name[96];
        std::snprintf (name, sizeof name, "Silence, DC, impulses, +24 dBFS noise at %.0f Hz: finite", rate);
        check (name, ok);
    }
}

void testCost()
{
    std::printf ("\nCost (stereo, real-time factor)\n");
    const double rate = 48000.0;
    const auto in = harmonicTone (196.0, 10.0, rate, 0.4);
    Signal l = in, r = in;

    auto time = [&] (const std::function<void (float**, int)>& process)
    {
        const auto start = std::chrono::steady_clock::now();
        for (size_t i = 0; i < l.size(); i += 256)
        {
            float* p[] = { l.data() + i, r.data() + i };
            process (p, 256);
        }
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        return (double) l.size() / rate / seconds;
    };

    for (auto d : delays)
    {
        LowDelayShifter g;
        g.prepare (rate, 2, d);
        g.setRatio (semitonesToRatio (-5.0));
        char name[64];
        std::snprintf (name, sizeof name, "%s -5 semitones", nameOf (d));
        checkCost (name, time ([&] (float** p, int n) { g.process (p, p, 2, n); }), 5.0, 1.0e9);
    }

    HighShifter h;
    h.prepare (rate, 2, 256);
    h.setSemitones (-5.0);
    checkCost ("High -5 semitones", time ([&] (float** p, int n) { h.process (p, p, 2, n); }), 5.0, 1.0e9);

    Bend b;
    b.prepare (rate, 2, 256);
    b.setSetting (1);
    b.setTreadle (1.0);
    checkCost ("Bend Classic 1 Oct Up", time ([&] (float** p, int n) { b.process (p, p, 2, n); }), 20.0, 1.0e9);
}
} // namespace

int main()
{
    testIdentity();
    testLivePitch (48000.0);
    testLivePitch (44100.0);
    testHighPitch();
    testHighBass();
    testLatency();
    testMicroTransparency();
    testPeriodTracker();
    testPeriodTrackerRoom();
    testClassicPitch();
    testBass();
    testBlend();
    testOctave();
    testBendSweeps();
    testHarmonyAndDetune();
    testTuningEstimator();
    testShiftOnChords();
    testStereo();
    testMoreChannels();
    testInPlace();
    testRobustness();
    testCost();

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "All passed" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
