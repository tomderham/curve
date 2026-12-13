// Checks the Reverb node's processing: decay times against the
// controls at several sample rates, the low and high decay, Freeze, stability while the
// controls move, stereo, Mix, sleeping, sound already playing at a reset, Character (Vintage
// and Lo-Fi), and the cost. Build and run: tests/reverb-dsp/run.sh

#include "../../Source/Plugins/ReverbDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace ReverbDsp;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-56s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

// Speed depends on the machine. CI's shared runners vary too much to hold to a limit (2x and more
// between runs), so there the cost is only reported.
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

double db (double x) { return 10.0 * std::log10 (std::max (x, 1e-30)); }     // of a power

struct Stereo { std::vector<float> left, right; };

/** Runs through a freshly prepared reverb in uneven blocks. change(reverb, seconds) may alter the controls per block.
    A silent block first, as from a reverb waiting for sound, so the input isn't faded in. */
template <typename Change>
Stereo run (Controls c, Stereo signal, double sampleRate, bool mono, Change change)
{
    Reverb reverb;
    reverb.setControls (c);
    reverb.prepare (sampleRate);

    float quietLeft[64] = {}, quietRight[64] = {};
    reverb.process (quietLeft, quietRight, mono, 64);

    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t position = 0;
    for (int block = 0; position < signal.left.size(); ++block)
    {
        const auto n = std::min<size_t> (signal.left.size() - position, (size_t) sizes[block % 5]);
        change (reverb, c, (double) position / sampleRate);
        reverb.process (signal.left.data() + position, signal.right.data() + position, mono, (int) n);
        position += n;
    }
    return signal;
}

Stereo run (const Controls& c, Stereo signal, double sampleRate, bool mono = false)
{
    return run (c, std::move (signal), sampleRate, mono, [] (Reverb&, Controls&, double) {});
}

Stereo silence (double sampleRate, double seconds)
{
    const auto n = (size_t) (seconds * sampleRate);
    return { std::vector<float> (n, 0.0f), std::vector<float> (n, 0.0f) };
}

Stereo impulse (double sampleRate, double seconds)
{
    auto s = silence (sampleRate, seconds);
    s.left[0] = s.right[0] = 1.0f;
    return s;
}

Stereo noise (double sampleRate, double seconds, float rms = 0.1f, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> d (0.0f, rms);
    auto s = silence (sampleRate, seconds);
    for (size_t n = 0; n < s.left.size(); ++n)
    {
        s.left[n] = d (rng);
        s.right[n] = d (rng);
    }
    return s;
}

/** Wet only, no modulation or filtering, every band decaying alike: the tank's plain decay. */
Controls plain (double decaySeconds, double size = 0.5)
{
    Controls c;
    c.mix = 1.0;
    c.preDelayMs = 0.0;
    c.size = size;
    c.decaySeconds = decaySeconds;
    c.lowDecay = c.highDecay = 1.0;
    c.lowCutHz = 5.0;
    c.highCutHz = 30000.0;
    c.modulation = 0.0;
    return c;
}

/** RBJ band-pass (constant 0 dB peak), run over x. */
std::vector<float> bandPass (const std::vector<float>& x, double hz, double q, double sampleRate)
{
    const double w = 2.0 * pi * hz / sampleRate, alpha = std::sin (w) / (2.0 * q), a0 = 1.0 + alpha;
    const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w) / a0, a2 = (1.0 - alpha) / a0;
    std::vector<float> y (x.size());
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (size_t n = 0; n < x.size(); ++n)
    {
        const double v = b0 * x[n] + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x[n]; y2 = y1; y1 = v;
        y[n] = (float) v;
    }
    return y;
}

/** Fourth-order Butterworth low- or high-pass (two RBJ biquads), run over x. */
std::vector<float> fourthOrder (std::vector<float> x, double hz, bool highPass, double sampleRate)
{
    for (double q : { 0.5412, 1.3066 })
    {
        const double w = 2.0 * pi * hz / sampleRate, alpha = std::sin (w) / (2.0 * q), cw = std::cos (w), a0 = 1.0 + alpha;
        const double b1 = (highPass ? -(1.0 + cw) : (1.0 - cw)) / a0, b0 = 0.5 * std::abs (b1 * a0) / a0, b2 = b0;
        const double a1 = -2.0 * cw / a0, a2 = (1.0 - alpha) / a0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& v : x)
        {
            const double y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = v; y2 = y1; y1 = y;
            v = (float) y;
        }
    }
    return x;
}

/** RT60 from Schroeder's backward integration, fitted between -5 and -35 dB. */
double rt60 (const std::vector<float>& x, double sampleRate)
{
    std::vector<double> edc (x.size() + 1, 0.0);
    for (size_t n = x.size(); n-- > 0;)
        edc[n] = edc[n + 1] + (double) x[n] * x[n];

    const double total = edc[0];
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int count = 0;
    for (size_t n = 0; n < x.size(); ++n)
    {
        const double level = db (edc[n] / total);
        if (level > -5.0 || level < -35.0)
            continue;
        const double t = (double) n / sampleRate;
        sx += t; sy += level; sxx += t * t; sxy += t * level; ++count;
    }
    const double slope = (count * sxy - sx * sy) / (count * sxx - sx * sx);     // dB per second
    return -60.0 / slope;
}

double power (const std::vector<float>& x, double sampleRate, double from, double to)
{
    double sum = 0.0;
    const auto a = (size_t) (from * sampleRate), b = std::min (x.size(), (size_t) (to * sampleRate));
    for (size_t n = a; n < b; ++n)
        sum += (double) x[n] * x[n];
    return sum / (double) std::max<size_t> (1, b - a);
}

double correlation (const std::vector<float>& a, const std::vector<float>& b)
{
    double ab = 0, aa = 0, bb = 0;
    for (size_t n = 0; n < a.size(); ++n)
    {
        ab += (double) a[n] * b[n];
        aa += (double) a[n] * a[n];
        bb += (double) b[n] * b[n];
    }
    return ab / std::sqrt (aa * bb + 1e-30);
}

/** The strongest normalized autocorrelation at lags of 0.2-30 ms, between two times: a fixed comb (a
    "stuck flanger" sound) shows as a peak. A dense, even tail stays near the estimate's noise, about 0.05. */
double combPeak (const std::vector<float>& x, double sampleRate, double from, double to)
{
    const auto a = (size_t) (from * sampleRate), b = (size_t) (to * sampleRate);
    double energy = 0.0;
    for (size_t n = a; n < b; ++n)
        energy += (double) x[n] * x[n];

    double best = 0.0;
    for (auto lag = (size_t) (0.0002 * sampleRate); lag < (size_t) (0.03 * sampleRate); ++lag)
    {
        double sum = 0.0;
        for (size_t n = a; n + lag < b; ++n)
            sum += (double) x[n] * x[n + lag];
        best = std::max (best, std::abs (sum / energy));
    }
    return best;
}

/** Normalized echo density (Abel and Huang): in a 20 ms window from `from`, the share of samples
    more than one standard deviation out, over Gaussian noise's (0.3173). About 1 once the echoes
    have merged into noise; lower while they're still apart. */
double echoDensity (const std::vector<float>& x, double sampleRate, double from)
{
    const auto a = (size_t) (from * sampleRate), n = (size_t) (0.02 * sampleRate);
    double sum = 0.0;
    for (size_t i = a; i < a + n; ++i)
        sum += (double) x[i] * x[i];
    const double sd = std::sqrt (sum / (double) n);
    size_t out = 0;
    for (size_t i = a; i < a + n; ++i)
        out += std::abs (x[i]) > sd ? 1 : 0;
    return (double) out / (double) n / 0.3173;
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
    std::printf ("Decay\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        for (double decay : { 0.5, 2.0, 6.0 })
        {
            for (double size : { 0.0, 0.5, 1.0 })
            {
                const auto out = run (plain (decay, size), impulse (rate, 1.0 + 1.5 * decay), rate);
                char name[96];
                std::snprintf (name, sizeof name, "RT60 / Decay, %.1f s, Size %.1f, %.1f kHz", decay, size, rate / 1000.0);
                checkRange (name, rt60 (out.left, rate) / decay, 0.9, 1.1);
            }
        }
    }

    {
        const double rate = 48000.0;
        auto c = plain (2.0);
        c.modulation = 1.0;
        const auto out = run (c, impulse (rate, 4.0), rate);
        checkRange ("RT60 / Decay with full modulation, at 1 kHz", rt60 (bandPass (out.left, 1000.0, 1.0, rate), rate) / 2.0, 0.85, 1.1);
    }

    std::printf ("\nColoration with no modulation\n");
    for (double size : { 0.2, 0.5, 0.8 })
    {
        const double rate = 48000.0;
        auto c = plain (2.5, size);
        const auto out = run (c, impulse (rate, 1.6), rate);
        std::vector<float> mid (out.left.size());
        for (size_t n = 0; n < mid.size(); ++n)
            mid[n] = out.left[n] + out.right[n];

        char name[96];
        std::snprintf (name, sizeof name, "Comb peak in the tail, left, Size %.1f", size);
        checkRange (name, combPeak (out.left, rate, 0.3, 1.5), 0.0, 0.08);
        std::snprintf (name, sizeof name, "Comb peak in the tail, left + right, Size %.1f", size);
        checkRange (name, combPeak (mid, rate, 0.3, 1.5), 0.0, 0.1);
    }

    std::printf ("\nLow and high decay\n");
    {
        const double rate = 48000.0;
        auto c = plain (3.0);
        c.lowDecay = 0.25;
        c.highDecay = 0.25;
        const auto out = run (c, impulse (rate, 5.0), rate);
        checkRange ("RT60 at 60 Hz / Decay (Low Decay 25%)", rt60 (fourthOrder (out.left, 60.0, false, rate), rate) / 3.0, 0.2, 0.36);
        checkRange ("RT60 at 1 kHz / Decay", rt60 (bandPass (out.left, 1000.0, 2.0, rate), rate) / 3.0, 0.8, 1.1);
        checkRange ("RT60 at 12 kHz / Decay (High Decay 25%)", rt60 (fourthOrder (out.left, 12000.0, true, rate), rate) / 3.0, 0.2, 0.36);
    }

    std::printf ("\nFreeze\n");
    for (double modulation : { 0.0, 0.3 })
    {
        const double rate = 48000.0;
        auto c = plain (2.0);
        c.modulation = modulation;
        auto in = noise (rate, 12.0);
        for (size_t n = (size_t) rate; n < in.left.size(); ++n)
            in.left[n] = in.right[n] = 0.0f;     // input for 1 s, then silence

        const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
        {
            k.freeze = t >= 0.9;
            r.setControls (k);
        });
        char name[96];
        std::snprintf (name, sizeof name, "Frozen level, 11-12 s vs 2-3 s (dB), Modulation %.0f%%", 100.0 * modulation);
        checkRange (name, db (power (out.left, rate, 11.0, 12.0) / power (out.left, rate, 2.0, 3.0)), -0.5, 0.5);
    }
    {
        // A long hold at the smallest Size, where a loss per pass adds up fastest
        const double rate = 48000.0;
        auto c = plain (2.0, 0.0);
        c.modulation = 0.3;
        auto in = noise (rate, 90.0);
        for (size_t n = (size_t) rate; n < in.left.size(); ++n)
            in.left[n] = in.right[n] = 0.0f;
        const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
        {
            k.freeze = t >= 0.9;
            r.setControls (k);
        });
        checkRange ("Frozen level, Size 0, 89-90 s vs 2-3 s (dB)", db (power (out.left, rate, 89.0, 90.0) / power (out.left, rate, 2.0, 3.0)), -0.2, 0.2);
    }
    {
        // Freeze off again: the tail decays at Decay's rate (2 s: 15 dB in 0.5 s)
        const double rate = 48000.0;
        auto in = noise (rate, 6.0);
        for (size_t n = (size_t) rate; n < in.left.size(); ++n)
            in.left[n] = in.right[n] = 0.0f;
        const auto out = run (plain (2.0), in, rate, false, [] (Reverb& r, Controls& k, double t)
        {
            k.freeze = t >= 0.9 && t < 4.0;
            r.setControls (k);
        });
        checkRange ("After unfreezing, 4.7-4.9 s vs 4.2-4.4 s (dB)", db (power (out.left, rate, 4.7, 4.9) / power (out.left, rate, 4.2, 4.4)), -19.0, -11.0);
    }

    std::printf ("\nStability\n");
    {
        const double rate = 48000.0;
        Controls c;
        c.mix = 1.0;
        c.decaySeconds = 30.0;
        c.lowDecay = 1.5;      // the top of each range
        c.highDecay = 1.0;
        c.modulation = 1.0;
        const auto out = run (c, noise (rate, 20.0, 0.3f), rate, false, [] (Reverb& r, Controls& k, double t)
        {
            k.size = std::fmod (t, 1.0) < 0.5 ? 0.0 : 1.0;          // Size jumps end to end twice a second
            k.preDelayMs = std::fmod (t, 0.7) < 0.35 ? 0.0 : 250.0;
            k.freeze = std::fmod (t, 3.0) > 2.0;
            r.setControls (k);
        });
        checkTrue ("Longest decay, full modulation, Size and Pre-delay jumping, Freeze: finite and below 20", finiteAndBelow (out, 20.0f));
    }

    std::printf ("\nLevel and stereo\n");
    {
        const double rate = 48000.0;
        Controls c;
        c.mix = 1.0;
        const auto in = noise (rate, 6.0);
        const auto out = run (c, in, rate);
        checkRange ("Wet level vs input, defaults, noise (dB)", db (power (out.left, rate, 3.0, 6.0) / power (in.left, rate, 3.0, 6.0)), -6.0, 3.0);

        const auto ir = run (plain (2.0), impulse (rate, 3.0), rate);
        checkRange ("Correlation of left and right, impulse", correlation (ir.left, ir.right), -0.3, 0.3);

        auto narrow = plain (2.0);
        narrow.width = 0.0;
        const auto mono = run (narrow, impulse (rate, 1.0), rate);
        checkTrue ("Width 0: left equals right", mono.left == mono.right);

        auto leftOnly = silence (rate, 2.0);
        leftOnly.left[0] = 1.0f;
        const auto side = run (plain (2.0), leftOnly, rate);
        checkRange ("Left input: left over right in the first 120 ms (dB)",
                    db (power (side.left, rate, 0.0, 0.12) / power (side.right, rate, 0.0, 0.12)), 4.0, 40.0);

        const auto monoIn = run (plain (2.0), impulse (rate, 1.0), rate, true);
        checkTrue ("Mono input gives stereo out", correlation (monoIn.left, monoIn.right) < 0.5);
    }

    std::printf ("\nMix, silence and sleeping\n");
    {
        const double rate = 48000.0;
        Controls c;
        c.mix = 0.0;
        const auto in = noise (rate, 2.0);
        const auto out = run (c, in, rate);
        checkTrue ("Mix 0: output is the input, bit for bit", out.left == in.left && out.right == in.right);

        const auto quiet = run (Controls(), silence (rate, 2.0), rate);
        checkTrue ("Silence in, silence out", quiet.left == silence (rate, 2.0).left && quiet.right == silence (rate, 2.0).right);

        // Mix turned up and back down to 0 lands exactly dry again
        const auto back = run (Controls(), in, rate, false, [] (Reverb& r, Controls& k, double t)
        {
            k.mix = t < 0.5 ? 0.6 : 0.0;
            r.setControls (k);
        });
        bool dry = true;
        for (size_t n = (size_t) (1.5 * rate); n < in.left.size(); ++n)
            dry = dry && back.left[n] == in.left[n] && back.right[n] == in.right[n];
        checkTrue ("Mix back to 0 after moving: dry, bit for bit", dry);

        Reverb r;
        Controls k;
        k.decaySeconds = 0.5;
        r.setControls (k);
        r.prepare (rate);
        auto burst = noise (rate, 0.2);
        r.process (burst.left.data(), burst.right.data(), false, (int) burst.left.size());
        checkTrue ("Awake while there's sound", ! r.isAsleep());
        auto rest = silence (rate, 4.0);
        for (size_t n = 0; n < rest.left.size(); n += 512)
            r.process (rest.left.data() + n, rest.right.data() + n, false, (int) std::min<size_t> (512, rest.left.size() - n));
        checkTrue ("Asleep once the tail has died away", r.isAsleep());

        // Freeze on while asleep in silence: nothing to hold, so it stays asleep
        k.freeze = true;
        r.setControls (k);
        auto still = silence (rate, 0.1);
        r.process (still.left.data(), still.right.data(), false, (int) still.left.size());
        checkTrue ("Freeze on in silence stays asleep", r.isAsleep());

        // Mix at 0 for a while in silence: the tail is still there when Mix comes back up
        Controls m;
        m.decaySeconds = 6.0;
        auto burst4 = noise (rate, 4.0);
        for (size_t n = (size_t) (0.5 * rate); n < burst4.left.size(); ++n)
            burst4.left[n] = burst4.right[n] = 0.0f;
        const auto held = run (m, burst4, rate, false, [] (Reverb& rv, Controls& c, double t)
        {
            c.mix = t >= 1.0 && t < 3.0 ? 0.0 : 1.0;
            rv.setControls (c);
        });
        checkRange ("Tail after 2 s at Mix 0, 3.2-3.6 s (dB re 0.6-1.0 s)",
                    db (power (held.left, rate, 3.2, 3.6) / power (held.left, rate, 0.6, 1.0)), -40.0, -10.0);
    }

    std::printf ("\nSound already playing at a reset\n");
    {
        // A held 220 Hz tone, the reverb reset mid-cycle as on switching it on: the input mustn't
        // start with a jump, which the tank rings out as a puff of noise. The treble in the first
        // 100 ms stays near where the tone settles, rather than ~30 dB above it
        const double rate = 48000.0;
        auto c = plain (2.0);
        c.highCutHz = 12000.0;
        const auto tone = [rate] (size_t n) { return 0.5f * (float) std::sin (1.3 + 2.0 * pi * 220.0 * (double) n / rate); };

        Reverb r;
        r.setControls (c);
        r.prepare (rate);
        auto in = silence (rate, 5.0);
        for (size_t n = 0; n < in.left.size(); ++n)
            in.left[n] = in.right[n] = tone (n);

        for (size_t n = 0; n < in.left.size(); n += 256)
        {
            if (n == (size_t) (4.0 * rate))
                r.reset();     // 4 s in, with the tone settled and still playing
            r.process (in.left.data() + n, in.right.data() + n, false, (int) std::min<size_t> (256, in.left.size() - n));
        }

        // Second difference: the treble, with the 220 Hz tone itself 60 dB down. After the reset,
        // from 10 ms on: clearing the tank steps the wet output to nothing, which the node's bypass
        // fade covers but a bare reset doesn't
        std::vector<float> treble (in.left.size(), 0.0f);
        for (size_t n = 2; n < treble.size(); ++n)
            treble[n] = in.left[n] - 2.0f * in.left[n - 1] + in.left[n - 2];

        checkRange ("Treble 10-100 ms after the reset vs 3-4 s, settled (dB)",
                    db (power (treble, rate, 4.01, 4.1) / power (treble, rate, 3.0, 4.0)), -40.0, 10.0);
        checkRange ("Treble 0-100 ms after prepare vs 3-4 s, settled (dB)",
                    db (power (treble, rate, 0.0, 0.1) / power (treble, rate, 3.0, 4.0)), -40.0, 10.0);
    }

    std::printf ("\nCharacter\n");
    {
        const double rate = 48000.0;
        const auto highShare = [rate] (int character, double hz)
        {
            // The wet's energy above hz, re all of it, for noise in
            auto c = plain (2.0);
            c.character = character;
            const auto out = run (c, noise (rate, 3.0), rate);
            const auto high = fourthOrder (fourthOrder (out.left, hz, true, rate), hz, true, rate);
            return db (power (high, rate, 1.0, 3.0) / power (out.left, rate, 1.0, 3.0));
        };
        const double modernAbove17 = highShare (modern, 17000.0), modernAbove12 = highShare (modern, 12000.0);
        checkRange ("Vintage: above 17 kHz, re Modern (dB)", highShare (vintage, 17000.0) - modernAbove17, -200.0, -25.0);
        checkRange ("Vintage: above 12 kHz, re Modern (dB; its band reaches 15 kHz)", highShare (vintage, 12000.0) - modernAbove12, -8.0, 0.5);
        checkRange ("Lo-Fi: above 12 kHz, re Modern (dB; gentler filters)", highShare (loFi, 12000.0) - modernAbove12, -200.0, -15.0);

        // Vintage's sparser tank: the echoes stay apart for longer
        const auto density = [rate] (int character, double from)
        {
            auto c = plain (2.0);
            c.character = character;
            c.preDelayMs = 0.0;
            const auto out = run (c, impulse (rate, 1.0), rate);
            return echoDensity (out.left, rate, from);
        };
        for (double from : { 0.04, 0.08 })
        {
            char name[96];
            std::snprintf (name, sizeof name, "Echo density at %.0f ms: Modern", 1000.0 * from);
            const double modernDensity = density (modern, from);
            checkRange (name, modernDensity, 0.6, 1.3);
            std::snprintf (name, sizeof name, "Echo density at %.0f ms: Vintage, re Modern", 1000.0 * from);
            checkRange (name, density (vintage, from) / modernDensity, 0.0, 0.8);
        }
        checkRange ("Echo density at 400 ms: Vintage (merged by then)", density (vintage, 0.4), 0.6, 1.3);

        // Lo-Fi samples at 20 kHz behind gentle filters: a 15 kHz tone partly aliases to 5 kHz
        const auto alias = [rate] (int character)
        {
            auto c = plain (2.0);
            c.character = character;
            auto in = silence (rate, 2.0);
            for (size_t n = 0; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = (float) (0.1 * std::sin (2.0 * pi * 15000.0 * (double) n / rate));
            const auto out = run (c, in, rate);
            const auto at5k = bandPass (bandPass (out.left, 5000.0, 8.0, rate), 5000.0, 8.0, rate);
            return db (power (at5k, rate, 1.0, 2.0) / power (in.left, rate, 1.0, 2.0));
        };
        checkRange ("Vintage: a 15 kHz tone's wet at 5 kHz (dB; no aliasing, only its 16-bit grain)", alias (vintage), -400.0, -60.0);
        checkRange ("Lo-Fi: a 15 kHz tone's wet at 5 kHz (dB; aliased)", alias (loFi), -50.0, -15.0);

        for (int character : { vintage, loFi })
        {
            auto c = plain (2.0);
            c.character = character;
            const auto out = run (c, impulse (rate, 6.0), rate);
            char name[96];
            std::snprintf (name, sizeof name, "%s: RT60 at Decay 2 s (s)", character == vintage ? "Vintage" : "Lo-Fi");
            checkRange (name, rt60 (bandPass (out.left, 1000.0, 1.0, rate), rate), 1.8, 2.2);
        }

        // Lo-Fi's converters: a noise that follows the level, about 60 dB under it; none on Modern
        const auto noiseShare = [rate] (int character)
        {
            auto c = plain (4.0);
            c.character = character;
            auto in = silence (rate, 3.0);
            for (size_t n = 0; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = (float) (0.1 * std::sin (2.0 * pi * 500.0 * (double) n / rate));
            const auto out = run (c, in, rate);
            const auto high = fourthOrder (fourthOrder (out.left, 2500.0, true, rate), 2500.0, true, rate);
            return db (power (high, rate, 1.5, 3.0) / power (out.left, rate, 1.5, 3.0));
        };
        const double modernNoise = noiseShare (modern), loFiNoise = noiseShare (loFi);
        checkRange ("Modern: a 500 Hz sine's wet above 2.5 kHz (dB)", modernNoise, -400.0, -80.0);
        checkRange ("Lo-Fi: a 500 Hz sine's wet above 2.5 kHz (dB; the converters' noise and aliasing)", loFiNoise, -50.0, -30.0);
        checkRange ("Vintage: a 500 Hz sine's wet above 2.5 kHz (dB; 16-bit, far down)", noiseShare (vintage), -400.0, -65.0);

        // The fixed-point tank stops dead, so it sleeps
        {
            auto c = plain (2.0);
            c.character = vintage;
            Reverb r;
            r.setControls (c);
            r.prepare (rate);
            auto in = impulse (rate, 16.0);
            for (size_t p = 0; p < in.left.size(); p += 512)
                r.process (in.left.data() + p, in.right.data() + p, false, (int) std::min<size_t> (512, in.left.size() - p));
            checkTrue ("Vintage: asleep 16 s after an impulse at Decay 2 s", r.isAsleep());
        }

        // Frozen, the tank isn't truncated, so the tail holds
        for (int character : { vintage, loFi })
        {
            auto c = plain (2.0);
            c.character = character;
            auto in = noise (rate, 12.0);
            for (size_t n = (size_t) rate; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = 0.0f;
            const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
            {
                k.freeze = t >= 0.9;
                r.setControls (k);
            });
            char name[96];
            std::snprintf (name, sizeof name, "%s: frozen level, 11-12 s vs 2-3 s (dB)", character == vintage ? "Vintage" : "Lo-Fi");
            checkRange (name, db (power (out.left, rate, 11.0, 12.0) / power (out.left, rate, 2.0, 3.0)), -0.5, 0.5);
        }

        // Switching Character in a tail: a crossfade, no jump
        {
            auto c = plain (3.0);
            auto in = noise (rate, 4.0);
            for (size_t n = (size_t) rate; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = 0.0f;
            const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
            {
                k.character = t < 1.5 ? modern : (t < 2.0 ? loFi : (t < 2.5 ? vintage : modern));
                r.setControls (k);
            });
            checkTrue ("Switching Character in a tail: finite and below 20", finiteAndBelow (out, 20.0f));
            double worst = 0.0;
            for (double t : { 1.5, 2.0, 2.5 })
            {
                const double before = db (power (out.left, rate, t - 0.02, t)), after = db (power (out.left, rate, t, t + 0.02));
                worst = std::max (worst, std::abs (after - before));
            }
            checkRange ("Switching Character: level change across a switch, 20 ms each side (dB)", worst, 0.0, 3.0);
            const auto high = fourthOrder (fourthOrder (out.left, 16000.0, true, rate), 16000.0, true, rate);
            double click = 0.0, around = 0.0;
            for (double t : { 1.5, 2.0, 2.5 })
            {
                click = std::max (click, power (high, rate, t, t + 0.025));
                around = std::max (around, power (high, rate, t - 0.2, t - 0.1));
            }
            checkRange ("Switching Character: treble burst at a switch, re 100 ms before (dB)", db (click / around), -200.0, 3.0);
        }
    }

    std::printf ("\nCost\n");
    {
        const double rate = 48000.0, seconds = 20.0;
        Controls c;
        c.modulation = 0.5;
        auto in = noise (rate, seconds);
        const auto start = std::chrono::steady_clock::now();
        const auto out = run (c, in, rate);
        const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("     stereo at 48 kHz: %.0fx real time (this build is sanitized)\n", seconds / elapsed);
        checkCost ("Real-time factor (sanitized build)", seconds / elapsed, 20.0, 1e9);
        (void) out;
    }
    {
        const double rate = 48000.0, seconds = 20.0;
        Controls c;
        c.modulation = 0.5;
        c.character = loFi;
        auto in = noise (rate, seconds);
        const auto start = std::chrono::steady_clock::now();
        const auto out = run (c, in, rate);
        const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("     stereo at 48 kHz, Lo-Fi: %.0fx real time (this build is sanitized)\n", seconds / elapsed);
        checkCost ("Real-time factor, Lo-Fi (sanitized build)", seconds / elapsed, 15.0, 1e9);
        (void) out;
    }

    std::printf ("\n%s\n", failures == 0 ? "All reverb tests passed" : "Some reverb tests FAILED");
    return failures == 0 ? 0 : 1;
}
