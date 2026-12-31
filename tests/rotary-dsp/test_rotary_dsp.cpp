// Checks the rotary speaker: the rotors' speeds and how long they take to change; the horn's Doppler
// against its speed and radius; the crossover flat; its level near the input's, and steady over
// Drive, Distance and the models; Width 0 mono; no clicks as anything is switched; the same output
// whatever the block size; asleep in silence, still turning; finite at the extremes; and its cost.
// Build and run: tests/rotary-dsp/run.sh

#include "../../Source/Plugins/RotaryDsp.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <random>
#include <tuple>
#include <vector>

using namespace RotaryDsp;

namespace
{
int failures = 0;
constexpr double rate = 48000.0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

double dbOf (double x) { return 20.0 * std::log10 (std::max (x, 1e-30)); }

struct Stereo { std::vector<float> left, right; };
using Change = std::function<void (Controls&, double)>;

Stereo run (Controls c, const std::vector<float>& in, int block = 256, const Change& change = {}, double sampleRate = rate)
{
    Stereo s { in, in };
    Rotary r;
    r.setControls (c);
    r.prepare (sampleRate);
    for (size_t start = 0; start < in.size(); start += (size_t) block)
    {
        if (change)
        {
            change (c, (double) start / sampleRate);
            r.setControls (c);
        }
        r.process (s.left.data() + start, s.right.data() + start, (int) std::min ((size_t) block, in.size() - start));
    }
    return s;
}

std::vector<float> sine (double hz, double amp, double seconds)
{
    std::vector<float> x ((size_t) (seconds * rate));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (float) (amp * std::sin (2.0 * pi * hz * (double) i / rate));
    return x;
}

/** Pink noise, about -20 dBFS. */
std::vector<float> pink (double seconds)
{
    std::mt19937 random (7);
    std::normal_distribution<double> white (0.0, 1.0);
    double a = 0, b = 0, c = 0;
    std::vector<float> x ((size_t) (seconds * rate));
    for (auto& v : x)
    {
        const double w = white (random);
        a = 0.99765 * a + w * 0.0990460;
        b = 0.96300 * b + w * 0.2965164;
        c = 0.57000 * c + w * 1.0526913;
        v = (float) (0.05 * (a + b + c + w * 0.1848));
    }
    return x;
}

double rms (const std::vector<float>& x, double from, double to)
{
    double sum = 0.0;
    size_t n = 0;
    for (auto i = (size_t) (from * rate); i < std::min (x.size(), (size_t) (to * rate)); ++i, ++n)
        sum += (double) x[i] * x[i];
    return std::sqrt (sum / (double) std::max<size_t> (n, 1));
}

/** Seconds until both speeds are within 2% of the change from where they're going. */
void changeTimes (Controls from, Controls to, double& hornSeconds, double& drumSeconds)
{
    Rotary r;
    r.setControls (from);
    r.prepare (rate);
    const double horn0 = r.hornRpm(), drum0 = r.drumRpm();
    r.setControls (to);
    Rotary end;
    end.setControls (to);
    end.prepare (rate);
    hornSeconds = drumSeconds = 0.0;
    std::vector<float> a (48), b (48);
    for (int ms = 0; ms < 30000; ++ms)
    {
        r.process (a.data(), b.data(), 48);
        if (std::abs (r.hornRpm() - end.hornRpm()) > 0.02 * std::abs (horn0 - end.hornRpm())) hornSeconds = (ms + 1) / 1000.0;
        if (std::abs (r.drumRpm() - end.drumRpm()) > 0.02 * std::abs (drum0 - end.drumRpm())) drumSeconds = (ms + 1) / 1000.0;
    }
}

/** The worst of a tone's harmonics to fold back under 16 kHz, re the tone, in the last second. hz is
    whole, so that they land on whole Hz. */
double foldedBack (const std::vector<float>& x, int hz)
{
    constexpr int hostRate = (int) rate;
    const auto level = [&] (int at)
    {
        double re = 0.0, im = 0.0;
        for (int n = 0; n < hostRate; ++n)
        {
            const double p = 2.0 * pi * (double) ((long long) n * at % hostRate) / hostRate;
            const double v = (double) x[x.size() - (size_t) hostRate + (size_t) n];
            re += v * std::cos (p);
            im += v * std::sin (p);
        }
        return std::sqrt (re * re + im * im);
    };
    double worst = 0.0;
    for (int h = 2; h <= 60; ++h)
    {
        const int at = std::min (h * hz % hostRate, hostRate - h * hz % hostRate);
        if (h * hz > hostRate / 2 && at > 20 && at < 16000 && at % hz != 0)
            worst = std::max (worst, level (at));
    }
    return dbOf (worst / level (hz));
}
}

int main()
{
    std::printf ("The amp: a sine's harmonics folded back under 16 kHz (dB)\n");
    for (const auto& [amp, hz, most] : { std::tuple { 0.25, 4999, -45.0 }, std::tuple { 1.0, 1249, -55.0 } })
    {
        Amp driven;
        driven.setDrive (1.0);
        driven.prepare (rate);
        driven.reset();
        auto x = sine (hz, amp, 1.5);
        for (auto& v : x)
            v = (float) driven.process (v);
        char name[96];
        std::snprintf (name, sizeof name, "Drive 100%%, %d Hz at %.0f dBFS", hz, dbOf (amp));
        checkRange (name, foldedBack (x, hz), -300.0, most);
    }

    std::printf ("\nRotors\n");
    {
        Controls slow, fast;
        fast.fast = true;
        Rotary r;
        r.setControls (slow);
        r.prepare (rate);
        checkRange ("Slow: horn (rpm)", r.hornRpm(), 43.9, 44.1);
        checkRange ("Slow: drum (rpm)", r.drumRpm(), 41.9, 42.1);
        r.setControls (fast);
        r.reset();
        checkRange ("Fast: horn (rpm)", r.hornRpm(), 401.0, 403.0);
        checkRange ("Fast: drum (rpm)", r.drumRpm(), 371.0, 373.0);

        double horn = 0.0, drum = 0.0;
        changeTimes (slow, fast, horn, drum);
        checkRange ("Slow to fast: horn (s)", horn, 1.71, 1.89);
        checkRange ("Slow to fast: drum (s)", drum, 6.65, 7.35);
        changeTimes (fast, slow, horn, drum);
        checkRange ("Fast to slow: horn (s)", horn, 2.28, 2.52);
        checkRange ("Fast to slow: drum (s)", drum, 5.22, 5.78);
        fast.acceleration = slow.acceleration = 2.0;
        changeTimes (slow, fast, horn, drum);
        checkRange ("Acceleration 200%: horn (s)", horn, 0.85, 0.95);

        Controls brake = fast;
        brake.brake = true;
        r.setControls (brake);
        std::vector<float> a (4800), b (4800);
        for (int i = 0; i < 100; ++i)
            r.process (a.data(), b.data(), 4800);
        checkRange ("Brake: horn, 10 s on (rpm)", r.hornRpm(), 0.0, 0.0);
        checkRange ("Brake: drum, 10 s on (rpm)", r.drumRpm(), 0.0, 0.0);
    }

    std::printf ("\nDoppler\n");
    {
        // The direct path alone: the horn's mouth moves at 2 pi x 0.19 x 6.7 = 8.0 m/s, 41 cents up
        // and 40 down; its darkening as it turns away shifts the phase a little too
        Controls c;
        c.fast = true;
        c.width = 0.0;
        c.drive = 0.0;
        auto out = sine (3000.0, 0.1, 4.0);
        auto other = out;
        Rotary straight;
        straight.setControls (c);
        straight.setDirectOnly (true);
        straight.prepare (rate);
        straight.process (out.data(), other.data(), (int) out.size());
        std::complex<double> poles[3] {};
        double previous = 0.0, highest = 0.0, lowest = 0.0;
        const double k = 1.0 - std::exp (-2.0 * pi * 400.0 / rate);
        for (size_t i = 0; i < out.size(); ++i)
        {
            auto x = (double) out[i] * std::polar (1.0, -2.0 * pi * 3000.0 * (double) i / rate);
            for (auto& p : poles)
                x = p += k * (x - p);
            const double phase = std::arg (x);
            double step = phase - previous;
            previous = phase;
            step -= 2.0 * pi * std::round (step / (2.0 * pi));
            const double cents = 1200.0 * std::log2 (1.0 + step * rate / (2.0 * pi * 3000.0));
            if (i > 24000)
            {
                highest = std::max (highest, cents);
                lowest = std::min (lowest, cents);
            }
        }
        checkRange ("Fast, 3 kHz: highest pitch (cents)", highest, 37.5, 44.5);
        checkRange ("Fast, 3 kHz: lowest pitch (cents)", lowest, -44.5, -37.5);

        const auto spread = [&] (bool fast, double hz)
        {
            Controls s;
            s.fast = fast;
            const auto y = run (s, sine (hz, 0.1, 6.0), 256).left;
            double loud = 0.0, soft = 1.0;
            for (double t = 1.0; t < 5.9; t += 0.01)
            {
                const double level = rms (y, t, t + 0.02);
                loud = std::max (loud, level);
                soft = std::min (soft, level);
            }
            return dbOf (loud / soft);
        };
        checkRange ("Fast: level swing at 2 kHz (dB)", spread (true, 2000.0), 3.0, 9.0);
        checkRange ("Fast: level swing at 400 Hz, the drum (dB)", spread (true, 400.0), 3.0, 7.0);
        checkRange ("Fast: level swing at 60 Hz (dB)", spread (true, 60.0), 0.0, 2.5);

        // The highs' level, tones from 1.2 to 5 kHz together, sways once a turn; if it moves as much
        // several times a turn, it flutters
        std::vector<double> power (500);
        for (int k = 0; k < 16; ++k)
        {
            Controls f;
            f.fast = true;
            const auto y = run (f, sine (1200.0 * std::pow (5000.0 / 1200.0, k / 15.0), 0.05, 6.0)).left;
            for (size_t i = 0; i < power.size(); ++i)
                power[i] += std::pow (rms (y, 1.0 + 0.01 * (double) i, 1.01 + 0.01 * (double) i), 2);
        }
        double mean = 0.0;
        for (double p : power)
            mean += std::sqrt (p) / (double) power.size();
        const auto moves = [&] (int timesATurn)
        {
            std::complex<double> sum = 0.0;
            for (size_t i = 0; i < power.size(); ++i)
                sum += (1.0 - std::cos (2.0 * pi * (double) i / (double) power.size())) * (std::sqrt (power[i]) / mean - 1.0)
                       * std::polar (1.0, -2.0 * pi * 402.0 / 60.0 * timesATurn * 0.01 * (double) i);
            return 2.0 * std::abs (sum) / (double) power.size();
        };
        double faster = 0.0;
        for (int h = 2; h <= 8; ++h)
            faster += std::pow (moves (h), 2);
        checkRange ("Fast: the highs' sway, once a turn (%)", 100.0 * moves (1), 12.0, 35.0);
        checkRange ("Fast: the highs' flutter, 2 to 8 times a turn (%)", 100.0 * std::sqrt (faster), 0.0, 14.0);
    }

    std::printf ("\nLevels\n");
    {
        Rotary r;
        r.prepare (rate);
        double worst = 0.0;
        for (double hz = 50.0; hz < 15000.0; hz *= 1.2)
        {
            Rotary x;
            x.prepare (rate);
            double peak = 0.0;
            for (int i = 0; i < 9600; ++i)
            {
                const double y = x.crossoverSum (std::sin (2.0 * pi * hz * i / rate));
                if (i > 4800)
                    peak = std::max (peak, std::abs (y));
            }
            worst = std::max (worst, std::abs (dbOf (peak)));
        }
        checkRange ("The crossover's two sides together, 50 Hz to 15 kHz (dB from flat)", worst, 0.0, 0.5);

        const auto in = pink (8.0);
        const double dry = rms (in, 1.0, 8.0);
        const auto level = [&] (Controls c)
        {
            c.fast = true;
            const auto out = run (c, in);
            return dbOf (std::sqrt (0.5 * (std::pow (rms (out.left, 1.0, 8.0), 2) + std::pow (rms (out.right, 1.0, 8.0), 2))) / dry);
        };
        checkRange ("Pink noise, defaults, re the input (dB)", level ({}), -1.5, 1.5);
        Controls c;
        c.distance = 0.05;
        checkRange ("The same, microphones close (dB)", level (c), -2.0, 2.0);
        c.distance = 1.5;
        checkRange ("The same, microphones far (dB)", level (c), -2.0, 2.0);
        c = {};
        c.drive = 1.0;
        checkRange ("The same, Drive 100% (dB)", level (c), -3.0, 4.0);
        c = {};
        c.model = drumOnly;
        checkRange ("The same, Drum (dB)", level (c), -2.0, 2.0);
        c.speaker = false;
        checkRange ("The same, Drum without its speaker (dB)", level (c), -1.0, 1.0);

        // Without its speaker: no amp, so Drive does nothing and the level carries straight through,
        // and the lows and highs the speaker takes off are back
        const auto drum = [&] (bool speaker, double drive, double hz, double amp)
        {
            Controls d;
            d.model = drumOnly;
            d.speaker = speaker;
            d.drive = drive;
            d.fast = true;
            return dbOf (rms (run (d, sine (hz, amp, 4.0)).left, 1.0, 4.0) / (amp * std::sqrt (0.5)));
        };
        checkRange ("Drum without its speaker: Drive 100% against 0 (dB)", drum (false, 1.0, 400.0, 0.3) - drum (false, 0.0, 400.0, 0.3), 0.0, 0.0);
        checkRange ("Drum without its speaker: loud against quiet (dB)", drum (false, 0.0, 400.0, 0.9) - drum (false, 0.0, 400.0, 0.01), -0.01, 0.01);
        checkRange ("50 Hz against 400 Hz, its speaker off against on (dB)", drum (false, 0.0, 50.0, 0.05) - drum (false, 0.0, 400.0, 0.05)
                                                                              - drum (true, 0.0, 50.0, 0.05) + drum (true, 0.0, 400.0, 0.05), 8.0, 16.0);
        checkRange ("10 kHz against 400 Hz, its speaker off against on (dB)", drum (false, 0.0, 10000.0, 0.05) - drum (false, 0.0, 400.0, 0.05)
                                                                               - drum (true, 0.0, 10000.0, 0.05) + drum (true, 0.0, 400.0, 0.05), 9.0, 18.0);

        c = {};
        c.width = 0.0;
        const auto mono = run (c, pink (1.0));
        double apart = 0.0;
        for (size_t i = 0; i < mono.left.size(); ++i)
            apart = std::max (apart, (double) std::abs (mono.left[i] - mono.right[i]));
        checkRange ("Width 0: left and right the same", apart, 0.0, 1.0e-6);

        c = {};
        c.active = false;
        const auto bypassed = run (c, in);
        double changed = 0.0;
        for (size_t i = 0; i < in.size(); ++i)
            changed = std::max (changed, (double) std::abs (bypassed.left[i] - in[i]));
        checkRange ("Bypassed: the input as it came", changed, 0.0, 0.0);
    }

    std::printf ("\nSwitching\n");
    {
        const auto in = sine (220.0, 0.3, 4.0);
        const auto biggestStep = [&] (const Change& change)
        {
            const auto out = run ({}, in, 256, change);
            double step = 0.0, biggest = 0.0;
            for (size_t i = 4800; i < in.size(); ++i)
            {
                step = std::max (step, (double) std::abs (out.left[i] - out.left[i - 1]));
                biggest = std::max (biggest, (double) std::abs (out.left[i]));
            }
            return step / biggest;
        };
        // A 220 Hz tone moves by up to 0.029 of its peak a sample
        checkRange ("Steady: biggest step / biggest sample", biggestStep ({}), 0.0, 0.05);
        const auto odd = [] (double t) { return (int) (t * 10.0) % 2 != 0; };

        // Loud into the horn, then all but silent with the drum alone, long enough for that to die away
        auto loudThenQuiet = sine (3000.0, 0.5, 1.0);
        for (size_t i = 24000; i < loudThenQuiet.size(); ++i)
            loudThenQuiet[i] = 1.0e-5f;
        const auto back = run ({}, loudThenQuiet, 48, [] (Controls& c, double t) { c.model = t >= 0.47 && t < 0.8 ? drumOnly : hornAndDrum; });
        double old = 0.0;
        for (size_t i = (size_t) (0.79 * rate); i < back.left.size(); ++i)
            old = std::max (old, (double) std::abs (back.left[i]));
        checkRange ("Back to the horn: nothing of what it last played (peak)", old, 0.0, 1.0e-3);
        checkRange ("Speed every 100 ms", biggestStep ([&] (Controls& c, double t) { c.fast = odd (t); }), 0.0, 0.05);
        checkRange ("Models every 100 ms", biggestStep ([&] (Controls& c, double t) { c.model = odd (t) ? 1 : 0; }), 0.0, 0.06);
        checkRange ("Drum's speaker every 100 ms", biggestStep ([&] (Controls& c, double t) { c.model = drumOnly; c.speaker = odd (t); }), 0.0, 0.06);
        checkRange ("Bypass every 100 ms", biggestStep ([&] (Controls& c, double t) { c.active = ! odd (t); }), 0.0, 0.06);
        checkRange ("Distance, Width, Balance and Drive every 100 ms", biggestStep ([&] (Controls& c, double t)
        {
            c.distance = odd (t) ? 1.5 : 0.05;
            c.width = odd (t) ? 1.0 : 0.0;
            c.balance = odd (t) ? 1.0 : -1.0;
            c.drive = odd (t) ? 0.6 : 0.0;
        }), 0.0, 0.08);
    }

    std::printf ("\nIn use\n");
    {
        const auto in = pink (2.0);
        Controls c;
        c.fast = true;
        const auto a = run (c, in, 64), b = run (c, in, 480), d = run (c, in, 37);
        checkRange ("The same whatever the block size", a.left == b.left && b.right == d.right && a.left == d.left ? 1.0 : 0.0, 1.0, 1.0);

        Rotary r;
        r.prepare (rate);
        std::vector<float> left (in.begin(), in.begin() + 4800), right = left, zeros (4800), zeros2 (4800);
        r.process (left.data(), right.data(), 4800);
        checkRange ("Awake after noise", r.isAwake() ? 1.0 : 0.0, 1.0, 1.0);
        for (int i = 0; i < 10; ++i)
            r.process (zeros.data(), zeros2.data(), 4800);
        checkRange ("Asleep after 1 s of silence", r.isAwake() ? 1.0 : 0.0, 0.0, 0.0);
        double left2 = 0.0;
        for (float v : zeros)
            left2 = std::max (left2, (double) std::abs (v));
        checkRange ("And silent", left2, 0.0, 0.0);

        for (double sampleRate : { 22050.0, 44100.0, 192000.0 })
        {
            std::mt19937 random (3);
            std::uniform_real_distribution<float> any (-4.0f, 4.0f);
            std::vector<float> wild ((size_t) sampleRate);
            for (auto& v : wild)
                v = any (random);
            wild[100] = std::numeric_limits<float>::quiet_NaN();
            wild[200] = std::numeric_limits<float>::infinity();
            Controls e;
            e.fast = true;
            e.fastTrim = 1.5;
            e.drive = 1.0;
            e.distance = 1.5;
            e.width = 1.0;
            const auto out = run (e, wild, 512, [] (Controls& k, double t) { k.distance = std::fmod (t, 0.1) > 0.05 ? 0.05 : 1.5; }, sampleRate);
            double biggest = 0.0;
            for (float v : out.left)
                biggest = std::isfinite (v) ? std::max (biggest, (double) std::abs (v)) : 1.0e9;
            char name[64];
            std::snprintf (name, sizeof name, "Loud noise at %.1f kHz: finite, biggest sample", sampleRate / 1000.0);
            checkRange (name, biggest, 0.0, 12.0);
        }

        // Its cost, without the sanitizers' (about 4 times)
        const auto longer = pink (10.0);
        const auto start = std::chrono::steady_clock::now();
        run (c, longer);
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("     %-66s %10.4f\n", "Cost, sanitized (% of a core at 48 kHz)", 10.0 * seconds);
    }

    std::printf (failures == 0 ? "\nAll rotary tests passed\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
