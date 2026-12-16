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
}
}

int main()
{
    testClassicMatchesReference();
    testDirectAndReflections();
    testAmbienceGenerator();
    testRatesAndDeterminism();
    testSettings();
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
