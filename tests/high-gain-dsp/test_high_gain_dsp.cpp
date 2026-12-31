/*  The high gain amp: its voltages at rest against the drawing's, its quiet response against a nodal solution
    made separately from the drawing, power and distortion by mode, the modes' switches, reverb, tremolo and
    rectifier, aliasing, other sample rates, and that nothing makes it fail.
*/
#include "../../Source/Plugins/HighGainDsp.h"

#include <complex>
#include <cstdio>
#include <functional>
#include <string>

using namespace ComboDsp;
using C = American100Controls;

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
const char* const names[] { "Clean", "Vintage", "Blues", "Modern" };

C mode (int m)
{
    C c;
    c.mode = m;
    return c;
}

template <int factor = 4>
std::unique_ptr<American100<factor>> make (const C& c, double rate = 48000.0, double resistor = 0.0)
{
    auto amp = std::make_unique<American100<factor>>();
    if (resistor > 0.0)
        amp->load = Speakers::resistor (resistor);
    amp->prepare (rate);
    amp->setControls (c);
    amp->reset();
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

//==============================================================================
void testVoltages()
{
    std::printf ("\nAt rest, against the drawing\n");
    const auto amp = make<2> ({});
    const auto v = amp->atRest();
    checkNear ("Supply: 460 V", v.supply, 460.0, 0.01);
    checkNear ("After the choke: 454 V", v.screens, 454.0, 0.02);
    checkNear ("Rail C: 422 V", v.railC, 422.0, 0.03);
    checkNear ("Rail D: 406 V", v.railD, 406.0, 0.03);
    checkNear ("Rail E: 380 V", v.railE, 380.0, 0.03);
    checkNear ("First stage's plate: 195 V", v.plate1, 195.0, 0.05);
    checkNear ("Second's: 280 V", v.plate2, 280.0, 0.05);
    checkNear ("Third's: 390 V", v.plate3, 390.0, 0.05);
    checkNear ("and its cathode: 5 V", v.cathode3, 5.0, 0.25);
    checkNear ("Fourth's: 215 V", v.plate4, 215.0, 0.05);
    checkNear ("Follower: 220 V", v.follower, 220.0, 0.05);
    checkNear ("After Master: 290 V", v.plate5, 290.0, 0.05);
    checkNear ("Reverb driver's plate: 425 V", v.driverPlate, 425.0, 0.05);
    checkNear ("Reverb recovery's: 250 V", v.recoveryPlate, 250.0, 0.05);
    checkNear ("Phase inverter's: 280 V", v.inverterPlateA, 280.0, 0.05);
    checkNear ("and 280 V", v.inverterPlateB, 280.0, 0.05);
    checkNear ("and its cathode: 48 V", v.inverterCathode, 48.0, 0.05);
    checkRange ("Each 6L6GC's plate dissipation (W; its limit is 30)", 0.25 * v.powerAmps * v.supply, 8.0, 21.0);
    checkRange ("With the tube rectifier, the supply is lower (V)", amp->atRest (true).supply, 395.0, 440.0);
}

//==============================================================================
void testResponse()
{
    std::printf ("\nA quiet sound's gain (dB), against a nodal solution of the drawing made on its own\n");
    const double hz[] { 82.0, 320.0, 1280.0, 5120.0 };
    // Everything at 5 but Master at 3; then Gain and Treble 8, Middle and Presence 9, Bass 2, Master 7
    const double expected[8][4] { { 53.6, 48.1, 51.5, 59.1 }, { 60.1, 65.2, 69.8, 63.4 }, { 64.4, 62.6, 66.1, 59.2 }, { 68.5, 74.3, 83.8, 83.0 },
                                  { 71.2, 69.4, 76.1, 86.2 }, { 83.2, 92.9, 98.9, 93.0 }, { 82.2, 83.8, 91.3, 89.8 }, { 92.3, 101.7, 111.5, 108.8 } };
    const auto amp = make<8> ({});
    for (int k = 0; k < 8; ++k)
    {
        C c = mode (k % 4);
        if (k > 3)
        {
            c.gain = c.treble = 0.8;
            c.middle = c.presence = 0.9;
            c.bass = 0.2;
            c.master = 0.7;
        }
        amp->setControls (c);
        for (int f = 0; f < 4; ++f)
        {
            constexpr double quiet = 1e-5;
            const size_t length = 16000, last = (size_t) std::round (std::floor (hz[f] * 0.15) * 48000.0 / hz[f]);
            std::vector<double> x (length), nothing (length, 0.0);
            for (size_t i = 0; i < length; ++i)
                x[i] = quiet * std::sin (2.0 * pi * hz[f] * (double) i / 48000.0);
            amp->reset();
            run (*amp, x);
            amp->reset();
            run (*amp, nothing);
            std::complex<double> h;
            for (size_t i = length - last; i < length; ++i)
                h += (x[i] - nothing[i]) * std::polar (2.0 / (double) last, -2.0 * pi * hz[f] * (double) i / 48000.0);
            const double db = decibels (std::abs (h) / quiet);
            checkRange (std::string (names[k % 4]) + (k > 3 ? ", turned up, " : ", ") + std::to_string ((int) hz[f]) + " Hz", db, expected[k][f] - 0.8, expected[k][f] + 0.8);
        }
    }
}

//==============================================================================
void testPower()
{
    std::printf ("\nInto an 8 ohm resistor, at 1 kHz\n");
    const auto amp = make ({}, 48000.0, 8.0);
    for (int m = 0; m < 4; ++m)
    {
        C c = mode (m);
        c.master = 1.0;
        c.gain = 0.4;
        amp->setControls (c);
        const auto t = play (*amp, 1000.0, 0.3);
        checkRange (std::string (names[m]) + ", driven hard (W)", t.rms * t.rms / 8.0, 100.0, 160.0);
    }
    C c = mode (C::clean);
    c.master = 1.0;
    c.gain = 0.4;
    amp->setControls (c);
    const auto t = play (*amp, 1000.0, 0.1);
    checkRange ("Clean is clean at 40 W or more (W)", t.rms * t.rms / 8.0, 40.0, 100.0);
    checkRange ("there (%)", 100.0 * t.distortion, 0.0, 3.0);
}

//==============================================================================
void testModes()
{
    std::printf ("\nThe modes\n");
    const auto amp = make ({});
    const auto distortion = [&] (int m, double gain, double volts)
    {
        C c = mode (m);
        c.gain = gain;
        amp->setControls (c);
        return 100.0 * play (*amp, 220.0, volts).distortion;
    };
    checkRange ("Clean, Gain 3, a soft guitar: distortion (%)", distortion (C::clean, 0.3, 0.05), 0.0, 3.0);
    checkRange ("Blues, Gain 3 (%)", distortion (C::blues, 0.3, 0.05), 0.0, 10.0);
    checkRange ("Vintage, Gain 7 (%)", distortion (C::vintage, 0.7, 0.05), 15.0, 80.0);
    checkRange ("Modern, Gain 7 (%)", distortion (C::modern, 0.7, 0.05), 25.0, 80.0);

    // Without feedback, four times the load raises the voltage much more
    const auto rise = [] (int m)
    {
        const auto on = make (mode (m), 48000.0, 8.0), light = make (mode (m), 48000.0, 32.0);
        return decibels (play (*light, 1000.0, 1e-4).fundamental / play (*on, 1000.0, 1e-4).fundamental);
    };
    const double modern = rise (C::modern), vintage = rise (C::vintage), blues = rise (C::blues);
    checkRange ("Four times the load: Modern (dB)", modern, 8.0, 12.0);
    checkRange ("Vintage less than Modern by (dB)", modern - vintage, 3.0, 10.0);
    checkRange ("Blues less than Vintage by (dB)", vintage - blues, 0.5, 6.0);

    for (int m = 0; m < 4; ++m)
    {
        const auto level = [&] (double presence)
        {
            C c = mode (m);
            c.presence = presence;
            amp->setControls (c);
            return decibels (play (*amp, 4000.0, 1e-4).fundamental);
        };
        checkRange (std::string (names[m]) + ": Presence at 4 kHz, 0 to 10 (dB)", level (1.0) - level (0.0), 2.0, 20.0);
    }
    C off = mode (C::clean);
    off.gain = 0.0;
    amp->setControls (off);
    checkRange ("Gain at 0: next to nothing (V)", play (*amp, 1000.0, 0.1).rms, 0.0, 0.05);
    off = mode (C::modern);
    off.master = 0.0;
    amp->setControls (off);
    checkRange ("Master at 0: only what the stages' shared supply lets by (V)", play (*amp, 1000.0, 0.1).rms, 0.0, 0.15);
}

//==============================================================================
void testEffects()
{
    std::printf ("\nReverb, tremolo and the rectifier\n");
    const auto amp = make (mode (C::clean));
    std::vector<double> burst (72000, 0.0);
    unsigned seed = 1;
    double low = 0.0, lower = 0.0;
    for (size_t i = 0; i < 9600; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        low += 0.25 * ((int) seed / 2147483648.0 - low);
        lower += 0.03 * (low - lower);
        burst[i] = 0.02 * (low - lower);
    }
    const auto tail = [&] (double reverb)
    {
        C c = mode (C::clean);
        c.reverb = reverb;
        amp->setControls (c);
        amp->reset();
        auto x = burst;
        run (*amp, x);
        return decibels (rms (x, 24000, 28800) / rms (x, 2000, 9600));
    };
    checkRange ("Reverb at 0: nothing half a second on (dB)", tail (0.0), -300.0, -55.0);
    checkRange ("Reverb at 5: a tail half a second on (dB)", tail (0.5), -24.0, -12.0);

    const auto depth = [&] (bool on, double turned)
    {
        C c = mode (C::clean);
        c.gain = 0.2;
        c.tremolo = on;
        c.depth = turned;
        c.speed = 0.7;
        amp->setControls (c);
        amp->reset();
        std::vector<double> x (72000);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = 0.003 * std::sin (2.0 * pi * 500.0 * (double) i / 48000.0);
        run (*amp, x);
        double least = 1e9, most = 0.0;
        for (size_t i = 36000; i + 480 <= x.size(); i += 240)
        {
            least = std::min (least, rms (x, i, i + 480));
            most = std::max (most, rms (x, i, i + 480));
        }
        return decibels (most / least);
    };
    checkRange ("Tremolo off (dB)", depth (false, 1.0), 0.0, 0.2);
    checkRange ("On, at its deepest (dB)", depth (true, 1.0), 10.0, 25.0);
    checkRange ("Its slowest (Hz)", American100<4>::speedHz (0.0), 1.6, 1.8);
    checkRange ("Its fastest (Hz)", American100<4>::speedHz (1.0), 7.5, 8.6);

    C hard = mode (C::modern);
    hard.master = 0.8;
    amp->setControls (hard);
    const double silicon = play (*amp, 110.0, 0.3).rms;
    hard.tubeRectifier = true;
    amp->setControls (hard);
    checkRange ("The tube rectifier, driven hard: quieter by (dB)", decibels (silicon / play (*amp, 110.0, 0.3).rms), 0.5, 5.0);
}

//==============================================================================
/** What isn't in a sine's harmonics, below 16 kHz, against them. */
template <int factor>
double aliasing (const C& c, double hz)
{
    const auto amp = make<factor> (c);
    constexpr int length = 16384;
    std::vector<double> x (12000 + length);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = 0.3 * std::sin (2.0 * pi * hz * (double) i / 48000.0);
    run (*amp, x);
    double harmonics = 0.0, rest = 0.0;
    for (int k = 20; k < 16000 * length / 48000; ++k)
    {
        const std::complex<double> turn = std::polar (1.0, -2.0 * pi * k / length);
        std::complex<double> sum, at = 1.0;
        for (int i = 0; i < length; ++i)
        {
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
            sum += x[(size_t) (12000 + i)] * window[(size_t) i] * at;
            at *= turn;
        }
        const double f = k * 48000.0 / length;
        (f > 0.5 * hz && std::abs (f - hz * std::round (f / hz)) < 40.0 ? harmonics : rest) += std::norm (sum);
    }
    return 10.0 * std::log10 (rest / harmonics);
}

void testAliasing()
{
    std::printf ("\nAliasing below 16 kHz, a sine at 2489 Hz played hard with Gain at 10 (dB)\n");
    for (int m : { C::vintage, C::modern })
    {
        C c = mode (m);
        c.gain = 1.0;
        checkRange (std::string (names[m]) + ", Low", aliasing<4> (c, 2489.1), -100.0, -37.0);
        checkRange (std::string (names[m]) + ", High", aliasing<8> (c, 2489.1), -100.0, -48.0);
    }
}

//==============================================================================
void testLimits()
{
    std::printf ("\nNothing makes it fail\n");
    for (int m = 0; m < 4; ++m)
    {
        C c = mode (m);
        c.gain = c.treble = c.middle = c.bass = c.presence = c.master = c.reverb = 1.0;
        c.tubeRectifier = m % 2 == 1;
        c.tremolo = true;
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
        checkRange (std::string (names[m]) + ", noise 20 dB over full scale, all on 10: the peak (V)", most, 1.0, 400.0);
        checkRange ("samples unsolved", amp->unsolvedSamples(), 0.0, 0.0);
    }
    // Every knob moved and every mode changed as it plays
    const auto amp = make<2> ({});
    double most = 0.0;
    for (int k = 0; k < 40; ++k)
    {
        C c = mode (k % 4);
        c.gain = (k * 7 % 11) / 10.0;
        c.treble = (k * 3 % 11) / 10.0;
        c.middle = (k * 5 % 11) / 10.0;
        c.bass = (k * 2 % 11) / 10.0;
        c.presence = (k * 9 % 11) / 10.0;
        c.master = (k * 4 % 11) / 10.0;
        c.reverb = (k * 6 % 11) / 10.0;
        amp->setControls (c);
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

//==============================================================================
void testRates()
{
    std::printf ("\nOther sample rates, 500 Hz and 3 kHz, quiet, against 48 kHz (dB)\n");
    const auto level = [] (auto& amp, double hz, double rate) { return decibels (play (amp, hz, 1e-4, 0.2, rate).fundamental); };
    const auto base = make<8> (mode (C::modern));
    const double low = level (*base, 500.0, 48000.0), high = level (*base, 3000.0, 48000.0);
    {
        const auto amp = make<4> (mode (C::modern), 44100.0);
        checkRange ("44.1 kHz, 500 Hz", level (*amp, 500.0, 44100.0) - low, -0.3, 0.3);
        checkRange ("44.1 kHz, 3 kHz", level (*amp, 3000.0, 44100.0) - high, -0.5, 0.5);
    }
    {
        const auto amp = make<2> (mode (C::modern), 96000.0);
        checkRange ("96 kHz, 500 Hz", level (*amp, 500.0, 96000.0) - low, -0.3, 0.3);
        checkRange ("96 kHz, 3 kHz", level (*amp, 3000.0, 96000.0) - high, -0.5, 0.5);
    }
}
/** What's left above 300 Hz, in dBV, from 2.3 to 3 s, with two notes played for the first 0.7 s and then nothing. */
template <typename Amp>
double leftAfterPlaying (Amp& amp)
{
    constexpr double rate = 48000.0;
    std::vector<double> x ((size_t) (3.0 * rate));
    for (size_t i = 0; i < (size_t) (0.7 * rate); ++i)
        x[i] = 0.15 * (std::sin (2.0 * pi * 110.0 * (double) i / rate) + std::sin (2.0 * pi * 164.8 * (double) i / rate));
    run (amp, x);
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
    return 10.0 * std::log10 (sum / (double) count + 1e-30);
}

// The solver's error, with the gain after it, once fed itself: a whistle that began with the first notes and stayed
void testSilence()
{
    std::printf ("\nSilent again after playing\n");
    for (int m = 0; m < 4; ++m)
        for (const double gain : { 0.6, 0.8, 1.0 })
            for (const bool most : { false, true })
            {
                C c = mode (m);
                c.gain = gain;
                if (most)
                    c.treble = c.presence = c.master = 1.0;
                const auto amp = make<4> (c);
                checkRange (std::string (names[m]) + ", Gain " + std::to_string ((int) (10.0 * gain)) + (most ? ", Treble, Presence and Master 10" : "")
                                + ": above 300 Hz (dBV)", leftAfterPlaying (*amp), -400.0, most ? -50.0 : -65.0);
            }
}

} // namespace

int main (int argc, char** argv)
{
    const std::pair<const char*, void (*)()> parts[] { { "voltages", testVoltages }, { "limits", testLimits }, { "response", testResponse }, { "power", testPower },
                                                       { "modes", testModes }, { "effects", testEffects }, { "aliasing", testAliasing }, { "rates", testRates },
                                                       { "silence", testSilence } };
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
