// Checks the Headphone Crossfeed's processing. Classic against a reference response at 44.1, 48 and
// 96 kHz, path by path and band by band, up to Nyquist; Amount: 0% bit for bit, 100% the full crossfeed,
// the mono sum flat at every setting, and the legacy curve for old presets; stability and DC gain at every
// rate from 22.05 to 384 kHz; block sizes don't change the result; Amount glides; reset; silence and
// denormals; and the cost. Build and run: tests/crossfeed-dsp/run.sh

#include "../../Source/Plugins/CrossfeedDsp.h"
#include "crossfeed_reference.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace CrossfeedDsp;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-72s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-72s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

void checkTrue (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

double db (double amplitude) { return 20.0 * std::log10 (std::max (amplitude, 1e-30)); }

struct Stereo { std::vector<float> left, right; };

/** The two outputs for an impulse on the left input (or on both, for a centered sound). */
Stereo impulse (double rate, double amount, bool legacy = false, bool centered = false, int length = 16384,
                Settings settings = {})
{
    Crossfeed x;
    x.setLegacyAmount (legacy);
    x.setSettingsImmediately (settings);
    x.prepare (rate);
    x.setAmountImmediately (amount);
    Stereo s { std::vector<float> ((size_t) length, 0.0f), std::vector<float> ((size_t) length, 0.0f) };
    s.left[0] = 1.0f;
    if (centered)
        s.right[0] = 1.0f;
    x.process (s.left.data(), s.right.data(), length);
    return s;
}

std::complex<double> response (const std::vector<float>& h, double rate, double hz)
{
    std::complex<double> sum = 0.0;
    const double w = -2.0 * pi * hz / rate;
    for (size_t n = 0; n < h.size(); ++n)
        sum += (double) h[n] * std::polar (1.0, w * (double) n);
    return sum;
}

Stereo noise (double rate, double seconds, unsigned seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> gauss (0.0f, 0.1f);
    const auto n = (size_t) (seconds * rate);
    Stereo s { std::vector<float> (n), std::vector<float> (n) };
    for (size_t i = 0; i < n; ++i)
    {
        s.left[i] = gauss (rng);
        s.right[i] = gauss (rng);
    }
    return s;
}

//==============================================================================
// Classic against the reference response, up to Nyquist. The limits are the fit's error plus
// 2 dB, in dB re full scale: the complex difference, so level and phase together.
void testClassicMatchesReference()
{
    struct Band { double low, high; };
    const Band bands[] = { { 20.0, 2000.0 }, { 2000.0, 5000.0 }, { 5000.0, 10000.0 }, { 10000.0, 20000.0 }, { 20000.0, 1.0e9 } };
    const double directLimit[3][5] = { { -39.8, -38.2, -38.8, -41.3, -40.0 },     // 96 kHz
                                       { -46.5, -43.1, -43.1, -44.3, -43.8 },     // 48 kHz
                                       { -46.5, -42.8, -43.1, -44.4, -43.6 } };   // 44.1 kHz
    const double crossLimit = -44.5;

    int t = 0;
    for (const auto& table : CrossfeedReference::tables)
    {
        const double rate = table.sampleRate;
        const auto out = impulse (rate, 1.0);
        double directErr[5] = { 0, 0, 0, 0, 0 }, crossErr = 0.0;
        double directLevel = 0.0, crossLevel = 0.0, crossPhase = 0.0;

        for (const auto& p : table.points)
        {
            const std::complex<double> dRef (p.dRe, p.dIm), cRef (p.cRe, p.cIm);
            const auto d = response (out.left, rate, p.hz), c = response (out.right, rate, p.hz);

            for (int b = 0; b < 5; ++b)
                if (p.hz >= bands[b].low && p.hz < bands[b].high)
                    directErr[b] = std::max (directErr[b], std::abs (d - dRef));
            crossErr = std::max (crossErr, std::abs (c - cRef));

            if (p.hz < 5000.0)
                directLevel = std::max (directLevel, std::abs (db (std::abs (d)) - db (std::abs (dRef))));
            if (p.hz < 2000.0)
            {
                crossLevel = std::max (crossLevel, std::abs (db (std::abs (c)) - db (std::abs (cRef))));
                crossPhase = std::max (crossPhase, std::abs (std::arg (c / cRef)) * 180.0 / pi);
            }
        }

        char name[128];
        for (int b = 0; b < 5; ++b)
        {
            if (b < 4)
                std::snprintf (name, sizeof name, "Classic at %.0f Hz: same ear, %.0f-%.0f Hz, error (dB re full scale)", rate, bands[b].low, bands[b].high);
            else
                std::snprintf (name, sizeof name, "Classic at %.0f Hz: same ear, 20 kHz to Nyquist, error (dB re full scale)", rate);
            checkRange (name, db (directErr[b]), -200.0, directLimit[t][b]);
        }
        std::snprintf (name, sizeof name, "Classic at %.0f Hz: opposite ear, 20 Hz to Nyquist, error (dB re full scale)", rate);
        checkRange (name, db (crossErr), -200.0, crossLimit);
        std::snprintf (name, sizeof name, "Classic at %.0f Hz: same ear's level below 5 kHz, worst difference (dB)", rate);
        checkRange (name, directLevel, 0.0, 0.1);
        std::snprintf (name, sizeof name, "Classic at %.0f Hz: opposite ear's level below 2 kHz, worst difference (dB)", rate);
        checkRange (name, crossLevel, 0.0, 0.08);
        std::snprintf (name, sizeof name, "Classic at %.0f Hz: opposite ear's phase below 2 kHz, worst difference (degrees)", rate);
        checkRange (name, crossPhase, 0.0, 1.0);
        ++t;
    }
}

//==============================================================================
void testAmount()
{
    const double rate = 48000.0;

    // 0%: the input, bit for bit
    {
        auto in = noise (rate, 0.5, 3);
        auto out = in;
        Crossfeed x;
        x.prepare (rate);
        x.setAmountImmediately (0.0);
        x.process (out.left.data(), out.right.data(), (int) out.left.size());
        checkTrue ("Amount 0%: the output is the input, bit for bit", out.left == in.left && out.right == in.right);
    }

    // 100%, either curve: the full crossfeed
    {
        const auto fixed = impulse (rate, 1.0), legacy = impulse (rate, 1.0, true);
        double diff = 0.0;
        for (size_t i = 0; i < fixed.left.size(); ++i)
            diff = std::max ({ diff, (double) std::abs (fixed.left[i] - legacy.left[i]), (double) std::abs (fixed.right[i] - legacy.right[i]) });
        checkRange ("Amount 100%: the fixed and the legacy curve are the same (max difference)", diff, 0.0, 1.0e-6);
    }

    // The mono sum (a centered sound) is flat at every Amount: within Classic's own +-0.6 dB
    for (double amount : { 0.0, 0.25, 0.5, 0.75, 1.0 })
    {
        const auto out = impulse (rate, amount, false, true);
        double worst = 0.0;
        for (double hz = 20.0; hz <= 20000.0; hz *= 1.05)
            worst = std::max (worst, std::abs (db (std::abs (response (out.left, rate, hz)))));
        char name[128];
        std::snprintf (name, sizeof name, "Amount %.0f%%: a centered sound's level, worst deviation 20 Hz-20 kHz (dB)", amount * 100.0);
        checkRange (name, worst, 0.0, 0.65);
    }

    // The legacy curve at 0% keeps D's bass shelf, as old presets had it
    {
        const auto out = impulse (rate, 0.0, true);
        checkRange ("Legacy curve, Amount 0%: same ear at 50 Hz (dB)", db (std::abs (response (out.left, rate, 50.0))), -5.1, -4.7);
        checkRange ("Legacy curve, Amount 0%: same ear at 10 kHz (dB)", db (std::abs (response (out.left, rate, 10000.0))), -0.1, 0.1);
        double opposite = 0.0;
        for (float v : out.right)
            opposite = std::max (opposite, (double) std::abs (v));
        checkRange ("Legacy curve, Amount 0%: nothing reaches the opposite ear", opposite, 0.0, 0.0);
    }

    // Amount glides over 50 ms, then holds
    {
        Crossfeed x;
        x.prepare (rate);
        x.setAmountImmediately (0.0);
        x.setAmount (1.0);
        std::vector<float> l (1200, 0.0f), r (1200, 0.0f);
        x.process (l.data(), r.data(), 1200);
        checkRange ("Amount glide: halfway through 50 ms", x.getAmount(), 0.49, 0.51);
        x.process (l.data(), r.data(), 1200);
        checkRange ("Amount glide: at 50 ms", x.getAmount(), 1.0, 1.0);
    }
}

//==============================================================================
// Natural against its definition, R from the sections it's built of and an exact delay: D = 1/(1+R),
// C = R/(1+R). Then what the definition promises: a centered sound passes untouched, the delay between
// the ears is the head's for the angle, and a sound on one side gets at most +1.5 dB anywhere.
void testNatural()
{
    for (double rate : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        for (double angle : { 15.0, 30.0, 45.0, 60.0 })
        {
            const Settings settings { Model::natural, angle };
            const auto out = impulse (rate, 1.0, false, false, 16384, settings);
            const auto centered = impulse (rate, 1.0, false, true, 16384, settings);

            const auto shelf = Section::firstOrder (Natural::shelf (angle), rate);
            const double delay = Natural::delaySeconds (angle);
            double defError = 0.0, maxD = -1e9, itdError = 0.0, ild200 = 0.0, ild4k = 0.0;
            for (double hz = 20.0; hz < std::min (20000.0, 0.45 * rate); hz *= 1.02)
            {
                const double w = 2.0 * pi * hz / rate;
                const auto z1 = std::polar (1.0, -w);
                const auto g = (shelf.b0 + shelf.b1 * z1) / (1.0 + shelf.a1 * z1);
                const auto r = g * g * std::polar (1.0, -2.0 * pi * hz * delay);
                const auto dRef = 1.0 / (1.0 + r), cRef = r / (1.0 + r);
                const auto d = response (out.left, rate, hz), c = response (out.right, rate, hz);
                if (hz < std::min (10000.0, 0.2 * rate))
                    defError = std::max ({ defError, std::abs (d - dRef), std::abs (c - cRef) });
                maxD = std::max (maxD, db (std::abs (d)));
                if (std::abs (hz - 100.0) < 1.0)
                    itdError = std::abs (-std::arg (c / d) / (2.0 * pi * hz) / Natural::interauralDelay (angle) - 1.0);
                if (std::abs (hz - 200.0) < 2.0)
                    ild200 = db (std::abs (d / c));
                if (std::abs (hz - 4000.0) < 40.0)
                    ild4k = db (std::abs (d / c));
            }

            double centerError = 0.0;
            for (size_t i = 0; i < centered.left.size(); ++i)
                centerError = std::max ({ centerError, std::abs (centered.left[i] - (i == 0 ? 1.0 : 0.0)),
                                          std::abs (centered.right[i] - (i == 0 ? 1.0 : 0.0)) });

            char name[160];
            std::snprintf (name, sizeof name, "Natural %.0f deg, %.0f Hz: matches its definition below 10 kHz (dB re 1)", angle, rate);
            checkRange (name, db (defError), -300.0, -40.0);
            std::snprintf (name, sizeof name, "Natural %.0f deg, %.0f Hz: a centered impulse passes untouched (dB)", angle, rate);
            checkRange (name, db (centerError), -700.0, -120.0);
            std::snprintf (name, sizeof name, "Natural %.0f deg, %.0f Hz: delay between the ears at 100 Hz, error", angle, rate);
            checkRange (name, itdError, 0.0, 0.03);
            std::snprintf (name, sizeof name, "Natural %.0f deg, %.0f Hz: one side's same-ear peak (dB)", angle, rate);
            checkRange (name, maxD, -6.1, 1.5);
            std::snprintf (name, sizeof name, "Natural %.0f deg, %.0f Hz: level between the ears at 200 Hz (dB)", angle, rate);
            checkRange (name, ild200, 0.0, 1.5);
            if (rate >= 44100.0)
            {
                std::snprintf (name, sizeof name, "Natural %.0f deg, %.0f Hz: level between the ears at 4 kHz (dB)", angle, rate);
                checkRange (name, ild4k, 14.0, 23.0);
            }
        }

    // Amount: a centered sound stays untouched at every setting
    {
        const Settings settings { Model::natural, 40.0 };
        const auto out = impulse (48000.0, 0.37, false, true, 4096, settings);
        double error = 0.0;
        for (size_t i = 0; i < out.left.size(); ++i)
            error = std::max (error, (double) std::abs (out.left[i] - (i == 0 ? 1.0f : 0.0f)));
        checkRange ("Natural at 37%: a centered impulse passes untouched (dB)", db (error), -700.0, -120.0);
        const auto none = impulse (48000.0, 0.0, true, false, 4096, settings);   // the legacy curve is Classic's only
        checkTrue ("Natural at 0%: the input passes bit for bit", none.left[0] == 1.0f && none.right[0] == 0.0f
                   && std::all_of (none.left.begin() + 1, none.left.end(), [] (float v) { return v == 0.0f; })
                   && std::all_of (none.right.begin(), none.right.end(), [] (float v) { return v == 0.0f; }));
    }
}

//==============================================================================
// A change of model or angle crossfades: no step in a tone on one side bigger than the tone's own,
// and afterwards it plays as if it had always been at the new setting.
void testChanges()
{
    const double rate = 48000.0;
    const int n = (int) (1.5 * rate);
    std::vector<float> tone ((size_t) n);
    for (int i = 0; i < n; ++i)
        tone[(size_t) i] = (float) (0.5 * std::sin (2.0 * pi * 440.0 * i / rate));

    Crossfeed x;
    x.prepare (rate);
    std::vector<float> l = tone, r ((size_t) n, 0.0f);
    const int block = 256;
    double steadyStep = 0.0, changeStep = 0.0;
    for (int pos = 0; pos < n; pos += block)
    {
        if (pos == (int) (0.3 * rate) / block * block)
            x.setSettings ({ Model::natural, 30.0 });
        if (pos == (int) (0.6 * rate) / block * block)
            x.setSettings ({ Model::natural, 55.0 });
        if (pos == (int) (0.62 * rate) / block * block)
            x.setSettings ({ Model::natural, 20.0 });   // during the crossfade: follows once it's done
        if (pos == (int) (0.9 * rate) / block * block)
            x.setSettings ({ Model::classic, 20.0 });
        x.process (l.data() + pos, r.data() + pos, std::min (block, n - pos));
    }
    for (int i = 1; i < n; ++i)
    {
        const double step = std::max (std::abs (l[(size_t) i] - l[(size_t) i - 1]), std::abs (r[(size_t) i] - r[(size_t) i - 1]));
        (i < (int) (0.25 * rate) ? steadyStep : changeStep) = std::max (i < (int) (0.25 * rate) ? steadyStep : changeStep, step);
    }
    checkRange ("Changes of model and angle: largest step re the steady tone's", changeStep / steadyStep, 0.0, 1.05);
    checkTrue ("Changes: ends on the last setting", x.getSettings() == Settings { Model::classic, 30.0 });

    // After the last change, the same as a crossfeed that was always there (Classic), within 1e-6
    Crossfeed y;
    y.prepare (rate);
    std::vector<float> l2 = tone, r2 ((size_t) n, 0.0f);
    y.process (l2.data(), r2.data(), n);
    double after = 0.0;
    for (int i = (int) (1.1 * rate); i < n; ++i)
        after = std::max ({ after, (double) std::abs (l[(size_t) i] - l2[(size_t) i]), (double) std::abs (r[(size_t) i] - r2[(size_t) i]) });
    checkRange ("Changes: settled, the same as always on the last setting", after, 0.0, 1.0e-6);

    // An angle reached through the crossfades: the one set
    Crossfeed z;
    z.prepare (rate);
    z.setSettings ({ Model::natural, 45.0 });
    std::vector<float> a (4800, 0.0f), b (4800, 0.0f);
    z.process (a.data(), b.data(), 4800);
    checkTrue ("Changes: settings applied after the crossfade", z.getSettings() == Settings { Model::natural, 45.0 });
}

//==============================================================================
void testRates()
{
    for (double rate : { 22050.0, 32000.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 384000.0 })
    {
        const int length = (int) (0.2 * rate);
        const auto out = impulse (rate, 1.0, false, false, length);
        double directDc = 0.0, crossDc = 0.0, late = 0.0;
        bool finite = true;
        for (int i = 0; i < length; ++i)
        {
            directDc += out.left[(size_t) i];
            crossDc += out.right[(size_t) i];
            finite = finite && std::isfinite (out.left[(size_t) i]) && std::isfinite (out.right[(size_t) i]);
            if (i >= (int) (tailSeconds * rate))
                late = std::max ({ late, (double) std::abs (out.left[(size_t) i]), (double) std::abs (out.right[(size_t) i]) });
        }
        char name[128];
        std::snprintf (name, sizeof name, "%.0f Hz: same ear's DC gain", rate);
        checkRange (name, directDc, Classic::directGain - 2e-4, Classic::directGain + 2e-4);
        std::snprintf (name, sizeof name, "%.0f Hz: opposite ear's DC gain", rate);
        checkRange (name, crossDc, Classic::crossGain - 2e-4, Classic::crossGain + 2e-4);
        std::snprintf (name, sizeof name, "%.0f Hz: impulse response finite, and below -120 dB after the tail time", rate);
        checkTrue (name, finite && late < 1.0e-6);

        for (double angle : { minAngleDegrees, maxAngleDegrees })
        {
            const auto nat = impulse (rate, 1.0, false, false, length, { Model::natural, angle });
            double natLate = 0.0;
            bool natFinite = true;
            for (int i = 0; i < length; ++i)
            {
                natFinite = natFinite && std::isfinite (nat.left[(size_t) i]) && std::isfinite (nat.right[(size_t) i]);
                if (i >= (int) (tailSeconds * rate))
                    natLate = std::max ({ natLate, (double) std::abs (nat.left[(size_t) i]), (double) std::abs (nat.right[(size_t) i]) });
            }
            std::snprintf (name, sizeof name, "%.0f Hz, Natural %.0f deg: finite, and below -120 dB after the tail time", rate, angle);
            checkTrue (name, natFinite && natLate < 1.0e-6);
        }
    }
}

//==============================================================================
void testBlocksResetSilence()
{
    const double rate = 44100.0;
    const auto in = noise (rate, 1.0, 5);
    const int n = (int) in.left.size();

    // One block, against random block sizes, with Amount changes at the same samples
    auto whole = in;
    {
        Crossfeed x;
        x.prepare (rate);
        x.setAmountImmediately (0.3);
        x.process (whole.left.data(), whole.right.data(), n / 2);
        x.setAmount (0.9);
        x.process (whole.left.data() + n / 2, whole.right.data() + n / 2, n - n / 2);
    }
    auto pieces = in;
    {
        Crossfeed x;
        x.prepare (rate);
        x.setAmountImmediately (0.3);
        std::mt19937 rng (9);
        int pos = 0;
        while (pos < n)
        {
            int len = std::min (n - pos, 1 + (int) (rng() % 700));
            if (pos < n / 2)
                len = std::min (len, n / 2 - pos);
            else if (pos == n / 2)
                x.setAmount (0.9);
            x.process (pieces.left.data() + pos, pieces.right.data() + pos, len);
            pos += len;
        }
    }
    checkTrue ("Block sizes don't change the result", whole.left == pieces.left && whole.right == pieces.right);

    // reset() clears what it's playing: the same as a fresh one
    {
        Crossfeed x;
        x.prepare (rate);
        auto first = in;
        x.process (first.left.data(), first.right.data(), n);
        x.reset();
        auto second = in;
        x.process (second.left.data(), second.right.data(), n);
        auto fresh = in;
        Crossfeed y;
        y.prepare (rate);
        y.process (fresh.left.data(), fresh.right.data(), n);
        checkTrue ("reset(): the same output as a fresh crossfeed", second.left == fresh.left && second.right == fresh.right);
    }

    // Silence after sound: the output reaches exact zero (no denormals ringing on)
    {
        Crossfeed x;
        x.prepare (rate);
        auto s = in;
        x.process (s.left.data(), s.right.data(), n);
        std::vector<float> l ((size_t) (2 * rate), 0.0f), r ((size_t) (2 * rate), 0.0f);
        x.process (l.data(), r.data(), (int) l.size());
        checkTrue ("Silence after sound: exactly zero within 2 s", l.back() == 0.0f && r.back() == 0.0f);
    }
}

//==============================================================================
/** The window's picture, against what the crossfeed does to a sine on the left. */
void testPicture()
{
    const double rate = 48000.0;
    for (auto model : { Model::classic, Model::natural })
        for (double amount : { 0.5, 1.0 })
        {
            const Settings settings { model, 40.0 };
            const auto picture = previewResponse (settings, amount, false, 50.0, 20000.0, 96);
            for (int point : { 10, 48, 70 })
            {
                const double hz = 50.0 * std::pow (400.0, (point + 0.5) / 96.0);
                Crossfeed x;
                x.setSettingsImmediately (settings);
                x.prepare (rate);
                x.setAmountImmediately (amount);
                std::vector<float> l ((size_t) rate), r ((size_t) rate, 0.0f);
                for (size_t n = 0; n < l.size(); ++n)
                    l[n] = (float) (0.5 * std::sin (2.0 * 3.14159265358979323846 * hz * (double) n / rate));
                x.process (l.data(), r.data(), (int) l.size());
                double same = 0.0, opposite = 0.0;
                for (size_t n = l.size() / 2; n < l.size(); ++n)
                {
                    same += (double) l[n] * l[n];
                    opposite += (double) r[n] * r[n];
                }
                const double half = 0.125 * (double) (l.size() / 2);
                checkTrue ("Picture: the same and the opposite ear's levels, as measured",
                           std::abs (10.0 * std::log10 (same / half) - picture.sameEar[(size_t) point]) < 0.2
                               && std::abs (10.0 * std::log10 (opposite / half) - picture.oppositeEar[(size_t) point]) < 0.2);
            }
        }
    const auto off = previewResponse ({ Model::classic, 30.0 }, 0.0, false, 50.0, 20000.0, 16);
    checkTrue ("Picture: at Amount 0, the same ear at 0 dB and nothing at the opposite",
               std::abs (off.sameEar[8]) < 0.01f && off.oppositeEar[8] < -100.0f);
}

//==============================================================================
void testCost()
{
    const double rate = 48000.0;
    auto s = noise (rate, 10.0, 11);
    Crossfeed x;
    x.prepare (rate);
    const auto start = std::chrono::steady_clock::now();
    for (size_t pos = 0; pos < s.left.size(); pos += 256)
        x.process (s.left.data() + pos, s.right.data() + pos, (int) std::min<size_t> (256, s.left.size() - pos));
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    checkCost ("Cost: share of one core at 48 kHz, stereo (sanitized build, %)", 100.0 * seconds / 10.0, 0.0, 2.0);
}
}

int main()
{
    testClassicMatchesReference();
    testAmount();
    testNatural();
    testChanges();
    testRates();
    testBlocksResetSilence();
    testPicture();
    testCost();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) FAILED\n", failures);
        return 1;
    }
    std::printf ("\nAll crossfeed DSP checks passed\n");
    return 0;
}
