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
Stereo impulse (double rate, double amount, bool legacy = false, bool centered = false, int length = 16384)
{
    Crossfeed x;
    x.setLegacyAmount (legacy);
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
    testRates();
    testBlocksResetSilence();
    testCost();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) FAILED\n", failures);
        return 1;
    }
    std::printf ("\nAll crossfeed DSP checks passed\n");
    return 0;
}
