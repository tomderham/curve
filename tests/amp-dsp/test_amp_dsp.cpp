// Checks the guitar amp: its tubes against their published curves and its voltages at rest; its response
// to a quiet sound, and what each knob does to it; the power it gives, and its supply's sag; every setting
// solved, at both oversamplings, within the solver's tolerance; the knobs moved without a click; the same
// output whatever the block size; silence; what folds back past Nyquist kept down; and its cost.
// The attenuator is checked against its equations, and every notch in the amp.
// Build and run: tests/amp-dsp/run.sh

#include "../../Source/Plugins/AmpDsp.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace AmpDsp;

namespace
{
int failures = 0;
constexpr double rate = 48000.0, twoPi = 6.283185307179586;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

double dbOf (double x) { return 20.0 * std::log10 (std::max (x, 1e-30)); }

std::vector<float> sine (double hz, double amp, size_t length)
{
    std::vector<float> x (length);
    for (size_t i = 0; i < length; ++i)
        x[i] = (float) (amp * std::sin (twoPi * hz * (double) i / rate));
    return x;
}

template <int factor>
std::unique_ptr<Model<factor>> make (const Controls& c, double tolerance = 5.0)
{
    auto m = std::make_unique<Model<factor>>();
    m->setControls (c);
    m->prepare (rate);
    m->getSolver().tolerance = tolerance;
    return m;
}

template <typename M>
void play (M& m, std::vector<float>& x, size_t block = 256)
{
    for (size_t start = 0; start < x.size(); start += block)
        m.process (x.data() + start, (int) std::min (block, x.size() - start));
}

/** The level of one frequency, from the given sample on, through a window that keeps others out. */
double levelAt (const std::vector<float>& x, double hz, size_t from)
{
    double re = 0.0, im = 0.0, sum = 0.0;
    const size_t length = x.size() - from;
    for (size_t i = 0; i < length; ++i)
    {
        const double t = twoPi * (double) i / (double) length, w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t);
        const double phase = twoPi * hz * (double) i / rate;
        re += w * (double) x[from + i] * std::cos (phase);
        im += w * (double) x[from + i] * std::sin (phase);
        sum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / sum;
}

double biggestBend (const std::vector<float>& x, size_t from, size_t to)
{
    double most = 0.0;
    for (size_t i = from; i < to; ++i)
        most = std::max (most, std::abs ((double) x[i] - 2.0 * (double) x[i - 1] + (double) x[i - 2]));
    return most;
}

double peakOf (const std::vector<float>& x, size_t from)
{
    double most = 0.0;
    for (size_t i = from; i < x.size(); ++i)
        most = std::max (most, std::abs ((double) x[i]));
    return most;
}

//==============================================================================
void testRest()
{
    const auto& p = RestingPoint::get();
    checkRange ("The amp's resting point is found", p.found ? 1.0 : 0.0, 1.0, 1.0);
    checkRange ("At rest: the output tubes' plate supply, V", p.supply.volts[Head::reservoir], 440.0, 490.0);
    checkRange ("At rest: the first stage's supply, V", p.supply.volts[Head::first], 220.0, 290.0);
    auto m = make<4> ({});
    const auto& s = m->getState();
    checkRange ("At rest: the first stage's current, mA", s.i[1] * 1e3, 0.7, 1.4);
    checkRange ("At rest: one side's two output tubes' current, mA", s.i[13] * 1e3, 60.0, 85.0);
    checkRange ("At rest: the two sides are even, mA apart", std::abs (s.i[13] - s.i[16]) * 1e3, 0.0, 1.0);

    std::vector<float> nothing ((size_t) rate * 4, 0.0f);
    play (*m, nothing);
    checkRange ("Nothing in: nothing to be heard out, dB", dbOf (peakOf (nothing, 0)), -600.0, -90.0);
    for (const double presence : { 0.0, 1.0 })
    {
        Controls c;
        c.presence = presence;
        auto other = make<4> (c);
        std::vector<float> start (9600, 1e-20f);
        play (*other, start);
        checkRange (presence > 0.5 ? "... nor with Presence at 10, dB" : "... nor with Presence at 0, dB", dbOf (peakOf (start, 0)), -600.0, -80.0);
    }
    auto rested = make<4> ({});
    auto a = sine (220.0, 0.1, 4800), b = a;
    play (*m, a);
    play (*rested, b);
    double most = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        most = std::max (most, std::abs ((double) (a[i] - b[i])));
    // Not the same: the mains' ripple is at another point
    checkRange ("After a long silence, a note sounds as at first, difference dB", dbOf (most), -600.0, -45.0);
}

/** The amp from about 1967: its supplies as its drawing has them, and what sets it apart. */
double responseAt (const Controls& c, double hz);
void testSixties()
{
    const auto& p = RestingPoint::get (Circuit::sixties);
    checkRange ("1967: the resting point is found", p.found ? 1.0 : 0.0, 1.0, 1.0);
    checkRange ("1967: the output tubes' plate supply, V, 460 on the drawing", p.supply.volts[Head::reservoir], 445.0, 480.0);
    checkRange ("1967: the splitter's supply, V, 375 on the drawing", p.supply.volts[Head::splitter], 360.0, 390.0);
    checkRange ("1967: the first stage's supply, V, 270 on the drawing", p.supply.volts[Head::first], 255.0, 315.0);

    Controls now, then;
    then.circuit = Circuit::sixties;
    auto m = make<4> (then);
    checkRange ("1967: the two input triodes share a cathode, volts apart", std::abs (m->getState().i[1] - m->getState().i[3]) * 820.0, 0.0, 1e-3);
    std::vector<float> nothing ((size_t) rate, 0.0f);
    play (*m, nothing);
    checkRange ("1967: nothing in, nothing to be heard out, dB", dbOf (peakOf (nothing, 0)), -600.0, -80.0);

    const auto lows = [] (const Controls& c) { return responseAt (c, 82.0) - responseAt (c, 1000.0); };
    checkRange ("1967: the bright channel's lows against the reissue's, dB", lows (then) - lows (now), 8.0, 16.0);
    checkRange ("1967: its gain at 1 kHz against the reissue's, dB", responseAt (then, 1000.0) - responseAt (now, 1000.0), -14.0, -7.0);
    now.jacks = then.jacks = Jacks::normal;
    checkRange ("1967: the normal channel's gain against the reissue's, dB", responseAt (then, 1000.0) - responseAt (now, 1000.0), -14.0, -7.0);

    // The circuit asked for comes with a reset, and not before
    auto playing = make<4> ({});
    auto same = make<4> ({});
    auto a = sine (220.0, 0.05, 4800), b = a;
    playing->setControls (then);
    Controls normal;
    normal.jacks = Jacks::normal;
    same->setControls (normal);
    play (*playing, a);
    play (*same, b);
    checkRange ("Another circuit asked for: still the one playing, difference", std::abs ((double) (a[4000] - b[4000])), 0.0, 1e-9);
    playing->reset();
    auto fresh = make<4> (then);
    a = b = sine (220.0, 0.05, 4800);
    play (*playing, a);
    play (*fresh, b);
    checkRange ("... and after a reset, the other, difference", std::abs ((double) (a[4000] - b[4000])), 0.0, 1e-9);
}

/** Decibels at a frequency, from the picture's response. */
double responseAt (const Controls& c, double hz) { return previewResponse (c, hz, hz, 1)[0]; }

void testResponse()
{
    const Controls c;
    for (const double hz : { 50.0, 1000.0, 8000.0 })
    {
        auto x = sine (hz, 1e-4, 24000);
        auto m = make<4> (c);
        play (*m, x);
        checkRange (("The picture against a quiet tone, dB, at Hz " + std::to_string ((int) hz)).c_str(), responseAt (c, hz) - dbOf (levelAt (x, hz, 9600) / 1e-4), -0.3, 0.3);
    }

    const auto change = [&] (double Controls::* knob, double hz)
    {
        Controls low = c, high = c;
        low.*knob = 0.0;
        high.*knob = 1.0;
        return responseAt (high, hz) - responseAt (low, hz);
    };
    checkRange ("Bass, 0 to 10, at 80 Hz, dB", change (&Controls::bass, 80.0), 6.0, 30.0);
    checkRange ("Bass, 0 to 10, at 3 kHz, dB", change (&Controls::bass, 3000.0), -2.0, 3.0);
    checkRange ("Middle, 0 to 10, at 500 Hz, dB", change (&Controls::middle, 500.0), 3.0, 15.0);
    checkRange ("Treble, 0 to 10, at 4 kHz, dB", change (&Controls::treble, 4000.0), 5.0, 30.0);
    checkRange ("Presence, 0 to 10, at 4 kHz, dB", change (&Controls::presence, 4000.0), 4.0, 16.0);
    checkRange ("Presence, 0 to 10, at 200 Hz, dB", change (&Controls::presence, 200.0), -5.0, 2.0);

    Controls normal = c, low = c, linked = c, reversed = c;
    normal.jacks = Jacks::normal;
    low.lowSensitivity = true;
    linked.jacks = Jacks::brightToNormal;
    reversed.jacks = Jacks::normalToBright;
    checkRange ("The bright channel is brighter, 5 kHz over 200 Hz, dB",
                (responseAt (c, 5000.0) - responseAt (c, 200.0)) - (responseAt (normal, 5000.0) - responseAt (normal, 200.0)), 8.0, 45.0);
    checkRange ("The Low jack, dB", responseAt (low, 1000.0) - responseAt (c, 1000.0), -6.6, -5.4);
    checkRange ("Linked has more lows than the bright channel alone, dB", responseAt (linked, 100.0) - responseAt (c, 100.0), 3.0, 40.0);
    // The second channel is reached through more resistance, which its triode's capacitance makes duller
    checkRange ("Linked from the normal channel is duller than from the bright one, 5 kHz over 1 kHz, dB",
                (responseAt (linked, 5000.0) - responseAt (linked, 1000.0)) - (responseAt (reversed, 5000.0) - responseAt (reversed, 1000.0)), 0.5, 6.0);
}

void testPower()
{
    Controls c;
    c.volume1 = 1.0;
    auto m = make<4> (c);
    const double atRest = m->getSupply().volts[Head::reservoir];
    auto x = sine (400.0, 0.3, 24000);
    play (*m, x);
    double sum = 0.0;
    for (size_t i = 12000; i < x.size(); ++i)
        sum += (double) x[i] * (double) x[i];
    checkRange ("Overdriven: the power into 8 ohms, W", sum / 12000.0 * outputVolts * outputVolts / 8.0, 120.0, 220.0);
    checkRange ("Overdriven: the supply sags, V", atRest - m->getSupply().volts[Head::reservoir], 20.0, 100.0);
}

/** The attenuator alone, from 10 ohms into an 8 ohm speaker: the speaker's voltage, dB, as solved in
    time and by the winding's equations. */
double attenuatorSolved (int notch, double hz)
{
    AmpCircuit::Netlist n;
    const int in = n.node(), amp = n.node();
    n.source (in, 0.0);
    n.resistor (in, amp, 10.0);
    const int out = Head::attenuator (n, amp, notch);
    n.variable (out, 0, 8.0);
    n.core (in, 0, 1e6, 1e6);   // the solver needs one: on the source, where it does nothing
    n.output (out);
    auto solver = std::make_unique<AmpCircuit::Solver<3, 1, 1, 1, 1>>();
    solver->prepare (n, rate * 8.0);
    decltype (solver)::element_type::State s;
    std::vector<float> x (48000);
    for (size_t i = 0; i < x.size(); ++i)
        for (int f = 0; f < 8; ++f)
        {
            s.source[0] = std::sin (twoPi * hz * (double) (i * 8 + (size_t) f) / (rate * 8.0));
            solver->step (s);
            x[i] = (float) s.out[0];
        }
    return dbOf (levelAt (x, hz, 24000));
}

double attenuatorByHand (int notch, double hz)
{
    using C = std::complex<double>;
    const double taps[] { 1.0, 0.70, 0.50, 0.35, 0.25, 0.18, 0.13, 0.09, 0.06, 0.045, 0.03 };
    if (notch == 0)
        return dbOf (8.0 / 18.0);
    const double out = taps[notch], load = notch < 3 ? 0.62 : 0.70, h = std::max (out, load), l = std::min (out, load), w = twoPi * hz;
    const C coil (0.25, w * 6.25e-3), cap (0.0, -1.0 / (w * 320e-6)), dummy = C (4.1, w * 0.5e-3) + coil * cap / (coil + cap), speaker = 8.0;
    const C zh = out > load ? speaker : dummy, zl = out > load ? dummy : speaker;
    // From the voltages at the two taps: the winding's current in its three parts, whose ampere-turns
    // cancel. Unknown: the winding's volts e, the currents a, b and c, with 1 V at the source
    C m[4][5] {
        { h - l, 0.0, 0.0, 0.0, 0.0 }, { l, 0.0, 0.0, 0.0, 0.0 }, { 1.0, 0.0, 0.0, 0.0, 1.0 }, { 0.0, 1.0 - h, h - l, l, 0.0 } };
    // Between the taps: zh (a - b) - zl (b - c) = e (h - l) + b R
    m[0][1] = -zh;         m[0][2] = zh + zl + 0.6 * (h - l);  m[0][3] = -zl;
    // The lowest part: zl (b - c) = e l + c R
    m[1][2] = -zl;         m[1][3] = zl + 0.6 * l;
    // The whole: 1 = 10 a + a R + e (1 - h) + zh (a - b)
    m[2][0] = 1.0 - h;     m[2][1] = 10.0 + 0.6 * (1.0 - h) + zh;  m[2][2] = -zh;
    for (int k = 0; k < 4; ++k)
    {
        int best = k;
        for (int r = k + 1; r < 4; ++r)
            if (std::abs (m[r][k]) > std::abs (m[best][k]))
                best = r;
        std::swap (m[k], m[best]);
        for (int r = 0; r < 4; ++r)
            if (r != k)
            {
                const C f = m[r][k] / m[k][k];
                for (int c = k; c < 5; ++c)
                    m[r][c] -= f * m[k][c];
            }
    }
    const C a = m[1][4] / m[1][1], b = m[2][4] / m[2][2], c = m[3][4] / m[3][3];
    return dbOf (std::abs (out > load ? zh * (a - b) : zl * (b - c)));
}

void testAttenuator()
{
    double apart = 0.0;
    for (int notch = 0; notch <= attenuatorNotches; ++notch)
        for (const double hz : { 60.0, 112.0, 1000.0, 5000.0 })
            apart = std::max (apart, std::abs (attenuatorSolved (notch, hz) - attenuatorByHand (notch, hz)));
    checkRange ("The attenuator against its equations, at every notch, dB", apart, 0.0, 0.05);

    // In the amp, by notches of about 3 dB
    Controls c;
    double least = 100.0, most = 0.0, last = responseAt (c, 1000.0);
    const double none = last;
    for (c.attenuator = 1; c.attenuator <= attenuatorNotches; ++c.attenuator)
    {
        const double now = responseAt (c, 1000.0);
        least = std::min (least, last - now);
        most = std::max (most, last - now);
        last = now;
    }
    checkRange ("The smallest notch, dB", least, 2.0, 3.0);
    // The first, which also takes away some of what the speaker's coil adds at 1 kHz
    checkRange ("The largest notch, dB", most, 3.0, 4.5);
    checkRange ("All ten notches, dB", none - last, 28.0, 32.0);
}

/** Every setting solved, and close to what a far tighter tolerance gives. */
template <int factor>
void testSettlingAt()
{
    std::mt19937 random (5);
    std::uniform_real_distribution<double> any (0.0, 1.0);
    long unsettled = 0;
    double worst = -600.0;
    for (int k = 0; k < 16; ++k)
    {
        Controls c;
        c.circuit = k < 8 ? Circuit::reissue : Circuit::sixties;
        c.jacks = (Jacks) (k % 4);
        double* knobs[] { &c.volume1, &c.volume2, &c.bass, &c.middle, &c.treble, &c.presence };
        for (auto* knob : knobs)
            *knob = k % 8 < 2 ? 1.0 : any (random);
        c.inputDb = k % 8 == 0 ? 24.0 : 0.0;
        c.attenuator = (k * 3) % (attenuatorNotches + 1);
        std::vector<float> x (4800);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (0.5 * std::sin (twoPi * 98.0 * (double) i / rate) + 0.4 * std::sin (twoPi * 1310.0 * (double) i / rate) + 0.1 * (any (random) - 0.5));
        auto y = x;
        auto m = make<factor> (c), exact = make<factor> (c, 1e-3);
        play (*m, x);
        play (*exact, y);
        unsettled += m->getState().unsettled;
        double error = 0.0, sum = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            error += (double) (x[i] - y[i]) * (double) (x[i] - y[i]);
            sum += (double) y[i] * (double) y[i];
        }
        worst = std::max (worst, 10.0 * std::log10 (std::max (1e-60, error) / sum));
    }
    std::printf ("%dx:\n", factor);
    checkRange ("Samples given up on, at every setting", (double) unsettled, 0.0, 0.0);
    checkRange ("The worst error of stopping early, dB under the sound", worst, -600.0, -75.0);
}

void testKnobs()
{
    const Controls c;
    const auto turned = [&] (double Controls::* knob, double to, double& before, double& during)
    {
        auto m = make<4> (c);
        auto x = sine (110.0, 0.002, 24000);
        const size_t half = 12032;
        m->process (x.data(), (int) half);
        Controls next = c;
        next.*knob = to;
        m->setControls (next);
        m->process (x.data() + half, (int) (x.size() - half));
        before = biggestBend (x, 6000, half);
        during = biggestBend (x, half, x.size());
    };
    const std::pair<const char*, double Controls::*> knobs[] {
        { "Bright Volume", &Controls::volume1 }, { "Bass", &Controls::bass }, { "Middle", &Controls::middle },
        { "Treble", &Controls::treble }, { "Presence", &Controls::presence } };
    for (const auto& [name, knob] : knobs)
        for (const double to : { 0.0, 1.0 })
        {
            double before = 0.0, during = 0.0;
            turned (knob, to, before, during);
            checkRange ((std::string (name) + (to > 0.5 ? " turned to 10 at once" : " turned to 0 at once") + ": the sharpest bend").c_str(), during, 0.0, 0.006);
        }

    // Whatever the block size
    auto a = sine (330.0, 0.1, 9600), b = a;
    auto one = make<8> (c), other = make<8> (c);
    play (*one, a, 512);
    play (*other, b, 37);
    double most = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        most = std::max (most, std::abs ((double) (a[i] - b[i])));
    checkRange ("The same whatever the block size, difference", most, 0.0, 1e-6);

    // Reset is the start again, and what isn't a number doesn't stay
    auto first = sine (330.0, 0.1, 4800), again = first;
    auto m = make<4> (c);
    play (*m, first);
    m->reset();
    play (*m, again);
    checkRange ("Reset is a fresh start, difference", std::abs ((double) (first[4000] - again[4000])), 0.0, 1e-6);
    std::vector<float> bad (512, std::nanf (""));
    for (size_t i = 0; i < bad.size(); i += 2)
        bad[i] = 1e30f;
    play (*m, bad);
    auto after = sine (330.0, 0.1, 9600);
    play (*m, after);
    bool finite = true;
    for (const float v : after)
        finite = finite && std::isfinite (v) && std::abs (v) < 4.0f;
    checkRange ("Sounds again after a bad input", finite ? 1.0 : 0.0, 1.0, 1.0);

    // At other sample rates
    for (const double other_ : { 44100.0, 96000.0, 192000.0 })
    {
        auto r = std::make_unique<Model<4>>();
        r->prepare (other_);
        std::vector<float> x (9600);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (0.1 * std::sin (twoPi * 440.0 * (double) i / other_));
        r->process (x.data(), (int) x.size());
        checkRange (("Its peak at Hz " + std::to_string ((int) other_)).c_str(), peakOf (x, 4800), 0.15, 0.6);
        checkRange ("... with samples given up on", (double) r->getState().unsettled, 0.0, 0.0);
    }
}

/** A high note, hard driven: what's not a harmonic, nor the mains' ripple around one, has folded back. */
template <int factor>
double foldedBack (double hz)
{
    Controls c;
    c.volume1 = 0.8;
    auto m = make<factor> (c);
    auto x = sine (hz, 0.2, 28800);
    play (*m, x);
    const size_t from = 9600;
    const double fundamental = levelAt (x, hz, from);
    double most = 0.0;
    for (int h = 2; h < 200; ++h)
    {
        const double harmonic = h * hz;
        if (harmonic < rate / 2.0)
            continue;
        const double folded = std::abs (harmonic - rate * std::round (harmonic / rate));
        const double off = std::abs (std::remainder (folded, hz));
        if (folded > 60.0 && folded < 16000.0 && off > 30.0 && std::abs (std::remainder (off, 120.0)) > 25.0)
            most = std::max (most, levelAt (x, folded, from));
    }
    return dbOf (most / fundamental);
}

void testAliasing()
{
    checkRange ("4999 Hz, driven: folded back under 16 kHz at 8x, dB", foldedBack<8> (4999.0), -200.0, -50.0);
    checkRange ("4999 Hz, driven: folded back under 16 kHz at 4x, dB", foldedBack<4> (4999.0), -200.0, -33.0);
}

template <int factor>
double costOf (Circuit circuit = Circuit::reissue)
{
    Controls c;
    c.circuit = circuit;
    c.volume1 = 0.8;
    auto m = make<factor> (c);
    double best = 1e9;
    for (int k = 0; k < 5; ++k)
    {
        auto x = sine (220.0, 0.1, 12000);
        const auto start = std::chrono::steady_clock::now();
        play (*m, x, 128);
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
    }
    return best / (12000.0 / rate) * 100.0;
}

void testCost()
{
    const double fine = std::max (costOf<8>(), costOf<8> (Circuit::sixties)), light = std::max (costOf<4>(), costOf<4> (Circuit::sixties));
    if (std::getenv ("CI") != nullptr)
        std::printf ("     Cost, %% of a core: %.1f at 8x, %.1f at 4x (not checked on CI)\n", fine, light);
    else
    {
        checkRange ("Cost at 8x, % of a core", fine, 0.0, 55.0);
        checkRange ("Cost at 4x, % of a core", light, 0.0, 30.0);
    }
}
}

namespace
{
/** The amp as the node runs it: oversampled to the same rate whatever the host's, and the same sound. */
void testRates()
{
    const double usual[2] { responseAt ({}, 1000.0), responseAt ({}, 5000.0) };
    for (const double host : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (const bool fine : { true, false })
        {
            Amp amp;
            amp.prepare (host);
            amp.setFine (fine);
            const std::string name = "At Hz " + std::to_string ((int) host) + (fine ? ", High" : ", Low");
            const double inside = host * amp.getFactor() / 1000.0;
            checkRange ((name + ": runs at kHz").c_str(), inside, fine ? 350.0 : 175.0, host > 120000.0 || fine ? 385.0 : 193.0);
            double apart = 0.0;
            for (int k = 0; k < 2; ++k)
            {
                const double hz = k == 0 ? 1000.0 : 5000.0;
                std::vector<float> x ((size_t) host / 2);
                for (size_t i = 0; i < x.size(); ++i)
                    x[i] = (float) (1e-4 * std::sin (twoPi * hz * (double) i / host));
                play (amp, x);
                amp.reset();
                apart = std::max (apart, std::abs (dbOf (levelAt (x, hz * rate / host, x.size() / 2) / 1e-4) - usual[k]));
            }
            checkRange ((name + ": the tone against the usual, dB").c_str(), apart, 0.0, 0.6);
        }
}
}

int main (int count, char** arguments)
{
    const std::string part = count > 1 ? arguments[1] : "";
    const auto wants = [&part] (const char* name) { return part.empty() || part == name; };
    if (wants ("rest"))      testRest();
    if (wants ("sixties"))   testSixties();
    if (wants ("response"))  testResponse();
    if (wants ("attenuator")) testAttenuator();
    if (wants ("power"))     testPower();
    if (wants ("settling"))  { testSettlingAt<8>(); testSettlingAt<4>(); }
    if (wants ("rates"))     testRates();
    if (wants ("knobs"))     testKnobs();
    if (wants ("aliasing"))  testAliasing();
    if (wants ("cost"))      testCost();
    return failures == 0 ? 0 : 1;
}
