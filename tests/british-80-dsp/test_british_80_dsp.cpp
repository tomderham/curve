/*  British 80: its voltages at rest against the drawing's, its quiet response up to the driver against a nodal
    solution made separately from the drawings, power and distortion, what each control does, aliasing, other
    sample rates, silence after playing, that nothing makes it fail, and its cost.
*/
#include "../../Source/Plugins/British80Dsp.h"

#include <complex>
#include <cstdio>
#include <ctime>
#include <string>

using namespace ComboDsp;
using C = British80Controls;

namespace
{
constexpr double pi = 3.14159265358979323846;
int failures = 0;

void checkRange (const std::string& name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s  %-76s %10.4f (expected %.4f to %.4f)\n", ok ? "ok  " : "FAIL", name.c_str(), actual, low, high);
    failures += ok ? 0 : 1;
}
void checkNear (const std::string& name, double actual, double expected, double share)
{
    checkRange (name, actual, expected - share * std::abs (expected), expected + share * std::abs (expected));
}
double decibels (double x) { return 20.0 * std::log10 (std::max (x, 1e-15)); }
const char* const names[] { "1972", "Mid-70s" };

C circuit (int k)
{
    C c;
    c.circuit = k;
    return c;
}

template <int factor = 4>
std::unique_ptr<British80<factor>> make (const C& c, double rate = 48000.0, double resistor = 0.0)
{
    auto amp = std::make_unique<British80<factor>>();
    if (resistor > 0.0)
        amp->load = Speakers::resistor (resistor);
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
    double sum = 0.0;
    for (int i = from; i < from + length; ++i)
    {
        h += x[(size_t) i] * std::polar (2.0 / length, -2.0 * pi * hz * i / rate);
        sum += x[(size_t) i] * x[(size_t) i];
    }
    const double all = std::sqrt (sum / length), f = std::abs (h);
    return { all, f, std::sqrt (std::max (0.0, all * all - 0.5 * f * f)) / (f / std::sqrt (2.0)) };
}

/** A quiet sound's level at the speakers, in dB. */
double quietly (const C& c, double hz) { return decibels (play (*make (c), hz, 1e-4).fundamental / 1e-4); }

//==============================================================================
void testVoltages()
{
    std::printf ("\nAt rest, against the 1974 drawing, whose circuit Mid-70s has but for the tone controls\n");
    const auto amp = make<2> ({});
    const auto v = amp->atRest (C::later);
    checkNear ("Supply: 480 V", v.plates, 480.0, 0.01);
    checkNear ("After the choke: 470 V", v.screens, 470.0, 0.03);
    checkNear ("The inverter's rail: 370 V", v.inverterRail, 370.0, 0.05);
    checkNear ("The first tube's: 330 V", v.preampRail, 330.0, 0.05);
    checkNear ("First stage's plate: 170 V", v.plate1, 170.0, 0.13);
    checkNear ("Second's: 170 V", v.plate2, 170.0, 0.13);
    checkRange ("The driver's plate: 57 V, as far as it can be read", v.driverPlate, 50.0, 95.0);
    checkNear ("Inverter's plate: 275 V", v.inverterPlate, 275.0, 0.13);
    // The drawing's 150 V isn't what its plate's current makes: that's 95
    checkNear ("and its cathode as far from ground as its plate from the rail", v.inverterCathode, v.inverterRail - v.inverterPlate, 0.01);
    checkNear ("The bias: -37 V, set by hand", v.bias, -37.0, 0.12);
    checkRange ("Each EL34's plate dissipation (W; its limit is 25)", v.tubeAmps * v.plates, 12.0, 20.0);
    checkRange ("The driver's cathode, through 1.5k beside Boost's 1k (V)", v.driverCathode, 0.40, 0.48);
    const auto w = amp->atRest (C::early);
    checkRange ("1972: the supply, from a winding of 190 V rather than 180 (V)", w.plates, 495.0, 520.0);
    checkNear ("1972: the inverter's halves", w.inverterCathode, w.inverterRail - w.inverterPlate, 0.03);
}

void testTone()
{
    std::printf ("\nA quiet sound's gain to the driver (dB), against a nodal solution made on its own\n");
    // Circuit, Volume, Bass, Treble, Low Cut; at 60, 125, 400, 1250, 4000 and 8000 Hz
    const double hz[] { 60.0, 125.0, 400.0, 1250.0, 4000.0, 8000.0 };
    const struct { int circuit; double volume, bass, treble; int lowCut; double expected[6]; } settings[] {
        { 0, 0.5, 0.5, 0.5, 0, { 35.1, 35.3, 37.0, 42.1, 46.5, 46.5 } }, { 1, 0.5, 0.5, 0.5, 0, { 37.0, 37.9, 39.0, 42.7, 46.6, 46.5 } },
        { 0, 0.8, 1.0, 0.0, 0, { 58.4, 53.6, 44.4, 35.0, 25.1, 18.6 } }, { 1, 0.8, 0.0, 1.0, 0, { 37.1, 41.9, 49.9, 55.3, 60.1, 60.9 } },
        { 0, 0.3, 0.3, 0.7, 3, { 14.6, 23.4, 34.3, 42.3, 48.0, 48.4 } }, { 1, 0.3, 0.7, 0.3, 5, { 6.4, 10.3, 19.3, 31.0, 40.1, 41.7 } } };
    for (const auto& s : settings)
    {
        C c = circuit (s.circuit);
        c.volume = s.volume;
        c.bass = s.bass;
        c.treble = s.treble;
        c.lowCut = s.lowCut;
        const auto amp = make<8> (c);
        double worst = 0.0;
        for (int k = 0; k < 6; ++k)
        {
            // One sample at a time, to see the driver's grid
            const int from = 24000, length = (int) std::round (std::round (0.1 * hz[k]) * 48000.0 / hz[k]);
            amp->reset();
            std::complex<double> h;
            for (int i = 0; i < from + length; ++i)
            {
                double x = 1e-5 * std::sin (2.0 * pi * hz[k] * i / 48000.0);
                amp->process (&x, 1);
                if (i >= from)
                    h += amp->now().driverGrid * std::polar (2.0 / length, -2.0 * pi * hz[k] * i / 48000.0);
            }
            const double jack = decibels (220.0 / 254.0);   // which the solution leaves out
            const double apart = decibels (std::abs (h) / 1e-5) - jack - s.expected[k];
            if (std::abs (apart) > std::abs (worst))
                worst = apart;
        }
        checkRange (std::string (names[s.circuit]) + ", Volume " + std::to_string ((int) (10 * s.volume)) + ", Bass " + std::to_string ((int) (10 * s.bass)) + ", Treble "
                        + std::to_string ((int) (10 * s.treble)) + ", Low Cut " + std::to_string (s.lowCut) + ": furthest apart (dB)", worst, -0.7, 0.7);
    }
}

void testPower()
{
    std::printf ("\nPower into 8 ohms, 1 kHz, everything before it wide open\n");
    for (int k = 0; k < 2; ++k)
    {
        C c = circuit (k);
        c.volume = 1.0;
        c.boost = 0.0;
        const auto amp = make (c, 48000.0, 8.0);
        double clean = 0.0, most = 0.0;
        for (double volts = 0.002; volts < 2.0; volts *= 1.25)
        {
            const auto t = play (*amp, 1000.0, volts, 0.15);
            const double watts = t.rms * t.rms / 8.0;
            if (t.distortion < 0.05)
                clean = std::max (clean, watts);
            most = std::max (most, watts);
        }
        // The later driver, its plate at a low voltage, bends the sound from early on
        checkRange (std::string (names[k]) + ": the most below 5% distortion (W)", clean, k == 0 ? 55.0 : 25.0, k == 0 ? 85.0 : 55.0);
        checkRange (std::string (names[k]) + ": driven hard (W)", most, 65.0, 110.0);
    }
}

void testControls()
{
    std::printf ("\nWhat the controls do, to a quiet sound\n");
    for (int k = 0; k < 2; ++k)
    {
        const std::string name = std::string (names[k]) + ": ";
        const C c = circuit (k);
        auto with = [&] (double C::* knob, double value) { C d = c; d.*knob = value; return d; };
        checkRange (name + "Bass, 0 to 10, at 80 Hz (dB)", quietly (with (&C::bass, 1.0), 80.0) - quietly (with (&C::bass, 0.0), 80.0), 8.0, 30.0);
        checkRange (name + "Treble, 0 to 10, at 5 kHz", quietly (with (&C::treble, 1.0), 5000.0) - quietly (with (&C::treble, 0.0), 5000.0), 12.0, 40.0);
        checkRange (name + "Boost, 0 to 10, at 3 kHz", quietly (with (&C::boost, 1.0), 3000.0) - quietly (with (&C::boost, 0.0), 3000.0), 3.0, 22.0);
        checkRange (name + "and at 100 Hz", quietly (with (&C::boost, 1.0), 100.0) - quietly (with (&C::boost, 0.0), 100.0), -1.0, 1.0);
        checkRange (name + "Master, 10 to 3, at 1 kHz", quietly (with (&C::master, 0.3), 1000.0) - quietly (with (&C::master, 1.0), 1000.0), -25.0, -6.0);
        checkRange (name + "Master at 0", quietly (with (&C::master, 0.0), 1000.0) - quietly (with (&C::master, 1.0), 1000.0), -300.0, -50.0);
        double before = quietly (c, 80.0);
        for (int cut = 1; cut < C::numLowCuts; ++cut)
        {
            C d = c;
            d.lowCut = cut;
            const double now = quietly (d, 80.0);
            checkRange (name + "Low Cut " + std::to_string (cut) + " against the one before, at 80 Hz", now - before, -15.0, -1.0);
            before = now;
        }
    }
    // The feedback, from what a resistor in place of the speakers does: without it the pentodes hardly hold their output
    const C c;
    const double eight = decibels (play (*make (c, 48000.0, 8.0), 400.0, 1e-4).fundamental), sixteen = decibels (play (*make (c, 48000.0, 16.0), 400.0, 1e-4).fundamental);
    checkRange ("Twice the load: how much louder (dB; 6 with no feedback at all)", sixteen - eight, 0.3, 4.0);
}

void testAliasing()
{
    std::printf ("\nAliasing, 0.3 V, Volume 10: what isn't a harmonic, below 16 kHz, under the sound (dB)\n");
    for (int k = 0; k < 2; ++k)
        for (const double hz : { 441.0, 1323.0, 3528.0 })
        {
            C c = circuit (k);
            c.volume = 1.0;
            const auto amp = make<4> (c, 44100.0);
            std::vector<double> x (22050 + 4410);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = 0.3 * std::sin (2.0 * pi * hz * (double) i / 44100.0);
            run (*amp, x);
            // A tenth of a second holds a whole number of each: every tenth of a bin's 10 Hz is either a harmonic or isn't
            double all = 0.0, other = 0.0;
            constexpr int length = 4410;
            for (int bin = 3; bin < 1600; ++bin)
            {
                std::complex<double> h;
                const std::complex<double> turn = std::polar (1.0, -2.0 * pi * bin / length);
                std::complex<double> w = 1.0;
                for (int i = 0; i < length; ++i, w *= turn)
                    h += x[(size_t) (22050 + i)] * (0.5 - 0.5 * std::cos (2.0 * pi * i / length)) * w;
                const double power = std::norm (h), nearest = std::round (bin * 10.0 / hz) * hz;
                all += power;
                if (std::abs (bin * 10.0 - nearest) > 25.0)
                    other += power;
            }
            checkRange (std::string (names[k]) + ", " + std::to_string ((int) hz) + " Hz", 10.0 * std::log10 (other / all), -300.0, -30.0);
        }
}

void testRates()
{
    std::printf ("\nThe same at every sample rate (dB from 48 kHz, 4x)\n");
    C c;
    c.volume = 0.5;
    for (const double hz : { 100.0, 1000.0, 5000.0 })
    {
        const double expected = decibels (play (*make<4> (c), hz, 1e-4).fundamental);
        checkRange (std::to_string ((int) hz) + " Hz, 44.1 kHz, 8x", decibels (play (*make<8> (c, 44100.0), hz, 1e-4, 0.25, 44100.0).fundamental) - expected, -0.3, 0.3);
        checkRange (std::to_string ((int) hz) + " Hz, 96 kHz, 2x", decibels (play (*make<2> (c, 96000.0), hz, 1e-4, 0.25, 96000.0).fundamental) - expected, -0.3, 0.3);
        checkRange (std::to_string ((int) hz) + " Hz, 192 kHz, 2x", decibels (play (*make<2> (c, 192000.0), hz, 1e-4, 0.25, 192000.0).fundamental) - expected, -0.3, 0.3);
    }
}

void testSilence()
{
    std::printf ("\nSilent again after playing: above 300 Hz (dBV)\n");
    constexpr double rate = 48000.0;
    for (int k = 0; k < 2; ++k)
        for (const double volume : { 0.5, 1.0 })
        {
            C c = circuit (k);
            c.volume = volume;
            c.treble = c.boost = 1.0;
            const auto amp = make (c);
            std::vector<double> x ((size_t) (3.0 * rate));
            for (size_t i = 0; i < (size_t) (0.7 * rate); ++i)
                x[i] = 0.15 * (std::sin (2.0 * pi * 110.0 * (double) i / rate) + std::sin (2.0 * pi * 164.8 * (double) i / rate));
            run (*amp, x);
            const double share = 1.0 - std::exp (-2.0 * pi * 300.0 / rate);
            double below[4] {}, sum = 0.0;
            size_t count = 0;
            for (size_t i = (size_t) (1.7 * rate); i < x.size(); ++i)
            {
                double v = x[i];
                for (auto& b : below)
                {
                    b += share * (v - b);
                    v -= b;
                }
                if (i > (size_t) (2.3 * rate))
                {
                    sum += v * v;
                    ++count;
                }
            }
            checkRange (std::string (names[k]) + ", Volume " + std::to_string ((int) (10.0 * volume)), 10.0 * std::log10 (sum / (double) count + 1e-30), -400.0, -65.0);
        }
}

/** It starts where it stays: with nothing played, nothing moves. */
void testStart()
{
    std::printf ("\nStarted with nothing played\n");
    for (int k = 0; k < 2; ++k)
    {
        C c = circuit (k);
        const auto amp = make (c);
        std::vector<double> x (48000);
        run (*amp, x);
        double peak = 0.0;
        for (size_t i = 480; i < x.size(); ++i)
            peak = std::max (peak, std::abs (x[i]));
        checkRange (std::string (names[k]) + ": the most after 10 ms (V, of 33)", peak, 0.0, 0.05);
        const auto rest = amp->atRest (k);
        checkNear (std::string (names[k]) + ": the driver's plate a second on (V)", amp->now().driverPlate, rest.driverPlate, 0.002);
    }

    // Low Cut to a much larger capacitor under a loud low note: soon as if it had been there all along
    C from = circuit (1), to = from;
    from.volume = to.volume = 0.5;
    from.lowCut = 5;
    to.lowCut = 1;
    const auto a = make (from), b = make (to);
    double worst = 0.0;
    for (int n = 0; n < 100000; ++n)
    {
        if (n == 96150)
            a->setControls (to);
        double x = std::sin (2.0 * pi * 82.0 * n / 48000.0), y = x;
        a->process (&x, 1);
        b->process (&y, 1);
        if (n >= 96150 + 48 && n < 96150 + 240)
            worst = std::max (worst, std::abs (x - y));
    }
    checkRange ("Low Cut, 5 to 1, loud: off by at most, 1 to 5 ms on (V, of 33)", worst, 0.0, 20.0);
}

void testLimits()
{
    std::printf ("\nNothing makes it fail\n");
    for (int k = 0; k < 2; ++k)
    {
        C c = circuit (k);
        c.volume = c.treble = c.bass = c.boost = c.master = 1.0;
        const auto amp = make<2> (c);
        std::vector<double> x (9600);
        unsigned seed = 7;
        for (auto& s : x)
        {
            seed = seed * 1664525u + 1013904223u;
            s = 30.0 * ((int) seed / 2147483648.0);
        }
        run (*amp, x);
        double most = 0.0;
        for (const double s : x)
            most = std::isfinite (s) ? std::max (most, std::abs (s)) : 1e9;
        checkRange (std::string (names[k]) + ", noise 20 dB over full scale, all on 10: the peak (V)", most, 1.0, 400.0);
        checkRange ("samples unsolved", amp->unsolvedSamples(), 0.0, 0.0);
    }
    const auto amp = make<2> ({});
    double most = 0.0;
    for (int k = 0; k < 40; ++k)
    {
        C c = circuit (k / 20);
        c.volume = (k * 7 % 11) / 10.0;
        c.treble = (k * 3 % 11) / 10.0;
        c.bass = (k * 2 % 11) / 10.0;
        c.boost = (k * 9 % 11) / 10.0;
        c.master = (k * 4 % 11) / 10.0;
        c.lowCut = k % C::numLowCuts;
        amp->setControls (c);
        if (k == 20)
            amp->reset();
        std::vector<double> x (480);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = 0.5 * std::sin (0.03 * (double) i);
        run (*amp, x);
        for (const double s : x)
            most = std::isfinite (s) ? std::max (most, std::abs (s)) : 1e9;
    }
    checkRange ("Controls moved as it plays: the peak (V)", most, 1.0, 400.0);
    checkRange ("samples unsolved", amp->unsolvedSamples(), 0.0, 0.0);
}

void testCost()
{
    std::printf ("\nCost at 48 kHz (%% of a core)\n");
    const auto cost = [] (auto& amp, double low)
    {
        std::vector<double> x (96000);
        for (size_t i = 0; i < x.size(); ++i)
            for (const double r : { 1.0, 1.5, 2.0, 2.52, 3.0, 4.0 })
                x[i] += 0.04 * std::sin (2.0 * pi * low * r * (double) i / 48000.0);
        const auto start = std::clock();
        run (amp, x);
        return 100.0 * (double) (std::clock() - start) / CLOCKS_PER_SEC / 2.0;
    };
    for (int k = 0; k < 2; ++k)
        for (const double low : { 82.4, 329.6 })
        {
            C c = circuit (k);
            c.volume = 0.7;
            checkRange (std::string (names[k]) + ", a chord from " + std::to_string ((int) low) + " Hz, 4x", cost (*make<4> (c), low), 0.0, 60.0);
            checkRange ("    8x", cost (*make<8> (c), low), 0.0, 120.0);
        }
}
} // namespace

int main (int argc, char** argv)
{
    const std::pair<const char*, void (*)()> parts[] { { "voltages", testVoltages }, { "start", testStart }, { "limits", testLimits }, { "tone", testTone }, { "power", testPower }, { "controls", testControls },
                                                       { "aliasing", testAliasing }, { "rates", testRates }, { "silence", testSilence }, { "cost", testCost } };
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
