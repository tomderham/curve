// Checks the Compressor node's two tube models, Variable-Mu and Tube Opto: their curves, timing,
// distortion and response against the circuits' figures; what the controls do, without clicks; and
// links, extremes, aliasing and cost.
// Build and run: tests/tube-compressors/run.sh

#include "../../Source/Plugins/TubeCompressors.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <vector>

using namespace CompressorDsp;
using cd = std::complex<double>;

namespace
{
int failures = 0;
constexpr double pi = 3.14159265358979323846;
double rate = 48000.0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-70s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

double dbOf (double x)   { return 20.0 * std::log10 (std::max (x, 1e-15)); }
double gainFor (double db) { return std::pow (10.0, db / 20.0); }

std::vector<float> sine (double hz, double amplitude, double seconds)
{
    std::vector<float> v ((size_t) (seconds * rate));
    for (size_t n = 0; n < v.size(); ++n)
        v[n] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) n / rate));
    return v;
}

using Signals = std::vector<std::vector<float>>;

/** Runs channels in blocks of 64, with a change of the controls before each. */
template <typename Model, typename Controls>
void run (Model& model, Signals& s, Controls c, const std::function<void (int, Controls&)>& change = {})
{
    model.setControls (c);
    model.reset();
    const int length = (int) s[0].size();
    std::vector<float*> p (s.size());
    for (int start = 0, block = 0; start < length; start += 64, ++block)
    {
        if (change)
        {
            change (block, c);
            model.setControls (c);
        }
        for (size_t k = 0; k < s.size(); ++k)
            p[k] = s[k].data() + start;
        model.process (p.data(), (int) s.size(), std::min (64, length - start));
    }
}

template <typename Model, typename Controls>
std::vector<float> runOne (Model& model, std::vector<float> x, Controls c, const std::function<void (int, Controls&)>& change = {})
{
    Signals s { std::move (x) };
    run (model, s, c, change);
    return s[0];
}

/** The level at hz over the last seconds, as an amplitude. */
double levelAt (const std::vector<float>& x, double hz, double seconds = 0.2)
{
    const size_t cycles = (size_t) std::floor (seconds * hz), length = (size_t) std::lround ((double) cycles * rate / hz), start = x.size() - length;
    cd sum = 0.0;
    for (size_t n = start; n < x.size(); ++n)
        sum += (double) x[n] * std::polar (1.0, -2.0 * pi * hz * (double) n / rate);
    return 2.0 * std::abs (sum) / (double) length;
}

/** The sharpest corner in the last part: a click stands far over a low tone's own. */
double sharpest (const std::vector<float>& x, size_t from)
{
    double most = 0.0;
    for (size_t k = from + 4; k < x.size(); ++k)
        most = std::max (most, std::abs (x[k] - 4.0 * x[k - 1] + 6.0 * x[k - 2] - 4.0 * x[k - 3] + x[k - 4]));
    return dbOf (most / 16.0);
}

/** The loudest of a tone's harmonics that folded back from above Nyquist, against the tone. */
double aliasing (const std::vector<float>& x, int bin)
{
    constexpr int size = 16384;
    std::vector<double> w (size);
    for (int k = 0; k < size; ++k)
    {
        const double a = 2.0 * pi * k / size;
        w[(size_t) k] = (0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2 * a) - 0.01168 * std::cos (3 * a)) * x[x.size() - size + (size_t) k];
    }
    const auto at = [&w] (int b)
    {
        cd sum = 0.0, turn = 1.0;
        const cd step = std::polar (1.0, -2.0 * pi * b / size);
        for (double v : w) { sum += v * turn; turn *= step; }
        return std::abs (sum);
    };
    double most = 0.0;
    for (int h = size / 2 / bin + 1; h < 60; ++h)
    {
        int b = (int) ((long) h * bin % size);
        b = b > size / 2 ? size - b : b;
        // Just under Nyquist the filters let some through, unheard
        if (b < 8 || b > 20000.0 * size / rate || b % bin < 5 || b % bin > bin - 5)
            continue;
        most = std::max (most, at (b));
    }
    return dbOf (most / at (bin));
}

template <typename Model, typename Controls>
double steady (Model& model, Controls c, double inDb, double seconds, double hz = 1000.0)
{
    return dbOf (levelAt (runOne (model, sine (hz, gainFor (inDb), seconds), c), hz)) - inDb;
}
}

int main()
{
    VariableMuModel mu;
    TubeOptoModel opto;
    mu.prepare (rate, 2);
    opto.prepare (rate, 2);
    using MuC = VariableMuControls;
    using OptoC = TubeOptoControls;

    //==========================================================================
    std::printf ("Variable-Mu\n");
    {
        MuC fast; fast.recovery = 0; fast.doubled = false;
        const double quiet = steady (mu, fast, -60.0, 0.5);
        checkRange ("Quiet gain at 1 kHz (dB)", quiet, 6.5, 8.0);
        checkRange ("Starts to turn down at about -31 dBFS: change at -34 (dB)", steady (mu, fast, -34.0, 1.0) - quiet, -0.05, 0.05);
        checkRange ("  change at -26 dBFS (dB)", steady (mu, fast, -26.0, 1.0) - quiet, -4.2, -2.5);
        checkRange ("  change at -10 dBFS (dB)", steady (mu, fast, -10.0, 1.0) - quiet, -15.5, -13.0);
        checkRange ("  the meter against it (dB apart)", mu.gainReductionDb() + (steady (mu, fast, -10.0, 1.0) - quiet), -1.0, 1.0);

        for (double hz : { 50.0, 10000.0 })
        {
            char text[96];
            std::snprintf (text, sizeof text, "Response at %.0f Hz, quiet, against 1 kHz (dB)", hz);
            checkRange (text, steady (mu, fast, -60.0, 0.6, hz) - quiet, -1.5, 1.5);
        }

        // A loud second, then a quiet tone: how far the gain has come back after a time
        const auto recovered = [&] (MuC c, double after)
        {
            auto x = sine (1000.0, 0.5, 1.0 + after);
            for (size_t n = (size_t) rate; n < x.size(); ++n)
                x[n] *= 0.002f;
            return dbOf (levelAt (runOne (mu, x, c), 1000.0, 0.02)) - dbOf (0.001) - quiet;
        };
        MuC slow = fast; slow.recovery = 2;
        MuC medium = fast; medium.recovery = 1;
        const double f = recovered (fast, 1.0), m = recovered (medium, 1.0), s = recovered (slow, 1.0);
        checkRange ("A second after a loud one, Fast: still down (dB)", f, -13.0, -8.0);
        checkRange ("  Medium: further down than Fast (dB)", f - m, 2.0, 8.0);
        checkRange ("  Slow: further down than Medium (dB)", m - s, 1.0, 8.0);
        MuC doubled = medium; doubled.doubled = true;
        checkRange ("  Double after a brief sound: sooner back than Single (dB)", recovered (doubled, 1.0) - m, 1.0, 12.0);

        // The second harmonic comes from an output stage out of balance; the third doesn't care
        MuC level = medium; level.inputDb = -6.0;
        const auto harmonic = [&] (double balance, int h)
        {
            MuC c = level; c.balance = balance;
            const auto y = runOne (mu, sine (100.0, 0.25, 1.5), c);
            return dbOf (levelAt (y, 100.0 * h) / levelAt (y, 100.0));
        };
        checkRange ("Balance 0: second harmonic at 100 Hz (dB)", harmonic (0.0, 2), -200.0, -80.0);
        checkRange ("Balance 50%: second harmonic (dB)", harmonic (0.5, 2), -56.0, -44.0);
        checkRange ("Balance 100%: second harmonic (dB)", harmonic (1.0, 2), -50.0, -38.0);
        checkRange ("Balance 100%: change of the third harmonic (dB)", harmonic (1.0, 3) - harmonic (0.0, 3), -1.5, 1.5);

        MuC louder = medium; louder.outputDb = 6.0;
        checkRange ("Output 6 dB up: change (dB)", steady (mu, louder, -40.0, 0.5) - steady (mu, medium, -40.0, 0.5), 5.95, 6.05);
        checkRange ("Samples the solver gave up on", (double) mu.unsettled(), 0.0, 0.0);
    }

    //==========================================================================
    std::printf ("\nTube Opto\n");
    {
        OptoC c; c.thresholdDb = -24.0; c.gainDb = 0.0;
        const double quiet = steady (opto, c, -70.0, 0.4);
        checkRange ("Gain 0 dB: quiet gain at 1 kHz (dB)", quiet, -0.1, 0.1);
        for (double t : { -40.0, -24.0, -10.0 })
        {
            OptoC k = c; k.thresholdDb = t;
            char text[96];
            std::snprintf (text, sizeof text, "Threshold %.0f dBFS: a tone at that level is turned down (dB)", t);
            checkRange (text, steady (opto, k, -70.0, 0.4) - steady (opto, k, t, 0.8), 0.8, 1.2);
        }

        // The ratio, over the 12 dB from 24 dB past the threshold
        const auto ratio = [&] (double r)
        {
            OptoC k = c; k.thresholdDb = -44.0; k.ratio = r;
            return 12.0 / (12.0 + steady (opto, k, -8.0, 0.8) - steady (opto, k, -20.0, 0.8));
        };
        const double low = ratio (2.0), mid = ratio (6.0), high = ratio (10.0);
        checkRange ("Ratio 2: measured, 24 to 36 dB past the threshold", low, 1.7, 2.5);
        checkRange ("Ratio 6: measured", mid, low * 1.2, 7.0);
        checkRange ("Ratio 10: measured", high, mid * 1.2, 14.0);

        OptoC louder = c; louder.gainDb = 12.0;
        checkRange ("Gain 12 dB: change (dB)", steady (opto, louder, -60.0, 0.4) - quiet, 11.9, 12.1);
        for (double hz : { 50.0, 10000.0 })
        {
            char text[96];
            std::snprintf (text, sizeof text, "Response at %.0f Hz, quiet, against 1 kHz (dB)", hz);
            checkRange (text, steady (opto, c, -60.0, 0.6, hz) - quiet, -1.0, 1.0);
        }

        // The meter's figure against the gain itself
        OptoC deep = c; deep.thresholdDb = -44.0;
        const double down = steady (opto, deep, -70.0, 0.4) - steady (opto, deep, -12.0, 0.8);
        checkRange ("Meter, against about 20 dB of reduction (dB apart)", opto.gainReductionDb() - down, -0.7, 0.7);

        // The time the gain takes, down and back up: 63% of the way
        const auto times = [&] (OptoC k, double& attackMs, double& releaseMs)
        {
            const double hz = 4000.0;
            const size_t lead = (size_t) (0.3 * rate), loud = (size_t) (1.5 * rate), tail = (size_t) (4.0 * rate);
            std::vector<float> x (lead + loud + tail);
            for (size_t n = 0; n < x.size(); ++n)
                x[n] = (float) ((n >= lead && n < lead + loud ? 0.3 : 0.01) * std::sin (2.0 * pi * hz * (double) n / rate));
            const auto y = runOne (opto, x, k);
            const auto gain = [&] (size_t n)   // over ten cycles, windowed, as the change of gain also moves the lows
            {
                cd a = 0.0, b = 0.0;
                for (size_t q = 0; q < 120; ++q)
                {
                    const cd w = (1.0 - std::cos (2.0 * pi * (double) q / 120.0)) * std::polar (1.0, -2.0 * pi * hz * (double) q / rate);
                    a += (double) x[n + q] * w;
                    b += (double) y[n + q] * w;
                }
                return dbOf (std::abs (b) / std::abs (a));
            };
            const double open = gain (lead - 480), held = gain (lead + loud - 480);
            size_t n = lead + 12;
            while (n < lead + loud && gain (n) > open + 0.63 * (held - open)) n += 12;
            attackMs = 1000.0 * (double) (n - lead) / rate;
            n = lead + loud + 24;
            while (n + 132 < x.size() && gain (n) < held + 0.63 * (open - held)) n += 12;
            releaseMs = 1000.0 * (double) (n - lead - loud) / rate;
        };
        double a = 0, r = 0, a2 = 0, r2 = 0, a3 = 0, r3 = 0;
        OptoC k = c; k.thresholdDb = -30.0;
        times (k, a, r);
        checkRange ("Fixed: attack (ms)", a, 0.2, 4.0);
        checkRange ("Fixed: release (ms)", r, 2.0, 20.0);
        k.timing = OptoC::manual; k.attack = 0.0; k.release = 0.0;
        times (k, a2, r2);
        k.attack = 1.0; k.release = 0.5;
        times (k, a3, r3);
        checkRange ("Manual, Attack 0 to 100%: this much longer (ms)", a3 - a2, 30.0, 600.0);
        checkRange ("Manual, Release 0 to 50%: this much longer (ms)", r3 - r2, 40.0, 4000.0);
        k.timing = OptoC::both; k.attack = 1.0;
        times (k, a2, r2);
        checkRange ("Both: attack as Fixed (times)", a2 / a, 0.7, 1.5);
        checkRange ("Both: release as Manual (times)", r2 / r3, 0.5, 1.5);
        checkRange ("Samples the solver gave up on", (double) opto.unsettled(), 0.0, 0.0);
    }

    //==========================================================================
    std::printf ("\nControls moved with a tone playing: no clicks\n");
    {
        const auto tone = sine (110.0, 0.25, 1.5);
        const size_t from = (size_t) (0.3 * rate);
        const auto on = [] (int block, int count) { return (block / 150) % count; };   // every 0.2 s
        const auto check = [&] (const char* name, auto& model, auto c, auto change, double most)
        {
            using C = decltype (c);
            checkRange (name, sharpest (runOne (model, tone, c, std::function<void (int, C&)> (change)), from), -200.0, most);
        };
        check ("Variable-Mu Input 0 to 12 dB, sharpest corner (dBFS)", mu, MuC {}, [&] (int b, MuC& c) { c.inputDb = 12.0 * on (b, 2); }, -80.0);
        check ("Variable-Mu Recovery (dBFS)", mu, MuC {}, [&] (int b, MuC& c) { c.recovery = on (b, 3); }, -90.0);
        check ("Variable-Mu Double (dBFS)", mu, MuC {}, [&] (int b, MuC& c) { c.doubled = on (b, 2) == 0; }, -90.0);
        check ("Variable-Mu Balance 0 to 100% (dBFS)", mu, MuC {}, [&] (int b, MuC& c) { c.balance = on (b, 2); }, -80.0);
        check ("Tube Opto Threshold -50 to -30 dBFS (dBFS)", opto, OptoC {}, [&] (int b, OptoC& c) { c.thresholdDb = on (b, 2) ? -50.0 : -30.0; }, -80.0);
        check ("Tube Opto Ratio 2 to 10 (dBFS)", opto, OptoC {}, [&] (int b, OptoC& c) { c.ratio = on (b, 2) ? 10.0 : 2.0; }, -80.0);
        check ("Tube Opto Timing (dBFS)", opto, OptoC {}, [&] (int b, OptoC& c) { c.timing = on (b, 3); }, -80.0);
        check ("Tube Opto Gain 0 to 20 dB (dBFS)", opto, OptoC {}, [&] (int b, OptoC& c) { c.gainDb = 20.0 * on (b, 2); }, -60.0);
    }

    //==========================================================================
    std::printf ("\nBoth models\n");
    {
        const auto both = [&] (const char* name, auto& model, auto c)
        {
            char text[96];
            c.link = true;
            Signals s { sine (1000.0, 0.5, 2.0), sine (1000.0, 0.02, 2.0) };
            run (model, s, c);
            std::snprintf (text, sizeof text, "%s linked: loud left and quiet right get the same gain (dB apart)", name);
            checkRange (text, std::abs (dbOf (levelAt (s[0], 1000.0) / 0.5) - dbOf (levelAt (s[1], 1000.0) / 0.02)), 0.0, 0.5);
            c.link = false;
            s = { sine (1000.0, 0.5, 2.0), sine (1000.0, 0.02, 2.0) };
            run (model, s, c);
            std::snprintf (text, sizeof text, "%s unlinked: the quiet right is turned down less (dB apart)", name);
            checkRange (text, dbOf (levelAt (s[1], 1000.0) / 0.02) - dbOf (levelAt (s[0], 1000.0) / 0.5), 3.0, 60.0);

            // Two equal channels run as one; parting and coming together again must not be heard
            c.link = true;
            s = { sine (110.0, 0.25, 3.0), {} };
            s[1] = s[0];
            const auto alone = runOne (model, s[0], c);
            const size_t apart = (size_t) rate, together = (size_t) (1.2 * rate);
            for (size_t n = apart; n < together; ++n)
                s[1][n] += (float) (0.02 * std::sin (2.0 * pi * 300.0 * (double) (n - apart) / rate));
            run (model, s, c);
            double before = 0.0;
            for (size_t n = 0; n < apart; ++n)
                before = std::max (before, (double) std::max (std::abs (s[0][n] - alone[n]), std::abs (s[1][n] - alone[n])));
            std::snprintf (text, sizeof text, "%s: two equal channels against one alone", name);
            checkRange (text, before, 0.0, 0.0);
            std::snprintf (text, sizeof text, "%s: parted, then equal again: sharpest corner (dBFS)", name);
            checkRange (text, std::max (sharpest (s[0], together + 200), sharpest (s[1], together + 200)), -200.0, -90.0);

            // Bad input, 24 dB over full scale
            auto nasty = sine (1000.0, 16.0, 3.0);
            nasty[100] = std::numeric_limits<float>::quiet_NaN();
            nasty[200] = std::numeric_limits<float>::infinity();
            nasty[300] = -std::numeric_limits<float>::infinity();
            std::fill (nasty.begin() + (long) rate, nasty.end(), 0.0f);
            const auto y = runOne (model, nasty, c);
            double peak = 0.0, tail = 0.0;
            for (size_t n = 0; n < y.size(); ++n)
            {
                peak = std::isfinite (y[n]) ? std::max (peak, (double) std::abs (y[n])) : 1e9;
                if (n > (size_t) (2.5 * rate))
                    tail = std::max (tail, (double) std::abs (y[n]));
            }
            std::snprintf (text, sizeof text, "%s: +24 dBFS with NaN and infinities, peak out", name);
            checkRange (text, peak, 0.0, 6.0);
            std::snprintf (text, sizeof text, "%s: 1.5 s of silence after, peak", name);
            checkRange (text, tail, 0.0, 1e-3);

            // What aliases, for a tone at -6 dBFS
            for (int bin : { 1707, 3072 })
            {
                const double hz = bin * rate / 16384.0;
                std::snprintf (text, sizeof text, "%s: aliasing of %.0f Hz at -6 dBFS (dB)", name, hz);
                checkRange (text, aliasing (runOne (model, sine (hz, 0.5, 1.0), c), bin), -300.0, -85.0);
            }
        };
        both ("Variable-Mu", mu, MuC {});
        both ("Tube Opto", opto, OptoC {});
    }

    //==========================================================================
    std::printf ("\nSample rates\n");
    {
        const double muHere = steady (mu, MuC {}, -12.0, 1.0), optoHere = steady (opto, OptoC {}, -12.0, 0.6);
        for (double r : { 24000.0, 44100.0, 96000.0, 192000.0 })
        {
            rate = r;
            mu.prepare (rate, 1);
            opto.prepare (rate, 1);
            char text[96];
            std::snprintf (text, sizeof text, "%.1f kHz: Variable-Mu's gain at -12 dBFS against 48 kHz (dB)", r / 1000.0);
            checkRange (text, steady (mu, MuC {}, -12.0, 1.0) - muHere, -0.05, 0.05);
            std::snprintf (text, sizeof text, "%.1f kHz: Tube Opto's (dB)", r / 1000.0);
            checkRange (text, steady (opto, OptoC {}, -12.0, 0.6) - optoHere, -0.05, 0.05);
        }

        // The circuits run at 192 kHz for both rates, so all that differs is the oversampling's delay
        const auto secondsLate = [&] (auto& model, auto c, double r)
        {
            rate = r;
            model.prepare (rate, 1);
            const auto x = sine (1000.0, 0.01, 1.0);
            const auto y = runOne (model, x, c);
            double re = 0.0, im = 0.0;
            for (size_t n = x.size() / 2; n < x.size(); ++n)
            {
                const double w = 2.0 * 3.14159265358979 * 1000.0 * (double) n / rate;
                re += y[n] * std::sin (w);
                im += y[n] * std::cos (w);
            }
            return -std::atan2 (im, re) / (2.0 * 3.14159265358979 * 1000.0);
        };
        const auto samplesLate = [&] (auto& model, auto c)
        {
            const double here = secondsLate (model, c, 48000.0), there = secondsLate (model, c, 96000.0);
            return 96000.0 * (there - here) + 2.0 * 4.12;
        };
        checkRange ("Variable-Mu's latency at 96 kHz (samples)", samplesLate (mu, MuC {}), 3.7, 4.4);
        checkRange ("Tube Opto's", samplesLate (opto, OptoC {}), 3.7, 4.4);
        rate = 48000.0;
    }

    //==========================================================================
    std::printf ("\nCost, one channel at 48 kHz\n");
    {
        mu.prepare (rate, 1);
        opto.prepare (rate, 1);
        const auto cost = [&] (const char* name, auto& model, auto c)
        {
            const auto x = sine (220.0, 0.4, 1.0);
            const auto start = std::chrono::steady_clock::now();
            runOne (model, x, c);
            const double ns = std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - start).count() / (double) x.size();
            std::printf ("     %-70s %10.1f (sanitized)\n", name, ns);
        };
        cost ("Variable-Mu, ns per sample", mu, MuC {});
        cost ("Tube Opto, ns per sample", opto, OptoC {});
    }

    std::printf ("\n%s\n", failures == 0 ? "All checks passed" : "SOME CHECKS FAILED");
    return failures == 0 ? 0 : 1;
}
