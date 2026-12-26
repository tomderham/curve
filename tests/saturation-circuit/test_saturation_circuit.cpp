// Checks the circuit solver against closed forms (an RC low-pass, a diode clipper, op-amp gain
// and rails, diodes in an op-amp's feedback, a transistor stage's, a JFET stage's
// and a triode stage's bias and gain), the time
// solution against the small-signal one, and the circuit pedals: their knobs' directions and
// ranges, their bias (and that it follows a knob that moves it), every clip mode and knob extreme at a hot level, and their cost.
// Build and run: tests/saturation-circuit/run.sh

#include "../../Source/Plugins/SaturationPedals.h"

#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace SaturationCircuit;
using namespace SaturationDsp::Pedals;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

// Speed depends on the machine; CI's shared runners vary too much to hold to a limit
void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-66s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

double dbOf (double x) { return 20.0 * std::log10 (std::max (x, 1e-30)); }

constexpr double pi = 3.14159265358979323846;
constexpr double rate = 384000.0;   // 8x 48 kHz, as the pedals run

/** The peak of the last cycles of a sine through a circuit (after it settles). */
double sinePeak (Circuit& c, double hz, double amplitude, double seconds = 0.05)
{
    Circuit::State st;
    c.prepare (st);
    const int n = (int) (seconds * rate);
    double y = 0.0, peak = 0.0;
    for (int i = 0; i < n; ++i)
    {
        c.step (st, amplitude * std::sin (2.0 * pi * hz * i / rate), &y);
        if (i > n / 2)
            peak = std::max (peak, std::abs (y));
    }
    return peak;
}

/** The voltage across a diode string carrying current i (Shockley plus series resistance; the
    other string's reverse current, at most Is, is left out: a few microvolts for germanium). */
double diodeVolts (const DiodeModel& d, int count, double i)
{
    return count * (d.emission * thermalVoltage * std::log1p (i / d.saturationCurrent) + d.seriesOhms * i);
}

//==============================================================================
void testLinear()
{
    // RC low-pass at 1.59 kHz: the small-signal solve against the closed form, and the time
    // solution against the small-signal one (the bilinear warp is tiny at this rate)
    Circuit c;
    const int in = c.node(), out = c.node();
    c.input (in);
    c.resistor (in, out, 1e3);
    c.capacitor (out, Circuit::ground, 100e-9);
    c.output (out);
    c.finish (rate);
    for (double hz : { 100.0, 1591.5, 10000.0 })
    {
        const double expected = 1.0 / std::sqrt (1.0 + std::pow (hz / 1591.5, 2.0));
        char name[96];
        std::snprintf (name, sizeof name, "RC low-pass, small-signal gain at %.0f Hz", hz);
        checkRange (name, std::abs (c.response (hz, 0)), expected * 0.999, expected * 1.001);
        std::snprintf (name, sizeof name, "RC low-pass, simulated over small-signal at %.0f Hz", hz);
        checkRange (name, sinePeak (c, hz, 1.0) / std::abs (c.response (hz, 0)), 0.99, 1.01);
    }
}

void testDiodes()
{
    // A diode pair to ground through 1k: the clipped level against the diode equation
    for (const auto* model : { &silicon, &germanium, &redLed })
    {
        Circuit c;
        const int in = c.node(), out = c.node();
        c.input (in);
        c.resistor (in, out, 1e3);
        c.diodes (out, Circuit::ground, *model, 1, 1);
        c.output (out);
        c.finish (rate);
        Circuit::State st;
        c.prepare (st);
        double y = 0.0;
        for (int i = 0; i < 100; ++i)
            c.step (st, 5.0, &y);
        // At 5 V in, i = (5 - v) / 1k: solve v = diodeVolts (i) by bisection
        double lo = 0.0, hi = 5.0;
        for (int k = 0; k < 200; ++k)
        {
            const double v = 0.5 * (lo + hi);
            (diodeVolts (*model, 1, (5.0 - v) / 1e3) > v ? lo : hi) = v;
        }
        char name[96];
        std::snprintf (name, sizeof name, "diode pair (Is %.0e), clipped level against the equation (V)", model->saturationCurrent);
        checkRange (name, y, lo - 1e-5, hi + 1e-5);
    }

    // Two each way: about twice the level; switching the counts at run time follows
    Circuit c;
    const int in = c.node(), out = c.node();
    c.input (in);
    c.resistor (in, out, 1e3);
    const int d = c.diodes (out, Circuit::ground, silicon, 1, 1);
    c.output (out);
    c.finish (rate);
    Circuit::State st;
    c.prepare (st);
    double one = 0.0, two = 0.0, back = 0.0;
    for (int i = 0; i < 100; ++i) c.step (st, 5.0, &one);
    c.setDiodes (d, 2, 2);
    for (int i = 0; i < 100; ++i) c.step (st, 5.0, &two);
    for (int i = 0; i < 100; ++i) c.step (st, -5.0, &back);
    checkRange ("diode counts switched from 1 to 2: level ratio", two / one, 1.9, 2.1);
    checkRange ("diode counts 2 each way: the negative level matches", -back / two, 0.98, 1.02);
}

void testOpAmps()
{
    // Non-inverting, gain 11; the rails at the swing about the centre
    Circuit c;
    const int in = c.node(), m = c.node(), out = c.node();
    c.input (in);
    c.resistor (m, Circuit::ground, 1e3);
    c.resistor (m, out, 10e3);
    c.clippingOpAmp (in, m, out, 3.0, 0.5);
    c.output (out);
    c.finish (rate);
    checkRange ("op-amp, small-signal gain", std::abs (c.response (1000.0, 0)), 10.99, 11.01);
    Circuit::State st;
    c.prepare (st);
    double y = 0.0, top = -10.0, bottom = 10.0, small = 0.0;
    for (int i = 0; i < 4000; ++i)
    {
        c.step (st, 2.0 * std::sin (2.0 * pi * 1000.0 * i / rate), &y);
        top = std::max (top, y);
        bottom = std::min (bottom, y);
    }
    checkRange ("op-amp, top rail (centre + swing)", top, 3.49, 3.5001);
    checkRange ("op-amp, bottom rail (centre - swing)", bottom, -2.5001, -2.49);
    c.step (st, 0.01, &small);
    c.step (st, 0.01, &small);
    checkRange ("op-amp, linear again after clipping (gain at 10 mV)", small / 0.01, 10.5, 11.5);

    // Inverting, diodes as its feedback: the output is the diodes' voltage at in / R
    for (int count : { 1, 2 })
    {
        Circuit d;
        const int i2 = d.node(), m2 = d.node(), o2 = d.node();
        d.input (i2);
        d.resistor (i2, m2, 10e3);
        d.resistor (m2, o2, 1e6);
        d.diodes (m2, o2, silicon, count, count);
        d.clippingOpAmp (Circuit::ground, m2, o2, 3.0);
        d.output (o2);
        d.finish (rate);
        Circuit::State s2;
        d.prepare (s2);
        double v = 0.0;
        for (int k = 0; k < 100; ++k) d.step (s2, 2.0, &v);
        // The current in = 2 V / 10k splits between 1M and the diodes: solve for the voltage
        double lo = 0.0, hi = 3.0;
        for (int k = 0; k < 200; ++k)
        {
            const double x = 0.5 * (lo + hi);
            (diodeVolts (silicon, count, 2.0 / 10e3 - x / 1e6) > x ? lo : hi) = x;
        }
        char name[96];
        std::snprintf (name, sizeof name, "op-amp with %d+%d diodes in its feedback: output (V)", count, count);
        checkRange (name, -v, lo - 1e-4, hi + 1e-4);
    }
}

void testTransistor()
{
    // A common-emitter stage: 9 V, 47k / 10k base divider, 4k7 collector, 1k emitter
    const TransistorModel q { 1e-14, 200.0, 2.0, 1.0, false };
    Circuit c;
    const int in = c.node(), vcc = c.node(), b = c.node(), col = c.node(), e = c.node(), out = c.node();
    c.input (in);
    c.supply (vcc, 9.0);
    c.capacitor (in, b, 10e-6);
    c.resistor (vcc, b, 47e3);
    c.resistor (b, Circuit::ground, 10e3);
    c.resistor (vcc, col, 4.7e3);
    c.resistor (e, Circuit::ground, 1e3);
    c.transistor (col, b, e, q);
    c.capacitor (col, out, 10e-6);
    c.resistor (out, Circuit::ground, 1e6);
    c.output (out);
    c.finish (rate);
    // Thevenin: 1.58 V through 8.25k; Ve = Vb - Vbe; Ic = beta Ib
    const double vb = c.operatingVoltage (b), ve = c.operatingVoltage (e), vc = c.operatingVoltage (col);
    checkRange ("transistor stage, base-emitter voltage", vb - ve, 0.55, 0.70);
    const double ie = ve / 1e3, ic = (9.0 - vc) / 4.7e3;
    checkRange ("transistor stage, collector over emitter current (beta / (beta + 1))", ic / ie, 0.99, 0.999);
    const double expectedIb = (9.0 * 10.0 / 57.0 - vb) / (47e3 * 10e3 / 57e3);
    checkRange ("transistor stage, beta from the bias", ic / expectedIb, 180.0, 220.0);
    // Gain about Rc / (Re + re)
    const double small = std::abs (c.response (1000.0, 0));
    const double expected = 4.7e3 / (1e3 + thermalVoltage / ic);
    checkRange ("transistor stage, small-signal gain against Rc / (Re + re)", small / expected, 0.97, 1.01);
    checkRange ("transistor stage, simulated over small-signal at 1 kHz", sinePeak (c, 1000.0, 0.01) / 0.01 / small, 0.98, 1.02);
}

void testJfet()
{
    // A self-biased common-source stage: 9 V, 4k7 drain, 1k source, 1M gate to ground. In
    // saturation Id = beta (Vgs - Vt)^2 with Vgs = -Id Rs: solved by bisection
    const JfetModel q { 1e-3, -2.0, 0.0, 1e-14, 1.0, false };
    Circuit c;
    const int in = c.node(), vdd = c.node(), g = c.node(), d = c.node(), s = c.node(), out = c.node();
    c.input (in);
    c.supply (vdd, 9.0);
    c.capacitor (in, g, 1e-6);
    c.resistor (g, Circuit::ground, 1e6);
    c.resistor (vdd, d, 4.7e3);
    c.resistor (s, Circuit::ground, 1e3);
    c.jfet (d, g, s, q);
    c.capacitor (d, out, 10e-6);
    c.resistor (out, Circuit::ground, 1e6);
    c.output (out);
    c.finish (rate);
    double lo = 0.0, hi = 2e-3;
    for (int k = 0; k < 200; ++k)
    {
        const double id = 0.5 * (lo + hi), vgs = -id * 1e3;
        (q.beta * (vgs - q.threshold) * (vgs - q.threshold) > id ? lo : hi) = id;
    }
    const double id = 0.5 * (lo + hi);
    checkRange ("JFET stage, source voltage against the square law (V)", c.operatingVoltage (s), id * 1e3 - 1e-4, id * 1e3 + 1e-4);
    checkRange ("JFET stage, drain voltage (V)", c.operatingVoltage (d), 9.0 - id * 4.7e3 - 1e-3, 9.0 - id * 4.7e3 + 1e-3);
    // Gain gm Rd / (1 + gm Rs), gm = 2 beta (Vgs - Vt)
    const double gm = 2.0 * q.beta * (-id * 1e3 - q.threshold);
    const double small = std::abs (c.response (1000.0, 0));
    checkRange ("JFET stage, small-signal gain against gm Rd / (1 + gm Rs)", small / (gm * 4.7e3 / (1.0 + gm * 1e3)), 0.99, 1.01);
    checkRange ("JFET stage, simulated over small-signal at 1 kHz", sinePeak (c, 1000.0, 0.01) / 0.01 / small, 0.98, 1.02);
    // Driven hard, the drain swings no higher than the supply and stays finite
    checkRange ("JFET stage, driven at 5 V, output peak (V)", sinePeak (c, 1000.0, 5.0), 1.0, 9.0);
}

void testTriode()
{
    // A cathode-biased stage: 250 V, 100k plate, 1k5 cathode, grid to ground. The bias solves
    // Ip = Ik (Vgk + Vpk / mu) with the grid taking nothing: by bisection
    const TriodeModel t;
    Circuit c;
    const int in = c.node(), ht = c.node(), g = c.node(), p = c.node(), k = c.node(), out = c.node();
    c.input (in);
    c.supply (ht, 250.0);
    c.capacitor (in, g, 1e-6);
    c.resistor (g, Circuit::ground, 1e6);
    c.resistor (ht, p, 100e3);
    const int cathode = c.resistor (k, Circuit::ground, 1.5e3);
    c.triode (p, g, k, t);
    c.capacitor (p, out, 1e-6);
    c.resistor (out, Circuit::ground, 10e6);
    c.output (out);
    c.trackOperatingPoint();
    c.finish (rate);
    const auto idle = [&t] (double rk)
    {
        double lo = 0.0, hi = 2.4e-3;
        for (int n = 0; n < 200; ++n)
        {
            const double i = 0.5 * (lo + hi), vk = i * rk, u = -vk + (250.0 - i * 100e3 - vk) / t.mu;
            const double ik = t.perveance * std::pow (std::log1p (std::exp (t.smoothing * u)) / t.smoothing, t.exponent);
            (ik > i ? lo : hi) = i;
        }
        return 0.5 * (lo + hi);
    };
    const double i = idle (1.5e3);
    checkRange ("Triode stage, cathode voltage against the model's equation (V)", c.operatingVoltage (k) - i * 1.5e3, -1e-3, 1e-3);
    checkRange ("Triode stage, plate voltage (V)", c.operatingVoltage (p) - (250.0 - i * 100e3), -0.05, 0.05);
    checkRange ("Triode stage, idle current (mA): a 12AX7's is about 0.8", i * 1e3, 0.6, 1.1);
    // Unbypassed cathode, a 12AX7 gives about 30
    const double small = std::abs (c.response (1000.0, 0));
    checkRange ("Triode stage, small-signal gain", small, 25.0, 45.0);
    checkRange ("Triode stage, simulated over small-signal at 1 kHz", sinePeak (c, 1000.0, 0.01) / 0.01 / small, 0.98, 1.02);
    checkRange ("Triode stage, driven at 20 V, output peak (V)", sinePeak (c, 1000.0, 20.0), 50.0, 250.0);

    // The bias follows a resistor that moves it, there and back, as if built with it
    c.setResistance (cathode, 10e3);
    c.update();
    checkRange ("Triode stage, cathode voltage after its resistor moves (V)", c.operatingVoltage (k) - idle (10e3) * 10e3, -1e-3, 1e-3);
    c.setResistance (cathode, 1.5e3);
    c.update();
    checkRange ("Triode stage, ... and back (V)", c.operatingVoltage (k) - i * 1.5e3, -1e-3, 1e-3);
}

/** A harmonic's level against the fundamental, dB, of a 220 Hz sine at amp through the design. */
double harmonicOf (const Design& d, const Knobs& k, double amp, int n)
{
    CircuitPedal<8> pedal (d);
    pedal.setControls (k);
    pedal.prepare (48000.0, 1);
    std::vector<float> x (48000);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (float) (amp * std::sin (2.0 * pi * 220.0 * (double) i / 48000.0));
    float* channels[] = { x.data() };
    pedal.process (channels, 1, (int) x.size());
    const auto level = [&x] (int m)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 24000; i < x.size(); ++i)
        {
            re += x[i] * std::cos (2.0 * pi * 220.0 * m * (double) i / 48000.0);
            im += x[i] * std::sin (2.0 * pi * 220.0 * m * (double) i / 48000.0);
        }
        return std::hypot (re, im);
    };
    return dbOf (level (n) / level (1));
}

/** The Saturation plug-in's Tube: a warm 2nd harmonic at the defaults, and Character changing the
    sound all the way round the knob, at any Drive. */
void testTube()
{
    Knobs k;
    checkRange ("Tube: 2nd harmonic at the defaults, -12 dBFS (dBc)", harmonicOf (TubePreamp::design, k, 0.25, 2), -35.0, -25.0);
    checkRange ("Tube: 2nd over 3rd at the defaults (dB)",
                harmonicOf (TubePreamp::design, k, 0.25, 2) - harmonicOf (TubePreamp::design, k, 0.25, 3), 6.0, 40.0);
    for (double drive : { 0.0, 12.0 })
        for (double character : { 0.25, 0.5, 0.75 })
        {
            Knobs low, high;
            low.driveDb = high.driveDb = drive;
            low.gain = character;
            high.gain = character + 0.25;
            char label[96];
            std::snprintf (label, sizeof label, "Tube: 2nd harmonic, Character %.0f%% to %.0f%%, Drive %+.0f (dB)", 100 * low.gain, 100 * high.gain, drive);
            checkRange (label, harmonicOf (TubePreamp::design, high, 0.25, 2) - harmonicOf (TubePreamp::design, low, 0.25, 2), 0.5, 12.0);
        }
}

//==============================================================================
struct NamedDesign
{
    const char* name;
    const Design* design;
    std::vector<const char*> knobs;
    int clipModes = 1;
    Knobs base {};   // the switches' settings
};

double& knob (Knobs& k, const char* name)
{
    const std::string n (name);
    return n == "gain" || n == "fuzz" || n == "blend" ? k.gain : n == "tone" ? k.tone : n == "bass" ? k.bass : n == "mid" ? k.mid
         : n == "treble" ? k.treble : k.contour;
}

Circuit built (const Design& d, const Knobs& k)
{
    Circuit c;
    Wiring w;
    d.build (c, w);
    d.set (c, w, k);
    c.finish (rate);
    return c;
}

double gainAt (const Design& d, const Knobs& k, double hz)
{
    return dbOf (std::abs (built (d, k).response (hz, 0)));
}

/** How far below the whole output its harmonics are (dB, 0 = all harmonics): a 220 Hz sine at
    -36 dBFS (light picking) through the pedal, the fundamental fitted over whole cycles once
    it settles. */
double harmonicsDb (const Design& d, const Knobs& k)
{
    CircuitPedal<8> pedal (d);
    pedal.setControls (k);
    pedal.prepare (48000.0, 1);
    const double hz = 220.0;
    std::vector<float> x (48000);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (float) (0.0158 * std::sin (2.0 * pi * hz * (double) i / 48000.0));
    float* channels[] = { x.data() };
    pedal.process (channels, 1, (int) x.size());
    const size_t start = 24000, count = 24000;   // 110 whole cycles
    double s = 0.0, c = 0.0, total = 0.0, mean = 0.0;
    for (size_t i = start; i < start + count; ++i)
        mean += x[i];
    mean /= (double) count;
    for (size_t i = start; i < start + count; ++i)
    {
        const double phase = 2.0 * pi * hz * (double) i / 48000.0, v = x[i] - mean;
        s += v * std::sin (phase);
        c += v * std::cos (phase);
        total += v * v;
    }
    const double fundamental = 2.0 * (s * s + c * c) / (double) count;
    return 10.0 * std::log10 (std::max (total - fundamental, 1e-30) / total);
}

void testDirections (const NamedDesign& p)
{
    // Each knob raises its band clockwise: Gain at 1 kHz, Fuzz the share of harmonics, a blend of
    // two fuzz stages (the second always clipped) the lows against 1 kHz, Bass at 100 Hz, Mid at 1 kHz,
    // Treble and Tone at 5 kHz relative to 300 Hz, Contour cuts at 500 Hz
    for (const char* name : p.knobs)
    {
        const std::string n (name);
        Knobs low = p.base, high = p.base;
        knob (low, name) = 0.0;
        knob (high, name) = 1.0;
        double change = 0.0;
        if (n == "fuzz") change = harmonicsDb (*p.design, high) - harmonicsDb (*p.design, low);
        else if (n == "blend") change = (gainAt (*p.design, high, 300.0) - gainAt (*p.design, high, 1000.0))
                                      - (gainAt (*p.design, low, 300.0) - gainAt (*p.design, low, 1000.0));
        else if (n == "gain") change = gainAt (*p.design, high, 1000.0) - gainAt (*p.design, low, 1000.0);
        else if (n == "bass") change = gainAt (*p.design, high, 100.0) - gainAt (*p.design, low, 100.0);
        else if (n == "mid") change = gainAt (*p.design, high, 1000.0) - gainAt (*p.design, low, 1000.0);
        else if (n == "contour") change = gainAt (*p.design, low, 500.0) - gainAt (*p.design, high, 500.0);
        else change = (gainAt (*p.design, high, 5000.0) - gainAt (*p.design, high, 300.0))
                    - (gainAt (*p.design, low, 5000.0) - gainAt (*p.design, low, 300.0));
        char label[96];
        std::snprintf (label, sizeof label, "%s: %s clockwise raises its band (dB)", p.name, name);
        // A boost's level knob all the way down (the treble booster's collector pot) is silence
        checkRange (label, change, 3.0, p.design->realGain ? 200.0 : 80.0);
    }
}

void testHot (const NamedDesign& p)
{
    // Knob extremes and every clip mode at +12 dB drive into a hot noisy signal with jumps:
    // finite, bounded output
    std::mt19937 random (7);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
    bool finite = true;
    double peak = 0.0;
    for (int mode = 0; mode < p.clipModes; ++mode)
        for (double setting : { 0.0, 1.0 })
        {
            Knobs k = p.base;
            k.gain = k.tone = k.bass = k.mid = k.treble = k.contour = setting;
            k.clip = mode;
            k.driveDb = 12.0;
            CircuitPedal<8> pedal (*p.design);
            pedal.setControls (k);
            pedal.prepare (48000.0, 1);
            std::vector<float> x (4800);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = (i / 600) % 2 == 0 ? noise (random) : (float) std::sin (2.0 * pi * 110.0 * (double) i / 48000.0);
            float* channels[] = { x.data() };
            pedal.process (channels, 1, (int) x.size());
            for (float v : x)
            {
                finite = finite && std::isfinite (v);
                peak = std::max (peak, (double) std::abs (v));
            }
        }
    char label[96];
    std::snprintf (label, sizeof label, "%s: hot noise and jumps at every extreme, finite (1 = yes)", p.name);
    checkRange (label, finite ? 1.0 : 0.0, 1.0, 1.0);
    std::snprintf (label, sizeof label, "%s: hot noise and jumps, output peak", p.name);
    checkRange (label, peak, 0.05, 8.0);
}

/** The level match's reference at 48 kHz: every other sample of it (its period is odd, so two
    periods go by before it repeats), or the studio designs' sine. */
std::vector<float> levelReference (const NamedDesign& p, size_t length)
{
    std::vector<float> x (length);
    for (size_t i = 0; i < length; ++i)
        x[i] = (float) (p.design->guitarMatch ? SaturationDsp::Pedal::guitar.samples[2 * i % (size_t) SaturationDsp::Pedal::GuitarReference::period]
                                              : 0.25 * std::sin (2.0 * pi * 1000.0 * (double) i / 48000.0));
    return x;
}

/** The loudness of the last half against another's, dB. */
double loudnessDb (const std::vector<float>& x, const std::vector<float>& against)
{
    const auto power = [] (const std::vector<float>& v)
    {
        SaturationDsp::Pedal::LoudnessWeighting weighting (48000.0);
        double sum = 0.0;
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double y = weighting.process (v[i]);
            if (i >= v.size() / 2)
                sum += y * y;
        }
        return sum;
    };
    return dbOf (std::sqrt (power (x) / power (against)));
}

void testLevelMatch (const NamedDesign& p)
{
    // The reference comes out about as loud as it went in with the tone knobs at noon, at three
    // Gain settings
    for (double gain : { 0.0, 0.5, 1.0 })
    {
        Knobs k = p.base;
        k.gain = gain;
        CircuitPedal<8> pedal (*p.design);
        pedal.setControls (k);
        pedal.prepare (48000.0, 1);
        const auto reference = levelReference (p, 24000);
        auto x = reference;
        float* channels[] = { x.data() };
        pedal.process (channels, 1, (int) x.size());
        char label[96];
        std::snprintf (label, sizeof label, "%s: level-matched output at Gain %.1f (dB re input)", p.name, gain);
        checkRange (label, loudnessDb (x, reference), -1.5, 1.5);
    }
}

void testLevelMatchAfterMove (const NamedDesign& p)
{
    // Gain moved from 0 to 1 while running in 64-sample blocks, or before a reset (a switch to the
    // circuit): the level match, measured a part per block, catches up
    for (const bool afresh : { false, true })
    {
        Knobs k = p.base;
        k.gain = 0.0;
        CircuitPedal<8> pedal (*p.design);
        pedal.setControls (k);
        pedal.prepare (48000.0, 1);
        k.gain = 1.0;
        pedal.setControls (k);
        if (afresh)
            pedal.reset();
        const auto reference = levelReference (p, 24000);
        auto x = reference;
        for (size_t start = 0; start < x.size(); start += 64)
        {
            float* channels[] = { x.data() + start };
            pedal.process (channels, 1, 64);
        }
        char label[96];
        std::snprintf (label, sizeof label, "%s: level-matched after Gain moves%s, 64-sample blocks (dB)", p.name, afresh ? " and a reset" : "");
        checkRange (label, loudnessDb (x, reference), -1.5, 1.5);
    }
}

void testStereoCopy (const NamedDesign& p)
{
    // The same input on both channels: the second copies the first. Then a block that differs:
    // the second carries on from the first's state, as if it had run all along (checked against
    // a pedal given only the second channel)
    Knobs k = p.base;
    k.gain = 0.7;
    CircuitPedal<8> both (*p.design), alone (*p.design);
    for (auto* pedal : { &both, &alone })
    {
        pedal->setControls (k);
        pedal->prepare (48000.0, 2);
    }
    std::vector<float> a (4800), b (4800), c (4800);
    for (size_t i = 0; i < a.size(); ++i)
    {
        a[i] = (float) (0.3 * std::sin (2.0 * pi * 220.0 * (double) i / 48000.0));
        b[i] = i < 2400 ? a[i] : (float) (0.2 * std::sin (2.0 * pi * 330.0 * (double) i / 48000.0));
        c[i] = b[i];
    }
    double worst = 0.0;
    for (size_t start = 0; start < a.size(); start += 480)
    {
        float* stereo[] = { a.data() + start, b.data() + start };
        both.process (stereo, 2, 480);
        float* mono[] = { c.data() + start };
        alone.process (mono, 1, 480);
    }
    for (size_t i = 0; i < b.size(); ++i)
        worst = std::max (worst, (double) std::abs (b[i] - c[i]));
    char label[96];
    std::snprintf (label, sizeof label, "%s: copied channel matches running it alone (max diff)", p.name);
    checkRange (label, worst, 0.0, 1e-6);
}

void testStereoTailKept (const NamedDesign& p)
{
    // Different input on each channel, then silence on both (the same input): the second's tail
    // is its own, not the first's (checked against a pedal given only the second channel)
    Knobs k = p.base;
    k.gain = 0.7;
    CircuitPedal<8> both (*p.design), alone (*p.design);
    for (auto* pedal : { &both, &alone })
    {
        pedal->setControls (k);
        pedal->prepare (48000.0, 2);
    }
    std::vector<float> a (9600, 0.0f), b (9600, 0.0f), c;
    for (size_t i = 0; i < 2400; ++i)
    {
        a[i] = (float) (0.05 * std::sin (2.0 * pi * 220.0 * (double) i / 48000.0));
        b[i] = (float) (0.4 * std::sin (2.0 * pi * 330.0 * (double) i / 48000.0));
    }
    c = b;
    for (size_t start = 0; start < a.size(); start += 480)
    {
        float* stereo[] = { a.data() + start, b.data() + start };
        both.process (stereo, 2, 480);
        float* mono[] = { c.data() + start };
        alone.process (mono, 1, 480);
    }
    double worst = 0.0;
    for (size_t i = 0; i < b.size(); ++i)
        worst = std::max (worst, (double) std::abs (b[i] - c[i]));
    char label[96];
    std::snprintf (label, sizeof label, "%s: own tail kept when both go silent (max diff)", p.name);
    checkRange (label, worst, 0.0, 1e-6);
}

// Whether a block came out exactly silent: a resting channel's (a running circuit's rarely is)
bool silentBlock (const float* x, int n)
{
    return std::all_of (x, x + n, [] (float v) { return v == 0.0f; });
}

void testSilence (const NamedDesign& p)
{
    // A channel with nothing connected rests from the start, without running the circuit (or within
    // a few blocks, where the operating point's solution is a little off the time solution's); a
    // knob moving wakes it, and it rests again once the circuit's settled
    {
        Knobs k = p.base;
        k.gain = 0.7;
        CircuitPedal<8> pedal (*p.design);
        pedal.setControls (k);
        pedal.prepare (48000.0, 2);
        std::vector<float> left (64), right (64);
        int restingBefore = 0, restingAfter = 0;
        const int blocks = 48000 * 2 / 64, moved = blocks / 4;
        for (int b = 0; b < blocks; ++b)
        {
            if (b == moved)
            {
                k.gain = 0.2;
                k.clip = 1;
                pedal.setControls (k);
            }
            for (int i = 0; i < 64; ++i)
                left[(size_t) i] = (float) (0.3 * std::sin (2.0 * pi * 220.0 * (double) (b * 64 + i) / 48000.0));
            std::fill (right.begin(), right.end(), 0.0f);
            float* x[] = { left.data(), right.data() };
            pedal.process (x, 2, 64);
            const bool rested = silentBlock (right.data(), 64);
            restingBefore += b < moved && rested ? 1 : 0;
            restingAfter += b >= blocks - moved && rested ? 1 : 0;   // the last quarter
        }
        char label[96];
        std::snprintf (label, sizeof label, "%s: unconnected channel, share resting", p.name);
        checkRange (label, (double) restingBefore / moved, 0.95, 1.0);
        std::snprintf (label, sizeof label, "%s: unconnected channel, share resting after knobs move", p.name);
        checkRange (label, (double) restingAfter / moved, 0.98, 1.0);
    }

    // Silence after playing: the channel rests once the circuit's settled (the slowest bias can
    // take many seconds), and carries on from there when the input comes back. Checked against a
    // pedal given a tiny input in place of the silence, which never rests
    {
        Knobs k = p.base;
        k.gain = 0.7;
        CircuitPedal<8> resting (*p.design), running (*p.design);
        for (auto* pedal : { &resting, &running })
        {
            pedal->setControls (k);
            pedal->prepare (48000.0, 1);
        }
        const size_t length = 48000 * 3, silenceStart = 4800, silenceEnd = 48000 * 2 + 4800;
        std::vector<float> a (length), b (length);
        for (size_t i = 0; i < length; ++i)
        {
            const bool silent = i >= silenceStart && i < silenceEnd;
            const float x = (float) (0.3 * std::sin (2.0 * pi * 220.0 * (double) i / 48000.0));
            a[i] = silent ? 0.0f : x;
            b[i] = silent ? 1e-30f : x;
        }
        for (size_t start = 0; start < length; start += 64)
        {
            float* x[] = { a.data() + start };
            resting.process (x, 1, 64);
            float* y[] = { b.data() + start };
            running.process (y, 1, 64);
        }
        double worst = 0.0;
        for (size_t i = 0; i < length; ++i)
            worst = std::max (worst, (double) std::abs (a[i] - b[i]));
        char label[96];
        std::snprintf (label, sizeof label, "%s: after silence, as running all along (max diff)", p.name);
        checkRange (label, worst, 0.0, 1e-4);
    }
}

void testLowOversampling (const NamedDesign& p)
{
    // At 4x (Oversampling at Low), the same level at 1 kHz as at 8x
    const auto levelDb = [] (auto& pedal)
    {
        pedal.prepare (48000.0, 1);
        std::vector<float> a (12000);
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = (float) (0.25 * std::sin (2.0 * pi * 1000.0 * (double) i / 48000.0));
        float* x[] = { a.data() };
        pedal.process (x, 1, (int) a.size());
        double sum = 0.0;
        for (size_t i = a.size() / 2; i < a.size(); ++i)
            sum += (double) a[i] * a[i];
        return 10.0 * std::log10 (sum / (double) (a.size() / 2));
    };
    Knobs k = p.base;
    k.gain = 0.7;
    CircuitPedal<8> high (*p.design);
    CircuitPedal<4> low (*p.design);
    high.setControls (k);
    low.setControls (k);
    const double highDb = levelDb (high), lowDb = levelDb (low);
    char label[96];
    std::snprintf (label, sizeof label, "%s: 4x level against 8x (dB)", p.name);
    checkRange (label, lowDb - highDb, -0.3, 0.3);
}

/** A design run by its engine against the same design run as one circuit: the level, and every
    harmonic within 30 dB of the fundamental, over the knobs' range, quiet and hot. */
/** The design's engine (its fixed-size solver, or stages) against its circuit run by the general
    solver: the same sound. */
void testEngine (const NamedDesign& p)
{
    const Design plain { p.design->build, p.design->set, p.design->settleCycles, nullptr, p.design->realGain, p.design->guitarMatch };
    bool runsEngine = true;
    const auto run = [&runsEngine] (const Design& d, const Knobs& k, double amp)
    {
        CircuitPedal<8> pedal (d);
        pedal.setControls (k);
        pedal.prepare (48000.0, 1);
        if (d.engine != nullptr)
            runsEngine = runsEngine && pedal.runsEngine();
        std::vector<float> a (24000);
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = (float) (amp * std::sin (2.0 * pi * 220.0 * (double) i / 48000.0));
        float* x[] = { a.data() };
        pedal.process (x, 1, (int) a.size());
        return a;
    };
    const auto harmonic = [] (const std::vector<float>& v, int n)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = v.size() / 2; i < v.size(); ++i)
        {
            re += v[i] * std::cos (2.0 * pi * 220.0 * n * (double) i / 48000.0);
            im += v[i] * std::sin (2.0 * pi * 220.0 * n * (double) i / 48000.0);
        }
        return std::hypot (re, im);
    };
    double worstLevel = 0.0, worstHarmonic = 0.0;
    for (int clip = 0; clip < p.clipModes; ++clip)
    for (double gain : { 0.1, 1.0 })
        for (double tone : { 0.0, 1.0 })
            for (double amp : { 0.03, 0.3 })
            {
                Knobs k = p.base;
                k.clip = clip;
                k.gain = gain;
                k.tone = k.bass = k.mid = k.treble = k.contour = tone;
                const auto a = run (plain, k, amp), b = run (*p.design, k, amp);
                const double fundamental = harmonic (a, 1);
                worstLevel = std::max (worstLevel, std::abs (dbOf (harmonic (b, 1) / fundamental)));
                for (int n = 2; n <= 20; ++n)
                    if (harmonic (a, n) > 0.03 * fundamental)
                        worstHarmonic = std::max (worstHarmonic, std::abs (dbOf (harmonic (b, n) / harmonic (a, n))));
            }
    char label[96];
    std::snprintf (label, sizeof label, "%s: runs its engine (1 = yes)", p.name);
    checkRange (label, runsEngine ? 1.0 : 0.0, 1.0, 1.0);
    std::snprintf (label, sizeof label, "%s: engine's level against the circuit's (dB)", p.name);
    checkRange (label, worstLevel, 0.0, 0.1);
    std::snprintf (label, sizeof label, "%s: engine's harmonics within 30 dB, worst (dB)", p.name);
    checkRange (label, worstHarmonic, 0.0, 1.0);
}

/** A boost's level is its own (real gain): at Drive 0 dB, a quiet 1 kHz sine comes out at the
    circuit's small-signal gain; with Drive up, the reference sine comes out where it does at 0 dB,
    and the level match catches up as Drive moves in 64-sample blocks. */
void testRealGain (const NamedDesign& p)
{
    const auto outputDb = [&p] (Knobs k, double amp, double startDrive)
    {
        CircuitPedal<8> pedal (*p.design);
        Knobs first = k;
        first.driveDb = startDrive;
        pedal.setControls (first);
        pedal.prepare (48000.0, 1);
        pedal.setControls (k);
        std::vector<float> x (48000);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (amp * std::sin (2.0 * pi * 1000.0 * (double) i / 48000.0));
        for (size_t start = 0; start < x.size(); start += 64)
        {
            float* channels[] = { x.data() + start };
            pedal.process (channels, 1, 64);
        }
        double sum = 0.0;
        for (size_t i = 24000; i < x.size(); ++i)
            sum += (double) x[i] * x[i];
        return dbOf (std::sqrt (sum / 24000.0) / (amp / std::sqrt (2.0)));
    };
    // The loudness of the level match's reference
    const auto referenceDb = [&p] (Knobs k, double startDrive)
    {
        CircuitPedal<8> pedal (*p.design);
        Knobs first = k;
        first.driveDb = startDrive;
        pedal.setControls (first);
        pedal.prepare (48000.0, 1);
        pedal.setControls (k);
        const auto reference = levelReference (p, 48000);
        auto x = reference;
        for (size_t start = 0; start < x.size(); start += 64)
        {
            float* channels[] = { x.data() + start };
            pedal.process (channels, 1, 64);
        }
        return loudnessDb (x, reference);
    };
    for (double gain : { 0.3, 1.0 })
    {
        Knobs k = p.base;
        k.gain = gain;
        char label[96];
        std::snprintf (label, sizeof label, "%s: Boost %.1f, quiet, gain against small-signal (dB)", p.name, gain);
        checkRange (label, outputDb (k, 0.001, 0.0) - gainAt (*p.design, k, 1000.0), -0.3, 0.3);
        const double unity = referenceDb (k, 0.0);
        k.driveDb = 12.0;
        std::snprintf (label, sizeof label, "%s: Boost %.1f, reference at Drive +12 against 0 dB", p.name, gain);
        checkRange (label, referenceDb (k, 12.0) - unity, -1.0, 1.0);
        std::snprintf (label, sizeof label, "%s: Boost %.1f, after Drive moves to +12 (dB)", p.name, gain);
        checkRange (label, referenceDb (k, -12.0) - unity, -1.0, 1.0);
    }
}

void testCost (const NamedDesign& p, double limitNs)
{
    Knobs k = p.base;
    k.gain = 0.7;
    CircuitPedal<8> pedal (*p.design);
    pedal.setControls (k);
    pedal.prepare (48000.0, 2);
    std::vector<float> a (48000), b (48000);
    for (size_t i = 0; i < a.size(); ++i)
        a[i] = b[i] = (float) (0.3 * std::sin (2.0 * pi * 220.0 * (double) i / 48000.0));
    float* channels[] = { a.data(), b.data() };
    const auto start = std::chrono::steady_clock::now();
    pedal.process (channels, 2, 48000);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    char label[96];
    std::snprintf (label, sizeof label, "%s: ns per sample per channel (sanitized build)", p.name);
    checkCost (label, seconds / 96000.0 * 1e9, 0.0, limitNs);
}
} // namespace

// Drive moved right across at once: it waits for its level match, so there's no burst before it. Loudest in the
// half second after, against the louder of the two settled levels
void testDriveJumps()
{
    const double rate = 48000.0;
    const struct { const char* name; const Design* design; double most; } pedals[] {
        { "Tube", &TubePreamp::design, 5.0 }, { "Two-stage fuzz", &TwoStageFuzz::design, 6.0 }, { "Contour distortion", &Contour::design, 3.0 } };
    for (const auto& p : pedals)
        for (double to : { 12.0, -12.0 })
        {
            CircuitPedal<4> pedal (*p.design);
            Knobs k;
            k.gain = 0.5;
            k.driveDb = -to;
            pedal.setControls (k);
            pedal.prepare (rate, 1);
            std::vector<float> block (128);
            double t = 0.0, before = 0.0, jump = 0.0, after = 0.0;
            for (int b = 0; b < 750; ++b)
            {
                if (b == 375) { k.driveDb = to; pedal.setControls (k); }
                for (auto& x : block)
                {
                    x = (float) (0.2 * (std::sin (2.0 * 3.14159265358979 * 110.0 * t) + 0.5 * std::sin (2.0 * 3.14159265358979 * 330.0 * t)));
                    t += 1.0 / rate;
                }
                float* data[1] = { block.data() };
                pedal.process (data, 1, (int) block.size());
                for (auto x : block)
                {
                    const double a = std::abs (x);
                    if (b > 300 && b < 375) before = std::max (before, a);
                    if (b >= 375 && b < 562) jump = std::max (jump, a);
                    if (b > 650) after = std::max (after, a);
                }
            }
            char name[160];
            std::snprintf (name, sizeof name, "%s: Drive %+.0f to %+.0f dB at once: loudest re settled (dB)", p.name, -to, to);
            checkRange (name, 20.0 * std::log10 (jump / std::max (before, after)), -0.5, p.most);
        }
}

int main()
{
    testLinear();
    testDiodes();
    testOpAmps();
    testTransistor();
    testJfet();
    testTriode();
    testTube();
    testDriveJumps();

    const NamedDesign designs[] {
        { "Three-band LED distortion", &ThreeBand::design, { "gain", "bass", "mid", "treble" } },
        { "Contour distortion", &Contour::design, { "gain", "bass", "treble", "contour" } },
        { "Transparent overdrive", &Transparent::design, { "gain", "bass", "treble" }, 3 },
        { "Clean-blend overdrive", &CleanBlend::design, { "gain", "treble" } },
        { "Compact distortion", &Scooped::design, { "gain", "tone" } },
        { "Two-path overdrive", &TurboDrive::normal, { "gain", "tone" } },
        { "Two-path overdrive, turbo", &TurboDrive::boosted, { "gain", "tone" } },
        { "Germanium fuzz", &GermaniumFuzz::design, { "fuzz" } },
        { "Two-stage fuzz", &TwoStageFuzz::design, { "blend" } },
        { "Tube", &TubePreamp::design, {} },
    };
    // The boosts: their level is real gain, matched only as Drive moves. Switches: the treble
    // booster's Range (Treble, Mid, Full); the JFET boost's Bright and extra boost, as bits
    const NamedDesign boosts[] {
        { "Treble booster", &TrebleBooster::design, { "gain" }, 3 },
        { "Op-amp boost", &OpAmpBooster::design, { "gain" } },
        { "JFET boost", &JfetBooster::design, { "gain" }, 4 },
        { "Tube boost", &TubeBooster::design, { "gain" } },
    };
    for (const auto& p : boosts)
    {
        testDirections (p);
        testHot (p);
        testRealGain (p);
        testStereoCopy (p);
        testStereoTailKept (p);
        testSilence (p);
        testLowOversampling (p);
        testEngine (p);
        testCost (p, 40000.0);
    }

    // The boosts' figures, from their parts. The treble booster idles with its collector near
    // -6.5 V; Range lifts the lows (Mid and Full against Treble at 100 Hz) and leaves the treble.
    // The op-amp boost spans 1 + 56k / 502k7 to 1 + 56k / 2k7 (0.9 to 26.7 dB, less 0.4 dB in the
    // output's 470R into 10k). The JFET boost
    // idles at about 0.2 mA (its drain near 6.8 V); Bright lifts 5 kHz, the second switch the
    // level by 47k / 65k (2.8 dB). The tube boost's plate idles near 138 V, with about 0.5 mA in its
    // 100k; its small cathode cap lifts the treble; its 2nd harmonic is low, and grows as it's pushed
    {
        Circuit t = built (TrebleBooster::design, Knobs {});
        checkRange ("Treble booster: collector at DC (V)", t.operatingVoltage (6), -7.5, -5.5);
        Knobs treble, mid, full;
        mid.clip = 1;
        full.clip = 2;
        checkRange ("Treble booster: Mid against Treble at 100 Hz (dB)",
                    gainAt (TrebleBooster::design, mid, 100.0) - gainAt (TrebleBooster::design, treble, 100.0), 5.0, 9.0);
        checkRange ("Treble booster: Full against Treble at 100 Hz (dB)",
                    gainAt (TrebleBooster::design, full, 100.0) - gainAt (TrebleBooster::design, treble, 100.0), 9.0, 13.0);
        checkRange ("Treble booster: Full against Treble at 6 kHz (dB)",
                    gainAt (TrebleBooster::design, full, 6000.0) - gainAt (TrebleBooster::design, treble, 6000.0), -0.5, 0.5);

        Knobs low, high;
        low.gain = 0.0;
        high.gain = 1.0;
        checkRange ("Op-amp boost: gain at the lowest Boost, 1 kHz (dB)", gainAt (OpAmpBooster::design, low, 1000.0), 0.3, 0.8);
        checkRange ("Op-amp boost: gain at the highest Boost, 1 kHz (dB)", gainAt (OpAmpBooster::design, high, 1000.0), 25.8, 26.6);

        Circuit j = built (JfetBooster::design, Knobs {});
        checkRange ("JFET boost: drain at DC (V)", j.operatingVoltage (7), 6.0, 7.5);
        checkRange ("JFET boost: drain current at DC (mA)", j.operatingVoltage (8) / 4.7, 0.15, 0.3);
        Knobs plain, bright, hot;
        bright.clip = 1;
        hot.clip = 2;
        checkRange ("JFET boost: Bright at 5 kHz (dB)",
                    gainAt (JfetBooster::design, bright, 5000.0) - gainAt (JfetBooster::design, plain, 5000.0), 3.0, 9.0);
        checkRange ("JFET boost: extra boost at 1 kHz (dB)",
                    gainAt (JfetBooster::design, hot, 1000.0) - gainAt (JfetBooster::design, plain, 1000.0), 2.5, 3.1);
        checkRange ("JFET boost: Boost range at 1 kHz (dB)",
                    gainAt (JfetBooster::design, high, 1000.0) - gainAt (JfetBooster::design, low, 1000.0), 10.0, 16.0);

        Circuit v = built (TubeBooster::design, Knobs {});
        checkRange ("Tube boost: plate at DC (V)", v.operatingVoltage (3), 125.0, 150.0);
        checkRange ("Tube boost: gain at the highest Boost, 1 kHz (dB)", gainAt (TubeBooster::design, high, 1000.0), 10.0, 14.0);
        checkRange ("Tube boost: 5 kHz against 1 kHz (dB)",
                    gainAt (TubeBooster::design, high, 5000.0) - gainAt (TubeBooster::design, high, 1000.0), 3.5, 6.5);
        checkRange ("Tube boost: 100 Hz against 1 kHz (dB)",
                    gainAt (TubeBooster::design, high, 100.0) - gainAt (TubeBooster::design, high, 1000.0), -2.0, -0.5);
        Knobs pushed;
        pushed.driveDb = 12.0;
        checkRange ("Tube boost: 2nd harmonic, -12 dBFS (dBc)", harmonicOf (TubeBooster::design, Knobs {}, 0.25, 2), -42.0, -32.0);
        checkRange ("Tube boost: 2nd harmonic, -12 dBFS, Drive +12 (dBc)", harmonicOf (TubeBooster::design, pushed, 0.25, 2), -26.0, -14.0);
    }

    for (const auto& p : designs)
    {
        testDirections (p);
        testHot (p);
        testLevelMatch (p);
        testLevelMatchAfterMove (p);
        testStereoCopy (p);
        testStereoTailKept (p);
        testSilence (p);
        testLowOversampling (p);
        testEngine (p);
        testCost (p, 40000.0);
    }

    // Figures from the circuits: the compact distortion's op-amp stage spans 1 to 1 + 100k / 4k7
    // (26.9 dB); its booster idles at about 4.3 V on the collector. The three-band distortion's
    // ganged stages span about 54 dB.
    {
        Knobs low, high;
        low.gain = 0.0;
        high.gain = 1.0;
        checkRange ("Compact distortion: Dist range at 1 kHz (dB)",
                    gainAt (Scooped::design, high, 1000.0) - gainAt (Scooped::design, low, 1000.0), 26.0, 27.5);
        checkRange ("Three-band LED distortion: Gain range at 1 kHz (dB)",
                    gainAt (ThreeBand::design, high, 1000.0) - gainAt (ThreeBand::design, low, 1000.0), 50.0, 56.0);
    }

    // Bias: the germanium fuzz's collectors at about -0.6 V and -4.5 V (published figures for these
    // circuits); the two-stage fuzz's first collector near 3 V, its second starved near 0.85 V
    // (from the parts: 0.6 V + Ic x 1M2 / beta against 147k to 9 V)
    {
        Circuit g = built (GermaniumFuzz::design, Knobs {});
        checkRange ("Germanium fuzz: first collector at DC (V)", g.operatingVoltage (3), -0.9, -0.4);
        checkRange ("Germanium fuzz: second collector at DC (V)", g.operatingVoltage (4), -5.5, -3.8);
        Circuit t = built (TwoStageFuzz::design, Knobs {});
        checkRange ("Two-stage fuzz: first collector at DC (V)", t.operatingVoltage (3), 2.5, 3.5);
        checkRange ("Two-stage fuzz: second collector at DC (V)", t.operatingVoltage (5), 0.7, 1.0);
    }

    // The two-path overdrive's Drive gangs: 1 + 250k / 1k on the clipping stage (48 dB, less for
    // the discrete op-amp's low open-loop gain), and the turbo path's 1 + 250k / 4k7 first stage
    {
        Knobs low, high;
        low.gain = 0.0;
        high.gain = 1.0;
        checkRange ("Two-path overdrive: Drive range at 1 kHz (dB)",
                    gainAt (TurboDrive::normal, high, 1000.0) - gainAt (TurboDrive::normal, low, 1000.0), 38.0, 46.0);
        checkRange ("Two-path overdrive, turbo: Drive range at 1 kHz (dB)",
                    gainAt (TurboDrive::boosted, high, 1000.0) - gainAt (TurboDrive::boosted, low, 1000.0), 28.0, 35.0);
    }

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
