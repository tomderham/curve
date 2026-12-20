// Checks the Phaser node's processing: stage corners,
// the LED driver, LFO rates, each model's small-signal response against its circuit's transfer
// function (feedback included), as the trapezoidal rule realizes it, Drive compensation, stability with everything up, and the cost.
// Build and run: tests/phaser-dsp/run.sh

#include "../../Source/Plugins/PhaserDsp.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include <memory>
#include <limits>
#include <type_traits>

using namespace PhaserDsp;
using cd = std::complex<double>;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-64s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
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

double dbOf (double x) { return 20.0 * std::log10 (std::max (x, 1e-30)); }

/** Runs a mono signal through a model in uneven blocks. */
template <typename Model>
std::vector<float> run (Model& model, std::vector<float> signal)
{
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t position = 0;
    for (int block = 0; position < signal.size(); ++block)
    {
        const auto n = std::min<size_t> (signal.size() - position, (size_t) sizes[block % 5]);
        float* channels[] = { signal.data() + position };
        model.process (channels, 1, (int) n);
        position += n;
    }
    return signal;
}

std::vector<float> sine (double hz, double amplitude, double seconds, double rate)
{
    std::vector<float> v ((size_t) (seconds * rate));
    for (size_t n = 0; n < v.size(); ++n)
        v[n] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) n / rate));
    return v;
}

/** The output's gain at hz relative to the input's amplitude, over the last half of the signal. */
double gainAt (const std::vector<float>& out, double hz, double amplitude, double rate)
{
    double re = 0.0, im = 0.0;
    const size_t start = out.size() / 2;
    const size_t cycles = (size_t) ((double) (out.size() - start) * hz / rate);
    const size_t end = start + (size_t) ((double) cycles * rate / hz);
    for (size_t n = start; n < end; ++n)
    {
        const double phase = 2.0 * pi * hz * (double) n / rate;
        re += out[n] * std::cos (phase);
        im += out[n] * std::sin (phase);
    }
    return 2.0 * std::hypot (re, im) / (double) (end - start) / amplitude;
}

/** The total harmonic distortion at hz, relative to the fundamental, in dB. */
double thdAt (const std::vector<float>& out, double hz, double rate)
{
    double fundamental = 0.0, harmonics = 0.0;
    for (int h = 1; h <= 9; ++h)
    {
        const double g = gainAt (out, hz * h, 1.0, rate);
        (h == 1 ? fundamental : harmonics) += h == 1 ? g : g * g;
    }
    return 10.0 * std::log10 (harmonics / (fundamental * fundamental));
}

// The circuit's transfer functions as the trapezoidal rule realizes them: each capacitor's
// frequency axis is warped, exact at its own corner where it's prewarped, and at DC otherwise
double sampleRate = 48000.0;
cd s (double hz) { return cd (0.0, 2.0 * pi * hz); }
cd warped (double hz) { return s (sampleRate / pi * std::tan (pi * hz / sampleRate)); }
cd warped (double hz, double corner) { return s (corner * std::tan (pi * hz / sampleRate) / std::tan (pi * corner / sampleRate)); }
cd highPass (double hz, double corner) { return warped (hz) / (warped (hz) + 2.0 * pi * corner); }
cd allPass (double hz, double corner) { return (warped (hz, corner) - 2.0 * pi * corner) / (warped (hz, corner) + 2.0 * pi * corner); }
cd plusInput (double hz, double corner) { return warped (hz, corner) / (warped (hz, corner) + 2.0 * pi * corner); }

//==============================================================================
double jfetExpected (double hz, double corner, bool feedback)
{
    using namespace JfetCircuit;
    const cd dry = highPass (hz, inputHighPassHz);
    const cd h = allPass (hz, corner);
    const cd y1 = h * dry;
    const cd y2 = feedback ? ((2.0 + feedbackGain) * plusInput (hz, corner) - 1.0) * y1 / (1.0 + feedbackGain * h * h) : h * y1;
    const cd y4 = h * h * y2;
    return std::abs (highPass (hz, outputHighPassHz) * (dry + y4));
}

double opticalExpected (double hz, double swept, bool feedback)
{
    using namespace OpticalCircuit;
    const double fixed = 1.0 / (2.0 * pi * fixedR * stageC);
    const cd dry = bufferGain * highPass (hz, inputHighPassHz);
    const cd hf = allPass (hz, fixed), hs = allPass (hz, swept);
    const cd y2 = hf * hf * dry;
    const cd loop = std::pow (hs, 5) * hf;
    const cd y3 = feedback ? ((2.0 + feedbackGain) * plusInput (hz, swept) - 1.0) * y2 / (1.0 + feedbackGain * loop) : hs * y2;
    const cd y10 = std::pow (hs, 5) * hf * hf * y3;
    return std::abs (highPass (hz, outputHighPassHz) * 0.5 * (dry + y10));
}

double otaExpected (double hz, double bias, bool color)
{
    using namespace OtaCircuit;
    const double gm = bias / (2.0 * thermalVoltage);
    const auto stage = [&] (double a, double b)
    {
        const cd w = warped (hz, gm * b / (2.0 * pi * stageC));
        return (w * stageC - gm * a) / (w * stageC + gm * b);
    };
    const cd chain = stage (firstA, firstB) * std::pow (stage (otherA, otherB), 3);
    const cd branch = 1.0 / ((color ? colorOnR : colorOffR) + 1.0 / (warped (hz) * colorC));
    const cd bufferOf = bufferGain * highPass (hz, bufferHighPassHz);
    const cd a = (1.0 / inputR) / (1.0 / inputR + branch - tShare * branch * bufferOf * chain);
    const cd buffer = bufferOf * a, y4 = chain * buffer;
    return std::abs (highPass (hz, outputHighPassHz) * (buffer / dryR + y4 / wetR) / (1.0 / dryR + 1.0 / wetR));
}

double otaLoopGain (double hz, double bias, bool color)
{
    using namespace OtaCircuit;
    const double gm = bias / (2.0 * thermalVoltage);
    const auto stage = [&] (double a, double b)
    {
        const cd w = warped (hz, gm * b / (2.0 * pi * stageC));
        return (w * stageC - gm * a) / (w * stageC + gm * b);
    };
    const cd chain = stage (firstA, firstB) * std::pow (stage (otherA, otherB), 3);
    const cd branch = 1.0 / ((color ? colorOnR : colorOffR) + 1.0 / (warped (hz) * colorC));
    return std::abs (tShare * branch * bufferGain * highPass (hz, bufferHighPassHz) * chain / (1.0 / inputR + branch));
}

/** The LFO's period, from the triangle's turning points, over a few cycles. */
template <typename Model, typename Read>
double lfoPeriod (Model& model, double rate, double seconds, Read read)
{
    std::vector<float> silence (64, 0.0f);
    float* channels[] = { silence.data() };
    double last = read (model), slope = 0.0, firstTop = -1.0, lastTop = -1.0;
    int tops = 0;
    for (int block = 0; block * 64.0 / rate < seconds; ++block)
    {
        model.process (channels, 1, 64);
        const double v = read (model), d = v - last;
        if (slope > 0.0 && d < 0.0)
        {
            const double t = block * 64.0 / rate;
            if (firstTop < 0.0)
                firstTop = t;
            lastTop = t;
            ++tops;
        }
        if (d != 0.0)
            slope = d;
        last = v;
    }
    return tops >= 2 ? (lastTop - firstTop) / (tops - 1) : 0.0;
}
}

int main()
{
    const double rate = 48000.0;

    std::printf ("4-stage JFET\n");
    {
        using namespace JfetCircuit;
        checkRange ("Stage corner with the JFETs off (Hz)", Jfet::corner (0.0), 140.0, 142.0);
        checkRange ("Stage corner 0.296 V above pinch-off (Hz)", Jfet::corner (0.296), 2200.0, 2260.0);
        checkRange ("Trimmer (V)", trimVolts(), 2.25, 2.35);
        checkRange ("LFO rate at slowest Speed (Hz)", Jfet::lfoHz (0.0), 0.13, 0.15);
        checkRange ("LFO rate at fastest Speed (Hz)", Jfet::lfoHz (1.0), 7.5, 8.5);

        for (double speed : { 0.0, 1.0 })
        {
            Jfet j;
            JfetControls c;
            c.speed = speed;
            j.setControls (c);
            j.prepare (rate, 1);
            const double expected = 1.0 / Jfet::lfoHz (speed);
            const double period = lfoPeriod (j, rate, 4.5 * expected, [] (const Jfet& m) { return m.getTriangleVolts(); });
            checkRange (speed == 0.0 ? "Simulated / ideal LFO period, slowest" : "Simulated / ideal LFO period, fastest", period / expected, 0.9, 1.12);

            // The gate's swing, after a cycle to settle
            std::vector<float> silence (64, 0.0f);
            float* channels[] = { silence.data() };
            double low = 1e9, high = -1e9;
            for (int b = 0; b * 64.0 / rate < 3.0 * expected; ++b)
            {
                j.process (channels, 1, 64);
                if (b * 64.0 / rate > expected)
                {
                    low = std::min (low, j.getGateVolts());
                    high = std::max (high, j.getGateVolts());
                }
            }
            if (speed == 0.0)
            {
                checkRange ("Gate swing at slowest Speed (V)", high - low, 0.27, 0.31);
                checkRange ("Gate's lowest at slowest Speed, from pinch-off (V)", low - (vref + pinchOff), -0.02, 0.02);
            }
            else
            {
                checkRange ("Gate swing at fastest Speed, share of slowest", (high - low) / 0.296, 0.35, 0.6);
            }
        }

        for (bool feedback : { false, true })
        {
            for (double overdrive : { 0.0, 0.15, 0.296 })
            {
                const double corner = Jfet::corner (overdrive);
                double worst = 0.0;
                for (double hz : { 100.0, 300.0, 700.0, 1500.0, 3000.0, 6000.0 })
                {
                    Jfet j;
                    JfetControls c;
                    c.feedback = feedback;
                    j.setControls (c);
                    j.prepare (rate, 1);
                    j.holdGate (vref + pinchOff + overdrive);
                    const double amplitude = 1e-4;      // the channel's square law is felt even at 1 mV near pinch-off
                    const auto out = run (j, sine (hz, amplitude, 0.4, rate));
                    worst = std::max (worst, std::abs (gainAt (out, hz, amplitude, rate) - jfetExpected (hz, corner, feedback)));
                }
                char name[96];
                std::snprintf (name, sizeof name, "Response vs circuit, %s, %.2f V above pinch-off (linear)", feedback ? "R28" : "no R28", overdrive);
                checkRange (name, worst, 0.0, 0.01);
            }
        }

        {
            Jfet j;
            j.prepare (rate, 1);
            j.holdGate (vref + pinchOff + 0.15);
            const double notch = Jfet::corner (0.15) * std::tan (pi / 8.0);
            const auto out = run (j, sine (notch, 0.001, 0.4, rate));
            checkRange ("Depth of the first notch (dB)", dbOf (gainAt (out, notch, 0.001, rate)), -100.0, -30.0);
        }
    }

    std::printf ("\n10-stage optical\n");
    {
        using namespace OpticalCircuit;
        checkRange ("Swept stage corner with the LDRs dark (Hz)", Optical::sweptCorner (darkOhms), 158.0, 160.0);
        checkRange ("LED current, wide, bottom (mA)", Optical::ledMilliamps (thresholdLow, false), 0.058, 0.070);
        checkRange ("LED current, wide, top (mA)", Optical::ledMilliamps (thresholdHigh, false), 0.50, 0.61);
        checkRange ("LED current, narrow, bottom (mA)", Optical::ledMilliamps (thresholdLow, true), 0.064, 0.078);
        checkRange ("LED current, narrow, top (mA)", Optical::ledMilliamps (thresholdHigh, true), 0.13, 0.16);
        checkRange ("Swept corner, wide, bottom (Hz)", Optical::sweptCorner (Optical::ldrOhms (Optical::ledMilliamps (thresholdLow, false))), 990.0, 1100.0);
        checkRange ("Swept corner, wide, top (Hz)", Optical::sweptCorner (Optical::ldrOhms (Optical::ledMilliamps (thresholdHigh, false))), 6100.0, 6700.0);
        checkRange ("LFO rate at slowest Speed (Hz)", Optical::lfoHz (0.0), 0.09, 0.10);
        checkRange ("LFO rate at fastest Speed (Hz)", Optical::lfoHz (1.0), 9.5, 10.8);

        {
            Optical o;
            OpticalControls c;
            c.speed = 1.0;
            o.setControls (c);
            o.prepare (rate, 1);
            const double expected = 1.0 / Optical::lfoHz (1.0);
            const double period = lfoPeriod (o, rate, 10.0 * expected, [] (const Optical& m) { return m.getTriangleVolts(); });
            checkRange ("Simulated / ideal LFO period, fastest", period / expected, 0.97, 1.03);
        }

        {
            // The LDR, with the LFO held and moved: fast down, a jump up, then a slow rise
            Optical o;
            o.prepare (rate, 1);
            o.holdLfo (thresholdLow);
            const double dim = o.getLdrOhms();
            o.holdLfo (thresholdHigh);
            const double lit = o.getLdrOhms();
            checkRange ("LDR lit / dim at the sweep's ends", lit / dim, 0.05, 0.2);

            std::vector<float> silence (1, 0.0f);
            float* channels[] = { silence.data() };
            const auto runFor = [&] (double seconds)
            {
                for (int n = 0; n < (int) (seconds * rate); ++n)
                    o.process (channels, 1, 1);
            };

            o.holdLfo (thresholdLow);
            o.moveHeldLfo (thresholdHigh);
            runFor (0.006);
            checkRange ("Turn-on: share of the conductance change after 6 ms", (1.0 / o.getLdrOhms() - 1.0 / dim) / (1.0 / lit - 1.0 / dim), 0.6, 0.66);
            runFor (0.1);

            o.moveHeldLfo (thresholdLow);
            runFor (0.015);
            const double jumped = o.getLdrOhms();
            checkRange ("Turn-off: resistance after 15 ms / lit", jumped / lit, 2.0, 3.0);
            runFor (0.05);
            const double a = o.getLdrOhms();
            runFor (0.05);
            const double b = o.getLdrOhms();
            checkRange ("Turn-off: slow part's rise (kOhm/s, 65-115 ms, 1/G of the slow third)",
                        (1.0 / (1.0 / b - 2.0 / 3.0 / dim) - 1.0 / (1.0 / a - 2.0 / 3.0 / dim)) / 0.05 / 1000.0, 160.0, 180.0);
            double seconds = 0.115;
            while (o.getLdrOhms() < 0.9 * dim && seconds < 3.0)
            {
                runFor (0.005);
                seconds += 0.005;
            }
            checkRange ("Turn-off: time to 90% of the dim resistance (s)", seconds, 0.1, 0.4);
        }

        for (int intensity = 0; intensity < 4; ++intensity)
        {
            for (double c3 : { thresholdLow, thresholdHigh })
            {
                Optical probe;
                OpticalControls c;
                c.intensity = intensity;
                probe.setControls (c);
                probe.prepare (rate, 1);
                probe.holdLfo (c3);
                const double swept = Optical::sweptCorner (probe.getLdrOhms());
                double worst = 0.0;
                for (double hz : { 120.0, 400.0, 900.0, 2000.0, 5000.0, 9000.0 })
                {
                    Optical o;
                    o.setControls (c);
                    o.prepare (rate, 1);
                    o.holdLfo (c3);
                    const double amplitude = 0.001;
                    const auto out = run (o, sine (hz, amplitude, 0.4, rate));
                    worst = std::max (worst, std::abs (gainAt (out, hz, amplitude, rate) - opticalExpected (hz, swept, intensity >= 2)));
                }
                char name[96];
                std::snprintf (name, sizeof name, "Response vs circuit, Intensity %d, %s of sweep (linear)", intensity + 1, c3 == thresholdLow ? "bottom" : "top");
                checkRange (name, worst, 0.0, 0.01);
            }
        }
    }

    std::printf ("\nOTA\n");
    {
        using namespace OtaCircuit;
        checkRange ("Color off: stage corner at the bottom of the sweep (Hz)", Ota::corner (Ota::stageCurrent (0.0, false)), 240.0, 255.0);
        checkRange ("Color off: stage corner at the top of the sweep (Hz)", Ota::corner (Ota::stageCurrent (1.0, false)), 2180.0, 2270.0);
        checkRange ("Color on: stage corner at the bottom of the sweep (Hz)", Ota::corner (Ota::stageCurrent (0.0, true)), 155.0, 164.0);
        checkRange ("Color on: stage corner at the top of the sweep (Hz)", Ota::corner (Ota::stageCurrent (1.0, true)), 3270.0, 3400.0);
        checkRange ("Color off: LFO rate at fastest Rate (Hz)", Ota::lfoHz (1.0, false), 15.0, 17.0);
        checkRange ("Color off: LFO rate at slowest Rate (Hz)", Ota::lfoHz (0.0, false), 0.085, 0.10);
        checkRange ("Color on: LFO rate at fastest Rate (Hz)", Ota::lfoHz (1.0, true), 10.5, 11.5);
        checkRange ("Color on: LFO rate at slowest Rate (Hz)", Ota::lfoHz (0.0, true), 0.058, 0.07);

        for (bool color : { false, true })
        {
            Ota o;
            OtaControls c;
            c.rate = 0.7;
            c.color = color;
            o.setControls (c);
            o.prepare (rate, 1);
            const double expected = 1.0 / Ota::lfoHz (0.7, color);
            const double period = lfoPeriod (o, rate, 4.5 * expected, [] (const Ota& m) { return m.getStageHz(); });
            checkRange (color ? "Color on: simulated / ideal LFO period" : "Color off: simulated / ideal LFO period", period / expected, 0.98, 1.02);
        }

        checkRange ("Stage 1's gain at low frequencies (dB)", dbOf (firstA / firstB), -1.0, -0.8);

        for (bool color : { false, true })
        {
            for (double position : { 0.0, 0.5, 1.0 })
            {
                const double bias = Ota::stageCurrent (position, color);
                double worst = 0.0;
                for (double hz : { 100.0, 300.0, 700.0, 1500.0, 3000.0, 6000.0 })
                {
                    Ota o;
                    OtaControls c;
                    c.color = color;
                    o.setControls (c);
                    o.prepare (rate, 1);
                    o.holdLfo (position);
                    const double amplitude = 1e-5;
                    const auto out = run (o, sine (hz, amplitude, 0.5, rate));
                    worst = std::max (worst, std::abs (gainAt (out, hz, amplitude, rate) - otaExpected (hz, bias, color)));
                }
                char name[96];
                std::snprintf (name, sizeof name, "Response vs circuit, Color %s, ramp at %.1f (linear)", color ? "on" : "off", position);
                checkRange (name, worst, 0.0, 0.01);
            }
        }

        for (bool color : { false, true })
        {
            double loop = 0.0;
            for (double hz = 50.0; hz < 15000.0; hz *= 1.02)
                for (double position : { 0.0, 0.5, 1.0 })
                    loop = std::max (loop, otaLoopGain (hz, Ota::stageCurrent (position, color), color));
            checkRange (color ? "Color on: highest loop gain" : "Color off: highest loop gain", loop, color ? 0.85 : 0.25, color ? 0.95 : 0.33);
        }
    }

    std::printf ("\nThe stages' corner, read before any audio has run\n");
    {
        Jfet j;
        j.prepare (rate, 1);
        checkRange ("4-stage JFET (Hz)", j.getStageHz(), 140.0, 145.0);
        Optical o;
        o.prepare (rate, 1);
        checkRange ("10-stage optical (Hz)", o.getStageHz(), 990.0, 1100.0);
        Ota t;
        t.prepare (rate, 1);
        checkRange ("OTA (Hz)", t.getStageHz(), 240.0, 255.0);
    }

    std::printf ("\nDistortion at 1 kHz, 0 dBFS (dB re fundamental)\n");
    {
        const double hz = 1000.0;
        Jfet j;
        j.prepare (rate, 1);
        j.holdGate (JfetCircuit::vref + JfetCircuit::pinchOff + 0.15);
        checkRange ("4-stage JFET, mid-sweep", thdAt (run (j, sine (hz, 1.0, 0.5, rate)), hz, rate), -80.0, -20.0);
        Optical o;
        o.prepare (rate, 1);
        o.holdLfo (4.5);
        checkRange ("10-stage optical, mid-sweep", thdAt (run (o, sine (hz, 1.0, 0.5, rate)), hz, rate), -200.0, -40.0);
        Ota t;
        t.prepare (rate, 1);
        t.holdLfo (0.5);
        checkRange ("OTA, mid-sweep", thdAt (run (t, sine (hz, 1.0, 0.5, rate)), hz, rate), -80.0, -20.0);
    }

    std::printf ("\nDrive compensation (gain at Drive -24 dB re 0 dB, small signal)\n");
    {
        const double hz = 500.0, amplitude = 0.01;
        const auto level = [&] (auto& model, double drive, auto setup)
        {
            setup (model, drive);
            return gainAt (run (model, sine (hz, amplitude, 0.4, rate)), hz, amplitude, rate);
        };
        Jfet j0, j1;
        const auto jfet = [&] (Jfet& m, double drive) { JfetControls c; c.driveDb = drive; m.setControls (c); m.prepare (rate, 1); m.holdGate (2.8); };
        checkRange ("4-stage JFET (dB)", dbOf (level (j1, -24.0, jfet) / level (j0, 0.0, jfet)), -0.1, 0.1);
        Optical o0, o1;
        const auto optical = [&] (Optical& m, double drive) { OpticalControls c; c.driveDb = drive; m.setControls (c); m.prepare (rate, 1); m.holdLfo (4.5); };
        checkRange ("10-stage optical (dB)", dbOf (level (o1, -24.0, optical) / level (o0, 0.0, optical)), -0.1, 0.1);
        Ota t0, t1;
        const auto ota = [&] (Ota& m, double drive) { OtaControls c; c.driveDb = drive; m.setControls (c); m.prepare (rate, 1); m.holdLfo (0.5); };
        checkRange ("OTA (dB)", dbOf (level (t1, -24.0, ota) / level (t0, 0.0, ota)), -0.5, 0.5);
    }

    std::printf ("\nStability: noise at 0 dBFS, Drive +12 dB, fastest sweep, feedback on\n");
    {
        std::mt19937 rng (7);
        std::normal_distribution<float> normal (0.0f, 0.3f);
        std::vector<float> noise ((size_t) (6.0 * rate));
        for (auto& x : noise)
            x = std::clamp (normal (rng), -1.0f, 1.0f);

        const auto bounded = [] (const std::vector<float>& v)
        {
            float peak = 0.0f;
            for (float x : v)
            {
                if (! std::isfinite (x))
                    return 1e9f;
                peak = std::max (peak, std::abs (x));
            }
            return peak;
        };

        for (double sr : { 44100.0, 96000.0 })
        {
            Jfet j;
            JfetControls jc;
            jc.speed = 1.0;
            jc.feedback = true;
            jc.driveDb = 12.0;
            j.setControls (jc);
            j.prepare (sr, 1);
            checkRange (sr < 50e3 ? "4-stage JFET peak, 44.1 kHz" : "4-stage JFET peak, 96 kHz", bounded (run (j, noise)), 0.0, 4.0);

            Optical o;
            OpticalControls oc;
            oc.speed = 1.0;
            oc.intensity = 3;
            oc.driveDb = 12.0;
            o.setControls (oc);
            o.prepare (sr, 1);
            checkRange (sr < 50e3 ? "10-stage optical peak, 44.1 kHz" : "10-stage optical peak, 96 kHz", bounded (run (o, noise)), 0.0, 4.0);

            Ota t;
            OtaControls tc;
            tc.rate = 1.0;
            tc.color = true;
            tc.driveDb = 12.0;
            t.setControls (tc);
            t.prepare (sr, 1);
            checkRange (sr < 50e3 ? "OTA peak, 44.1 kHz" : "OTA peak, 96 kHz", bounded (run (t, noise)), 0.0, 4.0);
        }
    }

    std::printf ("\nCost\n");
    {
        const double seconds = 10.0;
        std::vector<float> left = sine (220.0, 0.5, seconds, rate), right = left;
        const auto time = [&] (auto& model)
        {
            model.prepare (rate, 2);
            const auto start = std::chrono::steady_clock::now();
            for (size_t p = 0; p < left.size(); p += 512)
            {
                float* channels[] = { left.data() + p, right.data() + p };
                model.process (channels, 2, (int) std::min<size_t> (512, left.size() - p));
            }
            return seconds / std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        };
        Jfet j;
        JfetControls jc;
        jc.feedback = true;
        j.setControls (jc);
        Optical o;
        OpticalControls oc;
        oc.intensity = 3;
        o.setControls (oc);
        Ota t;
        OtaControls tc;
        tc.color = true;
        t.setControls (tc);
        checkCost ("4-stage JFET, stereo, x real time (sanitized build)", time (j), 10.0, 1e9);
        checkCost ("10-stage optical, stereo, x real time (sanitized build)", time (o), 10.0, 1e9);
        checkCost ("OTA, stereo, x real time (sanitized build)", time (t), 10.0, 1e9);
    }

    // The editor's picture of the sweep runs the model's own sweep: it must match a model
    // processing audio at the same rate, sample for sample
    {
        const auto compare = [] (const char* label, auto model, const auto& controls)
        {
            constexpr double rate = 4000.0, seconds = 3.0;
            constexpr int points = 61;
            const auto preview = previewStageHz<std::remove_reference_t<decltype (*model)>> (controls, seconds, points);
            model->setControls (controls);
            model->prepare (rate, 1);
            float sample = 0.0f;
            float* channel = &sample;
            double worst = 0.0;
            const double perPoint = seconds * rate / (points - 1);
            double done = 0.0;
            for (int i = 0; i < points; ++i)
            {
                for (; done < i * perPoint; done += 1.0)
                {
                    sample = 0.0f;
                    model->process (&channel, 1, 1);
                }
                worst = std::max (worst, std::abs (model->getStageHz() - preview[(size_t) i]) / preview[(size_t) i]);
            }
            char name[120];
            std::snprintf (name, sizeof name, "%s preview matches the running model (relative)", label);
            checkRange (name, worst, 0.0, 1e-12);
        };
        JfetControls jc;
        jc.speed = 0.8;
        jc.feedback = true;
        compare ("JFET", std::make_unique<Jfet>(), jc);
        OpticalControls oc;
        oc.speed = 0.7;
        oc.intensity = 3;
        compare ("optical", std::make_unique<Optical>(), oc);
        OtaControls tc;
        tc.rate = 0.6;
        tc.color = true;
        compare ("OTA", std::make_unique<Ota>(), tc);
    }

    // A sample that isn't a number, or is infinite, doesn't stay in the circuits
    {
        const auto recovers = [&] (const char* name, auto model)
        {
            model->prepare (48000.0, 1);
            auto input = sine (440.0, 0.3, 0.5, 48000.0);
            input[100] = std::numeric_limits<float>::quiet_NaN();
            input[200] = std::numeric_limits<float>::infinity();
            const auto out = run (*model, input);
            bool finite = true;
            double peak = 0.0;
            for (size_t i = out.size() / 2; i < out.size(); ++i)
            {
                finite = finite && std::isfinite (out[i]);
                peak = std::max (peak, (double) std::abs (out[i]));
            }
            checkRange (name, finite ? peak : -1.0, 0.01, 10.0);
        };
        recovers ("JFET plays on after a NaN and an infinity (peak)", std::make_unique<Jfet>());
        recovers ("Optical plays on after a NaN and an infinity (peak)", std::make_unique<Optical>());
        recovers ("OTA plays on after a NaN and an infinity (peak)", std::make_unique<Ota>());
    }

    std::printf ("\n%s\n", failures == 0 ? "All phaser tests passed" : "Some phaser tests FAILED");
    return failures == 0 ? 0 : 1;
}
