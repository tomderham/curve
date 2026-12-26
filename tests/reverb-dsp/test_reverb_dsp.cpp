// Checks the Reverb node's processing: decay times against the
// controls at several sample rates, the low and high decay, Freeze, stability while the
// controls move, stereo, Mix, sleeping, sound already playing at a reset, Character (Vintage
// and Lo-Fi), the Plate (its bank against full-rate modes, decay, dispersion, stereo, level,
// Freeze, switching), the Spring (arrivals, echoes, decay, Dwell, level, Freeze, switching), and
// the cost. Build and run: tests/reverb-dsp/run.sh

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

/** A sine on both sides, faded in and out over 10 ms. */
Stereo sine (double sampleRate, double hz, double seconds, double tail, float amplitude = 0.25f)
{
    auto s = silence (sampleRate, seconds + tail);
    const auto n = (size_t) (seconds * sampleRate), ramp = (size_t) (0.01 * sampleRate);
    for (size_t i = 0; i < n; ++i)
    {
        const float fade = (float) std::min ({ 1.0, (double) i / (double) ramp, (double) (n - i) / (double) ramp });
        s.left[i] = s.right[i] = fade * amplitude * (float) std::sin (2.0 * pi * hz * (double) i / sampleRate);
    }
    return s;
}

/** The level (dB) within about a semitone either side of hz, from `from` to `to` seconds, of both sides'
    mean: a Hann-windowed DFT's bins summed (Goertzel), so a loud note nearby doesn't leak in as it would
    through a band-pass. */
double levelAt (const Stereo& x, double hz, double sampleRate, double from, double to)
{
    const auto a = (size_t) (from * sampleRate), b = std::min (x.left.size(), (size_t) (to * sampleRate));
    const size_t n = b - a;
    std::vector<double> w (n);
    for (size_t i = 0; i < n; ++i)
        w[i] = 0.5 * (x.left[a + i] + x.right[a + i]) * (0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) n));
    const double binHz = sampleRate / (double) n;
    double sum = 0.0;
    for (auto k = (long) std::ceil (hz * 0.944 / binHz); (double) k * binHz <= hz * 1.059; ++k)
    {
        const double coeff = 2.0 * std::cos (2.0 * pi * (double) k / (double) n);
        double s1 = 0.0, s2 = 0.0;
        for (double v : w)
        {
            const double s0 = v + coeff * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        sum += s1 * s1 + s2 * s2 - coeff * s1 * s2;
    }
    return db (sum);
}

/** When the energy (10 ms windows, both sides) peaks, and when it first comes within 3 dB of that. */
std::pair<double, double> energyPeak (const Stereo& x, double sampleRate)
{
    const auto w = (size_t) (0.01 * sampleRate);
    std::vector<double> e;
    for (size_t a = 0; a + w <= x.left.size(); a += w)
    {
        double sum = 0.0;
        for (size_t n = a; n < a + w; ++n)
            sum += (double) x.left[n] * x.left[n] + (double) x.right[n] * x.right[n];
        e.push_back (sum);
    }
    const auto peak = (size_t) (std::max_element (e.begin(), e.end()) - e.begin());
    size_t within = 0;
    while (e[within] < e[peak] * 0.5)
        ++within;
    return { (double) peak * 0.01, (double) within * 0.01 };
}

/** Wet only, a full band, highs decaying a little faster: the settings the Shimmer and Bloom targets
    were measured at. */
Controls shimmerBase (double decaySeconds)
{
    Controls c;
    c.mix = 1.0;
    c.preDelayMs = 0.0;
    c.decaySeconds = decaySeconds;
    c.lowDecay = 1.0;
    c.highDecay = 0.66;
    c.lowCutHz = 20.0;
    c.highCutHz = 20000.0;
    return c;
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

    std::printf ("\nLevel\n");
    {
        // About as loud in a room as in a hall, and Decay adds half of what it would
        const double rate = 48000.0;
        const auto level = [&] (double decay, double size)
        {
            const auto out = run (plain (decay, size), noise (rate, 12.0), rate);
            return db (power (out.left, rate, 9.0, 12.0));
        };
        const double usual = level (2.0, 0.5);
        checkRange ("Size 0 against 50 (dB)", level (2.0, 0.0) - usual, -2.0, 2.0);
        checkRange ("Size 100 against 50 (dB)", level (2.0, 1.0) - usual, -2.0, 2.0);
        checkRange ("Decay 0.5 s against 2 s (dB)", level (0.5, 0.5) - usual, -4.5, -1.5);
        checkRange ("Decay 8 s against 2 s (dB)", level (8.0, 0.5) - usual, 1.5, 4.5);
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
        // Switched on before anything's played, it waits for something to hold, then holds it
        const double rate = 48000.0;
        auto c = plain (2.0);
        c.freeze = true;
        auto in = noise (rate, 12.0);
        for (size_t n = 0; n < in.left.size(); ++n)
            if (n < (size_t) (2.0 * rate) || n >= (size_t) (4.0 * rate))
                in.left[n] = in.right[n] = 0.0f;     // plays from 2 s to 4 s
        const auto out = run (c, in, rate);
        checkTrue ("Freeze on first: a tail to hold once something's played", power (out.left, rate, 5.0, 6.0) > 1.0e-5);
        checkRange ("Freeze on first: held, 11-12 s vs 5-6 s (dB)",
                    db (power (out.left, rate, 11.0, 12.0) / power (out.left, rate, 5.0, 6.0)), -0.5, 0.5);
    }
    for (bool toPlate : { true, false })
    {
        // Switched to or from Plate while held: what's held stays, at its level
        const double rate = 48000.0;
        auto c = plain (3.0);
        c.character = toPlate ? modern : plate;
        auto in = noise (rate, 10.0);
        for (size_t n = (size_t) rate; n < in.left.size(); ++n)
            in.left[n] = in.right[n] = 0.0f;
        const auto out = run (c, in, rate, false, [toPlate] (Reverb& r, Controls& k, double t)
        {
            k.freeze = t >= 0.9;
            k.character = (t >= 4.0) == toPlate ? plate : modern;
            r.setControls (k);
        });
        checkRange (toPlate ? "Held through a switch to Plate, 9-10 s vs 2-3 s (dB)" : "Held through a switch from Plate, 9-10 s vs 2-3 s (dB)",
                    db (power (out.left, rate, 9.0, 10.0) / power (out.left, rate, 2.0, 3.0)), -0.5, 0.5);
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

    std::printf ("\nCloud\n");
    {
        const double rate = 48000.0;

        // Where an impulse's wet energy peaks, in 10 ms windows over the first second
        const auto peakTime = [rate] (const std::vector<float>& x)
        {
            double best = 0.0, at = 0.0;
            for (double t = 0.0; t < 1.0; t += 0.01)
                if (const double p = power (x, rate, t, t + 0.01); p > best)
                {
                    best = p;
                    at = t + 0.005;
                }
            return at;
        };
        const auto response = [rate] (int character, double decay = 4.0, double modulation = 0.0)
        {
            auto c = plain (decay);
            c.character = character;
            c.modulation = modulation;
            return run (c, impulse (rate, 3.0 * decay), rate);
        };
        const auto cloudOut = response (cloud), modernOut = response (modern);
        checkRange ("Modern: an impulse's energy peaks at (s)", peakTime (modernOut.left), 0.0, 0.08);
        checkRange ("Cloud: an impulse's energy peaks late (s)", peakTime (cloudOut.left), 0.1, 0.3);
        checkRange ("Cloud: echo density at 50 ms (sparse)", echoDensity (cloudOut.left, rate, 0.05), 0.0, 0.5);
        checkRange ("Cloud: echo density at 350 ms (merged)", echoDensity (cloudOut.left, rate, 0.35), 0.8, 1.3);
        checkRange ("Cloud: RT60 at Decay 4 s (s)", rt60 (bandPass (cloudOut.left, 1000.0, 1.0, rate), rate), 3.6, 4.4);
        checkRange ("Cloud: wet energy re Modern (dB)", db (power (cloudOut.left, rate, 0.0, 12.0) / power (modernOut.left, rate, 0.0, 12.0)), -3.0, 3.0);

        // Three times the modulation: a held note's tail spreads wider around it (its spectrum's
        // width 20 dB down, a second from 0.1 s after the note)
        const auto spread = [rate] (int character)
        {
            auto c = plain (2.6);
            c.character = character;
            c.modulation = 1.0;
            auto in = silence (rate, 3.2);
            for (size_t n = 0; n < (size_t) (2.0 * rate); ++n)
                in.left[n] = in.right[n] = (float) (0.1 * std::sin (2.0 * pi * 440.0 * (double) n / rate));
            const auto out = run (c, in, rate);
            const auto a = (size_t) (2.1 * rate), m = (size_t) rate;
            std::vector<double> magnitude;
            double loudest = 0.0;
            for (double f = 380.0; f <= 500.0; f += 0.5)
            {
                double re = 0.0, im = 0.0;
                for (size_t i = 0; i < m; ++i)
                {
                    const double w = (0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) m)) * out.left[a + i];
                    re += w * std::cos (2.0 * pi * f * (double) (a + i) / rate);
                    im -= w * std::sin (2.0 * pi * f * (double) (a + i) / rate);
                }
                magnitude.push_back (std::hypot (re, im));
                loudest = std::max (loudest, magnitude.back());
            }
            double low = 1e9, high = -1e9;
            for (size_t k = 0; k < magnitude.size(); ++k)
                if (magnitude[k] > 0.1 * loudest)
                {
                    low = std::min (low, 380.0 + 0.5 * (double) k);
                    high = std::max (high, 380.0 + 0.5 * (double) k);
                }
            return high - low;
        };
        checkRange ("Full Modulation: a held note's tail, its width 20 dB down, Cloud re Modern", spread (cloud) / spread (modern), 1.6, 4.0);
        checkRange ("Cloud, full Modulation: RT60 at Decay 4 s (s)", rt60 (bandPass (response (cloud, 4.0, 1.0).left, 1000.0, 1.0, rate), rate), 3.5, 4.5);

        // Freeze holds it, and it sleeps once the tail has gone
        {
            auto c = plain (2.0);
            c.character = cloud;
            auto in = noise (rate, 12.0);
            for (size_t n = (size_t) rate; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = 0.0f;
            const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
            {
                k.freeze = t >= 0.9;
                r.setControls (k);
            });
            checkRange ("Cloud: frozen level, 11-12 s vs 2-3 s (dB)", db (power (out.left, rate, 11.0, 12.0) / power (out.left, rate, 2.0, 3.0)), -0.5, 0.5);
        }
        {
            auto c = plain (2.0);
            c.character = cloud;
            c.modulation = 1.0;
            Reverb r;
            r.setControls (c);
            r.prepare (rate);
            auto in = impulse (rate, 30.0);
            for (size_t p = 0; p < in.left.size(); p += 512)
                r.process (in.left.data() + p, in.right.data() + p, false, (int) std::min<size_t> (512, in.left.size() - p));
            checkTrue ("Cloud: asleep 30 s after an impulse at Decay 2 s", r.isAsleep());
        }

        // Switching to and from Cloud in a tail: a crossfade, no jump
        {
            auto c = plain (3.0);
            c.modulation = 0.5;
            auto in = noise (rate, 4.0);
            for (size_t n = (size_t) rate; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = 0.0f;
            const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
            {
                k.character = t < 1.5 ? modern : (t < 2.0 ? cloud : (t < 2.5 ? vintage : cloud));
                r.setControls (k);
            });
            double worst = 0.0;
            for (double t : { 1.5, 2.0, 2.5 })
            {
                const double before = db (power (out.left, rate, t - 0.02, t)), after = db (power (out.left, rate, t, t + 0.02));
                worst = std::max (worst, std::abs (after - before));
            }
            checkRange ("Switching to and from Cloud: level change across a switch, 20 ms each side (dB)", worst, 0.0, 3.0);
            const auto high = fourthOrder (fourthOrder (out.left, 16000.0, true, rate), 16000.0, true, rate);
            double click = 0.0, around = 0.0;
            for (double t : { 1.5, 2.0, 2.5 })
            {
                click = std::max (click, power (high, rate, t, t + 0.025));
                around = std::max (around, power (high, rate, t - 0.2, t - 0.1));
            }
            checkRange ("Switching to and from Cloud: treble burst at a switch, re 100 ms before (dB)", db (click / around), -200.0, 3.0);
        }
    }

    std::printf ("\nPlate\n");
    {
        // The bank against the same modes run at the full rate, an impulse at several phases of its
        // decimation: right to the prototype's stopband once each mode has started
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            double worst = -400.0;
            for (int offset : { 0, 5, 11 })
            {
                ModalBank p;
                p.setDecay (2.0, 0.6, 0.5, false);
                p.prepare (rate, plateModes (rate));
                const int d = p.delaySamples(), length = (int) (0.12 * rate);
                std::vector<float> left ((size_t) (length + d + offset)), right (left.size());
                for (size_t n = 0; n < left.size(); ++n)
                    p.process ((int) n == offset ? 1.0f : 0.0f, left[n], right[n]);

                std::vector<double> reference ((size_t) length, 0.0);
                for (size_t i = 0; i < p.modeCount(); ++i)
                {
                    const auto m = p.mode (i);
                    if (m.left == 0.0)
                        continue;
                    const double w = 2.0 * pi * m.hz / rate, fall = std::exp (-m.perSecond / rate);
                    double c = 1.0, s = 0.0, a = m.left;
                    const double cw = std::cos (w), sw = std::sin (w);
                    for (auto& v : reference)
                    {
                        v += a * c;
                        const double next = c * cw - s * sw;
                        s = s * cw + c * sw;
                        c = next;
                        a *= fall;
                    }
                }
                double error = 0.0, signal = 0.0;
                for (auto n = (size_t) (0.01 * rate); n < reference.size(); ++n)
                {
                    const double e = left[n + (size_t) (d + offset)] - reference[n];
                    error += e * e;
                    signal += reference[n] * reference[n];
                }
                worst = std::max (worst, db (error / signal));
            }
            char name[96];
            std::snprintf (name, sizeof name, "Bank vs full-rate modes, 10-120 ms, at %.1f kHz (dB)", rate / 1000.0);
            checkRange (name, worst, -400.0, -55.0);
        }

        const double rate = 48000.0;
        // A steep band, so the lows' long ring and the highs' strong start don't leak into it
        const auto steepBand = [rate] (const std::vector<float>& x, double hz)
        {
            auto y = fourthOrder (fourthOrder (x, hz / 1.19, true, rate), hz / 1.19, true, rate);
            return fourthOrder (fourthOrder (y, hz * 1.19, false, rate), hz * 1.19, false, rate);
        };
        const auto platePlain = [] (double decaySeconds)
        {
            auto c = plain (decaySeconds);
            c.character = plate;
            return c;
        };

        // Decay: the controls' rate plus the plate's own loss, which is small at 1 kHz (a 4 s plate
        // rings 3.6 s there) and caps the highs: undamped, 5 s at 500 Hz falls to about 1.5 s at 10 kHz
        for (double decay : { 0.5, 2.0, 4.0 })
        {
            const auto out = run (platePlain (decay), impulse (rate, decay * 2.0 + 1.0), rate);
            const double expected = 1.0 / (1.0 / decay + (1.0 / 1.5 - 1.0 / 5.0) * 500.0 / 9500.0);
            char name[96];
            std::snprintf (name, sizeof name, "Plate: RT60 at 1 kHz / expected, Decay %.1f s", decay);
            checkRange (name, rt60 (bandPass (out.left, 1000.0, 1.0, rate), rate) / expected, 0.9, 1.1);
        }
        {
            const auto out = run (platePlain (5.0), impulse (rate, 8.0), rate);
            checkRange ("Plate, undamped (Decay 5 s): RT60 at 500 Hz (s)", rt60 (steepBand (out.left, 500.0), rate), 4.5, 5.5);
            checkRange ("Plate, undamped (Decay 5 s): RT60 at 10 kHz (s)", rt60 (steepBand (out.left, 10000.0), rate), 1.35, 1.65);
        }
        {
            auto c = platePlain (3.0);
            c.lowDecay = c.highDecay = 0.25;
            const auto out = run (c, impulse (rate, 5.0), rate);
            checkRange ("Plate: RT60 at 60 Hz / Decay (Low Decay 25%)", rt60 (fourthOrder (out.left, 60.0, false, rate), rate) / 3.0, 0.2, 0.36);
            checkRange ("Plate: RT60 at 12 kHz / Decay (High Decay 25%, and its own loss)",
                        rt60 (fourthOrder (out.left, 12000.0, true, rate), rate) / 3.0, 0.14, 0.24);
        }

        // Dispersion: highs travel faster, so they reach the pickup first
        {
            auto c = platePlain (2.0);
            c.preDelayMs = 20.0;
            const auto out = run (c, impulse (rate, 0.1), rate);
            const auto arrival = [&] (const std::vector<float>& x)
            {
                float top = 0.0f;
                for (float v : x)
                    top = std::max (top, std::abs (v));
                for (size_t n = 0; n < x.size(); ++n)
                    if (std::abs (x[n]) > 0.1f * top)
                        return 1000.0 * (double) n / rate;
                return 0.0;
            };
            // Bending waves' group velocity over the 0.59 m to the left pickup: 1.5 ms at 8 kHz, 6.0 ms
            // at 500 Hz (plus the bands' own delay, most at 500 Hz)
            const double high = arrival (steepBand (out.left, 8000.0)), low = arrival (steepBand (out.left, 500.0));
            // (the evened-out mode gains let a little of the highs through 0.6 ms early)
            checkRange ("Plate: 8 kHz arrives, Pre-delay 20 ms (ms; physics 21.5)", high, 20.6, 22.0);
            checkRange ("Plate: 500 Hz arrives after 8 kHz (ms; physics 4.5)", low - high, 3.8, 6.0);
        }

        // Stereo: two pickups at different distances, uncorrelated; one driver for both sides
        {
            const auto ir = run (platePlain (2.0), impulse (rate, 2.0), rate);
            checkRange ("Plate: correlation of left and right, impulse", correlation (ir.left, ir.right), -0.3, 0.3);
            auto in = noise (rate, 2.0);
            auto swapped = in;
            std::swap (swapped.left, swapped.right);
            const auto a = run (platePlain (2.0), in, rate), b = run (platePlain (2.0), swapped, rate);
            double most = 0.0, top = 0.0;
            for (size_t n = 0; n < a.left.size(); ++n)
            {
                most = std::max (most, (double) std::abs (a.left[n] - b.left[n]));
                top = std::max (top, (double) std::abs (a.left[n]));
            }
            checkRange ("Plate: one driver, swapping the input's sides (dB re peak)", 2.0 * db (most / top), -400.0, -120.0);
        }

        // Even through the guitar's range: no mode stands far out over its neighbours (an exact 2:1
        // plate, whose modes coincide in pairs, gives 12.7 dB here)
        {
            Controls c;
            c.mix = 1.0;
            c.character = plate;
            const auto ir = run (c, impulse (rate, 4.0), rate);
            double worst = 0.0;
            for (const auto* x : { &ir.left, &ir.right })
            {
                std::vector<double> bins;
                for (double f = 80.0; f < 330.0; f += 0.25)
                {
                    const double w = 2.0 * pi * f / rate, cw = std::cos (w), sw = std::sin (w);
                    double re = 0.0, im = 0.0, cs = 1.0, sn = 0.0;
                    for (float v : *x)
                    {
                        re += v * cs;
                        im += v * sn;
                        const double next = cs * cw - sn * sw;
                        sn = sn * cw + cs * sw;
                        cs = next;
                    }
                    bins.push_back (re * re + im * im);
                }
                double mean = 0.0;
                for (double b : bins)
                    mean += b / (double) bins.size();
                for (double b : bins)
                    worst = std::max (worst, db (b / mean));
            }
            checkRange ("Plate: strongest mode 80-330 Hz, re the band's mean (dB)", worst, 0.0, 10.0);
        }

        // Even through the mids too: with mode gains straight from the shapes, a few modes come out
        // far stronger than the rest, and the spectrum's spread over 1/6 octaves was 7.2 dB (Modern
        // 6.2, a random response 5.6); a tail like that rings on notes and sounds phasey
        {
            Controls c;
            c.mix = 1.0;
            c.character = plate;
            const auto ir = run (c, impulse (rate, 3.0), rate);
            double spread = 0.0;
            int bands = 0;
            for (const auto* x : { &ir.left, &ir.right })
                for (double centre : { 630.0, 1000.0, 1600.0, 2500.0 })
                {
                    double sum = 0.0, squares = 0.0;
                    int count = 0;
                    for (double f = centre / 1.06; f < centre * 1.06; f += 0.33)
                    {
                        const double w = 2.0 * pi * f / rate, cw = std::cos (w), sw = std::sin (w);
                        double re = 0.0, im = 0.0, cs = 1.0, sn = 0.0;
                        for (float v : *x)
                        {
                            re += v * cs;
                            im += v * sn;
                            const double next = cs * cw - sn * sw;
                            sn = sn * cw + cs * sw;
                            cs = next;
                        }
                        const double level = db (re * re + im * im);
                        sum += level;
                        squares += level * level;
                        ++count;
                    }
                    spread += std::sqrt (squares / count - (sum / count) * (sum / count));
                    ++bands;
                }
            checkRange ("Plate: spread of the spectrum over 1/6 octaves, 0.6-2.5 kHz (dB)", spread / bands, 0.0, 6.5);
        }

        // Level: the tail matches Modern's at the defaults, for a mono source with music's spectrum
        // (pink noise, the same in both sides). Uncorrelated sides come in 3 dB lower through the
        // plate's one driver.
        {
            auto in = noise (rate, 6.0);
            float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;     // Paul Kellet's pink filter
            for (size_t n = 0; n < in.left.size(); ++n)
            {
                const float w = in.left[n];
                b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f;
                b2 = 0.96900f * b2 + w * 0.1538520f; b3 = 0.86650f * b3 + w * 0.3104856f;
                b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
                in.left[n] = in.right[n] = 0.5f * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f);
                b6 = w * 0.115926f;
            }
            Controls c;
            c.mix = 1.0;
            const double modern = power (run (c, in, rate).left, rate, 3.0, 6.0);
            c.character = plate;
            const double plateLevel = power (run (c, in, rate).left, rate, 3.0, 6.0);
            checkRange ("Plate: wet level re Modern, defaults, mono pink noise (dB)", db (plateLevel / modern), -1.0, 1.0);
            c.character = spring;
            checkRange ("Spring: the same (dB)", db (power (run (c, in, rate).left, rate, 3.0, 6.0) / modern), -1.5, 1.5);
        }

        // As loud at every rate: a mid tone, the same at each
        {
            const auto levelAt = [] (double r)
            {
                auto in = noise (r, 3.0);
                for (size_t n = 0; n < in.left.size(); ++n)
                    in.left[n] = in.right[n] = 0.1f * (float) (std::sin (2.0 * 3.14159265358979 * 440.0 * (double) n / r)
                                                               + std::sin (2.0 * 3.14159265358979 * 1210.0 * (double) n / r));
                Controls c;
                c.mix = 1.0;
                c.character = plate;
                return power (run (c, in, r).left, r, 1.5, 3.0);
            };
            const double at48 = levelAt (48000.0);
            checkRange ("Plate: level at 44.1 kHz re 48 (dB)", db (levelAt (44100.0) / at48), -1.5, 1.5);
            checkRange ("Plate: level at 96 kHz re 48 (dB)", db (levelAt (96000.0) / at48), -1.5, 1.5);
        }

        // Freeze: held, and back to decaying after
        {
            auto c = platePlain (2.0);
            auto in = noise (rate, 30.0);
            for (size_t n = (size_t) rate; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = 0.0f;
            const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
            {
                k.freeze = t >= 0.9 && t < 26.0;
                r.setControls (k);
            });
            // Each band's energy is held exactly; modes under 1 Hz apart still beat, so the windows are long
            checkRange ("Plate: frozen level, 21-25 s vs 2-6 s (dB)", db (power (out.left, rate, 21.0, 25.0) / power (out.left, rate, 2.0, 6.0)), -0.15, 0.15);
            checkRange ("Plate: after unfreezing, 27.5-28 s vs 26.5-27 s (dB)",
                        db (power (out.left, rate, 27.5, 28.0) / power (out.left, rate, 26.5, 27.0)), -40.0, -10.0);
        }

        // Switching Modern to Plate in a tail: the tank takes no more input and rings out
        {
            auto c = plain (3.0);
            auto in = noise (rate, 6.0);
            for (size_t n = (size_t) (0.5 * rate); n < in.left.size(); ++n)
                in.left[n] = in.right[n] = 0.0f;
            const auto out = run (c, in, rate, false, [] (Reverb& r, Controls& k, double t)
            {
                k.character = t < 1.0 ? modern : plate;
                r.setControls (k);
            });
            checkTrue ("Switching to Plate in a tail: finite and below 20", finiteAndBelow (out, 20.0f));
            checkRange ("Switching to Plate: the tank's tail goes on, 1.0-1.1 s vs 0.9-1.0 s (dB)",
                        db (power (out.left, rate, 1.0, 1.1) / power (out.left, rate, 0.9, 1.0)), -3.0, 1.0);

            auto quiet = plain (2.0);
            quiet.character = plate;
            Reverb r;
            r.setControls (quiet);
            r.prepare (rate);
            auto burst = noise (rate, 0.2);
            auto rest = silence (rate, 12.0);
            r.process (burst.left.data(), burst.right.data(), false, (int) burst.left.size());
            for (size_t p = 0; p < rest.left.size(); p += 512)
                r.process (rest.left.data() + p, rest.right.data() + p, false, 512);
            checkTrue ("Plate: asleep 12 s after a burst at Decay 2 s", r.isAsleep());
        }
    }

    std::printf ("\nSpring\n");
    {
        const double rate = 48000.0;
        const auto springPlain = [] (double decaySeconds)
        {
            auto c = plain (decaySeconds);
            c.character = spring;
            c.preDelayMs = 20.0;
            c.dwell = 0.0;
            return c;
        };
        checkRange ("Spring: modes, about one for each turn", (double) springModes (rate).modes.size(), 900.0, 1000.0);
        checkRange ("Spring: the first coil's transition frequency (Hz)",
                    SpringModel::waveHz (SpringModel::coils[0].radiusMetres, SpringModel::slowestWavenumber (SpringModel::coils[0].radiusMetres)), 4250.0, 4350.0);

        // The highs come last: when each band's first chirp is at its peak, one way along the two
        // springs being 33 and 41 ms at low frequencies
        for (double r : { 44100.0, 48000.0, 96000.0 })
        {
            const auto ir = run (springPlain (2.0), impulse (r, 1.0), r).left;
            const auto arrival = [&] (double hz)
            {
                const auto y = bandPass (bandPass (ir, hz, 4.0, r), hz, 4.0, r);
                size_t best = 0;
                for (size_t n = (size_t) (0.02 * r); n < (size_t) (0.085 * r); ++n)
                    if (std::abs (y[n]) > std::abs (y[best]))
                        best = n;
                return 1000.0 * (double) best / r - 20.0;
            };
            char name[96];
            std::snprintf (name, sizeof name, "Spring: 1 kHz arrives, at %.1f kHz (ms)", r / 1000.0);
            checkRange (name, arrival (1000.0), 32.0, 44.0);
            checkRange ("Spring: 3.5 kHz arrives after 1 kHz (ms)", arrival (3500.0) - arrival (1000.0), 6.0, 35.0);
        }

        const auto ir = run (springPlain (2.0), impulse (rate, 6.0), rate);
        {
            // A muted note bubbles: the first echoes come apart, 66 and 82 ms after the first arrivals
            const auto y = bandPass (ir.left, 800.0, 1.4, rate);
            const double first = power (y, rate, 0.052, 0.072), between = power (y, rate, 0.088, 0.112), again = power (y, rate, 0.118, 0.138);
            checkRange ("Spring: between the echoes, re the first (dB)", db (between / first), -200.0, -10.0);
            checkRange ("Spring: between the echoes, re the second (dB)", db (between / again), -200.0, -10.0);
        }
        const auto above = fourthOrder (fourthOrder (ir.left, 8000.0, true, rate), 8000.0, true, rate);
        checkRange ("Spring: above 8 kHz, re the whole (dB)", db (power (above, rate, 0.02, 1.0) / power (ir.left, rate, 0.02, 1.0)), -200.0, -30.0);
        checkRange ("Spring: correlation of left and right, impulse", correlation (ir.left, ir.right), 0.2, 0.95);
        for (double decay : { 1.0, 3.0 })
        {
            const auto out = run (springPlain (decay), impulse (rate, decay * 2.0 + 1.0), rate);
            char name[96];
            std::snprintf (name, sizeof name, "Spring: RT60 at 1 kHz / Decay %.0f s", decay);
            checkRange (name, rt60 (bandPass (out.left, 1000.0, 1.4, rate), rate) / decay, 0.85, 1.15);
        }

        // Dwell: clean at 0, harmonics at the top, and a middling level about as loud
        const auto toneLevel = [&] (double dwell, double heard, float amplitude)
        {
            auto c = springPlain (1.0);
            c.dwell = dwell;
            const auto out = run (c, sine (rate, 500.0, 3.0, 3.0, amplitude), rate);
            return db (power (bandPass (bandPass (out.left, heard, 20.0, rate), heard, 20.0, rate), rate, 2.0, 3.0));
        };
        checkRange ("Spring, Dwell 0: 3rd harmonic (dB)", toneLevel (0.0, 1500.0, 0.1f) - toneLevel (0.0, 500.0, 0.1f), -200.0, -45.0);
        checkRange ("Spring, Dwell 100%: 3rd harmonic (dB)", toneLevel (1.0, 1500.0, 0.25f) - toneLevel (1.0, 500.0, 0.25f), -25.0, 3.0);
        checkRange ("Spring, Dwell 100% re 0, a middling level (dB)", toneLevel (1.0, 500.0, 0.125f) - toneLevel (0.0, 500.0, 0.125f), -3.0, 3.0);

        // Freeze, and switching to it and from it
        {
            auto in = noise (rate, 16.0);
            for (size_t n = (size_t) rate; n < in.left.size(); ++n)
                in.left[n] = in.right[n] = 0.0f;
            const auto out = run (springPlain (2.0), in, rate, false, [] (Reverb& r, Controls& k, double t)
            {
                k.freeze = t >= 0.9;
                r.setControls (k);
            });
            checkRange ("Spring: frozen level, 12-16 s vs 2-6 s (dB)", db (power (out.left, rate, 12.0, 16.0) / power (out.left, rate, 2.0, 6.0)), -0.3, 0.3);
        }
        for (int other : { (int) modern, (int) plate })
        {
            const auto in = sine (rate, 220.0, 4.0, 4.0);
            const auto out = run (springPlain (2.0), in, rate, false, [other] (Reverb& r, Controls& k, double t)
            {
                k.character = (int) (t * 4.0) % 2 == 0 ? (int) spring : other;
                k.dwell = 0.8;
                r.setControls (k);
            });
            float jump = 0.0f, biggest = 0.0f;
            for (size_t n = 1; n < out.left.size(); ++n)
            {
                jump = std::max (jump, std::abs (out.left[n] - out.left[n - 1]));
                biggest = std::max (biggest, std::abs (out.left[n]));
            }
            checkRange (other == plate ? "Spring and Plate, switched: biggest step / biggest sample"
                                       : "Spring and Modern, switched: biggest step / biggest sample", jump / biggest, 0.0, 0.25);
        }
    }

    std::printf ("\nShimmer and Bloom\n");
    {
        // Their other controls do nothing while both are off
        const double rate = 48000.0;
        Controls off;
        off.decaySeconds = 3.0;
        auto set = off;
        set.shimmerAmount = 0.9;
        set.shimmerInterval = 7;
        set.shimmerInterval2 = 19;
        set.bloomFeedback = 0.8;
        const auto a = run (off, noise (rate, 1.0), rate), b = run (set, noise (rate, 1.0), rate);
        checkTrue ("Off: Amount, intervals and Bloom Feedback change nothing", a.left == b.left && a.right == b.right);
    }
    {
        // Input: the octave against the note. Averaged over eight notes: a reverb's response to one sine
        // varies by several dB with the note, and a delay-line shifter's gain ripples with frequency.
        // Targets: Amount's own steps, measured the same way
        const double rate = 48000.0;
        const double notes[] { 392.0, 404.0, 415.3, 440.0, 466.2, 479.0, 493.9, 523.3 };
        const double targets[] { -9.5, -1.7, 6.4, 25.0 };
        for (int i = 0; i < 4; ++i)
        {
            auto c = shimmerBase (2.9);
            c.shimmerMode = shimmerInput;
            c.shimmerAmount = 0.25 * (i + 1);
            double sum = 0.0;
            for (double hz : notes)
            {
                const auto out = run (c, sine (rate, hz, 2.0, 0.5), rate);
                sum += levelAt (out, 2.0 * hz, rate, 1.0, 1.5) - levelAt (out, hz, rate, 1.0, 1.5);
            }
            char name[96];
            std::snprintf (name, sizeof name, "Input, Amount %d%%: octave against the note (dB)", 25 * (i + 1));
            checkRange (name, sum / 8.0, targets[i] - 3.0, targets[i] + 3.0);
        }

        // Regen: each pass climbs an octave. The steps from the note to its octave, and from two octaves
        // up to three
        const double first[] { -12.2, -10.2, -9.1, -8.7 }, third[] { -11.5, -9.6, -8.7, -8.5 };
        for (int i = 0; i < 4; ++i)
        {
            auto c = shimmerBase (2.9);
            c.shimmerMode = shimmerRegen;
            c.shimmerAmount = 0.25 * (i + 1);
            double up1 = 0.0, up3 = 0.0;
            for (double hz : notes)
            {
                const auto out = run (c, sine (rate, hz, 2.0, 0.5), rate);
                up1 += (levelAt (out, 2.0 * hz, rate, 1.0, 1.5) - levelAt (out, hz, rate, 1.0, 1.5)) / 8.0;
                up3 += (levelAt (out, 8.0 * hz, rate, 1.0, 1.5) - levelAt (out, 4.0 * hz, rate, 1.0, 1.5)) / 8.0;
            }
            char name[96];
            std::snprintf (name, sizeof name, "Regen, Amount %d%%: note to octave (dB)", 25 * (i + 1));
            checkRange (name, up1, first[i] - 3.0, first[i] + 3.0);
            std::snprintf (name, sizeof name, "Regen, Amount %d%%: two octaves up to three (dB)", 25 * (i + 1));
            checkRange (name, up3, third[i] - 4.5, third[i] + 4.5);
        }
    }
    {
        // A second interval adds its own ladder: +7 puts the fifth (1.5x) and the fifth's octave in
        const double rate = 48000.0, hz = 440.0;
        auto c = shimmerBase (2.9);
        c.shimmerMode = shimmerRegen;
        c.shimmerAmount = 0.75;
        const auto one = run (c, sine (rate, hz, 2.0, 0.5), rate);
        c.shimmerInterval2 = 7;
        const auto two = run (c, sine (rate, hz, 2.0, 0.5), rate);
        const double note = levelAt (two, hz, rate, 1.0, 1.5);
        checkRange ("Interval 2 +7: the fifth against the note (dB)", levelAt (two, 1.5 * hz, rate, 1.0, 1.5) - note, -25.0, -5.0);
        checkRange ("Interval 2 off: the fifth against the note (dB)", levelAt (one, 1.5 * hz, rate, 1.0, 1.5) - levelAt (one, hz, rate, 1.0, 1.5), -200.0, -40.0);
        // Down an octave: the note's lower octave appears, and stops at the loop's high-pass
        c.shimmerInterval = -12;
        c.shimmerInterval2 = 0;
        const auto down = run (c, sine (rate, hz, 2.0, 0.5), rate);
        checkRange ("Interval -12: the octave below against the note (dB)", levelAt (down, 0.5 * hz, rate, 1.0, 1.5) - levelAt (down, hz, rate, 1.0, 1.5), -25.0, -3.0);
    }
    {
        // The loop can't run away: the longest Decay, full Amount, both intervals, full Bloom Feedback,
        // a loud low E for 10 s, at every Character. Against the same without Shimmer
        const double rate = 48000.0;
        for (int character : { (int) modern, (int) vintage, (int) loFi, (int) plate, (int) cloud, (int) spring })
        {
            Controls c;
            c.mix = 1.0;
            c.decaySeconds = 30.0;
            c.lowDecay = 1.5;
            c.highDecay = 1.0;
            c.character = character;
            c.bloomSeconds = 0.8;
            c.bloomFeedback = 1.0;
            const auto plainOut = run (c, sine (rate, 82.41, 10.0, 20.0, 0.5f), rate);
            c.shimmerMode = shimmerRegen;
            c.shimmerAmount = 1.0;
            c.shimmerInterval2 = 19;
            const auto loop = run (c, sine (rate, 82.41, 10.0, 20.0, 0.5f), rate);
            // Both: Input's octave takes the note's place, and a plate rings louder an octave up, so
            // only the loop is held to the level without Shimmer
            c.shimmerMode = shimmerBoth;
            const auto out = run (c, sine (rate, 82.41, 10.0, 20.0, 0.5f), rate);
            float plainPeak = 0.0f;
            for (const auto* side : { &plainOut.left, &plainOut.right })
                for (float v : *side)
                    plainPeak = std::max (plainPeak, std::abs (v));
            const char* label = character == modern ? "Modern" : character == vintage ? "Vintage" : character == loFi ? "Lo-Fi"
                              : character == plate ? "Plate" : character == cloud ? "Cloud" : "Spring";
            char name[128];
            std::snprintf (name, sizeof name, "Runaway, %s: Regen finite, and within 6 dB of the peak without Shimmer", label);
            checkTrue (name, finiteAndBelow (loop, 2.0f * plainPeak));
            std::snprintf (name, sizeof name, "Runaway, %s: Both finite, and under +12 dBFS", label);
            checkTrue (name, finiteAndBelow (out, 4.0f));
            std::snprintf (name, sizeof name, "Runaway, %s: falling after the note, 11 s to 29 s (dB)", label);
            checkRange (name, db (power (out.left, rate, 28.0, 29.0)) - db (power (out.left, rate, 10.5, 11.5)), -200.0, -6.0);
        }
    }
    {
        // Freeze holds what's there without climbing: a note into Regen, frozen as it plays
        const double rate = 48000.0, hz = 440.0;
        auto c = shimmerBase (2.9);
        c.shimmerMode = shimmerRegen;
        c.shimmerAmount = 1.0;
        c.bloomSeconds = 0.5;
        const auto out = run (c, sine (rate, hz, 3.0, 30.0), rate, false, [] (Reverb& r, Controls& ctl, double t)
        {
            ctl.freeze = t >= 2.5;
            r.setControls (ctl);
        });
        // Averaged over 10 s: a held note's modes beat against each other over a few seconds
        const double held = db (power (out.left, rate, 4.0, 14.0)), later = db (power (out.left, rate, 22.0, 32.0));
        checkRange ("Freeze with Shimmer and Bloom: level, 4-14 s against 22-32 s (dB)", later - held, -0.3, 0.3);
        checkRange ("Freeze with Shimmer: two octaves up, 4-14 s against 22-32 s (dB)",
                    levelAt (out, 4.0 * hz, rate, 22.0, 32.0) - levelAt (out, 4.0 * hz, rate, 4.0, 14.0), -0.5, 0.5);
    }
    {
        // Bloom: the tail peaks about the time set, and comes within 3 dB of it a little before
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            for (double seconds : { 0.2, 0.5, 0.8 })
            {
                auto c = shimmerBase (2.5);
                c.bloomSeconds = seconds;
                const auto [peak, within] = energyPeak (run (c, impulse (rate, 6.0), rate), rate);
                char name[96];
                std::snprintf (name, sizeof name, "Bloom %.1f s, %.1f kHz: the peak (s)", seconds, rate / 1000.0);
                checkRange (name, peak, 0.8 * seconds, 1.35 * seconds);
                std::snprintf (name, sizeof name, "Bloom %.1f s, %.1f kHz: within 3 dB of it (s)", seconds, rate / 1000.0);
                checkRange (name, within, 0.5 * seconds, 1.0 * seconds);
            }
        }
        const double rate = 48000.0;
        const auto plainPeak = energyPeak (run (shimmerBase (2.5), impulse (rate, 6.0), rate), rate).first;
        checkRange ("No Bloom: the peak (s)", plainPeak, 0.0, 0.1);
    }
    {
        // Bloom Feedback lengthens the tail, the lows less than the mids
        const double rate = 48000.0;
        auto c = shimmerBase (2.5);
        c.bloomSeconds = 0.5;
        c.bloomFeedback = 0.5;
        const auto half = run (c, impulse (rate, 12.0), rate);
        c.bloomFeedback = 1.0;
        const auto full = run (c, impulse (rate, 60.0), rate);
        const double mid = rt60 (bandPass (full.left, 1000.0, 1.0, rate), rate);
        checkRange ("Bloom Feedback 50%: mid decay (s)", rt60 (bandPass (half.left, 1000.0, 1.0, rate), rate), 2.4, 5.0);
        checkRange ("Bloom Feedback 100%: mid decay (s)", mid, 25.0, 55.0);
        const auto lows = bandPass (bandPass (full.left, 150.0, 2.0, rate), 150.0, 2.0, rate);
        checkRange ("Bloom Feedback 100%: low decay / mid decay", rt60 (lows, rate) / mid, 0.05, 0.5);
    }
    {
        // On and off as it plays, at every Character: no jump bigger than the sound's own, and it sleeps after
        const double rate = 48000.0;
        for (int character : { (int) modern, (int) vintage, (int) loFi, (int) plate, (int) cloud, (int) spring })
        {
            auto c = shimmerBase (2.0);
            c.mix = 0.5;
            c.character = character;
            const auto out = run (c, sine (rate, 220.0, 3.0, 9.0), rate, false, [] (Reverb& r, Controls& ctl, double t)
            {
                ctl.shimmerMode = t >= 0.5 && t < 1.5 ? shimmerBoth : shimmerOff;
                ctl.bloomSeconds = t >= 1.0 && t < 2.0 ? 0.4 : 0.0;
                r.setControls (ctl);
            });
            float jump = 0.0f, biggest = 0.0f;
            for (size_t n = 1; n < out.left.size(); ++n)
            {
                jump = std::max (jump, std::abs (out.left[n] - out.left[n - 1]));
                biggest = std::max (biggest, std::abs (out.left[n]));
            }
            char name[96];
            std::snprintf (name, sizeof name, "Switching on and off, Character %d: biggest step / biggest sample", character);
            checkRange (name, jump / biggest, 0.0, 0.1);

            Reverb r;
            r.setControls (c);
            r.prepare (rate);
            auto ctl = c;
            ctl.shimmerMode = shimmerRegen;
            ctl.bloomSeconds = 0.3;
            r.setControls (ctl);
            auto burst = noise (rate, 0.2);
            auto rest = silence (rate, 12.0);
            r.process (burst.left.data(), burst.right.data(), false, (int) burst.left.size());
            for (size_t p = 0; p < rest.left.size(); p += 512)
                r.process (rest.left.data() + p, rest.right.data() + p, false, 512);
            std::snprintf (name, sizeof name, "Shimmer and Bloom, Character %d: asleep 12 s after a burst", character);
            checkTrue (name, r.isAsleep());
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
    {
        const double rate = 48000.0, seconds = 10.0;
        Controls c;
        c.character = plate;
        auto in = noise (rate, seconds);
        const auto start = std::chrono::steady_clock::now();
        const auto out = run (c, in, rate);
        const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("     stereo at 48 kHz, Plate: %.0fx real time (this build is sanitized)\n", seconds / elapsed);
        // The sanitizer checks every load of the mode loop and stops it vectorizing: an -O2 build
        // without it runs the Plate at about 39x real time
        checkCost ("Real-time factor, Plate (sanitized build)", seconds / elapsed, 0.8, 1e9);
        (void) out;
    }

    {
        const double rate = 48000.0, seconds = 20.0;
        Controls c;
        c.modulation = 0.5;
        c.shimmerMode = shimmerBoth;
        c.shimmerInterval2 = 7;
        c.bloomSeconds = 0.5;
        c.bloomFeedback = 0.5;
        auto in = noise (rate, seconds);
        const auto start = std::chrono::steady_clock::now();
        const auto out = run (c, in, rate);
        const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("     stereo at 48 kHz, Shimmer (two intervals) and Bloom: %.0fx real time (this build is sanitized)\n", seconds / elapsed);
        checkCost ("Real-time factor, Shimmer and Bloom (sanitized build)", seconds / elapsed, 15.0, 1e9);
        (void) out;
    }

    std::printf ("\nThe editor's picture\n");
    {
        // Levels in equal slices over the picture's own time; the tail's fall a second, left side
        const auto fallPerSecond = [] (const Tail& tail)
        {
            const double slices = (double) tail.left.size() / tail.seconds;
            const auto level = [&] (double at)
            {
                double p = 0.0;
                const auto from = (size_t) (at * slices), count = std::max<size_t> (1, (size_t) (0.25 * slices));
                for (size_t k = from; k < from + count; ++k)
                    p += (double) tail.left[k] * tail.left[k] / (double) count;
                return db (p);
            };
            return level (0.5) - level (1.5);
        };
        auto c = plain (2.0);
        const auto tail = previewTail (c, 80);
        checkTrue ("picture: as many slices as asked, each side", tail.left.size() == 80 && tail.right.size() == 80 && tail.bright.size() == 80);
        checkTrue ("picture: all wet shows no sound played", tail.played < 1.0e-6f);
        checkRange ("picture: Decay 2 s falls about 30 dB a second (dB)", fallPerSecond (tail), 25.0, 35.0);
        c.decaySeconds = 4.0;
        const auto longer = previewTail (c, 80);
        checkRange ("picture: Decay 4 s falls about 15 dB a second (dB)", fallPerSecond (longer), 11.0, 19.0);
        checkTrue ("picture: a longer Decay takes a longer picture", longer.seconds > tail.seconds);

        c.mix = 0.0;
        const auto dry = previewTail (c, 80);
        checkTrue ("picture: all dry shows only the sound played",
                   dry.played > 0.99f && *std::max_element (dry.left.begin(), dry.left.end()) < 1.0e-6f);

        c.mix = 1.0;
        c.highDecay = 0.25;
        const auto dull = previewTail (c, 80);
        checkTrue ("picture: a lower High Decay darkens the tail", dull.bright[30] < longer.bright[30] - 0.05f);
        c.freeze = true;
        const auto held = previewTail (c, 80);
        checkRange ("picture: Freeze holds level (dB over the second half)", 20.0 * std::log10 (held.left[75] / held.left[45]), -2.0, 2.0);
    }

    // Duck
    for (int character : { (int) modern, (int) plate, (int) spring })
    {
        auto c = plain (3.0);
        c.character = character;
        auto in = noise (48000.0, 1.0);
        in.left.resize (48000 * 4, 0.0f);
        in.right.resize (48000 * 4, 0.0f);
        const auto without = run (c, in, 48000.0);
        c.duckDb = 12.0;
        const auto with = run (c, in, 48000.0);
        const auto change = [&] (double from, double to)
        {
            double a = 0.0, b = 0.0;
            for (auto n = (size_t) (from * 48000.0); n < (size_t) (to * 48000.0); ++n)
            {
                a += (double) with.left[n] * with.left[n];
                b += (double) without.left[n] * without.left[n];
            }
            return db (a / b);
        };
        checkRange ("Duck 12 dB: the tail under the playing (dB)", change (0.3, 0.95), -12.1, -11.8);
        checkRange ("Duck: the tail 1.5 s after (dB)", change (2.4, 2.8), -0.6, 0.0);

        const auto before = previewTail (c, 80);
        c.duckDb = 0.0;
        const auto after = previewTail (c, 80);
        checkTrue ("Duck: the picture is as without it", before.left == after.left && before.right == after.right);
    }

    std::printf ("\n%s\n", failures == 0 ? "All reverb tests passed" : "Some reverb tests FAILED");
    return failures == 0 ? 0 : 1;
}
