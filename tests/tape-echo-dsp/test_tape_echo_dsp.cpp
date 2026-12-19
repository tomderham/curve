// Checks the Tape Echo node's processing against the model docs: the Repeat Rate law and each
// head's delay, the first echo's response against speed (the measured table), the loop's runaway
// point and Darkening, the tape's saturation, the tone stage, Mix and the levels, the input amp
// (its gain, distortion and swing) and the jack's treble lift, the motor's
// glide, wow and flutter against Tape Wear, Sync, stability, sleeping, other sample rates and the
// cost.
// Build and run: tests/tape-echo-dsp/run.sh

#include "../../Source/Plugins/TapeEchoDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

using namespace TapeEchoDsp;

namespace
{
int failures = 0;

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

// Speed depends on the machine. CI's shared runners vary too much to hold to a limit, so there the
// cost is only reported.
void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-68s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

void run (TapeEcho& echo, std::vector<float>& x)
{
    for (size_t i = 0; i < x.size(); i += 256)
    {
        float* p = x.data() + i;
        echo.process (&p, 1, (int) std::min<size_t> (256, x.size() - i));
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

/** The energy within a band around hz (wide enough for wow and flutter's sidebands), Hann window,
    on the exact bins of the window's length. */
double bandLevel (const std::vector<float>& y, size_t start, size_t length, double hz, double rate)
{
    const double width = std::max (0.03 * hz, 15.0), step = rate / (double) length;
    double energy = 0.0;
    for (double f = hz - width; f <= hz + width; f += step)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < length; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) length);
            const double phase = 2.0 * pi * f * (double) i / rate;
            re += w * y[start + i] * std::cos (phase);
            im += w * y[start + i] * std::sin (phase);
        }
        energy += re * re + im * im;
    }
    return std::sqrt (energy);
}

Controls echoOnly()
{
    Controls c;
    c.intensity = 0.0;
    c.echo = 1.0;
    c.mix = 1.0;
    c.wear = 0.0;
    return c;
}

/** The input level (dBFS rms) that records the tape's nominal level at the default Input. */
double nominalDbfs()
{
    return 20.0 * std::log10 (nominalJ / (inputGain (defaultInput) * fullScaleVolts()));
}

/** The echo's gain at hz (re the input's level), steady state, through head 3 at a Repeat Rate. */
double echoGainDb (double hz, double repeatRate, double rate = 48000.0, double darkening = defaultDarkening, bool longTape = false)
{
    TapeEcho echo;
    echo.prepare (rate, 1);
    auto c = echoOnly();
    c.repeatRate = repeatRate;
    c.darkening = darkening;
    c.longTape = longTape;
    c.mode = 2;
    echo.setControls (c);
    echo.reset();
    const double settle = longTape ? 1.2 : 0.8;
    auto x = sine (hz, -43.0, settle + 0.8, rate);
    const auto in = x;
    run (echo, x);
    const auto start = (size_t) (settle * rate), length = (size_t) (0.75 * rate);
    return 20.0 * std::log10 (bandLevel (x, start, length, hz, rate) / bandLevel (in, start, length, hz, rate));
}

/** Where an impulse's echo peaks, in ms. */
double echoPeakMs (int mode, double repeatRate, double rate = 48000.0, double syncSeconds = 0.0, bool longTape = false)
{
    TapeEcho echo;
    echo.prepare (rate, 1);
    auto c = echoOnly();
    c.repeatRate = repeatRate;
    c.mode = mode;
    c.syncSeconds = syncSeconds;
    c.longTape = longTape;
    echo.setControls (c);
    echo.reset();
    std::vector<float> x ((size_t) ((longTape ? 1.2 : 0.6) * rate + 3.0 * syncSeconds * rate), 0.0f);
    x[100] = 0.5f;
    run (echo, x);
    size_t peak = 200;
    for (size_t i = 200; i < x.size(); ++i)
        if (std::abs (x[i]) > std::abs (x[peak]))
            peak = i;
    return 1000.0 * (double) (peak - 100) / rate;
}

/** A harmonic's level re the fundamental at 1 kHz through the echo, at an input level. */
double harmonicDb (int harmonic, double dbfs)
{
    TapeEcho echo;
    echo.prepare (48000.0, 1);
    echo.setControls (echoOnly());
    echo.reset();
    auto x = sine (1000.0, dbfs, 2.0, 48000.0);
    run (echo, x);
    return 20.0 * std::log10 (bandLevel (x, 48000, 36000, 1000.0 * harmonic, 48000.0) / bandLevel (x, 48000, 36000, 1000.0, 48000.0));
}

double thirdHarmonicDb (double dbfs) { return harmonicDb (3, dbfs); }

/** The output's rms (dBFS) over each second, after a 0.1 s burst of noise, at an Intensity. */
std::vector<double> tail (double intensity, double seconds, double darkening = defaultDarkening)
{
    TapeEcho echo;
    echo.prepare (48000.0, 1);
    Controls c;
    c.intensity = intensity;
    c.darkening = darkening;
    c.mix = 1.0;
    c.echo = 1.0;
    echo.setControls (c);
    echo.reset();
    std::vector<float> x ((size_t) (seconds * 48000.0), 0.0f);
    uint32_t random = 3;
    for (int i = 0; i < 4800; ++i)
        x[(size_t) i] = (float) (0.1 * ModulationDsp::gaussian (random));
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
}

int main()
{
    std::printf ("Reset\n");
    {
        // Blank tape after a reset (as when it's switched back on), though it isn't cleared: what
        // was recorded before isn't played
        const double rate = 48000.0;
        TapeEcho echo;
        echo.prepare (rate, 1);
        auto c = echoOnly();
        c.repeatRate = 0.0;
        c.mode = 2;
        echo.setControls (c);
        echo.reset();
        auto loud = sine (440.0, -6.0, 12.0, rate);   // round the whole tape
        run (echo, loud);
        double before = 0.0;
        for (size_t i = loud.size() - (size_t) (0.1 * rate); i < loud.size(); ++i)
            before = std::max (before, (double) std::abs (loud[i]));
        echo.reset();
        std::vector<float> after ((size_t) (1.0 * rate), 0.0f);
        after[0] = 1.0e-6f;   // awake
        run (echo, after);
        double heard = 0.0;
        for (const auto v : after)
            heard = std::max (heard, (double) std::abs (v));
        checkRange ("after a reset: what was on the tape (dB re before)", 20.0 * std::log10 (std::max (heard, 1e-15) / before), -300.0, -60.0);
    }

    std::printf ("Repeat Rate and the heads\n");
    checkRange ("head 1 at the slowest (s)", repeatRateDelay (0.0), 0.1529, 0.1531);
    checkRange ("head 1 at the table's center point (s)", repeatRateDelay (128.0 / 255.0), 0.0929, 0.0930);
    checkRange ("head 1 at the fastest (s)", repeatRateDelay (1.0), 0.0549, 0.0550);
    checkRange ("the law at 1/4 (s), the table's point", repeatRateDelay (64.0 / 255.0), 0.1159, 0.1161);
    for (int mode = 0; mode < 3; ++mode)
        for (double rr : { 0.0, 0.5, 1.0 })
        {
            const double expected = 1000.0 * repeatRateDelay (rr) * headRatios[(size_t) mode];
            char name[96];
            std::snprintf (name, sizeof (name), "head %d's echo at Repeat Rate %.1f (ms)", mode + 1, rr);
            checkRange (name, echoPeakMs (mode, rr), expected * 0.995, expected * 1.01);
        }
    {
        // Two heads in parallel: each at half the level of one alone
        TapeEcho echo;
        echo.prepare (48000.0, 1);
        auto c = echoOnly();
        c.mode = 4;   // 1+2
        echo.setControls (c);
        echo.reset();
        std::vector<float> x (24000, 0.0f);
        x[100] = 0.5f;
        run (echo, x);
        const double one = std::abs (x[100 + (size_t) std::lround (echoPeakMs (0, 0.5) * 48.0)]);
        const double alone = std::abs ([&] { TapeEcho e; e.prepare (48000.0, 1); auto k = echoOnly(); e.setControls (k); e.reset();
                                              std::vector<float> y (24000, 0.0f); y[100] = 0.5f; run (e, y);
                                              return y[100 + (size_t) std::lround (echoPeakMs (0, 0.5) * 48.0)]; }());
        checkRange ("head 1's echo in mode 1+2, re mode 1 (dB)", 20.0 * std::log10 (one / alone), -6.5, -5.5);
    }

    std::printf ("\nThe first echo against speed (dB re 1 kHz; the measured table within 2 dB)\n");
    for (double darkening : { 0.0, 1.0 })
    {
        std::printf ("  Darkening %.0f%%\n", 100.0 * darkening);
        const std::array<double, 5> treble { 2000.0, 3000.0, 5000.0, 7000.0, 10000.0 };
        const std::array<std::pair<double, size_t>, 3> rows { { { 0.0, 0 }, { 0.5, 2 }, { 1.0, 4 } } };
        for (const auto& [rr, row] : rows)
        {
            const double ref = echoGainDb (1000.0, rr, 48000.0, darkening);
            for (size_t k = 0; k < treble.size(); ++k)
            {
                const double want = firstEchoDb[row][k + 1];
                char name[96];
                std::snprintf (name, sizeof (name), "Repeat Rate %.1f at %.0f Hz", rr, treble[k]);
                checkRange (name, echoGainDb (treble[k], rr, 48000.0, darkening) - ref, want - 2.0, want + 2.0);
            }
            char name[96];
            std::snprintf (name, sizeof (name), "Repeat Rate %.1f at 14 kHz", rr);
            checkRange (name, echoGainDb (14000.0, rr, 48000.0, darkening) - ref, firstEchoDb[row][6] - 3.0, firstEchoDb[row][6] + 3.0);
        }
        const double ref = echoGainDb (1000.0, 0.5, 48000.0, darkening);
        checkRange ("the bass at 30 Hz (measured -21.6)", echoGainDb (30.0, 0.5, 48000.0, darkening) - ref, -23.6, -19.6);
        checkRange ("the bass at 50 Hz (measured -13.9)", echoGainDb (50.0, 0.5, 48000.0, darkening) - ref, -15.9, -11.9);
        checkRange ("the bass at 100 Hz (measured -5.9)", echoGainDb (100.0, 0.5, 48000.0, darkening) - ref, -7.9, -3.9);
    }
    checkRange ("the first echo's 1 kHz level, Darkening 0 re 100% (dB)", echoGainDb (1000.0, 0.5, 48000.0, 0.0) - echoGainDb (1000.0, 0.5, 48000.0, 1.0), -0.5, 0.5);

    std::printf ("\nIntensity, the loop and Darkening\n");
    {
        const auto& cal = Calibration::get();
        checkRange ("VR12 at Darkening 100%, runaway at 75% (ohms; its range is 0-50k)", cal.trimOhms (1.0), 1e3, 49e3);
        checkRange ("VR12 at Darkening 0, runaway at 92% (ohms)", cal.trimOhms (0.0), 1e3, 49e3);
        const double speed = headOneDistance / repeatRateDelay (0.5);
        const auto peakDb = [&] (double intensity, double darkening)
        {
            IntensityNetwork net;
            net.setTrim (cal.trimOhms (darkening));
            net.setIntensity (intensity, Calibration::taper (darkening));
            return 20.0 * std::log10 (cal.peakLoopGain (net, speed, 0.0, darkening) + 1e-15);
        };
        checkRange ("Darkening 100%: the loop's peak gain at 75% (dB)", peakDb (0.75, 1.0), -0.05, 0.05);
        checkRange ("Darkening 100%: at 50% (dB)", peakDb (0.5, 1.0), -5.0, -1.0);
        checkRange ("Darkening 100%: at 0 (dB)", peakDb (0.0, 1.0), -300.0, -60.0);
        checkRange ("Darkening 0: the loop's peak gain at 92% (dB)", peakDb (0.92, 0.0), -0.05, 0.05);
        checkRange ("Darkening 0: at 88% (measured -0.6)", peakDb (0.88, 0.0), -1.5, -0.2);
        checkRange ("Darkening 0: at 75% (measured -3.5)", peakDb (0.75, 0.0), -4.5, -2.5);
        checkRange ("Darkening 0: at 50% (measured -7.4)", peakDb (0.5, 0.0), -10.0, -6.0);
        checkRange ("Darkening 0: at 25% (measured -17)", peakDb (0.25, 0.0), -20.0, -14.0);

        // The loop's shape pass to pass, re 1 kHz, at Repeat Rate 50% (the measured middle row)
        const auto shapeDb = [&] (double hz, double darkening)
        {
            IntensityNetwork net;
            net.setTrim (cal.trimOhms (darkening));
            net.setIntensity (0.75, Calibration::taper (darkening));
            return 20.0 * std::log10 (std::abs (cal.loopGain (net, hz, speed, 0.0, darkening)) / std::abs (cal.loopGain (net, 1000.0, speed, 0.0, darkening)));
        };
        for (size_t k = 1; k < 6; ++k)
        {
            char name[96];
            std::snprintf (name, sizeof (name), "Darkening 0: the loop at %.0f Hz (measured %.1f)", lossHz[k], flatLoopDb[1][k]);
            checkRange (name, shapeDb (lossHz[k], 0.0), flatLoopDb[1][k] - 1.0, flatLoopDb[1][k] + 1.0);
        }
        checkRange ("Darkening 0: the loop at 50 Hz (measured -1.3)", shapeDb (50.0, 0.0), -2.5, 0.0);
        checkRange ("Darkening 100%: the loop at 50 Hz (the coupling's loss)", shapeDb (50.0, 1.0), -20.0, -8.0);
        checkRange ("Darkening 100%: the loop at 10 kHz (the tape's loss)", shapeDb (10000.0, 1.0), -25.0, -12.0);

        const auto under = tail (0.85, 12.0), over = tail (0.97, 12.0);
        checkRange ("Darkening 0, Intensity 85%: decays (dB from second 1 to 11)", under[11] - under[1], -400.0, -30.0);
        checkRange ("Darkening 0, Intensity 97%: builds up and holds (dBFS at 11 s)", over[11], -30.0, -3.0);
        const auto darkUnder = tail (0.7, 12.0, 1.0), darkOver = tail (0.8, 12.0, 1.0);
        checkRange ("Darkening 100%, Intensity 70%: decays (dB from second 1 to 11)", darkUnder[11] - darkUnder[1], -200.0, -40.0);
        checkRange ("Darkening 100%, Intensity 80%: builds up and holds (dBFS at 11 s)", darkOver[11], -30.0, -3.0);
        const auto full = tail (1.0, 6.0);
        checkRange ("Intensity 100%: limited by the tape and preamp (dBFS)", full[5], -25.0, -3.0);
    }

    std::printf ("\nThe tape's saturation (1 kHz, the echo's output)\n");
    const double nominal = nominalDbfs();
    checkRange ("the nominal level at the default Input (dBFS; -18 records ~11 dB over)", nominal, -30.0, -28.0);
    checkRange ("third harmonic at the nominal level (dB; ~1%)", thirdHarmonicDb (nominal), -46.0, -34.0);
    checkRange ("third harmonic 6 dB over (dB; ~3%)", thirdHarmonicDb (nominal + 6.0), -36.0, -26.0);
    {
        const auto gain = [] (double dbfs)
        {
            TapeEcho echo;
            echo.prepare (48000.0, 1);
            echo.setControls (echoOnly());
            echo.reset();
            auto x = sine (1000.0, dbfs, 1.5, 48000.0);
            const auto in = x;
            run (echo, x);
            return 20.0 * std::log10 (bandLevel (x, 48000, 24000, 1000.0, 48000.0) / bandLevel (in, 48000, 24000, 1000.0, 48000.0));
        };
        const double small = gain (nominal - 18.0);
        checkRange ("compression 6 dB over nominal (dB; measured about -1)", gain (nominal + 6.0) - small, -1.6, 0.5);
        checkRange ("compression 18 dB over nominal (dB)", gain (nominal + 18.0) - small, -14.0, -2.0);
    }
    // Biased tape is clean when quiet: the third harmonic falls about 2 dB per dB
    checkRange ("third harmonic 12 dB under nominal (dB)", thirdHarmonicDb (nominal - 12.0), -100.0, -60.0);
    checkRange ("second harmonic at the nominal level (dB)", harmonicDb (2, nominal), -60.0, -40.0);
    checkRange ("second harmonic 12 dB over (dB)", harmonicDb (2, nominal + 12.0), -40.0, -24.0);

    std::printf ("\nPolarity (a noise burst, head 1)\n");
    {
        auto c = echoOnly();
        c.intensity = 0.6;
        TapeEcho echo;
        echo.prepare (48000.0, 1);
        echo.setControls (c);
        echo.reset();
        std::vector<float> x (96000, 0.0f);
        const double a = std::pow (10.0, nominal / 20.0);
        uint32_t seed = 12345;
        for (size_t i = 0; i < 1440; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const double noise = (double) seed / 4294967296.0 * 2.0 - 1.0;
            x[4800 + i] = (float) (a * noise * (0.5 - 0.5 * std::cos (2.0 * pi * (double) i / 1440.0)));
        }
        const auto in = x;
        run (echo, x);
        // The strongest correlation of the burst with the output around a lag
        const auto correlation = [&] (size_t from, size_t to)
        {
            double best = 0.0;
            for (size_t lag = from; lag < to; ++lag)
            {
                double sum = 0.0;
                for (size_t i = 4800; i < 6240; ++i)
                    sum += (double) in[i] * x[i + lag];
                if (std::abs (sum) > std::abs (best))
                    best = sum;
            }
            return best;
        };
        const auto delay = (size_t) (headOneDistance / echo.motorSpeed() * 48000.0);
        const double first = correlation (delay - 240, delay + 240), second = correlation (2 * delay - 240, 2 * delay + 240);
        check ("the first echo is in phase with the dry", first > 0.0);
        check ("the second is inverted against the first (the loop inverts)", first * second < 0.0);
    }

    std::printf ("\nThe tone stage (dB re flat)\n");
    {
        ToneNetwork tone;
        tone.setControls (0.5, 0.5);
        const double flat100 = std::abs (tone.transfer (100.0)), flat5k = std::abs (tone.transfer (5000.0));
        tone.setControls (1.0, 0.5);
        checkRange ("Bass full at 100 Hz", 20.0 * std::log10 (std::abs (tone.transfer (100.0)) / flat100), 9.0, 13.0);
        tone.setControls (0.0, 0.5);
        checkRange ("Bass zero at 100 Hz", 20.0 * std::log10 (std::abs (tone.transfer (100.0)) / flat100), -13.0, -9.0);
        tone.setControls (0.5, 1.0);
        checkRange ("Treble full at 5 kHz", 20.0 * std::log10 (std::abs (tone.transfer (5000.0)) / flat5k), 9.0, 13.0);
        tone.setControls (0.5, 0.0);
        checkRange ("Treble zero at 5 kHz", 20.0 * std::log10 (std::abs (tone.transfer (5000.0)) / flat5k), -13.0, -9.0);

        // The same in time, through the whole echo
        const auto at = [] (double bass, double treble, double hz)
        {
            TapeEcho echo;
            echo.prepare (48000.0, 1);
            auto c = echoOnly();
            c.bass = bass;
            c.treble = treble;
            echo.setControls (c);
            echo.reset();
            auto x = sine (hz, -40.0, 1.2, 48000.0);
            run (echo, x);
            return 20.0 * std::log10 (bandLevel (x, 24000, 24000, hz, 48000.0));
        };
        checkRange ("Bass full, through the echo (dB at 100 Hz)", at (1.0, 0.5, 100.0) - at (0.5, 0.5, 100.0), 9.0, 13.0);
    }

    std::printf ("\nLevels and Mix\n");
    {
        checkRange ("full scale at the jack (V peak; 0 dBFS rms is +8 dBm)", fullScaleVolts(), 2.7, 2.8);
        const auto level = [] (Controls c, double start, double seconds)
        {
            TapeEcho echo;
            echo.prepare (48000.0, 1);
            echo.setControls (c);
            echo.reset();
            auto x = sine (1000.0, -18.0, start + seconds, 48000.0);
            run (echo, x);
            return 20.0 * std::log10 (bandLevel (x, (size_t) (start * 48000.0), (size_t) (seconds * 48000.0), 1000.0, 48000.0)
                                      / bandLevel (sine (1000.0, -18.0, start + seconds, 48000.0), (size_t) (start * 48000.0), (size_t) (seconds * 48000.0), 1000.0, 48000.0));
        };
        Controls c;
        c.echo = 0.0;
        checkRange ("the dry at the default Input, Mix 50%, Echo 0 (dB)", level (c, 0.2, 0.5), -0.3, 0.3);
        c.echo = 1.0;
        c.intensity = 0.0;
        c.mix = 1.0;
        checkRange ("Mix 100%: nothing before the first echo (dB)", level (c, 0.02, 0.06), -200.0, -60.0);
        c.mix = 0.0;
        checkRange ("Mix 0: the dry only, after the echoes would come (dB)", level (c, 0.5, 0.5), -0.3, 0.3);

        // Echo at full, Mix 50%: the echo's 1 kHz level over the dry's, as the hardware mixes them
        const double dry = dryShare (0.5) * dryConductance, sum = dry + echoConductance + otherConductance;
        const double echoOverDry = 20.0 * std::log10 ((echoConductance * nominalToneOut) / (dry * nominalJ));
        checkRange ("the mix's echo over its dry at nominal (dB)", echoOverDry, -3.0, -1.0);
        checkRange ("Mix 100% lifts the echo as the dry leg goes (dB)",
                    20.0 * std::log10 (sum / (echoConductance + otherConductance)), 4.8, 5.4);
    }

    std::printf ("\nThe input amp and the jack\n");
    {
        const auto db = [] (double r) { return 20.0 * std::log10 (r); };

        // Small signals: the feedback pair's closed-loop gain, and the jack's divider in front of it
        checkRange ("Q1's base to J, small signals (dB; 51.5 annotated, 51.6 computed)", db (inputAmp (1e-6) / 1e-6), 51.0, 52.0);
        checkRange ("the closed-loop gain (380 from an open loop of ~2600)", inputClosedLoopGain(), 375.0, 385.0);
        const double v = 1e-4;   // at the jack
        const double toJ = inputAmp (inputDivider (defaultInput) * mixDivider() * v) / v;
        checkRange ("the jack to J at the default Input, re 380 x the divider (dB)", db (toJ / (380.0 * inputDivider (defaultInput) * mixDivider())), -0.2, 0.2);
        checkRange ("and re inputGain() (dB)", db (toJ / inputGain (defaultInput)), -0.01, 0.01);
        checkRange ("the jack to J at full Input (dB; 18.1 measured on the maker's software model)", db (inputGain (1.0)), 17.6, 18.6);
        // The amp's input load is solved from the mic's annotated levels; the instrument's then
        // sits the specified 26 dB under the mic (both at full)
        checkRange ("the mic jack over the instrument jack, to Q1's base (dB; 26 specified)",
                    db ((annotatedBase / annotatedMicJack) / (inputDivider (1.0) * mixDivider())), 25.0, 27.0);
        checkRange ("the amp's input load on the mix node (ohms; solved)", ampInputOhms(), 15e3, 30e3);

        // Distortion: Q1's exponential, cut by the loop; no third harmonic to speak of until the top
        const auto harmonics = [] (double peakAtJ)
        {
            const int length = 1024;
            std::vector<double> y ((size_t) length);
            const double base = peakAtJ / inputClosedLoopGain();
            for (int i = 0; i < length; ++i)
                y[(size_t) i] = inputAmp (base * std::sin (2.0 * pi * i / length));
            std::array<double, 4> h {};
            for (int k = 1; k < 4; ++k)
            {
                double re = 0.0, im = 0.0;
                for (int i = 0; i < length; ++i)
                {
                    re += y[(size_t) i] * std::cos (2.0 * pi * k * i / length);
                    im += y[(size_t) i] * std::sin (2.0 * pi * k * i / length);
                }
                h[(size_t) k] = 2.0 * std::hypot (re, im) / length;
            }
            return h;
        };
        const auto mid = harmonics (2.0);
        checkRange ("second harmonic at 2 V peak at J (dB; the loop cuts Q1's curve)", db (mid[2] / mid[1]), -66.0, -53.0);
        checkRange ("third harmonic there (dB)", db (mid[3] / mid[1] + 1e-12), -240.0, -85.0);
        const auto hot = harmonics (20.0);
        checkRange ("third harmonic driven 11 dB past the swing (dB; clipping)", db (hot[3] / hot[1]), -20.0, -6.0);
        checkRange ("second harmonic there (dB; the clip is symmetric)", db (hot[2] / hot[1] + 1e-12), -240.0, -50.0);

        // The top: Q2's swing, the same both ways (the schematic doesn't tell the sides apart)
        checkRange ("J's top, driven hard positive (V)", inputAmp (0.5), 5.45, 5.5);
        checkRange ("J's top, driven hard negative (V)", inputAmp (-0.5), -5.5, -5.45);
        checkRange ("the clip's asymmetry, driven hard (V)", inputAmp (0.5) + inputAmp (-0.5), -0.01, 0.01);
        checkRange ("at 5 V peak in the linear (V)", inputAmp (5.0 / inputClosedLoopGain()), 4.9, 5.1);
        checkRange ("and its negative (V)", inputAmp (-5.0 / inputClosedLoopGain()), -5.1, -4.9);
        checkRange ("huge or tiny bases stay finite and bounded (V)", inputAmp (1e30) - inputAmp (-1e30), 10.9, 11.001);
        check ("silence in, silence out", inputAmp (0.0) == 0.0);

        // C91's lift above the band: the filter against the circuit, then through the node
        const auto liftDb = [] (const Biquad& b, double hz, double rate)
        {
            const std::complex<double> z = std::exp (std::complex<double> (0.0, -2.0 * pi * hz / rate));
            return 20.0 * std::log10 (std::abs ((b.b0 + b.b1 * z) / (1.0 + b.a1 * z)));
        };
        const auto circuitDb = [] (double hz, double input)
        {
            // R93 || C91 in series with what it drives, written out apart from the code's
            const double load = padLoadOhms (input);
            const std::complex<double> pad = padOhms / std::complex<double> (1.0, 2.0 * pi * hz * padOhms * padFarads);
            return 20.0 * std::log10 (std::abs (load / (pad + load)) / (load / (padOhms + load)));
        };
        checkRange ("the circuit's lift at 20 kHz, default Input (dB)", circuitDb (20000.0, defaultInput), 1.5, 2.5);
        checkRange ("and at 1 kHz (dB)", circuitDb (1000.0, defaultInput), 0.0, 0.05);
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (double input : { 0.0, 1.0 })
                for (double hz : { 1000.0, 10000.0, 16000.0, 20000.0 })
                {
                    Biquad b;
                    setInputLift (b, input, rate);
                    char name[96];
                    std::snprintf (name, sizeof (name), "the lift at %.0f Hz, Input %.0f%%, %.1f kHz, re the circuit (dB)", hz, 100.0 * input, rate / 1000.0);
                    checkRange (name, liftDb (b, hz, rate) - circuitDb (hz, input), -0.3, 0.3);
                }
        {
            Biquad b;
            setInputLift (b, defaultInput, 48000.0);
            checkRange ("the lift's DC gain (dB)", liftDb (b, 0.0, 48000.0), -0.001, 0.001);
        }

        // Through the node: the dry (Mix 0) at 18 kHz re 1 kHz is the lift and the output's trap
        const auto dryAt = [] (double hz)
        {
            TapeEcho echo;
            echo.prepare (48000.0, 1);
            Controls c;
            c.mix = 0.0;
            c.echo = 0.0;
            echo.setControls (c);
            echo.reset();
            auto x = sine (hz, -30.0, 0.5, 48000.0);
            const auto in = x;
            run (echo, x);
            return 20.0 * std::log10 (bandLevel (x, 12000, 9600, hz, 48000.0) / bandLevel (in, 12000, 9600, hz, 48000.0));
        };
        Biquad b;
        setInputLift (b, defaultInput, 48000.0);
        const auto trapDb = [] (double hz)
        {
            const double k = 1.0 - std::exp (-2.0 * pi * outputTrapHz / 48000.0);
            const std::complex<double> z = std::exp (std::complex<double> (0.0, -2.0 * pi * hz / 48000.0));
            return 20.0 * std::log10 (std::abs (k / (1.0 - (1.0 - k) * z)));
        };
        const double expected = liftDb (b, 18000.0, 48000.0) + trapDb (18000.0) - liftDb (b, 1000.0, 48000.0) - trapDb (1000.0);
        checkRange ("the dry at 18 kHz re 1 kHz, re the lift and the trap (dB)", dryAt (18000.0) - dryAt (1000.0) - expected, -0.3, 0.3);
    }

    std::printf ("\nThe motor\n");
    {
        const auto sweep = [] (double from, double to)
        {
            TapeEcho echo;
            echo.prepare (48000.0, 1);
            Controls c;
            c.repeatRate = from;
            echo.setControls (c);
            echo.reset();
            c.repeatRate = to;
            echo.setControls (c);
            const double d0 = headOneDistance / echo.motorSpeed(), d1 = repeatRateDelay (to);
            std::vector<float> x (480, 0.0f);
            for (int block = 0; block < 1000; ++block)
            {
                run (echo, x);
                const double d = headOneDistance / echo.motorSpeed();
                if (std::abs (d - d0) >= 0.86 * std::abs (d1 - d0))
                    return (block + 1) * 0.01;
            }
            return 10.0;
        };
        checkRange ("a full sweep, slowing: 86% of the delay's change (s)", sweep (1.0, 0.0), 3.6, 3.95);
        checkRange ("a full sweep, speeding up: 86% of the delay's change (s)", sweep (0.0, 1.0), 2.0, 2.3);

        const auto flutter = [] (double wear)
        {
            TapeEcho echo;
            echo.prepare (48000.0, 1);
            Controls c;
            c.wear = wear;
            echo.setControls (c);
            echo.reset();
            std::vector<float> x (16, 0.0f);
            double sum = 0.0, sum2 = 0.0;
            int n = 0;
            for (int i = 0; i < 48000 * 20 / 16; ++i)
            {
                run (echo, x);
                const double d = echo.tapeSpeed() / echo.motorSpeed() - 1.0;
                sum += d;
                sum2 += d * d;
                ++n;
            }
            const double mean = sum / n;
            return 100.0 * std::sqrt (sum2 / n - mean * mean);
        };
        checkRange ("wow and flutter at Tape Wear 0 (% rms)", flutter (0.0), 0.07, 0.17);
        checkRange ("wow and flutter at Tape Wear 100% (% rms)", flutter (1.0), 0.3, 0.6);
    }

    std::printf ("\nSync\n");
    {
        check ("1/4 at 120 bpm is in range (head 1 at 250 ms)", TapeEcho::syncInRange (0.5));
        check ("1/2 at 60 bpm is in range (head 3 at 3 s)", TapeEcho::syncInRange (2.0));
        check ("1/32 at 180 bpm is in range (head 1 at 21 ms)", TapeEcho::syncInRange (60.0 / 180.0 / 8.0));
        check ("1/1 at 60 bpm is out of range", ! TapeEcho::syncInRange (4.0));
        check ("1/32 at 240 bpm is out of range", ! TapeEcho::syncInRange (60.0 / 240.0 / 8.0));
        TapeEcho echo;
        echo.prepare (48000.0, 1);
        Controls c;
        c.syncSeconds = 0.5;
        echo.setControls (c);
        echo.reset();
        checkRange ("synced, head 2's delay (ms)", 1000.0 * headOneDistance * syncRatios[1] / echo.motorSpeed(), 499.9, 500.1);
        c.syncSeconds = 10.0;
        echo.setControls (c);
        checkRange ("out of range: held at the slowest (ms, head 1)", 1000.0 * headOneDistance / echo.targetSpeed(), 1333.0, 1334.0);
        for (int mode = 0; mode < 3; ++mode)
        {
            const double expected = 250.0 * syncRatios[(size_t) mode];
            char name[96];
            std::snprintf (name, sizeof (name), "synced to 500 ms, head %d's echo (ms)", mode + 1);
            checkRange (name, echoPeakMs (mode, 0.5, 48000.0, 0.5), expected * 0.995, expected * 1.01);
        }
        checkRange ("synced to 2 s, head 3's echo (ms)", echoPeakMs (2, 0.5, 48000.0, 2.0), 2985.0, 3030.0);
    }

    std::printf ("\nLong\n");
    {
        for (int mode = 0; mode < 3; mode += 2)
            for (double rr : { 0.0, 1.0 })
            {
                const double expected = 1000.0 * longFactor * repeatRateDelay (rr) * headRatios[(size_t) mode];
                char name[96];
                std::snprintf (name, sizeof (name), "Long, head %d's echo at Repeat Rate %.1f (ms)", mode + 1, rr);
                checkRange (name, echoPeakMs (mode, rr, 48000.0, 0.0, true), expected * 0.995, expected * 1.01);
            }

        // Long only halves the speed: where its speed is inside the motor's range, the echo is the same
        double rr = 0.0, low = 0.0, high = 1.0;   // the rate whose delay is Long's at the fastest
        for (int i = 0; i < 40; ++i)
        {
            const double mid = 0.5 * (low + high);
            (repeatRateDelay (mid) > longFactor * repeatRateDelay (1.0) ? low : high) = mid;
        }
        rr = 0.5 * (low + high);
        for (double hz : { 1000.0, 5000.0, 10000.0 })
        {
            char name[96];
            std::snprintf (name, sizeof (name), "Long at the fastest = normal at the same speed, %.0f Hz (dB)", hz);
            checkRange (name, echoGainDb (hz, 1.0, 48000.0, 1.0, true) - echoGainDb (hz, rr, 48000.0, 1.0), -0.5, 0.5);
        }

        // Below the motor's range, the losses go on falling: the slowest row an octave lower
        const auto treble = [] (double hz, bool longTape) { return echoGainDb (hz, 0.0, 48000.0, 1.0, longTape) - echoGainDb (1000.0, 0.0, 48000.0, 1.0, longTape); };
        checkRange ("Long at the slowest, 5 kHz, re normal at the slowest (dB, darker)", treble (5000.0, true) - treble (5000.0, false), -20.0, -8.0);
        for (double hz : { 2500.0, 5000.0 })
        {
            // The tape's part moves down an octave; the electrical part stays, so within a few dB
            char name[96];
            std::snprintf (name, sizeof (name), "Long at the slowest, %.0f Hz, re normal at %.0f Hz (dB)", hz, 2.0 * hz);
            checkRange (name, treble (hz, true) - treble (2.0 * hz, false), -3.0, 3.0);
        }

        // Synced: the note sets the speed, and Long does nothing
        const auto syncedLevel = [] (bool longTape)
        {
            TapeEcho e;
            e.prepare (48000.0, 1);
            auto k = echoOnly();
            k.mode = 2;
            k.syncSeconds = 1.0;   // head 1 at 500 ms: below the motor's range
            k.longTape = longTape;
            e.setControls (k);
            e.reset();
            auto x = sine (5000.0, -43.0, 3.0, 48000.0);
            run (e, x);
            return bandLevel (x, 48000 * 3 / 2 + 24000, 24000, 5000.0, 48000.0);
        };
        checkRange ("Synced, 5 kHz with Long re without (dB)", 20.0 * std::log10 (syncedLevel (true) / syncedLevel (false)), -0.1, 0.1);
        TapeEcho echo;
        echo.prepare (48000.0, 1);
        Controls c;
        c.syncSeconds = 0.5;
        c.longTape = true;
        echo.setControls (c);
        echo.reset();
        checkRange ("Long and synced, head 2's delay (ms)", 1000.0 * headOneDistance * syncRatios[1] / echo.motorSpeed(), 499.9, 500.1);
    }

    std::printf ("\nStability\n");
    {
        TapeEcho echo;
        echo.prepare (48000.0, 2);
        Controls c;
        c.input = 1.0;
        c.intensity = 1.0;
        c.echo = 1.0;
        c.bass = 1.0;
        c.treble = 1.0;
        c.wear = 1.0;
        c.noise = true;
        echo.setControls (c);
        echo.reset();
        std::vector<float> a (512), b (512);
        uint32_t random = 7;
        bool finite = true;
        double peak = 0.0;
        for (int block = 0; block < 48000 * 10 / 512; ++block)
        {
            for (size_t i = 0; i < a.size(); ++i)
            {
                a[i] = (float) std::clamp (0.7 * ModulationDsp::gaussian (random), -1.0, 1.0);
                b[i] = block == 20 && i == 3 ? std::numeric_limits<float>::quiet_NaN() : a[i];
            }
            float* ch[] = { a.data(), b.data() };
            echo.process (ch, 2, 512);
            for (size_t i = 0; i < a.size(); ++i)
            {
                finite = finite && std::isfinite (a[i]) && std::isfinite (b[i]);
                peak = std::max ({ peak, (double) std::abs (a[i]), (double) std::abs (b[i]) });
            }
        }
        check ("everything at full, loud noise and a NaN: finite", finite);
        checkRange ("and bounded (peak)", peak, 0.0, 8.0);

        // Controls moving every block
        c = Controls {};
        echo.setControls (c);
        echo.reset();
        finite = true;
        for (int block = 0; block < 400; ++block)
        {
            c.repeatRate = 0.5 + 0.5 * std::sin (block * 0.1);
            c.intensity = 0.5 + 0.4 * std::sin (block * 0.07);
            c.bass = 0.5 + 0.5 * std::sin (block * 0.13);
            c.mode = block % 7;
            c.darkening = 0.5 + 0.5 * std::sin (block * 0.05);
            c.syncSeconds = (block / 50) % 2 == 1 ? 0.3 + 0.2 * std::sin (block * 0.03) : 0.0;
            echo.setControls (c);
            for (auto& v : a) v = (float) (0.2 * ModulationDsp::gaussian (random));
            b = a;
            float* ch[] = { a.data(), b.data() };
            echo.process (ch, 2, 512);
            for (size_t i = 0; i < a.size(); ++i)
                finite = finite && std::isfinite (a[i]) && std::isfinite (b[i]);
        }
        check ("controls moving every block: finite", finite);
    }

    std::printf ("\nSleeping\n");
    {
        TapeEcho echo;
        echo.prepare (48000.0, 1);
        echo.setControls (Controls {});
        echo.reset();
        std::vector<float> x (48000, 0.0f);
        x[10] = 0.5f;
        run (echo, x);
        for (int i = 0; i < 20; ++i)
        {
            std::fill (x.begin(), x.end(), 0.0f);
            run (echo, x);
        }
        double peak = 0.0;
        for (float v : x)
            peak = std::max (peak, (double) std::abs (v));
        check ("after the echoes die away, silence", peak == 0.0);
        x = sine (1000.0, -18.0, 0.2, 48000.0);
        run (echo, x);
        // Before the first echo comes back
        checkRange ("woken by input: the dry passes (dB)", 20.0 * std::log10 (bandLevel (x, 960, 2880, 1000.0, 48000.0)
                                                                         / bandLevel (sine (1000.0, -18.0, 0.2, 48000.0), 960, 2880, 1000.0, 48000.0)), -0.5, 0.5);
    }

    std::printf ("\nOther sample rates\n");
    for (double rate : { 44100.0, 96000.0 })
    {
        char name[96];
        std::snprintf (name, sizeof (name), "head 3 at %.0f Hz (ms)", rate);
        const double expected = 1000.0 * repeatRateDelay (0.5) * headRatios[2];
        checkRange (name, echoPeakMs (2, 0.5, rate), expected * 0.995, expected * 1.01);
        std::snprintf (name, sizeof (name), "10 kHz re 1 kHz at %.0f Hz (measured -15.4)", rate);
        checkRange (name, echoGainDb (10000.0, 0.5, rate) - echoGainDb (1000.0, 0.5, rate), -17.9, -12.9);
    }

    std::printf ("\nCost\n");
    {
        TapeEcho echo;
        echo.prepare (48000.0, 2);
        echo.setControls (Controls {});
        echo.reset();
        std::vector<float> a (512), b (512);
        uint32_t random = 1;
        const auto t0 = std::chrono::steady_clock::now();
        for (int block = 0; block < (int) (10.0 * 48000.0 / 512.0); ++block)
        {
            for (size_t i = 0; i < a.size(); ++i)
                a[i] = b[i] = (float) (0.1 * ModulationDsp::gaussian (random));
            float* ch[] = { a.data(), b.data() };
            echo.process (ch, 2, 512);
        }
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        checkCost ("stereo at 48 kHz (% of real time)", 100.0 * seconds / 10.0, 0.0, 30.0);
    }

    std::printf ("\n%s\n", failures == 0 ? "All tape echo DSP checks passed" : "Some tape echo DSP checks FAILED");
    return failures == 0 ? 0 : 1;
}
