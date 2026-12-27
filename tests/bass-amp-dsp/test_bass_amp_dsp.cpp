/*  The two bass amps. Each's quiet response against a nodal solution made separately from its drawing; the tube
    amp's voltages at rest, power and distortion; the solid-state amp's test procedure, from its service manual;
    aliasing, other sample rates, and that nothing makes them fail.
*/
#include "../../Source/Plugins/BassAmpDsp.h"
#include "../../Source/Plugins/SolidStateBassDsp.h"

#include <complex>
#include <cstdio>
#include <functional>
#include <string>

using namespace ComboDsp;
using T = American300Controls;
using S = SolidState400Controls;

namespace
{
constexpr double pi = 3.14159265358979323846;
int failures = 0;

void checkRange (const std::string& name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s  %-72s %10.4f (expected %.4f to %.4f)\n", ok ? "ok  " : "FAIL", name.c_str(), actual, low, high);
    failures += ok ? 0 : 1;
}
void checkNear (const std::string& name, double actual, double expected, double share)
{
    checkRange (name, actual, expected - share * std::abs (expected), expected + share * std::abs (expected));
}
double decibels (double x) { return 20.0 * std::log10 (std::max (x, 1e-15)); }

template <int factor = 4>
std::unique_ptr<American300<factor>> tube (const T& c, double rate = 48000.0, double resistor = 0.0)
{
    auto amp = std::make_unique<American300<factor>>();
    if (resistor > 0.0)
        amp->load = Speakers::resistor (resistor);
    amp->setControls (c);
    amp->prepare (rate);
    return amp;
}
template <int factor = 4>
std::unique_ptr<SolidState400<factor>> solidState (const S& c, double rate = 48000.0)
{
    auto amp = std::make_unique<SolidState400<factor>>();
    amp->setControls (c);
    amp->prepare (rate);
    return amp;
}

template <typename Amp>
void run (Amp& amp, std::vector<double>& x)
{
    for (size_t i = 0; i < x.size(); i += 64)
        amp.process (x.data() + i, (int) std::min<size_t> (64, x.size() - i));
}

double rms (const std::vector<double>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i)
        sum += x[i] * x[i];
    return std::sqrt (sum / (double) (to - from));
}

struct Tone { double rms, fundamental, distortion; };

template <typename Amp>
Tone play (Amp& amp, double hz, double volts, double settle = 0.25, double rate = 48000.0)
{
    const int from = (int) (settle * rate), length = (int) std::round (std::round (0.1 * hz) * rate / hz);
    std::vector<double> x ((size_t) (from + length));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = volts * std::sin (2.0 * pi * hz * (double) i / rate);
    amp.reset();
    run (amp, x);
    std::complex<double> h;
    for (int i = from; i < from + length; ++i)
        h += x[(size_t) i] * std::polar (2.0 / length, -2.0 * pi * hz * i / rate);
    const double all = rms (x, (size_t) from, x.size()), f = std::abs (h);
    return { all, f, std::sqrt (std::max (0.0, all * all - 0.5 * f * f)) / (f / std::sqrt (2.0)) };
}

/** A quiet sound's gain, in dB, over what silence plays. */
template <typename Amp>
double quietGain (Amp& amp, double hz, double quiet = 1e-5)
{
    const size_t last = (size_t) std::round (std::floor (hz * 0.1) * 48000.0 / hz), length = 12000 + last;
    std::vector<double> x (length), nothing (length, 0.0);
    for (size_t i = 0; i < length; ++i)
        x[i] = quiet * std::sin (2.0 * pi * hz * (double) i / 48000.0);
    amp.reset();
    run (amp, x);
    amp.reset();
    run (amp, nothing);
    std::complex<double> h;
    for (size_t i = length - last; i < length; ++i)
        h += (x[i] - nothing[i]) * std::polar (2.0 / (double) last, -2.0 * pi * hz * (double) i / 48000.0);
    return decibels (std::abs (h) / quiet);
}

template <typename Controls>
struct Case { const char* name; void (*set) (Controls&); double expected[5]; };

/** One line for each case: the furthest it is from what's expected. */
template <typename Controls, typename Amp, size_t count>
void checkResponses (Amp& amp, const Controls& start, const double (&hz)[5], const Case<Controls> (&cases)[count])
{
    for (const auto& c : cases)
    {
        auto controls = start;
        c.set (controls);
        amp.setControls (controls);
        double furthest = 0.0;
        for (int f = 0; f < 5; ++f)
        {
            const double apart = quietGain (amp, hz[f]) - c.expected[f];
            furthest = std::abs (apart) > std::abs (furthest) ? apart : furthest;
        }
        checkRange (std::string (c.name) + ", from the bass to 4 kHz: furthest from the drawing's (dB)", furthest, -0.25, 0.25);
    }
}

//==============================================================================
void testVoltages()
{
    std::printf ("\nThe tube amp at rest, against the drawings\n");
    const auto v = tube<2> ({})->atRest();
    checkNear ("Plates: 660 V", v.plates, 660.0, 0.01);
    checkNear ("Screens: 380 V", v.screens, 380.0, 0.01);
    checkNear ("Drivers' rail: 365 V", v.drivers, 365.0, 0.02);
    checkNear ("Inverter's rail: 345 V", v.inverterRail, 345.0, 0.03);
    checkNear ("Preamp's rail: 343 V", v.preampRail, 343.0, 0.01);
    checkNear ("First plate: 235 V", v.plate1, 235.0, 0.05);
    checkNear ("Second plate: 240 V", v.plate2, 240.0, 0.05);
    checkNear ("Third plate: 240 V", v.plate3, 240.0, 0.05);
    checkNear ("Follower: 100 V", v.follower, 100.0, 0.06);
    checkNear ("Power amp's first plate: 200 V", v.powerPlate1, 200.0, 0.15);
    checkNear ("Inverter's plate: 250 V", v.inverterPlate, 250.0, 0.06);
    checkNear ("Drivers' plates: 180 V", v.driverPlateA, 180.0, 0.03);
    checkNear ("Output tubes' grids: about -45 V", v.gridsA, -45.0, 0.08);
    checkNear ("Each output tube: 24 mA", 1000.0 * v.tubeAmps, 24.0, 0.01);
}

//==============================================================================
void testTube()
{
    std::printf ("\nThe tube amp's quiet response\n");
    const Case<T> cases[] {
        { "As it comes", [] (T&) {  }, { 39.60, 40.42, 40.18, 39.67, 38.82 } },
        { "Ultra Low", [] (T& c) { c.ultraLow = true; }, { 41.34, 36.65, 29.48, 34.72, 38.76 } },
        { "Ultra High", [] (T& c) { c.ultraHigh = true; }, { 39.53, 40.30, 40.32, 40.71, 45.82 } },
        { "The bright jack", [] (T& c) { c.input = T::bright; }, { 29.78, 31.87, 34.41, 36.81, 38.45 } },
        { "Bass 9, Treble 2", [] (T& c) { c.bass = 0.9; c.treble = 0.2; }, { 49.86, 40.60, 37.70, 34.30, 28.85 } },
        { "Bass 2, Treble 9", [] (T& c) { c.bass = 0.2; c.treble = 0.9; }, { 31.60, 41.25, 45.79, 47.42, 47.37 } },
        { "Gain 8, Master 9", [] (T& c) { c.gain = 0.8; c.master = 0.9; }, { 62.23, 63.05, 62.80, 62.28, 61.33 } },
        { "Middle 9 at 220 Hz", [] (T& c) { c.frequency = 0; c.middle = 0.9; }, { 41.59, 43.78, 43.21, 41.78, 38.89 } },
        { "Middle 1 at 220 Hz", [] (T& c) { c.frequency = 0; c.middle = 0.1; }, { 36.43, 35.15, 35.22, 35.78, 37.90 } },
        { "Middle 9 at 450 Hz", [] (T& c) { c.frequency = 1; c.middle = 0.9; }, { 39.78, 42.92, 43.50, 42.06, 38.90 } },
        { "Middle 1 at 450 Hz", [] (T& c) { c.frequency = 1; c.middle = 0.1; }, { 39.05, 36.17, 34.90, 35.44, 37.89 } },
        { "Middle 9 at 800 Hz", [] (T& c) { c.frequency = 2; c.middle = 0.9; }, { 39.64, 41.96, 43.16, 43.00, 40.22 } },
        { "Middle 1 at 800 Hz", [] (T& c) { c.frequency = 2; c.middle = 0.1; }, { 39.24, 37.39, 35.30, 34.36, 35.91 } },
        { "Middle 9 at 1.6 kHz", [] (T& c) { c.frequency = 3; c.middle = 0.9; }, { 39.53, 40.51, 41.28, 42.44, 40.44 } },
        { "Middle 1 at 1.6 kHz", [] (T& c) { c.frequency = 3; c.middle = 0.1; }, { 39.36, 39.49, 37.67, 35.04, 35.63 } },
        { "Middle 9 at 3 kHz", [] (T& c) { c.frequency = 4; c.middle = 0.9; }, { 39.53, 40.50, 41.16, 42.02, 42.05 } },
        { "Middle 1 at 3 kHz", [] (T& c) { c.frequency = 4; c.middle = 0.1; }, { 39.36, 39.51, 37.84, 35.55, 33.72 } },
    };
    checkResponses (*tube<4> ({}, 48000.0, 4.0), T {}, { 40.0, 220.0, 500.0, 1000.0, 4000.0 }, cases);

    const auto amp = tube ({});
    T low;
    low.input = T::low;
    const double plain = quietGain (*amp, 1000.0);
    amp->setControls (low);
    checkRange ("Pad (dB; the jack's marked -15)", quietGain (*amp, 1000.0) - plain, -15.5, -14.3);
}

void testPower()
{
    std::printf ("\nThe tube amp into a 4 ohm resistor, at 1 kHz\n");
    T c;
    c.gain = c.master = 1.0;
    const auto amp = tube (c, 48000.0, 4.0);
    const auto clean = play (*amp, 1000.0, 0.008 * std::sqrt (2.0));
    checkRange ("8 mV RMS in, Gain and Master on 10 (W)", clean.rms * clean.rms / 4.0, 250.0, 310.0);
    checkRange ("there (%)", 100.0 * clean.distortion, 0.0, 4.0);
    const auto full = play (*amp, 1000.0, 0.0095 * std::sqrt (2.0));
    checkRange ("9.5 mV RMS in: past the rated 300 W (W)", full.rms * full.rms / 4.0, 300.0, 380.0);
    // The diodes' part in it: the loudest that reaches the power amp's grid
    const auto reaching = [&] (bool clamp)
    {
        c.clamp = clamp;
        amp->setControls (c);
        amp->reset();
        double most = 0.0;
        for (int n = 0; n < 4800; ++n)
        {
            double x = 0.2 * std::sin (2.0 * pi * 100.0 * n / 48000.0);
            amp->process (&x, 1);
            most = std::max (most, std::abs (amp->now().preampOut));
        }
        return most;
    };
    checkRange ("Driven hard, what Clamp lets into the power amp (V)", reaching (true), 0.4, 0.8);
    checkRange ("and without it (V)", reaching (false), 2.0, 40.0);
    checkRange ("samples unsolved", amp->unsolvedSamples(), 0.0, 0.0);
}

//==============================================================================
void testSolidState()
{
    std::printf ("\nThe solid-state amp's quiet response\n");
    const Case<S> cases[] {
        { "As it comes", [] (S&) {  }, { 41.03, 46.48, 47.47, 49.12, 52.93 } },
        { "Treble 10", [] (S& c) { c.treble = 1.0; }, { 41.09, 47.02, 49.75, 54.80, 67.04 } },
        { "Treble 0", [] (S& c) { c.treble = 0.0; }, { 40.97, 45.95, 45.03, 43.26, 38.84 } },
        { "High Mid 10", [] (S& c) { c.highMid = 1.0; }, { 41.25, 48.81, 52.76, 55.36, 56.13 } },
        { "High Mid 0", [] (S& c) { c.highMid = 0.0; }, { 40.84, 44.57, 41.74, 39.61, 49.72 } },
        { "Low Mid 10", [] (S& c) { c.lowMid = 1.0; }, { 42.92, 52.37, 52.39, 51.89, 53.20 } },
        { "Low Mid 0", [] (S& c) { c.lowMid = 0.0; }, { 39.35, 37.42, 41.72, 46.38, 52.56 } },
        { "Bass 10", [] (S& c) { c.bass = 1.0; }, { 50.57, 49.56, 47.23, 48.60, 52.86 } },
        { "Bass 0", [] (S& c) { c.bass = 0.0; }, { 30.89, 43.78, 47.36, 49.53, 53.01 } },
        { "Low Cut", [] (S& c) { c.lowCut = true; }, { 28.51, 43.02, 46.71, 48.93, 52.94 } },
        { "Contour", [] (S& c) { c.contour = true; }, { 44.59, 44.61, 38.75, 44.17, 56.13 } },
        { "High Boost", [] (S& c) { c.highBoost = true; }, { 40.62, 47.19, 51.84, 57.49, 66.40 } },
        { "Pad", [] (S& c) { c.pad = true; }, { 27.24, 32.69, 33.69, 35.38, 39.96 } },
        { "Crossover 0, the lows", [] (S& c) { c.biAmp = true; c.crossover = 0.0; c.highMaster = 0.0; }, { 43.98, 33.18, 17.04, 6.40, -13.94 } },
        { "Crossover 0, the highs", [] (S& c) { c.biAmp = true; c.crossover = 0.0; c.lowMaster = 0.0; }, { 36.25, 49.53, 49.31, 50.71, 54.45 } },
        { "Crossover 10, the lows", [] (S& c) { c.biAmp = true; c.crossover = 1.0; c.highMaster = 0.0; }, { 44.40, 48.88, 49.71, 50.10, 31.04 } },
        { "Crossover 10, the highs", [] (S& c) { c.biAmp = true; c.crossover = 1.0; c.lowMaster = 0.0; }, { -8.08, 20.47, 37.23, 49.66, 54.68 } },
    };
    S start;
    start.volume = start.boost = 0.5;
    checkResponses (*solidState<8> (start), start, { 50.0, 200.0, 500.0, 1000.0, 4000.0 }, cases);
    checkRange ("The crossover's lowest (Hz; the amp's marked 100)", S::crossoverHz (0.0), 70.0, 110.0);
    checkRange ("its highest (Hz; the amp's marked 1k)", S::crossoverHz (1.0), 950.0, 1100.0);
}

/** From the service manual: 5 mV RMS at 200 Hz, with the tone controls, the masters and Boost on 10. */
void testProcedure()
{
    std::printf ("\nThe solid-state amp's test procedure\n");
    const double in = 0.005 * std::sqrt (2.0);
    S c;
    c.treble = c.highMid = c.lowMid = c.bass = c.boost = c.lowMaster = c.highMaster = 1.0;
    const auto amp = solidState (c);
    const auto v = amp->atRest();
    checkNear ("The JFET's source: 1.5 V", v.source, 1.5, 0.05);
    checkRange ("Its drain: 6 to 6.7 V, by the drawing", v.drain, 5.9, 7.2);

    // Volume up to where the 300 W amp starts to clip. It doesn't clip at once: the supply ripples
    const auto at = [&] (double volume)
    {
        c.volume = volume;
        amp->setControls (c);
        return play (*amp, 200.0, in, 0.6);
    };
    const double jfetOnly = at (0.4).distortion;
    double low = 0.4, high = 1.0;
    for (int n = 0; n < 9; ++n)
    {
        const double middle = 0.5 * (low + high);
        (at (middle).distortion < jfetOnly + 0.02 ? low : high) = middle;
    }
    checkNear ("The 300 W amp clips slightly: at 36 V RMS into 4 ohms", at (low).rms, 36.0, 0.07);

    low = 0.4;
    high = 1.0;
    for (int n = 0; n < 9; ++n)
    {
        const double middle = 0.5 * (low + high);
        (at (middle).rms < 28.0 ? low : high) = middle;
    }
    c.volume = low;
    c.pad = true;
    amp->setControls (c);
    checkNear ("From 28 V, the pad: 6 V", play (*amp, 200.0, in, 0.6).rms, 6.0, 0.08);
    c.pad = false;
    c.boost = 0.0;
    amp->setControls (c);
    checkNear ("From 28 V, Boost at 0: 3.1 V", play (*amp, 200.0, in, 0.6).rms, 3.1, 0.08);
    c.boost = 1.0;
    c.boostOn = false;
    amp->setControls (c);
    checkNear ("and with it switched off", play (*amp, 200.0, in, 0.6).rms, 3.1, 0.08);
    c.lowMaster = 0.0;
    amp->setControls (c);
    checkRange ("The master at 0: nothing (V)", play (*amp, 200.0, in, 0.6).rms, 0.0, 0.01);

    // The 100 W amp, by its own: all of the signal above the crossover's
    TransistorPowerAmp power { SolidState400<4>::highValues };
    const auto clipping = [&] (double volts)
    {
        power.prepare (192000.0);
        std::complex<double> h;
        double sum = 0.0;
        for (int n = 0; n < 153600; ++n)
        {
            const double y = power.step (volts * std::sin (2.0 * pi * 200.0 * n / 192000.0), 1.0);
            if (n >= 57600)
            {
                sum += y * y;
                h += y * std::polar (1.0, -2.0 * pi * 200.0 * n / 192000.0);
            }
        }
        const double all = sum / 96000.0, f = 2.0 * std::norm (h / 96000.0);
        return std::pair { std::sqrt (all), std::sqrt (std::max (0.0, all - f) / f) };
    };
    double volts = 0.4;
    while (clipping (volts * 1.01).second < 0.005)
        volts *= 1.01;
    checkNear ("The 100 W amp clips slightly: at 28 V RMS into 8 ohms", clipping (volts).first, 28.0, 0.05);
}

//==============================================================================
/** What isn't in a sine's harmonics, 20 Hz to 16 kHz, against them. */
template <typename Amp>
double aliasing (Amp& amp, double hz, double volts)
{
    constexpr int length = 16384;
    static const auto window = []
    {
        std::vector<double> w ((size_t) length);
        for (int n = 0; n < length; ++n)
        {
            const double a = 2.0 * pi * n / length;
            w[(size_t) n] = 0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2.0 * a) - 0.01168 * std::cos (3.0 * a);
        }
        return w;
    }();
    std::vector<double> x (24000 + length);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = volts * std::sin (2.0 * pi * hz * (double) i / 48000.0);
    run (amp, x);
    double harmonics = 0.0, rest = 0.0;
    for (int k = 200; k < 16000 * length / 48000; ++k)
    {
        const double turn = 2.0 * std::cos (2.0 * pi * k / length);
        double a = 0.0, b = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double y = x[(size_t) (24000 + i)] * window[(size_t) i] + turn * a - b;
            b = a;
            a = y;
        }
        const double f = k * 48000.0 / length, power = a * a + b * b - turn * a * b;
        (f > 0.5 * hz && std::abs (f - hz * std::round (f / hz)) < 260.0 ? harmonics : rest) += power;   // the supply's ripple is beside them
    }
    return 10.0 * std::log10 (rest / harmonics);
}

void testAliasing()
{
    std::printf ("\nAliasing below 16 kHz, a sine at 2489 Hz played hard (dB)\n");
    T t;
    t.gain = t.master = 0.8;
    checkRange ("The tube amp, Low", aliasing (*tube<4> (t), 2489.1, 0.1), -100.0, -40.0);
    checkRange ("The tube amp, High", aliasing (*tube<8> (t), 2489.1, 0.1), -110.0, -50.0);
    S s;
    s.volume = s.boost = 0.8;
    checkRange ("The solid-state amp, Low", aliasing (*solidState<4> (s), 2489.1, 0.1), -100.0, -40.0);
    checkRange ("The solid-state amp, High", aliasing (*solidState<8> (s), 2489.1, 0.1), -110.0, -50.0);
}

//==============================================================================
double loudest (const std::vector<double>& x)
{
    double most = 0.0;
    for (const double s : x)
        most = std::isfinite (s) ? std::max (most, std::abs (s)) : 1e9;
    return most;
}
std::vector<double> noise (size_t length, double volts)
{
    std::vector<double> x (length);
    unsigned seed = 7;
    for (auto& s : x)
    {
        seed = seed * 1664525u + 1013904223u;
        s = volts * ((int) seed / 2147483648.0);
    }
    return x;
}

void testLimits()
{
    std::printf ("\nNothing makes them fail\n");
    for (int k = 0; k < 4; ++k)
    {
        T t;
        t.gain = t.bass = t.middle = t.treble = t.master = 1.0;
        t.ultraLow = k % 2 == 1;
        t.ultraHigh = t.clamp = k < 2;
        t.frequency = k;
        t.input = k % 3;
        const auto amp = tube<2> (t);
        auto x = noise (9600, 30.0);
        run (*amp, x);
        checkRange ("The tube amp, noise 20 dB over full scale, all on 10: the peak (V)", loudest (x), 1.0, 300.0);
        checkRange ("samples unsolved", amp->unsolvedSamples(), 0.0, 0.0);

        S s;
        s.volume = s.treble = s.highMid = s.lowMid = s.bass = s.boost = s.lowMaster = s.highMaster = 1.0;
        s.contour = s.lowCut = k % 2 == 1;
        s.highBoost = s.biAmp = k < 2;
        const auto other = solidState<2> (s);
        auto y = noise (9600, 30.0);
        run (*other, y);
        checkRange ("The solid-state amp (V)", loudest (y), 1.0, 160.0);
        checkRange ("samples unsolved", other->unsolvedSamples(), 0.0, 0.0);
    }
    // Every knob and switch moved as they play
    const auto a = tube<2> ({});
    const auto b = solidState<2> ({});
    double most = 0.0, mostOther = 0.0;
    for (int k = 0; k < 40; ++k)
    {
        const auto knob = [k] (int by) { return (k * by % 11) / 10.0; };
        T t { knob (7), knob (2), knob (5), knob (3), knob (4) };
        t.frequency = k % 5;
        t.ultraLow = k % 3 == 0;
        t.ultraHigh = k % 4 == 0;
        t.clamp = k % 5 != 0;
        t.input = k % 3;
        a->setControls (t);
        S s { knob (7), knob (2), knob (5), knob (3), knob (4), knob (6), knob (8), knob (9), knob (10) };
        s.pad = k % 3 == 0;
        s.contour = k % 4 == 0;
        s.lowCut = k % 5 == 0;
        s.highBoost = k % 2 == 0;
        s.biAmp = k % 7 < 3;
        b->setControls (s);
        std::vector<double> x (480);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = 0.5 * std::sin (0.03 * (double) i);
        auto y = x;
        run (*a, x);
        run (*b, y);
        most = std::max (most, loudest (x));
        mostOther = std::max (mostOther, loudest (y));
    }
    checkRange ("The tube amp's controls moved as it plays: the peak (V)", most, 1.0, 300.0);
    checkRange ("The solid-state amp's (V)", mostOther, 1.0, 160.0);
    checkRange ("samples unsolved", a->unsolvedSamples() + b->unsolvedSamples(), 0.0, 0.0);
    std::vector<double> rest (9600, 0.0);
    b->setControls ({});
    b->reset();
    run (*b, rest);
    checkRange ("The solid-state amp at rest stays there (V)", loudest (rest), 0.0, 1e-3);
}

//==============================================================================
void testRates()
{
    std::printf ("\nOther sample rates, 100 Hz and 3 kHz, quiet, against 48 kHz (dB)\n");
    const auto level = [] (auto& amp, double hz, double rate) { return decibels (play (amp, hz, 1e-3, 0.2, rate).fundamental); };
    const auto compare = [&] (const char* name, auto& base, auto& other, double rate)
    {
        for (const double hz : { 100.0, 3000.0 })
            checkRange (std::string (name) + ", " + std::to_string ((int) hz) + " Hz", level (other, hz, rate) - level (base, hz, 48000.0), -0.4, 0.4);
    };
    const auto t = tube<4> ({});
    const auto s = solidState<4> ({});
    compare ("The tube amp at 44.1 kHz", *t, *tube<4> ({}, 44100.0), 44100.0);
    compare ("The tube amp at 96 kHz", *t, *tube<2> ({}, 96000.0), 96000.0);
    compare ("The solid-state amp at 44.1 kHz", *s, *solidState<4> ({}, 44100.0), 44100.0);
    compare ("The solid-state amp at 96 kHz", *s, *solidState<2> ({}, 96000.0), 96000.0);
}
} // namespace

int main (int argc, char** argv)
{
    const std::pair<const char*, void (*)()> parts[] { { "voltages", testVoltages }, { "limits", testLimits }, { "tube", testTube }, { "power", testPower },
                                                       { "solidstate", testSolidState }, { "procedure", testProcedure }, { "aliasing", testAliasing }, { "rates", testRates } };
    bool any = false;
    for (const auto& [name, test] : parts)
        if (argc < 2 || std::string (argv[1]) == name)
        {
            test();
            any = true;
        }
    if (! any)
        std::printf ("No such part\n");
    return failures == 0 && any ? 0 : 1;
}
