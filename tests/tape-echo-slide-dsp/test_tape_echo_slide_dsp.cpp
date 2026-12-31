// Checks the sliding-head tape echo's processing: its circuit against figures from a separate
// solver, the first echo's level and tone, runaway, the tape's distortion, the delay, the pitch
// as the head slides, the head overtaking the tape, wow and flutter, Sync, Bright, blank tape,
// sleeping, bad input, other sample rates and the cost.
// Build and run: tests/tape-echo-slide-dsp/run.sh

#include "../../Source/Plugins/TapeEchoSlideDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

using namespace TapeEchoDsp;
using Slide::SlideEcho;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-15)); }

Slide::Controls steady()
{
    Slide::Controls c;
    c.sustain = 0.0;
    c.wear = 0.0;
    return c;
}

/** The delay knob for a delay in seconds. */
double at (double seconds) { return (seconds - Slide::shortestDelay) / (Slide::longestDelay - Slide::shortestDelay); }

void run (SlideEcho& echo, std::vector<float>& x, size_t from = 0, size_t to = 0)
{
    to = to == 0 ? x.size() : to;
    for (size_t i = from; i < to; i += 256)
    {
        float* p = x.data() + i;
        echo.process (&p, 1, (int) std::min<size_t> (256, to - i));
    }
}

std::vector<float> sine (double hz, double dbfs, double seconds, double rate)
{
    std::vector<float> x ((size_t) (seconds * rate));
    const double a = std::pow (10.0, dbfs / 20.0) * std::sqrt (2.0);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (float) (a * std::sin (2.0 * pi * hz * (double) i / rate));
    return x;
}

/** The energy around hz, wide enough for wow and flutter's sidebands, Hann window. */
double bandLevel (const std::vector<float>& y, size_t start, size_t length, double hz, double rate)
{
    const double width = std::max (0.03 * hz, 15.0), step = rate / (double) length;
    double energy = 0.0;
    for (double f = std::max (step, hz - width); f <= hz + width; f += step)
    {
        std::complex<double> sum = 0.0, turn = 1.0;
        const auto by = std::exp (std::complex<double> (0.0, -2.0 * pi * f / rate));
        for (size_t i = 0; i < length; ++i, turn *= by)
            sum += (0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) length)) * y[start + i] * turn;
        energy += std::norm (sum);
    }
    return std::sqrt (energy);
}

/** The gain (dB) at hz: the first echo's alone (Volume at full), or the dry's (at zero). */
double gainDb (double hz, Slide::Controls c, double dbfs = -40.0, double rate = 48000.0)
{
    SlideEcho echo;
    echo.prepare (rate, 1);
    c.delay = 0.0;
    echo.setControls (c);
    echo.reset();
    auto x = sine (hz, dbfs, 0.6, rate);
    const auto in = x;
    run (echo, x);
    const auto start = (size_t) (0.25 * rate), length = (size_t) (0.3 * rate);
    return db (bandLevel (x, start, length, hz, rate) / bandLevel (in, start, length, hz, rate));
}

/** The first echo's level (dB, 1 kHz) over the tone's, at an Echo Volume. */
double echoAt (double volume)
{
    SlideEcho echo;
    echo.prepare (48000.0, 1);
    auto c = steady();
    c.volume = volume;
    c.delay = at (0.4);
    echo.setControls (c);
    echo.reset();
    auto x = sine (1000.0, -34.0, 0.2, 48000.0);
    x.resize (33600, 0.0f);
    const auto in = x;
    run (echo, x);
    return db (bandLevel (x, 20640, 7200, 1000.0, 48000.0) / bandLevel (in, 1440, 7200, 1000.0, 48000.0));
}

double harmonicDb (int harmonic, double dbfs)
{
    SlideEcho echo;
    echo.prepare (48000.0, 1);
    auto c = steady();
    c.volume = 1.0;
    c.delay = 0.0;
    echo.setControls (c);
    echo.reset();
    auto x = sine (1000.0, dbfs, 0.7, 48000.0);
    run (echo, x);
    return db (bandLevel (x, 14400, 14400, 1000.0 * harmonic, 48000.0) / bandLevel (x, 14400, 14400, 1000.0, 48000.0));
}

/** The level (dBFS) of each second after a burst. */
std::vector<double> tail (double sustain, double seconds)
{
    SlideEcho echo;
    echo.prepare (48000.0, 1);
    auto c = steady();
    c.sustain = sustain;
    c.volume = 1.0;
    c.delay = at (0.2);
    echo.setControls (c);
    echo.reset();
    std::vector<float> x ((size_t) (seconds * 48000.0), 0.0f);
    uint32_t random = 3;
    for (int i = 0; i < 4800; ++i)
        x[(size_t) i] = (float) (0.05 * ModulationDsp::gaussian (random));
    run (echo, x);
    std::vector<double> levels;
    for (size_t s = 0; s + 48000 <= x.size(); s += 48000)
    {
        double sum = 0.0;
        for (size_t i = s; i < s + 48000; ++i)
            sum += (double) x[i] * x[i];
        levels.push_back (10.0 * std::log10 (sum / 48000.0 + 1e-30));
    }
    return levels;
}

/** The frequency between two times, from its zero crossings. */
double frequency (const std::vector<float>& x, double from, double to, double rate)
{
    double first = -1.0, last = -1.0;
    int cycles = -1;
    for (size_t i = (size_t) (from * rate) + 1; i < (size_t) (to * rate); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            last = (double) i - (double) x[i] / ((double) x[i] - (double) x[i - 1]);
            if (first < 0.0) first = last;
            ++cycles;
        }
    return cycles > 0 ? cycles * rate / (last - first) : 0.0;
}

void circuit()
{
    std::printf ("The circuit (dB, against a separate solver)\n");
    Slide::RecordNetwork r;
    r.setControls (0.3, 0.5, 0.5);
    const double gm = Slide::Fet::transconductance();
    checkRange ("the FET's transconductance at rest (mS)", 1000.0 * gm, 1.6, 1.9);
    const auto gate = [] (double hz) { return Slide::gateDivider / std::sqrt (1.0 + std::pow (hz / Slide::gateHighHz, 2.0)); };
    const auto stage = [&] (double hz) { return gate (hz) * gm / (1.0 + gm * Slide::Fet::sourceOhms) * Slide::Fet::drainOhms; };
    struct Point { double hz, dry, output, head, loop, play; };
    for (const auto& p : { Point { 100.0, 12.9, 2.8, -7.7, -34.2, 71.8 }, Point { 1000.0, 13.0, 2.8, -6.1, -27.1, 54.6 },
                           Point { 5000.0, 12.6, 2.0, -0.9, -23.9, 46.1 }, Point { 10000.0, 11.7, 0.4, 1.8, -21.7, 44.8 } })
    {
        const auto fromFet = r.transfer (p.hz, true), fromEcho = r.transfer (p.hz, false);
        // The solver's head figures (dB re 1 mA/V) include the head's inductance
        const double inductance = Slide::recordHeadDb (p.hz);
        const auto check = [&] (const char* what, double actual, double want)
        {
            char name[96];
            std::snprintf (name, sizeof (name), "%s at %.0f Hz", what, p.hz);
            checkRange (name, actual, want - 0.7, want + 0.7);
        };
        check ("the jack to the dry leg", db (stage (p.hz) * std::abs (fromFet.dry)), p.dry);
        check ("the jack to the output", db (stage (p.hz) * std::abs (fromFet.output)), p.output);
        check ("the jack to the record head", db (1000.0 * stage (p.hz) * std::abs (fromFet.head)) + inductance, p.head);
        check ("the playback to the record head, Sustain 5", db (1000.0 * std::abs (fromEcho.head)) + inductance, p.loop);
        check ("the playback amp", db (Slide::PlaybackNetwork().gain (p.hz)), p.play);
    }
    r.setControls (0.3, 0.5, 0.0);
    checkRange ("Echo Volume at 0: the echo's leg", db (std::abs (r.transfer (1000.0, false).output)), -200.0, -80.0);
    r.setControls (0.3, 0.5, 1.0);
    checkRange ("Echo Volume at full: the dry's leg", db (std::abs (r.transfer (1000.0, true).output)), -200.0, -80.0);

    std::printf ("\nThe input stage\n");
    Slide::Fet fet;
    fet.reset();
    double peak = 0.0, low = 0.0;
    for (int i = 0; i < 960; ++i)
    {
        const double id = fet.process (4.0 * std::sin (2.0 * pi * i / 480.0), 0.0);
        peak = std::max (peak, id);
        low = std::min (low, id);
    }
    checkRange ("at rest, no current's change (A)", (fet.reset(), fet.process (0.0, 0.0)), -1e-9, 1e-9);
    checkRange ("the drain's current stops at its load's (mA over rest)", 1000.0 * peak, 0.3, 0.5);
    checkRange ("and at zero (mA)", 1000.0 * low, -0.334, -0.332);
}

void echoTests()
{
    std::printf ("The dry and the first echo (dB)\n");
    auto dry = steady(), wet = steady();
    dry.volume = 0.0;
    wet.volume = 1.0;
    auto middle = steady();
    middle.recordLevel = 0.0;
    checkRange ("the dry at the default Volume, 1 kHz", gainDb (1000.0, middle), -0.3, 0.6);
    const double dryAt = gainDb (1000.0, dry), wetAt = gainDb (1000.0, wet);
    checkRange ("the first echo over the dry, Volume at 9 against 1 (unity set)", wetAt - dryAt, -2.0, 2.0);
    for (const auto& [hz, low, high] : { std::array<double, 3> { 100.0, -3.0, 0.5 }, { 200.0, -2.0, 0.5 }, { 500.0, -1.5, 0.5 },
                                         { 2000.0, -1.0, 1.0 }, { 3000.0, -1.5, 1.0 }, { 5000.0, -3.5, 0.0 }, { 10000.0, -12.0, -6.0 } })
    {
        char name[96];
        std::snprintf (name, sizeof (name), "the first echo at %.0f Hz, re 1 kHz", hz);
        checkRange (name, gainDb (hz, wet) - wetAt, low, high);
    }
    // By hand, 220k into the pot's lower part beside 100k and the output's 150k: -8.1 and -2.9 dB
    const double middleEcho = echoAt (0.5);
    checkRange ("Echo Volume at 1, re 5: comes up gradually (dB)", echoAt (0.1) - middleEcho, -9.5, -7.0);
    checkRange ("at 2.5, re 5 (dB)", echoAt (0.25) - middleEcho, -4.0, -2.0);
    dry.bright = wet.bright = true;
    checkRange ("Bright: the dry at 5 kHz, re 1 kHz", gainDb (5000.0, dry) - gainDb (1000.0, dry), 4.5, 7.0);
    checkRange ("Bright: the first echo at 5 kHz, re 1 kHz", gainDb (5000.0, wet) - gainDb (1000.0, wet), 2.5, 6.0);

    std::printf ("\nSustain\n");
    const auto t0 = tail (0.60, 9.0), t1 = tail (0.78, 9.0), t2 = tail (1.0, 6.0);
    checkRange ("at 6.0: decays (dB from second 1 to 8)", t0[8] - t0[1], -400.0, -10.0);
    checkRange ("at 7.8: builds up and holds (dBFS)", t1[8], -30.0, 0.0);
    checkRange ("at 10: held by the tape and the amps (dBFS)", t2[5], -24.0, 3.0);

    std::printf ("\nDistortion (1 kHz, the echo)\n");
    checkRange ("third harmonic, -34 dBFS in (dB)", harmonicDb (3, -34.0), -90.0, -40.0);
    checkRange ("third harmonic, -18 dBFS in (dB)", harmonicDb (3, -18.0), -45.0, -20.0);
    checkRange ("third harmonic, -6 dBFS in (dB)", harmonicDb (3, -6.0), -25.0, -8.0);
}

void transport()
{
    std::printf ("The delay\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (double delay : { 0.08, 0.3, 0.8 })
        {
            SlideEcho echo;
            echo.prepare (rate, 1);
            auto c = steady();
            c.volume = 1.0;
            c.delay = at (delay);
            echo.setControls (c);
            echo.reset();
            std::vector<float> x ((size_t) (rate * (delay + 0.2)), 0.0f);
            // A short, smooth burst's envelope center, so the filters' own spread doesn't matter
            const int length = (int) (0.004 * rate), start = 100;
            for (int i = 0; i < length; ++i)
                x[(size_t) (start + i)] = (float) (0.1 * (0.5 - 0.5 * std::cos (2.0 * pi * i / length)) * std::sin (2.0 * pi * 1500.0 * i / rate));
            run (echo, x);
            double sum = 0.0, moment = 0.0;
            for (size_t i = (size_t) (0.02 * rate); i < x.size(); ++i)
            {
                sum += (double) x[i] * x[i];
                moment += (double) i * x[i] * x[i];
            }
            char name[96];
            std::snprintf (name, sizeof (name), "%.0f ms at %.1f kHz (ms)", 1000.0 * delay, rate / 1000.0);
            checkRange (name, 1000.0 * (moment / sum - start - 0.5 * length) / rate, 1000.0 * delay * 0.994 - 0.3, 1000.0 * delay * 1.006 + 0.5);
        }

    std::printf ("\nThe head slides (a 1 kHz tone)\n");
    const auto slide = [] (double from, double to)
    {
        SlideEcho echo;
        echo.prepare (48000.0, 1);
        auto c = steady();
        c.volume = 1.0;
        c.delay = at (from);
        echo.setControls (c);
        echo.reset();
        auto x = sine (1000.0, -30.0, 3.0, 48000.0);
        run (echo, x, 0, 48000);
        c.delay = at (to);
        echo.setControls (c);
        run (echo, x, 48000);
        return x;
    };
    // What is recorded as it slides is heard a delay later
    const auto longer = slide (0.30, 0.34), shorter = slide (0.34, 0.30);
    checkRange ("a longer delay: what's recorded meanwhile plays lower (Hz)", frequency (longer, 1.32, 1.42, 48000.0), 550.0, 850.0);
    checkRange ("a shorter one: higher (Hz)", frequency (shorter, 1.35, 1.41, 48000.0), 1150.0, 1600.0);
    checkRange ("back at pitch after (Hz)", frequency (longer, 2.0, 2.9, 48000.0), 995.0, 1005.0);

    const auto thrown = slide (0.8, 0.08);   // several times faster than the tape
    double loudest = 0.0, after = 0.0;
    for (size_t i = 48000; i < thrown.size(); ++i)
        loudest = std::max (loudest, (double) std::abs (thrown[i]));
    for (size_t i = 120000; i < thrown.size(); ++i)
        after = std::max (after, (double) std::abs (thrown[i]));
    checkRange ("thrown from 800 to 80 ms: never much louder than after (dB)", db (loudest / after), 0.0, 4.0);
    checkRange ("and at pitch after (Hz)", frequency (thrown, 2.0, 2.9, 48000.0), 995.0, 1005.0);
    {
        // The new delay is there at once: what was on the tape between is recorded over
        SlideEcho echo;
        echo.prepare (48000.0, 1);
        auto c = steady();
        c.volume = 1.0;
        c.delay = 1.0;
        echo.setControls (c);
        echo.reset();
        std::vector<float> x (96000, 0.0f);
        for (int i = 0; i < 9600; ++i)
            x[(size_t) i] = (float) (0.1 * std::sin (2.0 * pi * i / 48.0));   // 200 ms of tone
        run (echo, x, 0, 12000);
        c.delay = 0.0;
        echo.setControls (c);
        run (echo, x, 12000);
        double heard = 0.0;
        for (size_t i = 30000; i < x.size(); ++i)
            heard = std::max (heard, (double) std::abs (x[i]));
        checkRange ("what the head went back over is gone (dBFS)", db (heard), -400.0, -60.0);
    }

    std::printf ("\nWow and flutter (rms %% of the speed, from a tone's phase)\n");
    for (const auto& [wear, low, high] : { std::array<double, 3> { 0.0, 0.05, 0.25 }, { 0.2, 0.15, 0.50 }, { 1.0, 0.5, 1.6 } })
    {
        SlideEcho echo;
        echo.prepare (48000.0, 1);
        auto c = steady();
        c.volume = 1.0;
        c.wear = wear;
        c.delay = at (0.4);
        echo.setControls (c);
        echo.reset();
        auto x = sine (1500.0, -30.0, 8.0, 48000.0);
        run (echo, x);
        double sum = 0.0;
        int n = 0;
        for (double t = 1.0; t < 7.9; t += 0.01, ++n)
        {
            const double f = frequency (x, t, t + 0.012, 48000.0) / 1500.0 - 1.0;
            sum += f * f;
        }
        char name[96];
        std::snprintf (name, sizeof (name), "Tape Wear %.0f%%", 100.0 * wear);
        checkRange (name, 100.0 * std::sqrt (sum / n), low, high);
    }

    std::printf ("\nSync\n");
    checkRange ("a quarter note at 60 bpm fits", SlideEcho::syncInRange (1.0) ? 1.0 : 0.0, 1.0, 1.0);
    checkRange ("4 s doesn't", SlideEcho::syncInRange (4.0) ? 1.0 : 0.0, 0.0, 0.0);
    SlideEcho echo;
    echo.prepare (48000.0, 1);
    auto c = steady();
    c.syncSeconds = 0.5;
    echo.setControls (c);
    echo.reset();
    checkRange ("the delay shown (ms)", echo.currentDelayMs(), 499.9, 500.1);
}

void robust()
{
    std::printf ("Reset, sleep and bad input\n");
    SlideEcho echo;
    echo.prepare (48000.0, 2);
    Slide::Controls c;
    c.volume = 1.0;
    c.sustain = 0.3;
    echo.setControls (c);
    echo.reset();
    const auto process = [&] (std::vector<float>& l, std::vector<float>& r)
    {
        for (size_t i = 0; i < l.size(); i += 256)
        {
            float* p[2] { l.data() + i, r.data() + i };
            echo.process (p, 2, (int) std::min<size_t> (256, l.size() - i));
        }
    };
    const auto peak = [] (const std::vector<float>& x)
    {
        double most = 0.0;
        for (const auto v : x)
            most = std::isfinite (v) ? std::max (most, (double) std::abs (v)) : 1e9;
        return most;
    };
    auto l = sine (440.0, -12.0, 4.0, 48000.0), r = l;
    process (l, r);
    echo.reset();
    std::vector<float> a (48000, 0.0f), b (48000, 0.0f);
    a[0] = 1e-6f;
    process (a, b);
    checkRange ("after a reset, what was on the tape (dBFS)", db (peak (a)), -400.0, -100.0);

    for (int i = 0; i < 12; ++i)
        process (a, b);
    checkRange ("silence stays silent (dBFS)", db (peak (a)), -400.0, -110.0);

    // Every control thrown about, with bad samples in the input
    uint32_t random = 7;
    double most = 0.0;
    for (int i = 0; i < 400; ++i)
    {
        const auto any = [&] { return std::abs (std::fmod (ModulationDsp::gaussian (random), 1.0)); };
        c.delay = any(); c.sustain = any(); c.volume = any(); c.recordLevel = any(); c.wear = any();
        c.bright = any() > 0.5; c.noise = any() > 0.5;
        c.syncSeconds = any() > 0.7 ? 4.0 * any() : 0.0;
        echo.setControls (c);
        std::vector<float> x (512), y (512);
        for (size_t k = 0; k < x.size(); ++k)
            x[k] = y[k] = (float) ModulationDsp::gaussian (random);
        if (i % 50 == 0) x[5] = std::numeric_limits<float>::quiet_NaN();
        if (i % 50 == 1) x[5] = std::numeric_limits<float>::infinity();
        if (i % 50 == 2) x[5] = 1e30f;
        process (x, y);
        most = std::max ({ most, peak (x), peak (y) });
    }
    checkRange ("controls thrown about, bad input: finite and bounded (peak)", most, 0.0, 20.0);

    std::printf ("\nOther sample rates (the first echo, dB)\n");
    auto wet = steady();
    wet.volume = 1.0;
    for (double hz : { 200.0, 1000.0, 5000.0 })
    {
        const double at48 = gainDb (hz, wet);
        for (double rate : { 44100.0, 96000.0 })
        {
            char name[96];
            std::snprintf (name, sizeof (name), "%.0f Hz at %.1f kHz, re 48 kHz", hz, rate / 1000.0);
            checkRange (name, gainDb (hz, wet, -40.0, rate) - at48, -0.7, 0.7);
        }
    }
}

void cost()
{
    SlideEcho echo;
    echo.prepare (48000.0, 2);
    Slide::Controls c;
    c.sustain = 0.45;
    echo.setControls (c);
    echo.reset();
    uint32_t random = 5;
    std::vector<float> l (96000), r (96000);
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = r[i] = (float) (0.1 * ModulationDsp::gaussian (random));
    const auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < l.size(); i += 256)
    {
        float* p[2] { l.data() + i, r.data() + i };
        echo.process (p, 2, (int) std::min<size_t> (256, l.size() - i));
    }
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    std::printf ("\nCost: %.1f%% of real time, stereo at 48 kHz%s\n", 50.0 * seconds,
#if defined(__SANITIZE_ADDRESS__) || __has_feature(address_sanitizer)
                 " (sanitized, so several times slower than the app)");
#else
                 "");
#endif
}
}

int main (int argc, char** argv)
{
    const auto wants = [&] (const char* part) { return argc < 2 || std::strcmp (argv[1], part) == 0; };
    if (wants ("circuit"))   circuit();
    if (wants ("echo"))      echoTests();
    if (wants ("transport")) transport();
    if (wants ("robust"))    robust();
    if (wants ("cost"))      cost();
    std::printf ("\n%s\n", failures == 0 ? "Part passed" : "Part FAILED");
    return failures == 0 ? 0 : 1;
}
