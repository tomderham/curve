// Checks the Headphone Speaker Emulation's impulse responses. Classic's whole response against a reference
// at 48 kHz (third-octaves, at each ear, for each speaker and a centered sound); the direct sound and the
// reflections where they should be; the ambience generator's statistics (level, decay and the
// correlations between the paths); the controls (Ambience, Size, Damping); the same every time; every rate from 22.05 to 384 kHz; that the engine
// plays the right path to the right ear; and how long the responses take to make.
// Build and run: tests/speaker-emulation-dsp/run.sh

#include "../../Source/Plugins/SpeakerEmulationDsp.h"
#include "speaker_reference.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace SpeakerEmulationDsp;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-80s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-80s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

void checkTrue (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

/** Power spectrum (numpy's scale: |sum x e^-jwn|^2) of x, zero-padded to 2^log2n, bins 0 .. n/2 - 1. */
std::vector<double> powerSpectrum (const std::vector<float>& x, int log2n)
{
    const int n = 1 << log2n;
    ConvolutionDsp::Fft fft (log2n);
    std::vector<float> t ((size_t) n, 0.0f), re ((size_t) n / 2), im ((size_t) n / 2);
    std::copy (x.begin(), x.begin() + std::min ((int) x.size(), n), t.begin());
    fft.forward (t.data(), re.data(), im.data());
    std::vector<double> p ((size_t) n / 2);
    p[0] = 0.25 * (double) re[0] * re[0];
    for (int k = 1; k < n / 2; ++k)
        p[(size_t) k] = 0.25 * ((double) re[(size_t) k] * re[(size_t) k] + (double) im[(size_t) k] * im[(size_t) k]);
    return p;
}

std::vector<float> sum (const std::vector<float>& a, const std::vector<float>& b)
{
    std::vector<float> s (a.size());
    for (size_t i = 0; i < a.size(); ++i)
        s[i] = a[i] + b[i];
    return s;
}

/** x through a brick-wall band, lo to hi Hz, at the ambience's rate (FFT of 2^log2n). */
std::vector<double> bandFiltered (const std::vector<float>& x, double lo, double hi, int log2n)
{
    const int n = 1 << log2n, bins = n / 2;
    ConvolutionDsp::Fft fft (log2n);
    std::vector<float> t ((size_t) n, 0.0f), re ((size_t) bins), im ((size_t) bins);
    std::copy (x.begin(), x.end(), t.begin());
    fft.forward (t.data(), re.data(), im.data());
    re[0] = 0.0f;
    im[0] = 0.0f;
    for (int k = 1; k < bins; ++k)
    {
        const double f = (double) k * ambienceRate / n;
        if (f < lo || f >= hi)
            re[(size_t) k] = im[(size_t) k] = 0.0f;
    }
    fft.inverse (re.data(), im.data(), t.data());
    std::vector<double> y (x.size());
    for (size_t i = 0; i < y.size(); ++i)
        y[i] = t[i] / (2.0 * n);
    return y;
}

//==============================================================================
// Classic's whole response against the reference, third-octaves at 48 kHz. Its ambience is noise made
// to the reference's statistics, not a copy, so the levels differ a little band by band: most at the
// opposite ear, where the ambience is louder than the direct sound in the treble.
void testClassicMatchesReference()
{
    const double rate = 48000.0;
    const auto m = makeClassic (rate);
    const std::vector<float> views[6] = { m[0][0], m[0][1], m[1][0], m[1][1], sum (m[0][0], m[1][0]), sum (m[1][1], m[0][1]) };

    double nearWorst = 0.0, farWorst = 0.0, nearSq = 0.0, farSq = 0.0;
    int nearCount = 0, farCount = 0;
    for (int v = 0; v < 6; ++v)
    {
        const auto p = powerSpectrum (views[v], 17);
        for (const auto& band : SpeakerReference::bands)
        {
            double total = 0.0;
            int count = 0;
            for (size_t k = 0; k < p.size(); ++k)
            {
                const double f = (double) k * rate / SpeakerReference::fftSize;
                if (f >= band.hz * std::pow (2.0, -1.0 / 6.0) && f < band.hz * std::pow (2.0, 1.0 / 6.0))
                {
                    total += p[k];
                    ++count;
                }
            }
            const double diff = std::abs (10.0 * std::log10 (total / count) - band.level[v]);
            const bool far = v == 1 || v == 2;
            (far ? farWorst : nearWorst) = std::max (far ? farWorst : nearWorst, diff);
            (far ? farSq : nearSq) += diff * diff;
            ++(far ? farCount : nearCount);
        }
    }

    checkRange ("48 kHz, own ear and centered: worst third-octave difference from the reference (dB)", nearWorst, 0.0, 1.0);
    checkRange ("48 kHz, own ear and centered: rms third-octave difference (dB)", std::sqrt (nearSq / nearCount), 0.0, 0.45);
    checkRange ("48 kHz, opposite ear: worst third-octave difference (dB)", farWorst, 0.0, 2.5);
    checkRange ("48 kHz, opposite ear: rms third-octave difference (dB)", std::sqrt (farSq / farCount), 0.0, 0.85);
}

//==============================================================================
// The direct sound is the crossfeed's paths at Classic's gains, up to the first reflection; each
// reflection is a copy of them, from its side
void testDirectAndReflections()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto m = makeClassic (rate, {}, false);
        const int n = (int) m[0][0].size();
        std::vector<float> d, c;
        crossfeedPaths (rate, n, d, c);

        const int first = (int) std::lround (Classic::reflections[0].seconds * rate);
        double err = 0.0;
        for (int i = 0; i < first; ++i)
        {
            err = std::max (err, std::abs (m[0][0][(size_t) i] - Classic::sameEarGain * d[(size_t) i]));
            err = std::max (err, std::abs (m[1][1][(size_t) i] - Classic::sameEarGain * d[(size_t) i]));
            err = std::max (err, std::abs (m[0][1][(size_t) i] - Classic::oppositeEarGain * c[(size_t) i]));
            err = std::max (err, std::abs (m[1][0][(size_t) i] - Classic::oppositeEarGain * c[(size_t) i]));
        }
        char name[160];
        std::snprintf (name, sizeof name, "%.0f Hz: before the first reflection, the crossfeed's paths at Classic's gains (max error)", rate);
        checkRange (name, err, 0.0, 1.0e-6);

        // The first reflection is from the speaker's own side, the second from the other side
        const int second = (int) std::lround (Classic::reflections[1].seconds * rate);
        const double atFirst = m[0][0][(size_t) first] - Classic::sameEarGain * d[(size_t) first];
        const double atSecond = m[0][1][(size_t) second] - Classic::oppositeEarGain * c[(size_t) second]
                              - Classic::reflections[0].gain * c[(size_t) (second - first)];
        std::snprintf (name, sizeof name, "%.0f Hz: first reflection, own ear (share of its gain x D's first sample)", rate);
        checkRange (name, atFirst / (Classic::reflections[0].gain * d[0]), 0.999, 1.001);
        std::snprintf (name, sizeof name, "%.0f Hz: second reflection, other ear (share of its gain x D's first sample)", rate);
        checkRange (name, atSecond / (Classic::reflections[1].gain * d[0]), 0.999, 1.001);
    }
}

//==============================================================================
// The ambience generator, on a table whose bands are all alike (so it's white noise, below the top, with
// one envelope and one set of correlations), four seeds pooled: each octave from 1 to 16 kHz, both path
// types, level within 0.4 dB of the table's, decay (-5 to -20 dB) within 5% of its RT60, the
// correlations within 0.07
void testAmbienceGenerator()
{
    const Envelope same { -30.0, 0.020, 0.30 }, opposite { -34.0, 0.020, 0.30 };   // the same shape, so the correlation holds throughout
    const double corr[6] = { 0.3, -0.2, 0.5, 0.1, -0.4, 0.2 };
    std::vector<Band> bands;
    for (const auto& b : Classic::bands)
    {
        Band x { b.hz, same, opposite, {} };
        std::copy (corr, corr + 6, x.correlation);
        bands.push_back (x);
    }
    std::vector<std::array<std::vector<float>, 4>> runs;
    for (std::uint64_t seed : { 7, 8, 9, 10 })
        runs.push_back (makeAmbience (bands.data(), (int) bands.size(), Classic::topHz, seed));
    const auto& amb = runs[0];
    const int n = (int) amb[0].size();

    // Per sample, what the envelope gives (squared, summed): the level is for each millisecond at the start
    const auto envelopeEnergy = [&] (const Envelope& env)
    {
        const int plateau = (int) std::lround (env.plateauSeconds * ambienceRate);
        const double decay = std::pow (10.0, -6.0 / (env.rt60Seconds * ambienceRate));
        double e = 0.0, g = 1.0;
        for (int i = 0; i < n; ++i)
        {
            e += g;
            if (i >= plateau)
                g *= decay;
        }
        return e * std::pow (10.0, env.levelDb / 10.0) * 1000.0 / ambienceRate;
    };

    double worstLevel = 0.0, worstDecay = 0.0, worstCorrelation = 0.0;
    for (double fc : { 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 })
    {
        const double lo = fc / std::sqrt (2.0), hi = fc * std::sqrt (2.0);
        std::array<std::array<double, 4>, 4> cross {};
        std::array<std::vector<double>, 2> e { std::vector<double> ((size_t) n, 0.0), std::vector<double> ((size_t) n, 0.0) };

        for (const auto& run : runs)
        {
            std::array<std::vector<double>, 4> y;
            for (size_t p = 0; p < 4; ++p)
                y[p] = bandFiltered (run[p], lo, hi, 16);
            for (int i = 0; i < n; ++i)
            {
                for (size_t a = 0; a < 4; ++a)
                    for (size_t b = 0; b < 4; ++b)
                        cross[a][b] += y[a][(size_t) i] * y[b][(size_t) i];
                e[0][(size_t) i] += 0.5 * (y[0][(size_t) i] * y[0][(size_t) i] + y[3][(size_t) i] * y[3][(size_t) i]) / (double) runs.size();
                e[1][(size_t) i] += 0.5 * (y[1][(size_t) i] * y[1][(size_t) i] + y[2][(size_t) i] * y[2][(size_t) i]) / (double) runs.size();
            }
        }

        for (int type = 0; type < 2; ++type)
        {
            const auto& env = type == 0 ? same : opposite;
            double measured = 0.0;
            for (double v : e[(size_t) type])
                measured += v;
            // White noise of variance s2, through a band (lo, hi) of the ambience's rate: s2 x its share
            const double wanted = envelopeEnergy (env) * (hi - lo) / (0.5 * ambienceRate);
            worstLevel = std::max (worstLevel, std::abs (10.0 * std::log10 (measured / wanted)));

            std::vector<double> edc ((size_t) n);
            double acc = 0.0;
            for (int i = n - 1; i >= 0; --i)
                edc[(size_t) i] = (acc += e[(size_t) type][(size_t) i]);
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            int count = 0;
            for (int i = 0; i < n; ++i)
            {
                const double level = 10.0 * std::log10 (edc[(size_t) i] / edc[0]);
                if (level <= -5.0 && level >= -20.0)
                {
                    const double t = i / ambienceRate;
                    sx += t; sy += level; sxx += t * t; sxy += t * level; ++count;
                }
            }
            const double rt = -60.0 * (count * sxx - sx * sx) / (count * sxy - sx * sy);
            worstDecay = std::max (worstDecay, std::abs (rt / env.rt60Seconds - 1.0));
        }

        const int pairs[6][2] = { { 0, 1 }, { 0, 2 }, { 0, 3 }, { 1, 2 }, { 1, 3 }, { 2, 3 } };
        for (int k = 0; k < 6; ++k)
        {
            const size_t a = (size_t) pairs[k][0], b = (size_t) pairs[k][1];
            worstCorrelation = std::max (worstCorrelation, std::abs (cross[a][b] / std::sqrt (cross[a][a] * cross[b][b]) - corr[k]));
        }
    }

    checkRange ("Ambience generator, octaves 1-16 kHz: level against the table (worst, dB)", worstLevel, 0.0, 0.4);
    checkRange ("Ambience generator, octaves 1-16 kHz: decay against the table's RT60 (worst share off)", worstDecay, 0.0, 0.05);
    checkRange ("Ambience generator, octaves 1-16 kHz: correlations against the table (worst difference)", worstCorrelation, 0.0, 0.07);

    // Next to nothing above the top, where the last band has fallen to nothing (the response starts at
    // full level, and that edge spreads a little)
    const auto p = powerSpectrum (amb[0], 16);
    double below = 0.0, above = 0.0;
    int nb = 0, na = 0;
    for (size_t k = 1; k < p.size(); ++k)
    {
        const double f = (double) k * ambienceRate / 65536.0;
        if (f >= 10000.0 && f < 16000.0) { below += p[k]; ++nb; }
        if (f >= 26000.0) { above += p[k]; ++na; }
    }
    checkRange ("Ambience above 26 kHz, re 10-16 kHz (dB)", 10.0 * std::log10 ((above / na) / (below / nb)), -300.0, -40.0);
}

//==============================================================================
void testRatesAndDeterminism()
{
    checkTrue ("The same responses every time", makeClassic (48000.0) == makeClassic (48000.0));

    // Each octave's energy (1-8 kHz, LL) at every rate, against 48 kHz's: the same ambience, resampled
    const auto octaveEnergy = [] (const std::vector<float>& h, double rate, double fc)
    {
        const auto p = powerSpectrum (h, 17);
        double e = 0.0;
        int count = 0;
        for (size_t k = 1; k < p.size(); ++k)
        {
            const double f = (double) k * rate / (1 << 17);
            if (f >= fc / std::sqrt (2.0) && f < fc * std::sqrt (2.0)) { e += p[k]; ++count; }
        }
        return 10.0 * std::log10 (e / count);
    };

    const auto ref = makeClassic (48000.0);
    for (double rate : { 22050.0, 44100.0, 88200.0, 96000.0, 176400.0, 192000.0, 384000.0 })
    {
        const auto m = makeClassic (rate);
        bool finite = true, lengths = true;
        float peak = 0.0f;
        for (auto& row : m)
            for (auto& h : row)
            {
                lengths = lengths && (int) h.size() == (int) std::lround (lengthSeconds * rate);
                for (float v : h)
                {
                    finite = finite && std::isfinite (v);
                    peak = std::max (peak, std::abs (v));
                }
            }
        char name[160];
        std::snprintf (name, sizeof name, "%.0f Hz: four paths of %.0f ms, finite", rate, lengthSeconds * 1000.0);
        checkTrue (name, finite && lengths);
        std::snprintf (name, sizeof name, "%.0f Hz: peak of the responses", rate);
        checkRange (name, peak, 0.1, 1.0);
        double worst = 0.0;
        for (double fc : { 125.0, 1000.0, 4000.0, 8000.0 })
            if (fc * std::sqrt (2.0) < 0.45 * rate)
                worst = std::max (worst, std::abs (octaveEnergy (m[0][0], rate, fc) - octaveEnergy (ref[0][0], 48000.0, fc)));
        std::snprintf (name, sizeof name, "%.0f Hz: octave levels against 48 kHz's (worst, dB)", rate);
        checkRange (name, worst, 0.0, 0.15);
    }
}

//==============================================================================
// The controls: Ambience scales the room (reflections and ambience) and nothing else, and all the way
// down leaves the crossfeed; Size scales the room's times; Damping shortens the treble's decay only.
// Decay ratios are measured on one noise, so within 15%
void testSettings()
{
    const double rate = 96000.0;
    const auto roomOf = [&] (const Settings& s)
    {
        auto full = makeClassic (rate, s);
        const auto direct = makeClassic (rate, s, false);
        std::array<std::vector<float>, 4> room;
        const int path[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
        for (int p = 0; p < 4; ++p)
        {
            auto& f = full[(size_t) path[p][0]][(size_t) path[p][1]];
            const auto& d = direct[(size_t) path[p][0]][(size_t) path[p][1]];
            for (size_t i = 0; i < f.size(); ++i)
                f[i] -= d[i];
            room[(size_t) p] = f;
        }
        return room;
    };
    // Decay of the same-ear paths' ambience in an octave, from the energy decay curve between top and
    // bottom (dB): below the plateau's share
    const auto decay = [&] (const std::array<std::vector<float>, 4>& room, double fc, double top = -10.0, double bottom = -25.0)
    {
        const int n = (int) room[0].size();
        std::vector<double> e ((size_t) n, 0.0);
        for (int p : { 0, 3 })
        {
            const auto y = bandFiltered (room[(size_t) p], fc / std::sqrt (2.0), fc * std::sqrt (2.0), 17);
            for (int i = 0; i < n; ++i)
                e[(size_t) i] += y[(size_t) i] * y[(size_t) i];
        }
        double acc = 0.0;
        std::vector<double> edc ((size_t) n);
        for (int i = n - 1; i >= 0; --i)
            edc[(size_t) i] = (acc += e[(size_t) i]);
        double sx = 0, sy = 0, sxx = 0, sxy = 0;
        int count = 0;
        for (int i = 0; i < n; ++i)
        {
            const double level = 10.0 * std::log10 (edc[(size_t) i] / edc[0]);
            if (level <= top && level >= bottom)
            {
                const double t = i / rate;
                sx += t; sy += level; sxx += t * t; sxy += t * level; ++count;
            }
        }
        return -60.0 * (count * sxx - sx * sx) / (count * sxy - sx * sy);
    };

    const auto base = roomOf ({});

    // Ambience: the room exactly scaled; the direct sound the same
    {
        Settings s;
        s.ambienceDb = -6.0;
        const auto room = roomOf (s);
        double err = 0.0, peak = 0.0;
        const double g = std::pow (10.0, -6.0 / 20.0);
        for (size_t p = 0; p < 4; ++p)
            for (size_t i = 0; i < room[p].size(); ++i)
            {
                err = std::max (err, (double) std::abs (room[p][i] - g * base[p][i]));
                peak = std::max (peak, (double) std::abs (base[p][i]));
            }
        checkRange ("Ambience -6 dB: the room scaled by -6 dB (max error re its peak)", err / peak, 0.0, 1.0e-5);
        checkTrue ("Ambience -6 dB: the direct sound unchanged", makeClassic (rate, s, false)[0][0][0] == makeClassic (rate, {}, false)[0][0][0]);
    }

    // Ambience off: the crossfeed's paths at Classic's gains, and short
    {
        Settings s;
        s.ambienceDb = ambienceOffDb;
        const auto m = makeClassic (rate, s);
        const int n = (int) m[0][0].size();
        std::vector<float> d, c;
        crossfeedPaths (rate, n, d, c);
        double err = 0.0;
        for (int i = 0; i < n; ++i)
            err = std::max ({ err, std::abs (m[0][0][(size_t) i] - Classic::sameEarGain * d[(size_t) i]),
                                   std::abs (m[0][1][(size_t) i] - Classic::oppositeEarGain * c[(size_t) i]) });
        checkRange ("Ambience off: the crossfeed's paths only (max error)", err, 0.0, 1.0e-6);
        checkRange ("Ambience off: length (ms)", 1000.0 * n / rate, 0.0, 1000.0 * CrossfeedDsp::tailSeconds + 0.1);
    }

    // Size: twice the length, the reflections twice as late, twice the decay
    {
        Settings s;
        s.size = 2.0;
        const auto room = roomOf (s);
        checkRange ("Size 200%: length (ms)", 1000.0 * room[0].size() / rate, 511.0, 513.0);
        const auto m = makeClassic (rate, s, false);
        const auto d0 = makeClassic (rate, {}, false);
        const int at = (int) std::lround (2.0 * Classic::reflections[0].seconds * rate);
        checkRange ("Size 200%: the first reflection twice as late (its sample, re Classic's direct)",
                    (m[0][0][(size_t) at] - d0[0][0][(size_t) at]) / (Classic::reflections[0].gain * makeClassic (rate, {}, false)[0][0][0] / Classic::sameEarGain), 0.999, 1.001);
        for (double fc : { 1000.0, 4000.0 })
        {
            char name[120];
            std::snprintf (name, sizeof name, "Size 200%%: decay at %.0f Hz, re Classic's", fc);
            checkRange (name, decay (room, fc) / decay (base, fc), 1.7, 2.3);
        }
        s.size = 0.5;
        checkRange ("Size 50%: decay at 2 kHz, re Classic's", decay (roomOf (s), 2000.0) / decay (base, 2000.0), 0.42, 0.58);
    }

    // Damping: the treble decays four times as fast, below 1 kHz no change
    {
        Settings s;
        s.damping = 1.0;
        const auto room = roomOf (s);
        checkRange ("Damping 100%: decay at 500 Hz, re Classic's", decay (room, 500.0) / decay (base, 500.0), 0.95, 1.05);
        checkRange ("Damping 100%: decay at 4 kHz, re Classic's (0.5 expected)", decay (room, 4000.0) / decay (base, 4000.0), 0.42, 0.6);
        checkRange ("Damping 100%: decay at 16 kHz, re Classic's (0.25 expected)", decay (room, 16000.0, -15.0, -30.0) / decay (base, 16000.0, -15.0, -30.0), 0.22, 0.29);
    }
}

//==============================================================================
// Natural's head: minimum phase as it should be; the direct sound flat for a centered sound in the
// bass (less the headphone target's room shelf) and for the two paths' power above 1 kHz (the
// head's reference); the shelf as published; the delay between the ears
// as the measured head's, scaled by Head; a diffuse field's power 1 at each ear; Pinna moving the
// response in frequency above 1-3 kHz only; and the ears alike in a diffuse field in the bass only.
void testHead()
{
    namespace H = Natural::Head;

    // Minimum phase from a one-pole filter's magnitude: its phase
    {
        constexpr int log2k = 12, k = 1 << log2k, bins = k / 2;
        ConvolutionDsp::Fft fft (log2k);
        std::vector<double> logs (bins + 1);
        std::vector<std::complex<double>> h (bins + 1);
        for (int i = 0; i <= bins; ++i)
        {
            h[(size_t) i] = 0.1 / (1.0 - 0.9 * std::polar (1.0, -2.0 * pi * i / k));
            logs[(size_t) i] = std::log (std::abs (h[(size_t) i]));
        }
        const auto m = H::minimumPhase (fft, logs);
        double worst = 0.0;
        for (int i = 1; i < bins; ++i)
            worst = std::max (worst, std::abs (std::remainder (m[(size_t) i].imag() - std::arg (h[(size_t) i]), 2.0 * pi)));
        checkRange ("Head: minimum phase, a one-pole filter's (worst radians off)", worst, 0.0, 1.0e-4);
    }

    // The direct sound, by third octave: a centered sound in the bass, the paths' power above 1 kHz
    for (auto monitors : { Monitors::mains, Monitors::nearfield })
    {
        Settings s;
        s.model = Model::natural;
        s.monitors = monitors;
        const auto l = Natural::layout (s);
        const double rate = 48000.0;
        const auto d = H::directSound (l, s, rate, 14);
        const auto third = [&] (double fc, bool centered)
        {
            double sum = 0.0;
            int count = 0;
            const size_t size = d.paths[0][0].size();
            for (size_t i = 1; i < size; ++i)
            {
                const double f = (double) i * rate / (2.0 * (size - 1));
                if (f >= fc * std::pow (2.0, -1.0 / 6.0) && f < fc * std::pow (2.0, 1.0 / 6.0))
                {
                    for (int e = 0; e < 2; ++e)   // the two ears', averaged
                    {
                        const auto near = d.paths[e][e][i], far = d.paths[1 - e][e][i];
                        sum += 0.5 * (centered ? std::norm (near + far) : std::norm (near) + std::norm (far));
                    }
                    ++count;
                }
            }
            return 10.0 * std::log10 (sum / count);
        };
        double bass = 0.0, treble = 0.0;
        for (double fc : { 50.0, 63.0, 80.0, 100.0, 125.0, 160.0, 200.0, 250.0 })
            bass = std::max (bass, std::abs (third (fc, true) - 20.0 * std::log10 (std::abs (H::roomShelf (fc)))));
        for (double fc : { 1250.0, 1600.0, 2000.0, 2500.0, 3150.0, 4000.0, 5000.0, 6300.0, 8000.0, 10000.0, 12500.0, 16000.0 })
            treble = std::max (treble, std::abs (third (fc, false)));
        const char* which = monitors == Monitors::mains ? "Mains" : "Nearfield";
        char name[160];
        std::snprintf (name, sizeof name, "Head, %s: a centered sound's direct sound, 50-250 Hz (worst dB off the room shelf)", which);
        checkRange (name, bass, 0.0, 0.2);
        std::snprintf (name, sizeof name, "Head, %s: the direct paths' power, 1.25-16 kHz (worst dB off flat)", which);
        checkRange (name, treble, 0.0, 1.5);
    }

    // The room shelf: -3.8 dB at the bottom, half that at its corner, nothing two octaves up
    {
        const auto db = [] (double hz) { return 20.0 * std::log10 (std::abs (H::roomShelf (hz))); };
        checkRange ("Head: the room shelf at 10 Hz (dB)", db (10.0), -3.85, -3.70);
        checkRange ("Head: the room shelf at 105 Hz (dB)", db (105.0), -1.95, -1.85);
        checkRange ("Head: the room shelf at 1 kHz (dB)", db (1000.0), -0.1, 0.0);
    }

    // The delay between the ears: the measured head's, in proportion to Head
    {
        const auto lead = [] (double azimuth, double size)
        {
            const double a = azimuth * pi / 180.0;
            double y[H::numHarmonics];
            H::harmonics (HeadData::itdOrder, { std::cos (a), std::sin (a), 0.0 }, y);
            return H::leftLead (y, size);
        };
        checkRange ("Head: the delay between the ears at 30 degrees (us)", 1.0e6 * lead (30.0, 1.0), 285.0, 315.0);
        checkRange ("Head: the delay between the ears at 90 degrees (us)", 1.0e6 * lead (90.0, 1.0), 740.0, 820.0);
        checkRange ("Head: from the right, the right ear ahead (us)", 1.0e6 * lead (-30.0, 1.0), -315.0, -285.0);
        checkRange ("Head 115%: the delay, re 100%", lead (30.0, 1.15) / lead (30.0, 1.0), 1.1499, 1.1501);
    }

    // A diffuse field's power at the ear: 1, over directions spread evenly
    {
        double worst = 0.0;
        constexpr int points = 4000;
        for (int ear = 0; ear < 2; ++ear)
        {
            std::vector<double> power (HeadData::numBands, 0.0);
            for (int i = 0; i < points; ++i)
            {
                const double z = 1.0 - 2.0 * (i + 0.5) / points, r = std::sqrt (1.0 - z * z), phi = i * pi * (3.0 - std::sqrt (5.0));
                double y[H::numHarmonics], db[HeadData::numBands];
                H::harmonics (HeadData::shOrder, { r * std::cos (phi), r * std::sin (phi), z }, y);
                H::levels (ear, y, HeadData::shOrder, db);
                for (int b = 0; b < HeadData::numBands; ++b)
                    power[(size_t) b] += std::pow (10.0, db[b] / 10.0) / points;
            }
            for (int b = 0; b < HeadData::numBands; ++b)
                worst = std::max (worst, std::abs (10.0 * std::log10 (power[(size_t) b])));
        }
        checkRange ("Head: a diffuse field's power at each ear, by band (worst dB off 1)", worst, 0.0, 1.0);
    }

    // Pinna: nothing below 1 kHz; from 3 kHz, the response from that much higher up
    {
        double worst = 0.0;
        for (double hz : { 100.0, 500.0, 999.0 })
            worst = std::max (worst, std::abs (H::bandPosition (hz, 1.15) - H::bandPosition (hz, 1.0)));
        for (double hz : { 3000.0, 5000.0, 10000.0 })
            worst = std::max ({ worst, std::abs (H::bandPosition (hz, 1.15) - H::bandPosition (hz * 1.15, 1.0)),
                                std::abs (H::bandPosition (hz, 0.85) - H::bandPosition (hz * 0.85, 1.0)) });
        checkRange ("Head: Pinna moves the response from 1 kHz up only (worst bands off)", worst, 0.0, 1.0e-9);
    }

    // A diffuse field at the ears: alike in the bass, not above 1 kHz; a larger head's lower down
    {
        checkRange ("Head: a diffuse field's coherence between the ears at 50 Hz", H::diffuseCoherence (50.0, 1.0), 0.95, 1.0);
        double treble = 0.0;
        for (double hz = 1000.0; hz < 16000.0; hz *= 1.1)
            treble = std::max (treble, std::abs (H::diffuseCoherence (hz, 1.0)));
        checkRange ("Head: a diffuse field's coherence between the ears above 1 kHz (worst)", treble, 0.0, 0.15);
        checkRange ("Head 115%: the coherence at 300 Hz, as 100%'s at 345 Hz", H::diffuseCoherence (300.0, 1.15) - H::diffuseCoherence (345.0, 1.0), -1.0e-9, 1.0e-9);
    }
}

//==============================================================================
// Natural: the direct sound through the head, the two speakers nearly mirror images, as the measured
// head's two ears are, so a centered source isn't quite the same at both; the first reflection
// (the floor's) arrives when the geometry says; the room decays at Eyring's time; its late level is
// what the room's critical distance gives, less the first bounce; the ears are alike in the late bass
// and not in the treble, the two speakers' paths mirror images as far as the room is symmetric;
// Ambience scales the room, Reflections the clear reflections; the default room decays as the
// listening guides want; and the layout keeps everything inside the room.
void testNatural()
{
    const double rate = ambienceRate;
    Settings settings;
    settings.model = Model::natural;
    const auto l = Natural::layout (settings);

    const auto roomOf = [&] (const Settings& s)
    {
        auto full = makeNatural (rate, s);
        const auto direct = makeNatural (rate, s, false);
        std::array<std::vector<float>, 4> room;
        for (int p = 0; p < 4; ++p)
        {
            auto& f = full[(size_t) (p / 2)][(size_t) (p % 2)];
            const auto& d = direct[(size_t) (p / 2)][(size_t) (p % 2)];
            for (size_t i = 0; i < f.size(); ++i)
                f[i] -= d[i];
            room[(size_t) p] = f;
        }
        return room;
    };
    const auto room = roomOf (settings);
    const int n = (int) room[0].size();
    checkTrue ("Natural: the responses' length", n == (int) std::lround (responseSeconds (settings) * rate));

    // The direct sound
    {
        const auto direct = makeNatural (rate, settings, false);
        // The head's two ears as measured: each speaker's paths nearly the other's mirrored, and a
        // centered source a little different at the two ears in the treble, as at a real head
        {
            const auto head = Natural::Head::directSound (l, settings, rate, 14);
            const size_t size = head.paths[0][0].size();
            const auto third = [&] (const std::vector<std::complex<double>>& a, const std::vector<std::complex<double>>& b, double fc)
            {
                double sum = 0.0;
                int count = 0;
                for (size_t i = 1; i < size; ++i)
                {
                    const double f = (double) i * rate / (2.0 * (size - 1));
                    if (f >= fc * std::pow (2.0, -1.0 / 6.0) && f < fc * std::pow (2.0, 1.0 / 6.0))
                    {
                        sum += std::norm (a[i] + (b.empty() ? 0.0 : b[i]));
                        ++count;
                    }
                }
                return 10.0 * std::log10 (sum / count);
            };
            const std::vector<std::complex<double>> none;
            double mirror = 0.0, centered = 0.0;
            int count = 0;
            for (double fc = 100.0; fc < 8000.0; fc *= std::pow (2.0, 1.0 / 3.0))
            {
                mirror = std::max ({ mirror, std::abs (third (head.paths[1][1], none, fc) - third (head.paths[0][0], none, fc)),
                                     std::abs (third (head.paths[1][0], none, fc) - third (head.paths[0][1], none, fc)) });
                if (fc >= 2000.0)
                {
                    const double d = third (head.paths[0][1], head.paths[1][1], fc) - third (head.paths[0][0], head.paths[1][0], fc);
                    centered += d * d;
                    ++count;
                }
            }
            checkRange ("Natural: the direct sound, each speaker's paths the other's mirrored, 100 Hz-8 kHz (worst dB off)", mirror, 0.0, 3.0);
            checkRange ("Natural: the direct sound, a centered source's right ear against its left, 2-8 kHz (rms dB)", std::sqrt (centered / count), 0.3, 3.0);
        }

        // Before the first reflection, the room is only its parts' ringing. The floor's reflection
        // reaches the left ear when its path and the head's delays say
        const Natural::Point floorImage { l.speakers[0].x, l.speakers[0].y, -l.speakers[0].z };
        const auto leftEarDelay = [&] (const Natural::Point& from)
        {
            double y[Natural::Head::numHarmonics];
            Natural::Head::harmonics (HeadData::itdOrder, Natural::Head::toward (l.listener, from), y);
            return Natural::Head::earDelay (0, Natural::Head::leftLead (y, 1.0));
        };
        const double floorTime = ((floorImage - l.listener).length() - (l.speakers[0] - l.listener).length()) / Natural::speedOfSound
                               + leftEarDelay (floorImage) - leftEarDelay (l.speakers[0]);
        double before = 0.0;
        for (int i = 0; i < (int) ((floorTime - 0.001) * rate); ++i)
            before = std::max (before, (double) std::abs (room[0][(size_t) i]));
        checkRange ("Natural: the room before the first reflection, less 1 ms (dB re the direct sound's peak)",
                    20.0 * std::log10 (before + 1e-12), -300.0, -40.0);

        // The floor's reflection, above 2 kHz: the first, when the geometry says
        const auto treble = bandFiltered (room[0], 2000.0, 20000.0, 18);
        int peak = 0;
        for (int i = 1; i < (int) ((floorTime + 0.0007) * rate); ++i)
            if (std::abs (treble[(size_t) i]) > std::abs (treble[(size_t) peak]))
                peak = i;
        checkRange ("Natural: the floor's reflection arrives (ms)", 1000.0 * peak / rate, 1000.0 * floorTime - 0.15, 1000.0 * floorTime + 0.15);
    }

    // Decay against Eyring's, and the late level against the critical distance's. The octaves'
    // edges are smooth (a sixth of an octave), so they don't ring on long past what they filter.
    const auto smoothOctave = [&] (const std::vector<float>& x, double fc, bool whole = false)
    {
        const int log2n = 18, size = 1 << log2n, bins = size / 2;
        ConvolutionDsp::Fft fft (log2n);
        std::vector<float> t ((size_t) size, 0.0f), re ((size_t) bins), im ((size_t) bins);
        std::copy (x.begin(), x.end(), t.begin());
        fft.forward (t.data(), re.data(), im.data());
        re[0] = im[0] = 0.0f;
        for (int k = 1; k < bins; ++k)
        {
            const double edge = std::abs (std::log2 ((double) k * ambienceRate / size / fc));   // octaves from the center
            const double x = std::clamp ((edge - 0.5 + 1.0 / 12.0) * 6.0, 0.0, 1.0);
            const double g = std::cos (0.5 * pi * x);
            re[(size_t) k] *= (float) (g * g);
            im[(size_t) k] *= (float) (g * g);
        }
        fft.inverse (re.data(), im.data(), t.data());
        std::vector<double> y (whole ? (size_t) size : x.size());   // whole: with what rings before time 0, wrapped around
        for (size_t i = 0; i < y.size(); ++i)
            y[i] = t[i] / (2.0 * size);
        return y;
    };
    const auto octave = [&] (const std::array<std::vector<float>, 4>& r, int p, double fc)
    {
        const auto y = smoothOctave (r[(size_t) p], fc);
        std::vector<double> e (r[0].size());
        for (size_t i = 0; i < e.size(); ++i)
            e[i] = y[i] * y[i];
        return e;
    };
    const auto decayTime = [&] (const std::vector<double>& e)
    {
        const int len = (int) e.size();
        double acc = 0.0;
        std::vector<double> edc ((size_t) len);
        for (int i = len - 1; i >= 0; --i)
            edc[(size_t) i] = (acc += e[(size_t) i]);
        double sx = 0, sy = 0, sxx = 0, sxy = 0;
        int count = 0;
        for (int i = 0; i < len; ++i)
        {
            const double level = 10.0 * std::log10 (edc[(size_t) i] / edc[0] + 1e-30);
            if (level <= -5.0 && level >= -25.0)
            {
                const double t = i / rate;
                sx += t; sy += level; sxx += t * t; sxy += t * level; ++count;
            }
        }
        const double slope = (count * sxy - sx * sy) / (count * sxx - sx * sx);
        return -60.0 / slope;
    };

    for (double treatment : { 0.5, 0.1 })
    {
        Settings s = settings;
        s.treatment = treatment;
        const auto r = treatment == settings.treatment ? room : roomOf (s);
        double worstDecay = 0.0;
        for (double fc : { 500.0, 1000.0, 2000.0, 4000.0, 8000.0 })
        {
            double rt = 0.0;
            for (int p : { 0, 3 })
                rt += 0.5 * decayTime (octave (r, p, fc));
            worstDecay = std::max (worstDecay, std::abs (rt / Natural::reverbTime (l, treatment, fc) - 1.0));
        }
        char name[160];
        std::snprintf (name, sizeof name, "Natural, treatment %.0f%%: decay 500 Hz-8 kHz against Eyring's (worst share off)", 100.0 * treatment);
        checkRange (name, worstDecay, 0.0, 0.12);
    }

    // Finish: Panels' porous treatment and carpet absorb the treble at least as much as the mids, so
    // the room's decay shortens up the band; Wood's slats and floor absorb the mids more, so its
    // treble outlasts them, by the formula and in the room made. Both stay control rooms: in a large
    // room at Treatment 100%, neither rings past 0.45 s from 125 Hz to 4 kHz
    {
        Settings big = settings;
        big.widthMeters = 12.0;
        big.lengthMeters = 15.0;
        big.heightMeters = 6.0;
        big.treatment = 1.0;
        Settings wood = big;
        wood.finish = Finish::wood;
        const auto lp = Natural::layout (big), lw = Natural::layout (wood);
        const auto rise = [] (const Natural::Layout& x) { return Natural::reverbTime (x, 1.0, 2000.0) / Natural::reverbTime (x, 1.0, 500.0); };
        checkRange ("Natural, Panels: decay at 2 kHz re 500 Hz", rise (lp), 0.75, 1.0);
        checkRange ("Natural, Wood: decay at 2 kHz re 500 Hz", rise (lw), 1.15, 1.6);
        double longest = 0.0;
        for (const auto* x : { &lp, &lw })
            for (double hz : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0 })
                longest = std::max (longest, Natural::reverbTime (*x, 1.0, hz));
        checkRange ("Natural, large room at Treatment 100%: longest decay 125 Hz-4 kHz, either finish (s)", longest, 0.2, 0.45);

        const auto r = roomOf (wood);
        double low = 0.0, high = 0.0;
        for (int p : { 0, 3 })
        {
            low += 0.5 * decayTime (octave (r, p, 500.0));
            high += 0.5 * decayTime (octave (r, p, 2000.0));
        }
        checkRange ("Natural, Wood: the room made, decay at 2 kHz re 500 Hz", high / low, 1.1, 1.7);
    }

    {
        const auto direct = makeNatural (rate, settings, false);
        double worst = 0.0;
        for (double fc : { 1000.0, 2000.0, 4000.0 })
        {
            const double rt = Natural::reverbTime (l, settings.treatment, fc);
            const double area = 0.161 * l.volume() / rt;
            const double q = Natural::directivityFactor (settings.monitors, fc);
            const double firstBounce = 1.0 - l.meanAbsorption (settings.treatment, fc);
            const double reverberant = 16.0 * pi * l.distance * l.distance / (q * area) * firstBounce * std::norm (Natural::rollOff (settings.monitors, fc));
            const double from = 0.1, decay = 6.0 * std::log (10.0) / rt;
            // The late part on its own (gated in over 5 ms, so nothing earlier rings into it), and
            // what the critical distance gives through the same gate
            const auto gate = [&] (int i)
            {
                const double x = std::sin (0.5 * pi * std::clamp ((i / rate - from) / 0.005, 0.0, 1.0));
                return x * x;   // in power
            };
            double expected = 0.0;
            for (int i = (int) (from * rate); i < n; ++i)
                expected += gate (i) * std::exp (-decay * (i / rate + l.distance / Natural::speedOfSound)) * decay / rate;
            expected *= reverberant;

            // The direct sound at its own ear, without the head: its own ear's response over the
            // octave, re a diffuse field's (whose power at the ear is 1)
            double dir = 0.0, ear = 0.0, late = 0.0;
            {
                const auto head = Natural::Head::directSound (l, settings, rate, 15);
                int count = 0;
                const size_t size = head.paths[0][0].size();
                for (size_t i = 1; i < size; ++i)
                {
                    const double f = (double) i * rate / (2.0 * (size - 1));
                    if (f >= fc / std::sqrt (2.0) && f < fc * std::sqrt (2.0))
                    {
                        const auto reference = std::norm (std::exp (head.logReference[i]));
                        ear += 0.5 * (std::norm (head.paths[0][0][i]) + std::norm (head.paths[1][1][i])) / reference;
                        ++count;
                    }
                }
                ear /= count;
            }
            expected /= ear;
            for (int p : { 0, 3 })
            {
                auto gated = room[(size_t) p];
                for (int i = 0; i < n; ++i)
                    gated[(size_t) i] *= (float) std::sqrt (gate (i));
                for (double v : smoothOctave (gated, fc, true))
                    late += v * v;
                for (double v : smoothOctave (direct[(size_t) (p / 2)][(size_t) (p % 2)], fc, true))
                    dir += v * v;
            }
            worst = std::max (worst, std::abs (10.0 * std::log10 (late / dir / expected)));
        }
        checkRange ("Natural: late level (after 100 ms) re direct, 1-4 kHz, against the critical distance's, less the first bounce, through the head (worst dB)", worst, 0.0, 1.5);
    }

    // The ears in the late part: alike in the bass, not in the treble. The two speakers' paths in
    // the late part: mirror images, as far as the room and the listener are symmetric
    {
        const auto coherence = [&] (double lo, double hi, int x = 0, int y = 1)
        {
            const auto a = bandFiltered (room[(size_t) x], lo, hi, 18), b = bandFiltered (room[(size_t) y], lo, hi, 18);
            double ab = 0, aa = 0, bb = 0;
            for (int i = (int) (0.08 * rate); i < n; ++i)
            {
                ab += a[(size_t) i] * b[(size_t) i];
                aa += a[(size_t) i] * a[(size_t) i];
                bb += b[(size_t) i] * b[(size_t) i];
            }
            return ab / std::sqrt (aa * bb);
        };
        checkRange ("Natural: late coherence between the ears, 100-200 Hz", coherence (100.0, 200.0), 0.6, 1.0);
        checkRange ("Natural: late coherence between the ears, 2-8 kHz", std::abs (coherence (2000.0, 8000.0)), 0.0, 0.2);
        const auto mirrored = [] (double hz) { return Natural::mirrorCoherence (hz); };
        checkRange ("Natural: late LL against RR, 354-707 Hz (re the room's symmetry)", coherence (354.0, 707.0, 0, 3) / mirrored (500.0), 0.85, 1.15);
        checkRange ("Natural: late LR against RL, 354-707 Hz (re the room's symmetry)", coherence (354.0, 707.0, 1, 2) / mirrored (500.0), 0.85, 1.15);
        checkRange ("Natural: late LL against RR, 2-8 kHz (the symmetry lost)", std::abs (coherence (2000.0, 8000.0, 0, 3)), 0.0, 0.2);
    }

    // Ambience: -6 dB scales the room; Off leaves the direct sound
    {
        Settings quieter = settings;
        quieter.ambienceDb = -6.0;
        const auto q = roomOf (quieter);
        const double g = std::pow (10.0, -6.0 / 20.0);
        double worst = 0.0, peak = 0.0;
        for (int p = 0; p < 4; ++p)
            for (int i = 0; i < n; ++i)
            {
                worst = std::max (worst, (double) std::abs (q[(size_t) p][(size_t) i] - g * room[(size_t) p][(size_t) i]));
                peak = std::max (peak, (double) std::abs (room[(size_t) p][(size_t) i]));
            }
        checkRange ("Natural, Ambience -6 dB: the room scaled (worst difference re its peak, dB)", 20.0 * std::log10 (worst / peak + 1e-12), -300.0, -80.0);

        Settings off = settings;
        off.ambienceDb = ambienceOffDb;
        const auto o = makeNatural (rate, off);
        const auto direct = makeNatural (rate, settings, false);
        const int m = (int) std::lround (CrossfeedDsp::tailSeconds * rate);
        checkTrue ("Natural, Ambience off: the direct sound only", (int) o[0][0].size() == m
                   && std::equal (o[0][0].begin(), o[0][0].end(), direct[0][0].begin()) && std::equal (o[0][1].begin(), o[0][1].end(), direct[0][1].begin()));
    }

    // Each kind of speaker's pattern sends its power as its directivity index says: Mains only
    // forward, out of the wall they're set in
    {
        double worst = 0.0;
        for (int m = 0; m < numMonitors; ++m)
            for (double hz : { 63.0, 125.0, 1000.0, 8000.0 })
            {
                const auto monitors = (Monitors) m;
                const double order = Natural::patternOrder (monitors, hz);
                double mean = 0.0;   // the pattern's power, over the sphere: cosines spread evenly
                constexpr int steps = 4000;
                for (int i = 0; i < steps; ++i)
                {
                    const double cosine = -1.0 + 2.0 * (i + 0.5) / steps;
                    const double p = Natural::flush (monitors) && cosine < 0.0 ? 0.0 : Natural::pattern (order, cosine);
                    mean += p * p / steps;
                }
                worst = std::max (worst, std::abs (10.0 * std::log10 (1.0 / mean) - 10.0 * std::log10 (Natural::directivityFactor (monitors, hz))));
            }
        checkRange ("Natural: each kind of speaker's pattern has its directivity index (worst dB off)", worst, 0.0, 0.05);
    }

    // The speakers' bass roll-off: fourth order, -3 dB at its corner, -24 dB an octave below
    {
        double worst = 0.0;
        for (int m = 0; m < numMonitors; ++m)
        {
            const double corner = Natural::rollOffHz[m];
            const auto db = [&] (double hz) { return 20.0 * std::log10 (std::abs (Natural::rollOff ((Monitors) m, hz))); };
            worst = std::max ({ worst, std::abs (db (corner) + 3.01), std::abs (db (0.5 * corner) + 24.1), std::abs (db (16.0 * corner)) });
        }
        checkRange ("Natural: the speakers' bass roll-off (worst dB off)", worst, 0.0, 0.05);
    }

    // Mains: flush in the front wall at their height, the listener where distance and angle put
    // them, and no reflection that leaves a speaker toward the wall it's set in; free-standing
    // speakers have some
    {
        Settings mains = settings;
        mains.monitors = Monitors::mains;
        mains.distanceMeters = 2.0;
        const auto ml = Natural::layout (mains);
        const double across = 0.5 * (ml.speakers[0].x - ml.speakers[1].x);
        checkRange ("Mains: in the front wall (m off)", std::abs (ml.speakers[0].y - Natural::flushDepth) + std::abs (ml.speakers[1].y - Natural::flushDepth), 0.0, 1.0e-9);
        checkRange ("Mains: above the ears (m)", ml.speakers[0].z - ml.listener.z, 0.29, 0.31);
        checkRange ("Mains: the angle (degrees)", std::atan2 (across, ml.listener.y - Natural::flushDepth) * 180.0 / pi, 29.99, 30.01);
        checkRange ("Mains: the listener's distance (m)", ml.distance, 1.999, 2.001);

        const auto towardWall = [] (const Natural::Layout& lay, bool flushFront)
        {
            int count = 0;
            Natural::forEachImage (lay, lay.speakers[0], -1, 60.0, flushFront, [&] (const Natural::Image& image)
            {
                if (image.leaving.y < 0.0)
                    ++count;
            });
            return count;
        };
        checkTrue ("Mains: no reflection leaves toward the front wall", towardWall (ml, true) == 0);
        Settings near = mains;
        near.monitors = Monitors::nearfield;
        checkTrue ("Nearfield: some reflections leave toward the front wall", towardWall (Natural::layout (near), false) > 0);
    }

    // Reflections: the walls' scattering against frequency, on the published curves (at 707 Hz the
    // mean of the 500 Hz and 1 kHz octaves'; for the roughest walls 0.1, 0.4, 0.7 and 0.9 from 63 Hz;
    // a quarter each octave down below 0.1)
    {
        double worst = 0.0;
        const double roughest[] = { 0.1, 0.4, 0.7, 0.9, 0.9, 0.9 };
        const double hz[] = { 63.0, 125.0, 250.0, 500.0, 1000.0, 8000.0 };
        for (int i = 0; i < 6; ++i)
            worst = std::max (worst, std::abs (Natural::scattering (0.0, hz[i]) - roughest[i]));
        for (double r : { 0.05, 0.4, 0.8, 0.95 })
            worst = std::max (worst, std::abs (0.5 * (Natural::scattering (r, 500.0) + Natural::scattering (r, 1000.0))
                                               - Natural::maxScattering * (1.0 - r)));
        worst = std::max (worst, std::abs (Natural::scattering (0.8, 125.0) / Natural::scattering (0.8, 250.0) - 0.25));
        worst = std::max (worst, Natural::scattering (1.0, 1000.0));
        checkRange ("Natural: the walls' scattering on the published curves (worst off)", worst, 0.0, 0.01);
    }

    // The floor's reflection (before the ceiling's, the only one; one bounce), at 2 kHz: smooth walls
    // send it back whole, scattering walls only what they don't scatter
    {
        Settings clear = settings;
        clear.reflections = 1.0;
        const double seconds = responseSeconds (settings);
        const auto a = Natural::makeRoom (settings, l, seconds, Natural::seed, Natural::earlyPart);
        const auto b = Natural::makeRoom (clear, l, seconds, Natural::seed, Natural::earlyPart);
        const auto fa = bandFiltered (a[0], 1414.0, 2828.0, 18), fb = bandFiltered (b[0], 1414.0, 2828.0, 18);
        double ea = 0.0, eb = 0.0;
        for (int i = 0; i < (int) (0.005 * rate); ++i)
        {
            ea += fa[(size_t) i] * fa[(size_t) i];
            eb += fb[(size_t) i] * fb[(size_t) i];
        }
        checkRange ("Natural, Reflections 100%: the floor's reflection at 2 kHz up by what the walls scattered (dB, against expected)",
                    10.0 * std::log10 (eb / ea) + 10.0 * std::log10 (1.0 - Natural::scattering (settings.reflections, 2000.0)), -0.3, 0.3);
    }

    // The console. Mains: its sloped top sends their reflection over the ears, and it stands in the
    // way of the floor's reflection. Nearfield, at ear height: their reflection off it arrives when
    // the path says, weaker below the top's limiting frequency, and in the treble, where its
    // clutter scatters it; nothing changes before it
    {
        Settings withConsole = settings;
        withConsole.console = true;
        Natural::Image image {};
        checkTrue ("Console, Mains: no reflection off its top reaches the ears", ! Natural::consoleImage (l, l.speakers[0], image));

        const double seconds = responseSeconds (settings);
        const auto plain = Natural::makeRoom (settings, l, seconds, Natural::seed, Natural::earlyPart);
        const auto shaded = Natural::makeRoom (withConsole, l, seconds, Natural::seed, Natural::earlyPart);
        const Natural::Point floorImage { l.speakers[0].x, l.speakers[0].y, -l.speakers[0].z };
        const double floorTime = ((floorImage - l.listener).length() - (l.speakers[0] - l.listener).length()) / Natural::speedOfSound;
        const auto around = [&] (const std::vector<float>& x)
        {
            double e = 0.0;
            const auto y = bandFiltered (x, 2000.0, 4000.0, 18);
            for (int i = (int) ((floorTime - 0.00025) * rate); i < (int) ((floorTime + 0.00025) * rate); ++i)   // the ceiling's 0.47 ms later
                e += y[(size_t) i] * y[(size_t) i];
            return e;
        };
        checkRange ("Console, Mains: the floor's reflection at 2-4 kHz, re without it (dB)", 10.0 * std::log10 (around (shaded[0]) / around (plain[0])), -300.0, -10.0);

        Settings near = settings, nearConsole = settings;
        near.monitors = nearConsole.monitors = Monitors::nearfield;
        near.distanceMeters = nearConsole.distanceMeters = defaultDistanceMeters[(int) Monitors::nearfield];
        nearConsole.console = true;
        const auto nl = Natural::layout (near);
        checkTrue ("Console, Nearfield: the speakers' reflections meet its top",
                   Natural::consoleImage (nl, nl.speakers[0], image) && image.consoleHz > 60.0 && image.consoleHz < 400.0);
        const double nearSeconds = responseSeconds (near);
        const auto a = Natural::makeRoom (near, nl, nearSeconds, Natural::seed, Natural::earlyPart | Natural::bassPart);
        const auto b = Natural::makeRoom (nearConsole, nl, nearSeconds, Natural::seed, Natural::earlyPart | Natural::bassPart);
        std::vector<float> diff (a[0].size());
        for (size_t i = 0; i < diff.size(); ++i)
            diff[i] = b[0][i] - a[0][i];
        const auto mid = bandFiltered (diff, 500.0, 2000.0, 18);
        int peak = 0;
        for (int i = 1; i < (int) mid.size(); ++i)
            if (std::abs (mid[(size_t) i]) > std::abs (mid[(size_t) peak]))
                peak = i;
        const auto leftEar = [&] (const Natural::Point& from)
        {
            double y[Natural::Head::numHarmonics];
            Natural::Head::harmonics (HeadData::itdOrder, Natural::Head::toward (nl.listener, from), y);
            return Natural::Head::earDelay (0, Natural::Head::leftLead (y, 1.0));
        };
        const double consoleTime = ((image.position - nl.listener).length() - (nl.speakers[0] - nl.listener).length()) / Natural::speedOfSound
                                 + leftEar (image.position) - leftEar (nl.speakers[0]);
        checkRange ("Console, Nearfield: its reflection arrives (ms)", 1000.0 * peak / rate, 1000.0 * consoleTime - 0.15, 1000.0 * consoleTime + 0.15);

        // Its spectrum: everything up to just before the floor's reflection, which the console now shades
        const Natural::Point nearFloor { nl.speakers[0].x, nl.speakers[0].y, -nl.speakers[0].z };
        const double nearFloorTime = ((nearFloor - nl.listener).length() - (nl.speakers[0] - nl.listener).length()) / Natural::speedOfSound;
        const int until = (int) ((nearFloorTime - 0.0003) * rate);
        const auto energy = [&] (double lo, double hi)
        {
            double e = 0.0;
            int count = 0;
            for (double f = lo; f < hi; f *= std::pow (2.0, 1.0 / 24.0), ++count)
            {
                std::complex<double> x;
                for (int i = 0; i < until; ++i)
                    x += (double) diff[(size_t) i] * std::polar (1.0, -2.0 * pi * f * i / rate);
                e += std::norm (x);
            }
            return e / count;
        };

        // Less the ear's own tilt from the reflection's direction, it follows the console's: the
        // reflection's high pass at the limiting frequency, and its scattering in the treble
        double toImage[Natural::Head::numHarmonics], ear[HeadData::numBands];
        Natural::Head::harmonics (HeadData::shOrder, Natural::Head::toward (nl.listener, image.position), toImage);
        Natural::Head::levels (0, toImage, HeadData::shOrder, ear);
        const auto expected = [&] (double lo, double hi, bool withEar)
        {
            double e = 0.0;
            int n = 0;
            for (int k = 0; k < HeadData::numBands; ++k)
                if (HeadData::bandHz[k] >= lo && HeadData::bandHz[k] < hi)
                {
                    const double f = HeadData::bandHz[k], jf2 = (f / image.consoleHz) * (f / image.consoleHz);
                    e += withEar ? std::pow (10.0, ear[k] / 10.0)
                                 : (1.0 - Natural::consoleScattering (f)) * jf2 / (1.0 + jf2);
                    ++n;
                }
            return e / n;
        };
        const double measuredTilt = 10.0 * std::log10 (energy (2000.0, 8000.0) / energy (250.0, 500.0))
                                  - 10.0 * std::log10 (expected (2000.0, 8000.0, true) / expected (250.0, 500.0, true));
        const double modelTilt = 10.0 * std::log10 (expected (2000.0, 8000.0, false) / expected (250.0, 500.0, false));
        checkRange ("Console, Nearfield: its reflection, 2-8 kHz re 250-500 Hz, less the ear's (dB)",
                    measuredTilt, modelTilt - 2.0, modelTilt + 2.0);
        bool later = true;
        for (int i = 0; i < (int) ((consoleTime - 0.002) * rate); ++i)
            later = later && std::abs (diff[(size_t) i]) < 1.0e-6f;
        checkTrue ("Console, Nearfield: nothing changes before its reflection", later);
    }

    // Room EQ: a centered sound's bass at the ear brought toward the direct sound's, the treble left alone
    {
        Settings eq = settings;
        eq.roomEq = 1.0;
        const auto plain = makeNatural (rate, settings), corrected = makeNatural (rate, eq), direct = makeNatural (rate, settings, false);
        const auto centered = [] (const ConvolutionDsp::Matrix& m)
        {
            std::vector<float> c (m[0][0].size());
            for (size_t i = 0; i < c.size(); ++i)
                c[i] = m[0][0][i] + m[1][0][i];
            return c;
        };
        const auto pp = powerSpectrum (centered (plain), 18), pc = powerSpectrum (centered (corrected), 18), pd = powerSpectrum (centered (direct), 18);
        const auto deviation = [&] (const std::vector<double>& p, double lo, double hi)
        {
            double sum = 0.0;
            int count = 0;
            for (double fc = lo; fc < hi; fc *= std::pow (2.0, 1.0 / 6.0))
            {
                double a = 0.0, b = 0.0;
                for (size_t k = 1; k < p.size(); ++k)
                {
                    const double f = (double) k * rate / (2.0 * p.size());
                    if (f >= fc * std::pow (2.0, -1.0 / 12.0) && f < fc * std::pow (2.0, 1.0 / 12.0))
                    {
                        a += p[k];
                        b += pd[k];
                    }
                }
                const double db = 10.0 * std::log10 (a / b);
                sum += db * db;
                ++count;
            }
            return std::sqrt (sum / count);
        };
        const double before = deviation (pp, 30.0, 200.0), after = deviation (pc, 30.0, 200.0);
        checkRange ("Room EQ 100%: the centered bass's deviation from the direct sound's, 30-200 Hz, re without (rms dB ratio)", after / before, 0.0, 0.5);
        checkRange ("Room EQ 100%: the treble, 2-8 kHz (dB change)", std::abs (deviation (pc, 2000.0, 8000.0) - deviation (pp, 2000.0, 8000.0)), 0.0, 0.05);
    }

    // The bass is every reflection, clear whatever the walls' roughness; the diffuse tail starts
    // above the room's Schroeder frequency
    {
        Settings rough = settings, smooth = settings;
        rough.reflections = 0.0;
        smooth.reflections = 1.0;
        const double seconds = responseSeconds (settings);
        const auto a = Natural::makeRoom (rough, l, seconds, Natural::seed, Natural::bassPart);
        const auto b = Natural::makeRoom (smooth, l, seconds, Natural::seed, Natural::bassPart);
        checkTrue ("Natural: the bass the same at Reflections 0% and 100%", a == b);

        const double schroeder = Natural::schroederHz (l, settings.treatment);
        const auto tail = Natural::makeRoom (settings, l, seconds, Natural::seed, Natural::tailPart);
        double below = 0.0, above = 0.0;
        for (int p = 0; p < 4; ++p)
        {
            for (double v : bandFiltered (tail[(size_t) p], 0.5 * schroeder, 0.8 * schroeder, 18))
                below += v * v;
            for (double v : bandFiltered (tail[(size_t) p], 2.0 * schroeder, 3.2 * schroeder, 18))
                above += v * v;
        }
        checkRange ("Natural: the tail below the Schroeder frequency, re an octave above it (dB)", 10.0 * std::log10 (below / above), -300.0, -30.0);
    }

    // The default room, from its surfaces' published absorption: a well-treated control room's decay
    // times (Eyring), and its Schroeder frequency
    {
        const double hz[] = { 31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0 };
        const double expected[] = { 0.79, 0.31, 0.26, 0.28, 0.28, 0.26, 0.24, 0.22 };
        double worst = 0.0;
        for (int i = 0; i < 8; ++i)
            worst = std::max (worst, std::abs (Natural::reverbTime (l, settings.treatment, hz[i]) - expected[i]));
        checkRange ("Natural default room: decay times 31.5 Hz-4 kHz (worst s off)", worst, 0.0, 0.02);
        checkRange ("Natural default room: Schroeder frequency (Hz)", Natural::schroederHz (l, settings.treatment), 94.0, 104.0);
    }

    // The default room is a real control room's: its decay times within the listening guides'
    // tolerance (EBU Tech 3276: 0.25 s x (V / 100 m^3)^(1/3), +-0.05 s from 200 Hz to 4 kHz)
    {
        const double target = 0.25 * std::cbrt (l.volume() / 100.0);
        double worst = 0.0;
        for (double hz : { 250.0, 500.0, 1000.0, 2000.0, 4000.0 })
            worst = std::max (worst, std::abs (Natural::reverbTime (l, settings.treatment, hz) - target));
        checkRange ("Natural default room: decay times 250 Hz-4 kHz against the listening guides' target (worst s off)", worst, 0.0, 0.05);
    }

    {
        Settings tiny = settings;
        tiny.monitors = Monitors::nearfield;
        tiny.widthMeters = Natural::minWidth;
        tiny.lengthMeters = Natural::minLength;
        tiny.distanceMeters = Natural::maxDistance;
        tiny.angleDegrees = 60.0;
        bool inside = true;
        Settings standing = settings;
        standing.monitors = Monitors::nearfield;
        standing.distanceMeters = defaultDistanceMeters[(int) Monitors::nearfield];
        for (const auto& s : { standing, tiny })
        {
            const auto a = Natural::layout (s);
            for (const auto& p : { a.listener, a.speakers[0], a.speakers[1] })
                inside = inside && p.x >= Natural::wallGap - 1e-9 && p.x <= a.width - Natural::wallGap + 1e-9
                                && p.y >= Natural::wallGap - 1e-9 && p.y <= a.length - Natural::wallGap + 1e-9
                                && p.z > 0.0 && p.z < a.height;
        }
        checkTrue ("Natural layout, free-standing speakers: listener and speakers at least 30 cm from every wall", inside);

        // Wider apart than the room: Distance stops, and so do the listener and the speakers
        {
            Settings narrow = standing;
            narrow.distanceMeters = 5.0;
            const auto near = Natural::layout (narrow);
            narrow.distanceMeters = Natural::maxDistance;
            const auto beyond = Natural::layout (narrow);
            checkTrue ("Natural layout, free-standing speakers: past what the width allows, nothing moves",
                       near.distance < 5.0 && std::abs (near.distance - beyond.distance) < 1e-9
                       && (near.listener - beyond.listener).length() < 1e-9 && (near.speakers[0] - beyond.speakers[0]).length() < 1e-9);
        }

        // A large room has space to sit well back, as at the far end of a hall
        Settings far = settings;
        far.monitors = Monitors::midfield;
        far.widthMeters = 12.0;
        far.lengthMeters = 15.0;
        far.heightMeters = 6.0;
        far.distanceMeters = 7.0;
        const auto f = Natural::layout (far);
        checkRange ("Natural layout, large room: 7 m from the speakers, as asked (m)", f.distance, 6.999, 7.001);
        checkTrue ("Natural layout, large room: listener and speakers inside", f.listener.y <= f.length - Natural::wallGap + 1e-9
                   && f.speakers[0].y >= Natural::wallGap - 1e-9 && f.speakers[0].x <= f.width - Natural::wallGap + 1e-9);
        checkRange ("Natural layout, Mains: the default distance kept (m)", l.distance, 2.5 - 1e-9, 2.5 + 1e-9);
        checkRange ("Natural layout: a 3 m distance in the smallest room, shortened (m)", Natural::layout (tiny).distance, 0.5, 1.2);
        checkTrue ("Natural layout: the speakers either side, at the angle",
                   std::abs (std::atan2 (l.speakers[0].x - l.listener.x, l.listener.y - l.speakers[0].y) * 180.0 / pi - 30.0) < 1e-9);
        const auto st = Natural::layout (standing);
        checkTrue ("Natural layout, free-standing speakers: at ear height, the default distance kept",
                   std::abs (st.speakers[0].z - st.listener.z) < 1e-9 && std::abs (st.distance - 1.2) < 1e-9);
    }

    // The same every time; finite at other rates, with the same level by octave
    {
        checkTrue ("Natural: the same responses twice", makeNatural (48000.0, settings) == makeNatural (48000.0, settings));
        const auto at48 = makeNatural (48000.0, settings);
        const auto full96 = makeNatural (rate, settings);
        bool finite = true;
        for (double r : { 44100.0, 192000.0 })
            for (const auto& row : makeNatural (r, settings))
                for (const auto& h : row)
                    finite = finite && std::all_of (h.begin(), h.end(), [] (float v) { return std::isfinite (v); });
        checkTrue ("Natural: finite at 44.1 and 192 kHz", finite);

        double worst = 0.0;
        const auto p48 = powerSpectrum (at48[0][0], 17), p96 = powerSpectrum (full96[0][0], 18);
        const auto bandMean = [] (const std::vector<double>& p, double r, double fc)
        {
            double sum = 0.0;
            int count = 0;
            for (size_t k = 1; k < p.size(); ++k)
            {
                const double f = (double) k * r / (2.0 * p.size());
                if (f >= fc / std::sqrt (2.0) && f < fc * std::sqrt (2.0))
                {
                    sum += p[k];
                    ++count;
                }
            }
            return sum / count;
        };
        for (double fc : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 })
            worst = std::max (worst, std::abs (10.0 * std::log10 (bandMean (p48, 48000.0, fc) / bandMean (p96, rate, fc))));
        checkRange ("Natural: octave levels at 48 kHz against 96 kHz (worst dB)", worst, 0.0, 0.3);
    }
}

//==============================================================================
// Hold Level: on, and in Classic, no gain; off, 6 dB down per doubling of the distance the room allows
void testHoldLevel()
{
    const auto db = [] (const Settings& s) { return 20.0 * std::log10 (outputGain (s)); };
    Settings s;
    s.widthMeters = 8.0;   // wide enough for 5 m
    s.distanceMeters = 5.0;
    s.holdLevel = false;
    checkRange ("Hold Level off, Classic: no gain (dB)", db (s), 0.0, 0.0);
    s.model = Model::natural;
    s.holdLevel = true;
    checkRange ("Hold Level on: no gain at 5 m (dB)", db (s), 0.0, 0.0);
    s.holdLevel = false;
    checkRange ("Hold Level off, Mains: twice the default distance (dB)", db (s), -6.03, -6.01);
    s.distanceMeters = 1.25;
    checkRange ("Hold Level off, Mains: half the default distance (dB)", db (s), 6.01, 6.03);

    double worst = 0.0;
    for (int kind = 0; kind < numMonitors; ++kind)
    {
        s.monitors = (Monitors) kind;
        s.distanceMeters = defaultDistanceMeters[kind];
        worst = std::max (worst, std::abs (db (s)));
    }
    checkRange ("Hold Level off: no gain at each kind's default distance (worst dB)", worst, 0.0, 1.0e-6);

    s.widthMeters = Settings().widthMeters;
    s.monitors = Monitors::nearfield;
    s.distanceMeters = Natural::maxDistance;
    const double allowed = Natural::layout (s).distance;
    checkTrue ("Hold Level off: 10 m doesn't fit the default room", allowed < 6.0);
    checkRange ("Hold Level off: the gain is for the distance that fits (dB off)",
                db (s) - 20.0 * std::log10 (defaultDistanceMeters[(int) Monitors::nearfield] / allowed), -1.0e-6, 1.0e-6);
}

//==============================================================================
// Played by the engine: an impulse on the left gives LL on the left and LR on the right
void testEngine()
{
    const double rate = 48000.0;
    const auto m = makeClassic (rate);
    ConvolutionDsp::Engine engine (m, 2, false, rate, 1.0);
    const int n = (int) m[0][0].size();
    std::vector<float> inL ((size_t) n, 0.0f), inR ((size_t) n, 0.0f), outL ((size_t) n), outR ((size_t) n);
    inL[0] = 1.0f;
    const float* in[2] = { inL.data(), inR.data() };
    float* out[2] = { outL.data(), outR.data() };
    for (int pos = 0; pos < n; pos += 512)
    {
        const int len = std::min (512, n - pos);
        const float* i2[2] = { in[0] + pos, in[1] + pos };
        float* o2[2] = { out[0] + pos, out[1] + pos };
        engine.process (i2, o2, len);
    }
    double err = 0.0;
    for (int i = 0; i < n; ++i)
        err = std::max ({ err, (double) std::abs (outL[(size_t) i] - m[0][0][(size_t) i]), (double) std::abs (outR[(size_t) i] - m[0][1][(size_t) i]) });
    checkRange ("Engine: impulse on the left gives LL on the left, LR on the right (max error)", err, 0.0, 1.0e-5);
}

//==============================================================================
void testCost()
{
    for (double rate : { 48000.0, 96000.0, 192000.0 })
    {
        const auto start = std::chrono::steady_clock::now();
        const auto m = makeClassic (rate);
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        char name[160];
        std::snprintf (name, sizeof name, "Time to make the responses at %.0f Hz (sanitized build, s)", rate);
        checkCost (name, seconds, 0.0, 1.0);
    }

    // A bare room takes far longer: given up on when asked, with nothing made
    {
        Settings bare;
        bare.model = Model::natural;
        bare.treatment = 0.0;
        const auto start = std::chrono::steady_clock::now();
        const auto due = start + std::chrono::milliseconds (100);
        const auto m = makeResponses (48000.0, bare, [due] { return std::chrono::steady_clock::now() > due; });
        checkTrue ("A bare room given up on: nothing made", m[0][0].empty());
        checkCost ("A bare room given up on after 0.1 s: over by then (sanitized build, s)",
                   std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count(), 0.0, 2.5);
    }
}
}

int main()
{
    testClassicMatchesReference();
    testDirectAndReflections();
    testAmbienceGenerator();
    testRatesAndDeterminism();
    testSettings();
    testHead();
    testNatural();
    testHoldLevel();
    testEngine();
    testCost();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) FAILED\n", failures);
        return 1;
    }
    std::printf ("\nAll speaker emulation DSP checks passed\n");
    return 0;
}
