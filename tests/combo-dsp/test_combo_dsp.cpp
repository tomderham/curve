// Checks the amps' models: the circuit solver against what can be worked out by hand, the tubes
// against their data sheets, the amps at rest against the voltages on their drawings, their rated
// powers into a resistor, the tone controls, American 85's reverb and tremolo and British 30's vibrato
// and tremolo, agreement between sample rates, knobs moved without clicks, extreme input, and the cost.
// Build and run: tests/amp-dsp/run.sh, which runs its parts, named in main(), side by side.

#include "../../Source/Plugins/ComboDsp.h"

#include <complex>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace ComboDsp;

namespace
{
int failures = 0;
constexpr double pi = 3.14159265358979323846;

void checkRange (const std::string& name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name.c_str(), actual, low, high);
    failures += ok ? 0 : 1;
}

void checkNear (const std::string& name, double actual, double expected, double share)
{
    const double room = share * std::abs (expected);
    checkRange (name, actual, expected - room, expected + room);
}

double decibels (double x) { return 20.0 * std::log10 (std::max (x, 1e-15)); }

template <typename Amp>
std::unique_ptr<Amp> make (double sampleRate, const typename Amp::Controls& c, double resistor = 0.0)
{
    auto amp = std::make_unique<Amp>();
    if (resistor > 0.0)
        amp->load = Speakers::resistor (resistor);
    amp->prepare (sampleRate);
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

struct Tone { double rms, fundamental, distortion; };

/** A sine's level and distortion out of the amp, over whole periods once it has settled. */
template <typename Amp>
Tone play (Amp& amp, double hz, double volts, double settle = 0.3, double rate = 48000.0)
{
    const int from = (int) (settle * rate), length = (int) std::round (std::round (0.1 * hz) * rate / hz);
    std::vector<double> x ((size_t) (from + length));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = volts * std::sin (2.0 * pi * hz * (double) i / rate);
    run (amp, x);
    std::array<std::complex<double>, 8> h {};
    double sum = 0.0;
    for (int i = from; i < from + length; ++i)
    {
        const double y = x[(size_t) i];
        sum += y * y;
        for (size_t k = 1; k < h.size(); ++k)
            h[k] += y * std::polar (2.0 / length, -2.0 * pi * (double) k * hz * i / rate);
    }
    double rest = 0.0;
    for (size_t k = 2; k < h.size(); ++k)
        rest += std::norm (h[k]);
    return { std::sqrt (sum / length), std::abs (h[1]), std::sqrt (rest) / std::abs (h[1]) };
}

//==============================================================================
void testSolver()
{
    std::printf ("\nThe solver\n");
    constexpr double fs = 192000.0;

    // R into C, at the corner: 3 dB down, 45 degrees late (the trapezoidal rule's corner)
    {
        Netlist c;
        const int in = c.input(), out = c.node(), g = c.node();
        const double hz = 1000.0, r = 10e3, f = r / (2.0 * std::tan (pi * hz / fs) * fs) / (r * r);
        c.resistor (in, out, r);
        c.capacitor (out, Netlist::ground, f);
        c.resistor (g, Netlist::ground, 1e3);
        c.conductance (g, Netlist::ground);
        c.output (out);
        c.inputCurrent (0);
        Solver<1, 1, 1, 2> s;
        s.prepare (std::move (c), fs);
        std::complex<double> h;
        std::array<double, 2> y {};
        for (int i = 0; i < 1920 * 6; ++i)
        {
            s.step ({ std::sin (2.0 * pi * hz * i / fs) }, y);
            if (i >= 1920 * 5)
                h += y[0] * std::polar (2.0 / 1920.0, -2.0 * pi * hz * i / fs);
        }
        checkRange ("RC at its corner, level", std::abs (h), 0.70710, 0.70712);
        checkRange ("RC at its corner, phase (degrees from the input)", (std::arg (h) + 0.5 * pi) * 180.0 / pi, -45.001, -44.999);
        const auto dc = s.settle ({ 5.0 }, true);
        checkRange ("RC at rest: the input's voltage", dc[0], 4.99999, 5.00001);
    }

    // A transformer of 10 to 1 shows its load a hundred times over
    {
        Netlist c;
        const int in = c.input(), a = c.node(), b = c.node(), x = c.node();
        c.resistor (in, a, 800.0);
        c.winding (a, Netlist::ground, b, 10.0);
        c.resistor (b, Netlist::ground, 8.0);
        c.capacitor (x, Netlist::ground, 1e-6);
        c.resistor (x, Netlist::ground, 1.0);
        c.conductance (x, Netlist::ground);
        c.output (a);
        c.output (b);
        Solver<1, 1, 1, 2> s;
        s.prepare (std::move (c), fs);
        std::array<double, 2> y {};
        s.step ({ 1.0 }, y);
        checkRange ("10 to 1 transformer, primary", y[0], 0.49999, 0.50001);
        checkRange ("10 to 1 transformer, secondary", y[1], 0.049999, 0.050001);
    }

    // A triode with its plate and cathode resistors: the currents' balance at the answer
    {
        Netlist c;
        const int ht = c.input(), k = c.node(), pl = c.node(), g = c.node();
        c.triode (pl, g, k, Tubes::ecc83);
        c.resistor (g, Netlist::ground, 1e6);
        c.resistor (k, Netlist::ground, 1.5e3);
        c.capacitor (k, Netlist::ground, 25e-6);
        c.resistor (ht, pl, 100e3);
        c.output (k);
        c.output (pl);
        Solver<1, 2, 1, 2> s;
        s.prepare (std::move (c), fs);
        const auto y = s.settle ({ 300.0 }, true);
        const SaturationCircuit::TriodeModel m;
        const double soft = std::log1p (std::exp (m.smoothing * (-y[0] + (y[1] - y[0]) / m.mu))) / m.smoothing;
        checkNear ("Triode at rest: plate resistor's current is the tube's (mA)", 1e3 * (300.0 - y[1]) / 100e3, 1e3 * m.perveance * std::pow (soft, m.exponent), 0.001);
        checkNear ("Triode at rest: cathode resistor's is too (mA)", 1e3 * y[0] / 1.5e3, 1e3 * (300.0 - y[1]) / 100e3, 0.001);
    }
}

//==============================================================================
void testTubes()
{
    std::printf ("\nThe tubes, against their data sheets\n");
    const auto pentode = [] (const ComboCircuit::Pentode& tube, double grid, double screen, double plate)
    {
        const double v[3] { grid, screen, plate };
        double f[3], df[9];
        tube.evaluate (v, 1.0, f, df);
        return std::array<double, 3> { 1e3 * f[2], 1e3 * f[1], 1e3 * df[6] };
    };
    auto y = pentode (Tubes::el84, -7.3, 250.0, 250.0);
    checkNear ("EL84 at 250 V, 250 V, -7.3 V: plate (mA)", y[0], 48.0, 0.06);
    checkNear ("EL84: screen (mA)", y[1], 5.5, 0.15);
    checkNear ("EL84: transconductance (mA/V)", y[2], 11.3, 0.10);
    y = pentode (Tubes::sixL6GC, -14.0, 250.0, 250.0);
    checkNear ("6L6GC at 250 V, 250 V, -14 V: plate (mA)", y[0], 72.0, 0.06);
    checkNear ("6L6GC: screen (mA)", y[1], 5.0, 0.20);
    checkNear ("6L6GC: transconductance (mA/V)", y[2], 6.0, 0.12);
    y = pentode (Tubes::sixL6GC, -37.0, 400.0, 400.0);
    checkRange ("6L6GC near cutoff in class AB still conducts (mA)", y[0], 10.0, 80.0);
    y = pentode (Tubes::el84, 0.0, 300.0, -50.0);
    checkRange ("Next to no current back from a plate below the cathode (mA)", y[0], -4.0, 0.0);

    const auto triode = [] (const ComboCircuit::Triode& t, double grid, double plate)
    {
        double slope, gridSlope;
        return 1e3 * (t.cathode (grid + plate / t.mu, slope) - t.grid (grid, gridSlope));
    };
    checkNear ("ECC81 at 250 V, -2 V (mA)", triode (Tubes::ecc81, -2.0, 250.0), 10.0, 0.15);
    checkNear ("ECC82 at 250 V, -8.5 V (mA)", triode (Tubes::ecc82, -8.5, 250.0), 10.5, 0.15);
    checkNear ("ECC83 at 250 V, -2 V (mA)", triode (Tubes::ecc83, -2.0, 250.0), 1.2, 0.35);

    // The slopes Newton uses are the curves' own
    double worst = 0.0;
    for (const auto* t : { &Tubes::el84, &Tubes::sixL6GC })
        for (double g : { -30.0, -8.0, -1.0, 2.0 })
            for (double p : { -20.0, 5.0, 60.0, 400.0 })
            {
                const double v[3] { g, 300.0, p };
                double f[3], df[9];
                t->evaluate (v, 2.0, f, df);
                for (int c = 0; c < 3; ++c)
                {
                    double up[3] { v[0], v[1], v[2] }, down[3] { v[0], v[1], v[2] }, fu[3], fd[3], unused[9];
                    up[c] += 1e-4;
                    down[c] -= 1e-4;
                    t->evaluate (up, 2.0, fu, unused);
                    t->evaluate (down, 2.0, fd, unused);
                    for (int j = 0; j < 3; ++j)
                        worst = std::max (worst, std::abs ((fu[j] - fd[j]) / 2e-4 - df[3 * j + c]));
                }
            }
    checkRange ("Pentodes' slopes against differences, the furthest out (mA/V)", 1e3 * worst, 0.0, 0.05);
}

//==============================================================================
void testVoltages()
{
    std::printf ("\nBritish 30 at rest\n");
    {
        const auto amp = make<British30<2>> (48000.0, {});
        const auto v = amp->atRest();
        checkNear ("After the choke: 320 V", v.afterChoke, 320.0, 0.05);
        checkNear ("Top Boost's gain stage's plate: 180 V", v.v7Plate, 180.0, 0.10);
        checkNear ("Its cathode: 1.65 V", v.v7Cathode, 1.65, 0.25);
        checkNear ("The cathode follower: 180 V", v.followerCathode, 180.0, 0.10);
        checkRange ("The power tubes' cathodes, across 50 ohms (V)", v.powerCathode, 9.0, 13.0);
        checkRange ("Each EL84's plate dissipation (W; its limit is 12)", 0.25 * v.powerAmps * (v.supply - v.powerCathode), 11.0, 15.0);
    }
    std::printf ("\nAmerican 85 at rest, against the drawing, which allows 20%%\n");
    {
        const auto amp = make<American85<2>> (48000.0, {});
        const auto v = amp->atRest();
        checkNear ("Supply: 460 V", v.supply, 460.0, 0.02);
        checkNear ("After the choke: 458 V", v.screens, 458.0, 0.02);
        checkNear ("Rail C: 450 V", v.railC, 450.0, 0.05);
        checkNear ("Rail D: 410 V", v.railD, 410.0, 0.05);
        checkNear ("First stage's plate: 260 V", v.inputPlate, 260.0, 0.10);
        checkNear ("First stage's cathode: 2 V", v.inputCathode, 2.0, 0.10);
        checkNear ("Second stage's plate: 240 V on this channel, 270 V on the other", v.secondPlate, 240.0, 0.20);
        checkNear ("Reverb driver's cathode: 8.6 V", v.driverCathode, 8.6, 0.20);
        checkNear ("Reverb recovery's plate: 275 V", v.recoveryPlate, 275.0, 0.10);
        checkNear ("Phase inverter's plates: 245 V", v.inverterPlateA, 245.0, 0.10);
        checkNear ("and 235 V", v.inverterPlateB, 235.0, 0.10);
        checkNear ("Phase inverter's cathode: 100 V", v.inverterCathode, 100.0, 0.10);
    }
}

//==============================================================================
/** The power into a resistor at which the distortion reaches 5%. */
template <typename Amp>
double ratedPower (const typename Amp::Controls& c, double ohms)
{
    auto amp = make<Amp> (48000.0, c, ohms);
    double low = 0.001, high = 0.5;
    for (int i = 0; i < 9; ++i)
    {
        const double volts = std::sqrt (low * high);
        amp->reset();
        (play (*amp, 1000.0, volts, 0.2).distortion > 0.05 ? high : low) = volts;
    }
    amp->reset();
    const auto t = play (*amp, 1000.0, low, 0.2);
    return t.rms * t.rms / ohms;
}

void testPower()
{
    std::printf ("\nPower into a resistor at 5%% distortion\n");
    British30Controls a;
    a.channel = British30Controls::normal;
    a.normalVolume = 0.6;
    a.cut = 0.0;
    checkRange ("British 30 into 16 ohms: 30 W, up to 36 (W)", ratedPower<British30<4>> (a, 16.0), 28.0, 38.0);
    American85Controls b;
    b.channel = American85Controls::normal;
    b.volume = 0.6;
    checkRange ("American 85 into 4 ohms: 85 W (W)", ratedPower<American85<4>> (b, 4.0), 75.0, 98.0);

    // Without a load to speak of the voltage rises: much more without feedback round the power tubes
    const auto rise = [] (auto tag, auto c, double ohms)
    {
        using Amp = typename decltype (tag)::type;
        auto on = make<Amp> (48000.0, c, ohms), light = make<Amp> (48000.0, c, 4.0 * ohms);
        return decibels (play (*light, 1000.0, 0.002).fundamental / play (*on, 1000.0, 0.002).fundamental);
    };
    checkRange ("Four times the load, no feedback: British 30 (dB)", rise (std::common_type<British30<4>> {}, a, 16.0), 6.0, 12.0);
    checkRange ("Four times the load, feedback: American 85 (dB)", rise (std::common_type<American85<4>> {}, b, 4.0), 1.0, 6.0);
}

//==============================================================================
void testTone()
{
    std::printf ("\nTone controls: a small signal's gain (dB)\n");
    const auto gain = [] (auto& amp, auto c, double hz)
    {
        amp.setControls (c);
        amp.reset();
        return decibels (play (amp, hz, 0.001, 0.15).fundamental / 0.001);
    };
    {
        American85Controls c;
        c.volume = 0.4;
        c.treble = c.middle = c.bass = 0.5;
        c.channel = American85Controls::normal;
        auto amp = make<American85<4>> (48000.0, c, 4.0);
        const double at500 = gain (*amp, c, 500.0);
        checkRange ("American 85's scoop: 500 Hz below 80 Hz", gain (*amp, c, 80.0) - at500, 6.0, 16.0);
        checkRange ("and below 3 kHz", gain (*amp, c, 3000.0) - at500, 3.0, 15.0);
        auto off = c;
        off.treble = off.middle = off.bass = 0.0;
        checkRange ("All three tone knobs at 0: next to nothing", at500 - gain (*amp, off, 500.0), 40.0, 120.0);
        auto bright = c;
        bright.bright = true;
        checkRange ("Bright lifts 5 kHz", gain (*amp, bright, 5000.0) - gain (*amp, c, 5000.0), 5.0, 14.0);
        checkRange ("and leaves 200 Hz alone", gain (*amp, bright, 200.0) - gain (*amp, c, 200.0), -0.3, 0.3);
    }
    {
        British30Controls c;
        c.brilliantVolume = c.normalVolume = 0.4;
        c.cut = 0.0;
        auto amp = make<British30<4>> (48000.0, c, 16.0);
        auto up = c, down = c;
        up.treble = 1.0;
        down.treble = 0.0;
        checkRange ("British 30's Treble at 3 kHz, 0 to 10", gain (*amp, up, 3000.0) - gain (*amp, down, 3000.0), 6.0, 25.0);
        up = down = c;
        up.bass = 1.0;
        down.bass = 0.0;
        checkRange ("Bass at 100 Hz, 0 to 10", gain (*amp, up, 100.0) - gain (*amp, down, 100.0), 6.0, 25.0);
        auto cut = c;
        cut.cut = 1.0;
        checkRange ("Cut at 5 kHz, 0 to 10", gain (*amp, c, 5000.0) - gain (*amp, cut, 5000.0), 6.0, 25.0);
        checkRange ("Cut at 100 Hz", gain (*amp, c, 100.0) - gain (*amp, cut, 100.0), -1.5, 1.5);
        auto normal = c;
        normal.channel = British30Controls::normal;
        checkRange ("Normal is flat: 5 kHz against 200 Hz", gain (*amp, normal, 5000.0) - gain (*amp, normal, 200.0), -3.0, 1.0);
    }
}

//==============================================================================
/** The guitar in one channel and a cable on to the other: past the first one's jack resistors and the
    cable's, the second one loses highs into its grid's capacitance. */
void testLinked()
{
    std::printf ("\nBritish 30's channels linked: a small signal's gain (dB)\n");
    const auto gain = [] (int channel, double normal, double bright, double hz)
    {
        British30Controls c;
        c.channel = channel;
        c.normalVolume = normal;
        c.brilliantVolume = bright;
        auto amp = make<British30<4>> (48000.0, c);
        return decibels (play (*amp, hz, 0.0005, 0.15).fundamental / 0.0005);
    };
    using C = British30Controls;
    // One channel turned down: the other as it hears the guitar
    const auto loss = [&] (int channel, int alone, double normal, double bright, double hz) { return gain (channel, normal, bright, hz) - gain (alone, normal, bright, hz); };
    checkRange ("Guitar in Bright, heard through it: 8 kHz", loss (C::brilliantToNormal, C::brilliant, 0.0, 0.4, 8000.0) - loss (C::brilliantToNormal, C::brilliant, 0.0, 0.4, 200.0), -6.0, -0.5);
    checkRange ("Through the cable, in Normal: 8 kHz", loss (C::brilliantToNormal, C::normal, 0.5, 0.0, 8000.0) - loss (C::brilliantToNormal, C::normal, 0.5, 0.0, 200.0), -12.0, -2.0);
    checkRange ("The cable's end is darker than its start: 8 kHz", gain (C::normalToBrilliant, 0.4, 0.4, 8000.0) - gain (C::brilliantToNormal, 0.4, 0.4, 8000.0), -6.0, -1.0);
    // Bright has a stage more than Normal, so its sound is the other way up
    // The top boost stage's bypass capacitor: about 8 dB of gain in the bright channel, none in the other
    const auto cap = [] (int channel, double hz)
    {
        const auto with = [&] (bool on)
        {
            British30Controls c;
            c.channel = channel;
            c.bypassCap = on;
            auto amp = make<British30<4>> (48000.0, c);
            return decibels (play (*amp, hz, 0.0001, 0.15).fundamental);
        };
        return with (true) - with (false);
    };
    checkRange ("The bypass capacitor, in Bright at 100 Hz", cap (C::brilliant, 100.0), 6.5, 9.0);
    checkRange ("At 2 kHz", cap (C::brilliant, 2000.0), 6.5, 9.0);
    checkRange ("In Normal", cap (C::normal, 1000.0), -0.1, 0.1);
    checkRange ("Both, at 200 Hz: less than Bright alone, as they partly cancel", loss (C::brilliantToNormal, C::brilliant, 0.4, 0.4, 200.0), -8.0, -0.5);
}

//==============================================================================
/** As the plug-in runs them: oversampled for the host's rate, with levels, resting in silence. */
void testCombo()
{
    std::printf ("\nAs the plug-in runs them\n");
    const auto test = [] (const char* name, auto tag)
    {
        using Amp = typename decltype (tag)::type;
        for (double rate : { 44100.0, 96000.0, 192000.0 })
            for (bool fine : { true, false })
            {
                Amp amp;
                amp.setControls ({}, 0.0, 0.0);
                amp.prepare (rate);
                amp.startSoftly (fine);
                std::vector<float> x ((size_t) rate);
                double sum = 0.0;
                for (size_t i = 0; i < x.size(); ++i)
                    x[i] = (float) (0.02 * std::sin (2.0 * pi * 220.0 * (double) i / rate));
                amp.process (x.data(), (int) x.size());
                for (size_t i = x.size() / 2; i < x.size(); ++i)
                    sum += (double) x[i] * x[i];
                checkRange (std::string (name) + " at " + std::to_string ((int) rate) + ", " + std::to_string (amp.getFactor()) + "x: level (dB)",
                            decibels (std::sqrt (2.0 * sum / rate)), -40.0, -5.0);
                checkRange ("its circuit's rate (kHz)", 0.001 * rate * amp.getFactor(), 170.0, 390.0);
            }
        Amp amp;
        amp.setControls ({}, 0.0, 0.0);
        amp.prepare (48000.0);
        amp.startSoftly (false);
        std::vector<float> x (48000 * 8, 0.0f);
        for (int i = 0; i < 4800; ++i)
            x[(size_t) i] = 0.05f * (float) std::sin (2.0 * pi * 220.0 * i / 48000.0);
        amp.process (x.data(), (int) x.size());
        checkRange (std::string (name) + ": silent once it rests", (double) std::abs (x.back()), 0.0, 0.0);
    };
    test ("British 30", std::common_type<Combo<British30>> {});
    test ("American 85", std::common_type<Combo<American85>> {});

    // The channels with an oscillator start without a thump, louder than its own ripple
    const auto start = [] (const char* name, auto& amp, const auto& controls)
    {
        amp.setControls (controls, 0.0, 0.0);
        amp.prepare (48000.0);
        amp.startSoftly (true);
        std::vector<float> x (48000, 1e-6f);
        amp.process (x.data(), (int) x.size());
        double first = 0.0, later = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
            (i < 4800 ? first : later) = std::max (i < 4800 ? first : later, (double) std::abs (x[i]));
        checkRange (name, first / (later + 1e-4), 0.0, 1.5);
    };
    British30Controls british;
    british.channel = British30Controls::vibTrem;
    Combo<British30> vibTrem;
    start ("British 30's Vib/Trem started in silence, over its ripple", vibTrem, british);
    british.depth = 1.0;
    start ("... at full Depth", vibTrem, british);
    American85Controls american;
    american.vibratoOn = true;
    american.intensity = 1.0;
    Combo<American85> vibrato;
    start ("American 85's Vibrato started in silence, over its ripple", vibrato, american);
}

//==============================================================================
/** The level over time, each 5 ms, and its ups and downs. */
struct Swing { double depth, hz, pitch; };
template <typename Amp>
Swing swing (Amp& amp, double seconds)
{
    constexpr double rate = 48000.0, hz = 1000.0;
    std::vector<double> x ((size_t) (seconds * rate));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = 0.005 * std::sin (2.0 * pi * hz * (double) i / rate);
    run (amp, x);

    std::vector<std::complex<double>> level;
    const size_t start = 48000, hop = 240;
    for (size_t i = start; i + hop <= x.size(); i += hop)
    {
        std::complex<double> h;
        for (size_t j = i; j < i + hop; ++j)
            h += x[j] * std::polar (2.0 / hop, -2.0 * pi * hz * (double) j / rate);
        level.push_back (h);
    }
    double low = 1e9, high = 0.0, slowest = 1e9, fastest = -1e9;
    for (size_t i = 0; i < level.size(); ++i)
    {
        low = std::min (low, std::abs (level[i]));
        high = std::max (high, std::abs (level[i]));
        if (i > 0 && std::abs (level[i]) > 0.3 * high)
        {
            const double turn = std::arg (level[i] / level[i - 1]) / (2.0 * pi * hop / rate);
            slowest = std::min (slowest, turn);
            fastest = std::max (fastest, turn);
        }
    }
    // The rate: the strongest from 2 to 14 Hz of the level's spectrum, without its mean
    double mean = 0.0, best = 0.0, at = 0.0;
    for (const auto& h : level) mean += std::abs (h) / (double) level.size();
    for (double f = 2.0; f < 14.0; f += 0.02)
    {
        std::complex<double> h;
        for (size_t i = 0; i < level.size(); ++i)
            h += (std::abs (level[i]) - mean) * (0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) level.size())) * std::polar (1.0, -2.0 * pi * f * (double) i * hop / rate);
        if (std::abs (h) > best) { best = std::abs (h); at = f; }
    }
    return { decibels (high / low), at, 1200.0 * std::log2 ((hz + fastest) / (hz + slowest)) };
}

void testEffects()
{
    std::printf ("\nAmerican 85's reverb and tremolo\n");
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        // The springs by themselves, on a short 1 kHz tone: silent until it has come along them, then ringing
        ReverbDsp::SpringTank tank;
        tank.prepare (rate);
        auto energy = [&tank, rate, at = 0] (double seconds) mutable
        {
            double sum = 0.0;
            const int length = (int) (seconds * rate);
            for (int n = 0; n < length; ++n, ++at)
            {
                const double t = at / rate, y = tank.process (t < 0.01 ? std::sin (2.0 * pi * 1000.0 * t) * std::sin (pi * t / 0.01) : 0.0);
                sum += y * y;
            }
            return 10.0 * std::log10 (sum / rate + 1e-30);
        };
        const double early = energy (0.03), tail = energy (0.5);
        energy (0.97);
        const double late = energy (0.5);
        checkRange ("The springs: before the first echo (dB from the tail)", early - tail, -300.0, -30.0);
        checkRange ("The springs: level of the tail (dB)", tail, -46.0, -20.0);
        checkRange ("The springs: decay at 1 kHz (s)", 60.0 * 1.47 / (tail - late), 2.6, 3.3);
    }
    {
        const auto levels = [] (double reverb)
        {
            American85Controls c;
            c.reverb = reverb;
            auto amp = make<American85<4>> (48000.0, c);
            std::vector<double> x (48000 * 5 / 2, 0.0);
            for (int i = 0; i < 4800; ++i)
                x[(size_t) i] = 0.02 * std::sin (2.0 * pi * 700.0 * i / 48000.0) * std::sin (pi * i / 4800.0);
            run (*amp, x);
            std::vector<double> y;
            for (size_t i = 0; i + 4800 <= x.size(); i += 4800)
            {
                double sum = 0.0;
                for (size_t j = i; j < i + 4800; ++j) sum += x[j] * x[j];
                y.push_back (decibels (std::sqrt (sum / 4800.0)));
            }
            return y;
        };
        const auto off = levels (0.0), on = levels (0.5);
        checkRange ("Reverb at 0: silent 200 ms after a note (dB from it)", off[4] - off[0], -200.0, -60.0);
        checkRange ("Reverb at 5: the tail 200 ms after (dB from the note)", on[2] - off[0], -14.0, 6.0);
        checkRange ("The reverb's decay (seconds to -60 dB)", 60.0 / ((on[5] - on[20]) / 1.5), 2.0, 4.0);
        double before = 0.0;
        for (double reverb : { 0.2, 0.5, 1.0 })
        {
            const double now = levels (reverb)[3];
            checkRange ("More Reverb, more tail (dB)", now, before == 0.0 ? -200.0 : before + 2.0, 100.0);
            before = now;
        }
    }
    {
        American85Controls c;
        c.reverb = 0.0;
        c.vibratoOn = true;
        c.intensity = 1.0;
        auto amp = make<American85<4>> (48000.0, c);
        const auto deep = swing (*amp, 3.0);
        checkRange ("Tremolo at full Intensity: the level's swing (dB)", deep.depth, 6.0, 20.0);
        checkNear ("Its rate (Hz)", deep.hz, American85<4>::speedHz (0.5), 0.05);
        checkRange ("It moves the level, not the pitch (cents)", deep.pitch, 0.0, 6.0);
        c.vibratoOn = false;
        amp->setControls (c);
        amp->reset();
        checkRange ("With Vibrato off (dB)", swing (*amp, 1.5).depth, 0.0, 0.1);
    }

    std::printf ("\nBritish 30's vibrato and tremolo\n");
    British30Controls c;
    c.channel = British30Controls::vibTrem;
    c.vibTremVolume = 0.3;
    auto amp = make<British30<4>> (48000.0, c);
    double before = 3.0;
    for (int speed = 0; speed < 3; ++speed)
    {
        const double hz = amp->measureLfoHz (speed);
        checkRange ("The oscillator, slow to fast (Hz)", hz, before, 11.0);
        before = hz + 0.4;
    }
    checkRange ("Vibrato's bend, end to end (cents)", swing (*amp, 2.5).pitch, 15.0, 90.0);
    c.tremolo = true;
    amp->setControls (c);
    amp->reset();
    const auto t = swing (*amp, 2.5);
    checkRange ("Tremolo's swing (dB)", t.depth, 15.0, 60.0);
    checkNear ("Its rate (Hz)", t.hz, amp->measureLfoHz (c.speed), 0.05);
    const auto swingAt = [&] (double depth)
    {
        c.depth = depth;
        amp->setControls (c);
        amp->reset();
        return swing (*amp, 2.5).depth;
    };
    checkRange ("... with Depth at 0, the least the preset does", swingAt (0.0), 8.0, 15.0);
    checkRange ("... and up, deeper than as it comes", swingAt (0.6) - t.depth, 1.0, 40.0);
}

//==============================================================================
template <typename Amp>
double levelAt (double rate, const typename Amp::Controls& c, double volts)
{
    auto amp = make<Amp> (rate, c);
    return decibels (play (*amp, 440.0, volts, 0.3, rate).rms);
}

void testRates()
{
    std::printf ("\nSample rates and oversampling (dB from 48 kHz's, at 4x)\n");
    American85Controls b;
    b.reverb = 0.0;
    b.volume = 0.5;
    const double a48 = levelAt<British30<4>> (48000.0, {}, 0.05), b48 = levelAt<American85<4>> (48000.0, b, 0.1);
    for (double rate : { 44100.0, 96000.0 })
    {
        checkRange ("British 30 at " + std::to_string ((int) rate), levelAt<British30<4>> (rate, {}, 0.05) - a48, -0.1, 0.1);
        checkRange ("American 85 at " + std::to_string ((int) rate), levelAt<American85<4>> (rate, b, 0.1) - b48, -0.1, 0.1);
    }
    checkRange ("British 30 at 192000, 2x", levelAt<British30<2>> (192000.0, {}, 0.05) - a48, -0.1, 0.1);
    checkRange ("American 85 at 192000, 2x", levelAt<American85<2>> (192000.0, b, 0.1) - b48, -0.1, 0.1);
    checkRange ("British 30 at 2x", levelAt<British30<2>> (48000.0, {}, 0.05) - a48, -0.2, 0.2);
    checkRange ("American 85 at 2x", levelAt<American85<2>> (48000.0, b, 0.1) - b48, -0.2, 0.2);
    checkRange ("British 30 at 8x", levelAt<British30<8>> (48000.0, {}, 0.05) - a48, -0.1, 0.1);
    checkRange ("American 85 at 8x", levelAt<American85<8>> (48000.0, b, 0.1) - b48, -0.1, 0.1);
}

//==============================================================================
/** The most the output's fourth difference, which a click has and a low note doesn't, reaches as a
    control moves, against the note's own peak. */
template <typename Amp, typename Change>
double click (typename Amp::Controls c, Change change)
{
    auto amp = make<Amp> (48000.0, c);
    std::vector<double> x (48000);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = 0.005 * std::sin (2.0 * pi * 110.0 * (double) i / 48000.0);
    double most = 0.0, peak = 0.0;
    std::array<double, 5> last {};
    for (size_t at = 0; at < x.size(); at += 64)
    {
        if (at >= 24000 && at < 24064)
        {
            change (c);
            amp->setControls (c);
        }
        const int n = (int) std::min<size_t> (64, x.size() - at);
        amp->process (x.data() + at, n);
        for (int i = 0; i < n; ++i)
        {
            std::rotate (last.begin(), last.begin() + 1, last.end());
            last[4] = x[at + (size_t) i];
            if (at < 20000)
                continue;
            peak = std::max (peak, std::abs (last[4]));
            most = std::max (most, std::abs (last[0] - 4.0 * last[1] + 6.0 * last[2] - 4.0 * last[3] + last[4]));
        }
    }
    return decibels (most / peak);
}

void testKnobs()
{
    std::printf ("\nKnobs jumped from one end to the other: no click (dB)\n");
    British30Controls a;
    a.normalVolume = a.brilliantVolume = 0.3;
    using A = British30Controls;
    const auto top = [&] (const char* name, auto change) { checkRange (std::string ("British 30's ") + name, click<British30<4>> (a, change), -200.0, -55.0); };
    top ("Volume", [] (A& c) { c.brilliantVolume = 0.6; });
    top ("Treble", [] (A& c) { c.treble = 1.0; });
    top ("Bass", [] (A& c) { c.bass = 0.0; });
    top ("Cut", [] (A& c) { c.cut = 1.0; });
    American85Controls b;
    b.volume = 0.3;
    using B = American85Controls;
    const auto american = [&] (const char* name, auto change) { checkRange (std::string ("American 85's ") + name, click<American85<4>> (b, change), -200.0, -55.0); };
    american ("Volume", [] (B& c) { c.volume = 0.7; });
    american ("Treble", [] (B& c) { c.treble = 0.0; });
    american ("Middle", [] (B& c) { c.middle = 1.0; });
    american ("Bass", [] (B& c) { c.bass = 1.0; });
    american ("Reverb", [] (B& c) { c.reverb = 1.0; });
    checkRange ("American 85's Vibrato", click<American85<4>> (b, [] (B& c) { c.vibratoOn = true; }), -200.0, -45.0);
}

//==============================================================================
unsigned seed = 1;
double chance()
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) / 16777216.0;
}

template <typename Amp, typename Change>
void torture (const std::string& name, typename Amp::Controls c, Change change)
{
    auto amp = make<Amp> (48000.0, c);
    std::vector<double> x (480);
    double most = 0.0;
    bool finite = true;
    for (int block = 0; block < 80; ++block)
    {
        if (block % 7 == 0)
        {
            change (c);
            amp->setControls (c);
        }
        const double size = block % 40 == 20 ? 50.0 : block % 3 == 0 ? 0.1 : 3.0;
        for (auto& v : x)
            v = size * (2.0 * chance() - 1.0);
        amp->process (x.data(), (int) x.size());
        for (double v : x)
        {
            finite = finite && std::isfinite (v);
            most = std::max (most, std::abs (v));
        }
    }
    checkRange (name + ": white noise, knobs at random: finite", finite ? 1.0 : 0.0, 1.0, 1.0);
    checkRange (name + ": the highest voltage", most, 10.0, 400.0);
    checkRange (name + ": samples left unsolved", amp->unsolvedSamples(), 0.0, 0.0);

    x.assign (480, std::numeric_limits<double>::quiet_NaN());
    amp->process (x.data(), 480);
    for (int block = 0; block < 10; ++block)
    {
        x.assign (480, 0.0);
        amp->process (x.data(), 480);
    }
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = 0.01 * std::sin (2.0 * pi * 200.0 * (double) i / 48000.0);
    amp->process (x.data(), 480);
    double after = 0.0;
    for (double v : x)
        after = std::isfinite (v) ? std::max (after, std::abs (v)) : 1e9;
    checkRange (name + ": plays again after a NaN (V)", after, 0.001, 100.0);
}

void testLimits()
{
    std::printf ("\nExtremes\n");
    torture<British30<2>> ("British 30", {}, [] (British30Controls& c)
    {
        c.normalVolume = chance(); c.brilliantVolume = chance(); c.treble = chance(); c.bass = chance(); c.vibTremVolume = chance(); c.cut = chance(); c.depth = chance();
        c.tremolo = chance() > 0.5; c.speed = (int) (3.0 * chance()); c.channel = (int) (5.0 * chance());
    });
    torture<American85<2>> ("American 85", {}, [] (American85Controls& c)
    {
        c.volume = chance(); c.treble = chance(); c.middle = chance(); c.bass = chance(); c.reverb = chance(); c.speed = chance(); c.intensity = chance();
        c.bright = chance() > 0.5; c.vibratoOn = chance() > 0.5; c.channel = chance() > 0.7 ? 1 : 0;
    });
}

//==============================================================================
template <typename Amp>
double cost (const typename Amp::Controls& c)
{
    auto amp = make<Amp> (48000.0, c);
    double best = 1e9;
    std::vector<double> x (4800);
    for (int k = 0; k < 6; ++k)
    {
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = 0.1 * std::sin (2.0 * pi * 220.0 * (double) i / 48000.0);
        const auto now = [] { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec + 1e-9 * (double) t.tv_nsec; };
        const double start = now();
        run (*amp, x);
        best = std::min (best, now() - start);
    }
    return 100.0 * best / 0.1;
}

void testCost()
{
    std::printf ("\nCost at 48 kHz, 4x (%% of a core)\n");
    // Speed depends on the machine, and on what else it's doing. CI's vary too much to hold to a limit
    const double limit = std::getenv ("CI") != nullptr ? 1e9 : 90.0;
    checkRange ("British 30", cost<British30<4>> ({}), 0.0, limit);
    checkRange ("American 85", cost<American85<4>> ({}), 0.0, limit);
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
    for (const double volume : { 0.5, 1.0 })
    {
        British30Controls c;
        c.channel = British30Controls::vibTrem;
        c.vibTremVolume = volume;
        checkRange ("British 30, Vib/Trem " + std::to_string ((int) (10.0 * volume)) + ": above 300 Hz (dBV)", leftAfterPlaying (*make<British30<4>> (48000.0, c)), -400.0, -60.0);
        c.channel = British30Controls::brilliant;
        c.brilliantVolume = volume;
        checkRange ("British 30, Bright " + std::to_string ((int) (10.0 * volume)), leftAfterPlaying (*make<British30<4>> (48000.0, c)), -400.0, -100.0);
        American85Controls a;
        a.volume = volume;
        a.reverb = 0.0;
        checkRange ("American 85, Volume " + std::to_string ((int) (10.0 * volume)), leftAfterPlaying (*make<American85<4>> (48000.0, a)), -400.0, -100.0);
    }
}

} // namespace

int main (int argc, char** argv)
{
    const struct { const char* name; void (*run)(); } parts[] {
        { "solver", testSolver }, { "tubes", testTubes }, { "voltages", testVoltages }, { "limits", testLimits }, { "power", testPower },
        { "tone", testTone }, { "linked", testLinked }, { "combo", testCombo }, { "effects", testEffects }, { "rates", testRates }, { "knobs", testKnobs }, { "cost", testCost }, { "silence", testSilence } };
    int ran = 0;
    for (const auto& part : parts)
        if (argc < 2 || std::strcmp (argv[1], part.name) == 0)
        {
            part.run();
            ++ran;
        }
    if (ran == 0)
        std::printf ("No such part\n");
    return failures == 0 && ran > 0 ? 0 : 1;
}
