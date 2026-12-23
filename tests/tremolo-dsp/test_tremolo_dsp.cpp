// Checks the Tremolo node's processing against the model docs: the VCA pedal's LFO thresholds and
// rates, the gain it swings through at each Wave and Depth setting (the documentation's scope
// traces included), the control filter and the output high-pass; the amp models' oscillators
// (rates, the drawings' DC voltages, the lamp's pulses, the grids' LFO), their signal paths and
// depth, the harmonic model's bands, Drive and aliasing; Sync and its phase lock; and the cost.
// Build and run: tests/tremolo-dsp/run.sh

#include "../../Source/Plugins/TremoloDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

using namespace TremoloDsp;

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

/** The VCA's gain, sample by sample, over some seconds after a settling time. */
std::vector<double> gainCurve (Vca& vca, double seconds, double settle, double rate)
{
    float sample = 0.0f;
    float* channels[] = { &sample };
    for (int n = 0; n < (int) (settle * rate); ++n)
        vca.process (channels, 1, 1);

    std::vector<double> curve;
    for (int n = 0; n < (int) (seconds * rate); ++n)
    {
        vca.process (channels, 1, 1);
        curve.push_back (vca.getGain());
    }
    return curve;
}

double minOf (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }
double maxOf (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); }

double fractionBelow (const std::vector<double>& v, double level)
{
    return (double) std::count_if (v.begin(), v.end(), [level] (double g) { return g < level; }) / (double) v.size();
}

/** The gain curve's period, from the spacing of its upward crossings of its middle. */
double periodOf (const std::vector<double>& v, double rate)
{
    const double middle = 0.5 * (minOf (v) + maxOf (v));
    std::vector<double> crossings;
    for (size_t n = 1; n < v.size(); ++n)
        if (v[n - 1] < middle && v[n] >= middle)
            crossings.push_back ((double) n - (v[n] - middle) / (v[n] - v[n - 1]));
    if (crossings.size() < 2)
        return 0.0;
    return (crossings.back() - crossings.front()) / (double) (crossings.size() - 1) / rate;
}

void setUp (Vca& vca, double rate, double wave, double depth, double sampleRate, double syncHz = 0.0)
{
    vca.prepare (sampleRate, 1);
    VcaControls c;
    c.rate = rate;
    c.wave = wave;
    c.depth = depth;
    c.syncHz = syncHz;
    vca.setControls (c);
    vca.reset();
}

/** A sine's gain through the model at depth 0, after settling. */
double sineGain (double hz, double sampleRate)
{
    Vca vca; setUp (vca, 0.5, 0.0, 0.0, sampleRate);
    std::vector<float> signal ((size_t) sampleRate);
    for (size_t n = 0; n < signal.size(); ++n)
        signal[n] = (float) std::sin (2.0 * pi * hz * (double) n / sampleRate);
    for (size_t p = 0; p < signal.size(); p += 256)
    {
        float* channels[] = { signal.data() + p };
        vca.process (channels, 1, (int) std::min<size_t> (256, signal.size() - p));
    }
    double re = 0.0, im = 0.0;
    const size_t start = signal.size() / 2, cycles = (size_t) ((double) (signal.size() - start) * hz / sampleRate);
    const size_t end = start + (size_t) ((double) cycles * sampleRate / hz);
    for (size_t n = start; n < end; ++n)
    {
        const double phase = 2.0 * pi * hz * (double) n / sampleRate;
        re += signal[n] * std::cos (phase);
        im += signal[n] * std::sin (phase);
    }
    return 2.0 * std::hypot (re, im) / (double) (end - start);
}
}

int main()
{
    const double rate = 48000.0;

    std::printf ("VCA pedal: LFO\n");
    {
        const auto t = Vca::thresholds();
        checkRange ("Triangle's low threshold, V", t.low, 3.07, 3.09);
        checkRange ("Triangle's high threshold, V", t.high, 7.98, 8.00);
        checkRange ("Triangle's centre, V", 0.5 * (t.low + t.high), 5.52, 5.55);
        checkRange ("Rate 0%, Hz", Vca::lfoHz (0.0), 0.98, 1.00);
        checkRange ("Rate 25%, Hz", Vca::lfoHz (0.25), 2.82, 2.86);
        checkRange ("Rate 50%, Hz", Vca::lfoHz (0.5), 4.64, 4.68);
        checkRange ("Rate 75%, Hz", Vca::lfoHz (0.75), 7.29, 7.33);
        checkRange ("Rate 100%, Hz", Vca::lfoHz (1.0), 12.68, 12.76);
        checkRange ("Wave gain at 0%", Vca::waveGain (0.0), 1.199, 1.201);
        checkRange ("Wave gain at 100%", Vca::waveGain (1.0), 11.19, 11.21);

        for (const double r : { 0.0, 0.5, 1.0 })
        {
            Vca vca; setUp (vca, r, 0.0, 1.0, rate);
            const double measured = 1.0 / periodOf (gainCurve (vca, 6.0, 1.0, rate), rate);
            char name[96];
            std::snprintf (name, sizeof (name), "Measured rate / computed at Rate %.0f%%", 100.0 * r);
            checkRange (name, measured / Vca::lfoHz (r), 0.998, 1.002);
        }
    }

    std::printf ("\nVCA pedal: gain\n");
    {
        Vca flat; setUp (flat, 0.5, 0.5, 0.0, rate);
        const auto g = gainCurve (flat, 1.0, 0.2, rate);
        checkRange ("Depth 0: lowest gain", minOf (g), 0.995, 1.005);
        checkRange ("Depth 0: highest gain", maxOf (g), 0.995, 1.005);

        Vca triangle; setUp (triangle, 0.0, 0.0, 1.0, rate);
        const auto tg = gainCurve (triangle, 3.0, 1.0, rate);
        checkRange ("Depth max, Wave min, Rate min: lowest gain", minOf (tg), 0.19, 0.23);
        checkRange ("Depth max, Wave min, Rate min: highest gain", maxOf (tg), 0.97, 0.99);

        Vca square; setUp (square, 0.0, 1.0, 1.0, rate);
        const auto sg = gainCurve (square, 3.0, 1.0, rate);
        checkRange ("Depth max, Wave max, Rate min: lowest gain", minOf (sg), 0.0, 0.001);
        checkRange ("Depth max, Wave max, Rate min: highest gain", maxOf (sg), 0.97, 0.99);
        checkRange ("Depth max, Wave max, Rate min: share of the cycle below half", fractionBelow (sg, 0.5), 0.27, 0.31);

        Vca half; setUp (half, 0.0, 0.0, 0.5, rate);
        const auto hg = gainCurve (half, 3.0, 1.0, rate);
        checkRange ("Depth 50%, Wave min, Rate min: lowest gain", minOf (hg), 0.57, 0.61);
        checkRange ("Depth 50%, Wave min, Rate min: highest gain", maxOf (hg), 0.96, 0.99);

        Vca halfSquare; setUp (halfSquare, 0.0, 1.0, 0.5, rate);
        const auto hs = gainCurve (halfSquare, 3.0, 1.0, rate);
        checkRange ("Depth 50%, Wave max, Rate min: lowest gain", minOf (hs), 0.44, 0.48);
    }

    std::printf ("\nVCA pedal: the documentation's traces (Rate max, 10 kHz)\n");
    {
        Vca triangle; setUp (triangle, 1.0, 0.0, 1.0, rate);
        const auto tg = gainCurve (triangle, 2.0, 1.0, rate);
        checkRange ("Depth max, Wave min: lowest gain (trace about 0.33)", minOf (tg), 0.30, 0.38);
        checkRange ("Depth max, Wave min: highest gain (trace about 0.84)", maxOf (tg), 0.88, 0.95);
        checkRange ("Period, ms (trace about 80)", 1000.0 * periodOf (tg, rate), 77.0, 81.0);

        Vca square; setUp (square, 1.0, 1.0, 1.0, rate);
        const auto sg = gainCurve (square, 2.0, 1.0, rate);
        checkRange ("Depth max, Wave max: lowest gain, not quite silent", minOf (sg), 0.01, 0.08);
        checkRange ("Depth max, Wave max: share of the cycle above half (trace ~0.7)", 1.0 - fractionBelow (sg, 0.5), 0.62, 0.78);
    }

    std::printf ("\nVCA pedal: the square's edges (Wave and Depth max)\n");
    {
        // At slow rates the triangle takes a while to cross the Wave stage's linear range; at fast
        // rates the control filter (9 ms) sets the edge
        const auto edge = [rate] (double rateKnob)
        {
            Vca square; setUp (square, rateKnob, 1.0, 1.0, rate);
            const auto g = gainCurve (square, 2.0, 1.0, rate);
            const double bottom = minOf (g), top = maxOf (g);
            size_t start = 0;
            for (size_t n = 1; n < g.size(); ++n)
                if (g[n - 1] < bottom + 0.1 * (top - bottom) && g[n] >= bottom + 0.1 * (top - bottom)) { start = n; break; }
            size_t end = start;
            while (end < g.size() && g[end] < bottom + 0.9 * (top - bottom))
                ++end;
            return 1000.0 * (double) (end - start) / rate;
        };
        checkRange ("Rate min: rise, 10-90%, ms", edge (0.0), 47.0, 54.0);
        checkRange ("Rate max: rise, 10-90%, ms (about 2.2 x the filter's 9.1 ms)", edge (1.0), 18.0, 22.0);
    }

    std::printf ("\nVCA pedal: output high-pass\n");
    {
        checkRange ("Corner, Hz", Vca::outputHighPassHz(), 84.0, 86.0);
        checkRange ("1 kHz at depth 0", sineGain (1000.0, rate), 0.99, 1.0);
        checkRange ("At the corner, depth 0", sineGain (Vca::outputHighPassHz(), rate), 0.69, 0.72);
        checkRange ("40 Hz, depth 0", sineGain (40.0, rate), 0.39, 0.46);
    }

    std::printf ("\nSync\n");
    {
        checkRange ("1/4 at 120 BPM, Hz", syncHz (3, 120.0), 1.999, 2.001);
        checkRange ("1/8T at 120 BPM, Hz", syncHz (7, 120.0), 5.999, 6.001);
        checkRange ("Phase of 1/4 at 2.25 quarter notes", syncPhase (3, 2.25), 0.249, 0.251);

        Vca synced; setUp (synced, 0.5, 0.0, 1.0, rate, 6.0);
        check ("6 Hz is in range", synced.syncInRange());
        checkRange ("6 Hz: rate, Hz", synced.currentHz(), 5.999, 6.001);
        const double measured = 1.0 / periodOf (gainCurve (synced, 4.0, 1.0, rate), rate);
        checkRange ("6 Hz: measured rate, Hz", measured, 5.99, 6.01);

        Vca fast; setUp (fast, 0.5, 0.0, 1.0, rate, 20.0);
        check ("20 Hz is out of range", ! fast.syncInRange());
        checkRange ("20 Hz: held at the fastest, Hz", fast.currentHz(), Vca::maxHz() - 0.001, Vca::maxHz() + 0.001);

        Vca slow; setUp (slow, 0.5, 0.0, 1.0, rate, 0.5);
        checkRange ("0.5 Hz: held at the slowest, Hz", slow.currentHz(), Vca::minHz() - 0.001, Vca::minHz() + 0.001);

        bool roundTrip = true;
        for (const double p : { 0.0, 0.1, 0.25, 0.49, 0.5, 0.75, 0.99 })
        {
            synced.setPhase (p);
            roundTrip = roundTrip && std::abs (synced.getPhase() - p) < 1e-9;
        }
        check ("Phase set and read back", roundTrip);

        // Phase 0 is the top of the triangle: the gain's peak, as the cycle starts
        Vca atStart; setUp (atStart, 0.0, 0.0, 1.0, rate);
        const auto g = gainCurve (atStart, 1.0 / Vca::minHz(), 0.0, rate);
        const auto peak = (double) std::distance (g.begin(), std::max_element (g.begin(), g.end())) / (double) g.size();
        check ("The gain peaks within the first tenth of a cycle after phase 0 (the control filter's lag)", peak < 0.1 || peak > 0.98);
    }

    std::printf ("\nSample rates\n");
    {
        for (const double sr : { 44100.0, 96000.0, 192000.0 })
        {
            Vca vca; setUp (vca, 1.0, 1.0, 1.0, sr);
            const auto g = gainCurve (vca, 2.0, 1.0, sr);
            char name[96];
            std::snprintf (name, sizeof (name), "%.0f Hz: Rate max, square, lowest gain", sr);
            checkRange (name, minOf (g), 0.01, 0.08);
            std::snprintf (name, sizeof (name), "%.0f Hz: rate / computed", sr);
            checkRange (name, 1.0 / periodOf (g, sr) / Vca::maxHz(), 0.998, 1.002);
        }
    }

    std::printf ("\nOptical: oscillator and lamp\n");
    {
        using Osc = Optical::Oscillator;
        checkRange ("Slowest rate (Speed min, 3.1M), Hz", Optical::minHz(), 3.6, 4.0);
        checkRange ("Fastest rate (Speed max, 100k), Hz", Optical::maxHz(), 11.2, 12.0);
        bool rising = true;
        for (size_t i = 1; i < Osc::table().size(); ++i)
            rising = rising && Osc::table()[i].hz > Osc::table()[i - 1].hz;
        check ("Rate rises through the Speed table", rising);
        checkRange ("Speed at the middle (reverse log: 450k), Hz", Optical::speedHz (0.5), 6.0, 7.0);

        // The circuit at mid Speed, settled: the lamp driver's cathode, and the lamp's pulses
        Circuit<OpticalDesign::nodes> c;
        const auto h = OpticalDesign::build (c);
        c.setResistor (h.speed, Osc::speedOhms (0.5));
        c.setTimeStep (1.0 / 4000.0);
        c.solveOperatingPoint (OpticalDesign::guess());
        auto kicked = c.getState();
        kicked.x[OpticalDesign::grid1] += 0.5;
        c.setState (kicked);
        c.syncCapacitors();
        OpticalDesign::Extra extra;
        double cathode = 0.0, peakAmps = 0.0, lit = 0.0, gridLow = 0.0;
        const int settle = 16000, measure = 8000;
        for (int n = 0; n < settle + measure; ++n)
        {
            c.step();
            OpticalDesign::advance (c, extra, 1.0 / 4000.0);
            if (n >= settle)
            {
                cathode += c.voltage (OpticalDesign::cathode2) / measure;
                peakAmps = std::max (peakAmps, c.neonCurrent());
                lit += c.getNeon().lit ? 1.0 / measure : 0.0;
                gridLow = std::min (gridLow, c.voltage (OpticalDesign::ladderQ));
            }
        }
        checkRange ("Lamp driver's cathode, V (drawing 17 V, +-20%)", cathode, 13.6, 21.5);
        checkRange ("Lamp's peak current, mA", 1000.0 * peakAmps, 0.8, 1.5);
        checkRange ("Share of the cycle the lamp is lit", lit, 0.2, 0.35);
        checkRange ("The oscillator's swing at V4b's grid (negative peak), V", gridLow, -20.0, -10.0);
    }

    std::printf ("\nOptical: the cell and the signal\n");
    {
        const auto gains = [&] (double speed, double intensity)
        {
            Optical o; o.prepare (rate, 1);
            AmpControls c; c.speed = speed; c.intensity = intensity; o.setControls (c); o.reset();
            std::vector<float> block (16, 0.0f);
            float* ch[] = { block.data() };
            std::vector<double> g;
            for (int n = 0; n < (int) (3.0 * rate) / 16; ++n)
            {
                o.process (ch, 1, 16);
                if (n * 16 >= (int) rate)
                    g.push_back (o.getGain());
            }
            return g;
        };
        const auto db = [] (double g) { return 20.0 * std::log10 (g); };

        const auto off = gains (0.5, 0.0);
        checkRange ("Intensity 0: gain (dark cell taken as unity)", minOf (off), 0.995, 1.001);
        checkRange ("Intensity 0: no tremolo, dB", db (maxOf (off) / minOf (off)), 0.0, 0.05);
        const auto full = gains (0.5, 1.0);
        checkRange ("Intensity max, mid Speed: deepest dip, dB", db (minOf (full)), -15.5, -12.0);
        checkRange ("Intensity max, mid Speed: swing, dB", db (maxOf (full) / minOf (full)), 7.0, 10.5);
        const auto half = gains (0.5, 0.5);
        checkRange ("Intensity 50%: swing, dB", db (maxOf (half) / minOf (half)), 3.0, 5.0);
        const auto slow = gains (0.0, 1.0), fast = gains (1.0, 1.0);
        checkRange ("Speed min, Intensity max: swing, dB (the cell recovers fully)", db (maxOf (slow) / minOf (slow)), 10.0, 14.0);
        checkRange ("Speed max, Intensity max: swing, dB (the cell can't keep up)", db (maxOf (fast) / minOf (fast)), 3.5, 6.5);
        checkRange ("Dark cell, full Intensity: gain (Rcell 1.5M)", Optical::gain (1.0, OpticalDesign::cellDark), 0.98, 1.0);
        checkRange ("Cell at 5k, full Intensity: gain, dB", db (Optical::gain (1.0, 5e3)), -15.0, -13.5);

        // The coupling into M: .1 uF into 38k + 44k with the cell dark
        const double corner = 1.0 / (2.0 * pi * Optical::couplingC * (Optical::sourceR + Optical::load (0.0, OpticalDesign::cellDark)));
        checkRange ("Coupling high-pass corner, cell dark, Hz", corner, 18.0, 21.0);
        Optical o; o.prepare (rate, 1);
        AmpControls c; c.intensity = 0.0; o.setControls (c); o.reset();
        std::vector<float> sine ((size_t) (2.0 * rate));
        for (size_t n = 0; n < sine.size(); ++n)
            sine[n] = (float) std::sin (2.0 * pi * corner * (double) n / rate);
        float* ch[] = { sine.data() };
        o.process (ch, 1, (int) sine.size());
        double peak = 0.0;
        for (size_t n = sine.size() / 2; n < sine.size(); ++n)
            peak = std::max (peak, (double) std::abs (sine[n]));
        checkRange ("Response at the corner, dB", db (peak), -3.3, -2.7);

        // A cycle starts as the lamp strikes, with the level at its highest
        const auto g = gains (0.5, 1.0);
        const auto first = std::vector<double> (g.begin(), g.begin() + (int) (rate / Optical::speedHz (0.5) / 16));
        Optical fresh; fresh.prepare (rate, 1);
        AmpControls fc; fc.speed = 0.5; fc.intensity = 1.0; fresh.setControls (fc); fresh.reset();
        std::vector<float> block (16, 0.0f);
        float* fch[] = { block.data() };
        std::vector<double> cycle;
        for (int n = 0; n < (int) (rate / Optical::speedHz (0.5)) / 16; ++n)
        {
            fresh.process (fch, 1, 16);
            cycle.push_back (fresh.getGain());
        }
        const double atStart = cycle.front();
        checkRange ("Reset: the gain at the cycle's start, against the cycle's highest", atStart / maxOf (cycle), 0.97, 1.0);
        check ("Reset: already running (the cycle's dip as deep as when settled)", minOf (cycle) < 1.1 * minOf (first));
    }

    std::printf ("\nHarmonic: oscillator and LFO network\n");
    {
        using Osc = Harmonic::Oscillator;
        checkRange ("Slowest rate (Speed min, 4.1M), Hz", Harmonic::minHz(), 2.9, 3.3);
        checkRange ("Fastest rate (Speed max, 100k), Hz", Harmonic::maxHz(), 8.2, 9.0);
        bool rising = true;
        for (size_t i = 1; i < Osc::table().size(); ++i)
            rising = rising && Osc::table()[i].hz > Osc::table()[i - 1].hz;
        check ("Rate rises through the Speed table", rising);

        Circuit<HarmonicDesign::nodes> c;
        HarmonicDesign::build (c);
        c.setTimeStep (1.0 / 4000.0);
        c.solveOperatingPoint (HarmonicDesign::guess());
        checkRange ("Oscillator cathode, V (drawing 1.6 V)", c.voltage (HarmonicDesign::cathode), 1.3, 1.9);
        checkRange ("Follower cathode, V (drawing 175 V)", c.voltage (HarmonicDesign::follower), 140.0, 210.0);
        checkRange ("Phase splitter cathode, V (drawing 70 V)", c.voltage (HarmonicDesign::splitCathode), 56.0, 84.0);
        checkRange ("Phase splitter plate, V (drawing 295 V)", c.voltage (HarmonicDesign::splitPlate), 270.0, 320.0);

        Harmonic m; m.prepare (rate, 1);
        checkRange ("Modulated stage's cathode at rest, V (drawing 3.5 V)", m.restingCathodeVolts(), 2.8, 4.2);

        // The LFO on the grids: its swing at each end of Speed, at full Intensity
        const auto swing = [&] (double speed, double intensity)
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.speed = speed; a.intensity = intensity; h.setControls (a); h.reset();
            std::vector<float> block (16, 0.0f);
            float* ch[] = { block.data() };
            double low = 0.0, high = 0.0;
            for (int n = 0; n < (int) (3.0 * rate) / 16; ++n)
            {
                h.process (ch, 1, 16);
                if (n * 16 >= (int) (1.5 * rate))
                {
                    low = std::min (low, h.getTopGridVolts());
                    high = std::max (high, h.getTopGridVolts());
                }
            }
            return 0.5 * (high - low);
        };
        checkRange ("Grid LFO, Speed min, Intensity max, V peak", swing (0.0, 1.0), 1.2, 1.7);
        checkRange ("Grid LFO, Speed max, Intensity max, V peak (the 1.2 Hz low-pass)", swing (1.0, 1.0), 0.3, 0.6);
        checkRange ("Grid LFO, mid Speed, Intensity 50%, V peak", swing (0.5, 0.5), 0.3, 0.6);
        checkRange ("Grid LFO, Intensity 0, V peak", swing (0.5, 0.0), 0.0, 0.001);
    }

    std::printf ("\nHarmonic: bands and tube\n");
    {
        // A sine's level through the model, as its smallest and largest peak over a stretch
        struct Levels { double low, high; std::vector<double> peaks; };
        const auto levels = [&] (double hz, double amplitude, double speed, double intensity, double driveDb)
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.speed = speed; a.intensity = intensity; a.driveDb = driveDb; h.setControls (a); h.reset();
            std::vector<float> x ((size_t) (4.0 * rate));
            for (size_t n = 0; n < x.size(); ++n)
                x[n] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) n / rate));
            for (size_t p = 0; p < x.size(); p += 256)
            {
                float* ch[] = { x.data() + p };
                h.process (ch, 1, (int) std::min<size_t> (256, x.size() - p));
            }
            // The amplitude from the RMS over whole cycles of the tone (hz divides the rate), less
            // anything slower (the LFO's thump)
            Levels l { 1e9, 0.0, {} };
            const size_t period = (size_t) std::lround (rate / hz);
            for (size_t s = (size_t) (2.0 * rate); s + period < x.size(); s += period)
            {
                double mean = 0.0, square = 0.0;
                for (size_t k = 0; k < period; ++k)
                    mean += x[s + k] / (double) period;
                for (size_t k = 0; k < period; ++k)
                    square += (x[s + k] - mean) * (x[s + k] - mean) / (double) period;
                const double level = std::sqrt (2.0 * square) / amplitude;
                l.peaks.push_back (level);
                l.low = std::min (l.low, level);
                l.high = std::max (l.high, level);
            }
            return l;
        };
        const auto db = [] (double g) { return 20.0 * std::log10 (g); };

        checkRange ("High band's corner (250 pF + 90 pF Miller into 0.5M), Hz", Harmonic::highBandHz(), 900.0, 980.0);
        checkRange ("Intensity 0, 8 kHz (high band, normalized), dB", db (levels (8000.0, 0.03, 0.5, 0.0, 0.0).high), -0.5, 0.3);
        checkRange ("Intensity 0, 400 Hz (between the bands), dB", db (levels (400.0, 0.03, 0.5, 0.0, 0.0).high), -12.0, -9.5);
        checkRange ("Intensity 0, 60 Hz (low band's hump), dB", db (levels (60.0, 0.03, 0.5, 0.0, 0.0).high), -7.0, -4.5);
        checkRange ("Intensity 0, 20 Hz (the couplings after the mix as well), dB", db (levels (20.0, 0.03, 0.5, 0.0, 0.0).high), -30.0, -15.0);

        const auto high = levels (3000.0, 0.03, 0.5, 1.0, 0.0), low = levels (60.0, 0.03, 0.5, 1.0, 0.0);
        checkRange ("Intensity 0, 3 kHz (both bands), dB", db (levels (3000.0, 0.03, 0.5, 0.0, 0.0).high), -1.5, 0.0);
        checkRange ("Intensity max, mid Speed: high band's swing, dB", db (high.high / high.low), 13.0, 20.0);
        checkRange ("Intensity max, mid Speed: low band's swing, dB", db (low.high / low.low), 9.0, 15.0);
        checkRange ("Intensity 50%, mid Speed: high band's swing, dB", db (levels (3000.0, 0.03, 0.5, 0.5, 0.0).high
                                                                         / levels (3000.0, 0.03, 0.5, 0.5, 0.0).low), 3.0, 6.0);
        checkRange ("Intensity 0: no swing, dB", db (levels (3000.0, 0.03, 0.5, 0.0, 0.0).high / levels (3000.0, 0.03, 0.5, 0.0, 0.0).low), 0.0, 0.05);

        // The bands move in opposite phase: the high band's level against the low band's, over
        // the same stretch (both measured at the low band's period)
        {
            Harmonic h; h.prepare (rate, 2);
            AmpControls a; a.speed = 0.5; a.intensity = 1.0; h.setControls (a); h.reset();
            std::vector<float> hi ((size_t) (4.0 * rate)), lo (hi.size());
            for (size_t n = 0; n < hi.size(); ++n)
            {
                hi[n] = (float) (0.03 * std::sin (2.0 * pi * 3000.0 * (double) n / rate));
                lo[n] = (float) (0.03 * std::sin (2.0 * pi * 60.0 * (double) n / rate));
            }
            float* ch[] = { hi.data(), lo.data() };
            h.process (ch, 2, (int) hi.size());
            std::vector<double> a1, a2;
            const size_t period = (size_t) std::lround (rate / 60.0);
            const auto rms = [period] (const float* x)
            {
                double mean = 0.0, square = 0.0;
                for (size_t k = 0; k < period; ++k)
                    mean += x[k] / (double) period;
                for (size_t k = 0; k < period; ++k)
                    square += (x[k] - mean) * (x[k] - mean);
                return std::sqrt (square / (double) period);
            };
            for (size_t s = (size_t) (2.0 * rate); s + period < hi.size(); s += period / 4)
            {
                a1.push_back (rms (hi.data() + s));
                a2.push_back (rms (lo.data() + s));
            }
            double m1 = 0.0, m2 = 0.0;
            for (size_t i = 0; i < a1.size(); ++i) { m1 += a1[i] / a1.size(); m2 += a2[i] / a2.size(); }
            double cov = 0.0, v1 = 0.0, v2 = 0.0;
            for (size_t i = 0; i < a1.size(); ++i)
            {
                cov += (a1[i] - m1) * (a2[i] - m2);
                v1 += (a1[i] - m1) * (a1[i] - m1);
                v2 += (a2[i] - m2) * (a2[i] - m2);
            }
            checkRange ("High and low bands' levels: correlation (opposite phase)", cov / std::sqrt (v1 * v2), -1.0, -0.8);
        }

        // With no signal in, nothing of the LFO comes out: neither its thump nor its 4 kHz steps,
        // even at the lowest Drive, which scales the output up the most
        for (double driveDb : { -24.0, 0.0, 18.0 })
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.speed = 0.0; a.intensity = 1.0; a.driveDb = driveDb; h.setControls (a); h.reset();
            std::vector<float> x ((size_t) (4.0 * rate), 0.0f);
            float* ch[] = { x.data() };
            h.process (ch, 1, (int) x.size());
            double peak = 1e-12;
            for (const float v : x)
                peak = std::max (peak, (double) std::abs (v));
            char name[128];
            std::snprintf (name, sizeof (name), "Silence in, Speed min, Intensity max, Drive %+.0f dB: peak out, dBFS", driveDb);
            checkRange (name, db (peak), -240.0, -120.0);
        }

        // Drive: the level is compensated (small signals), and the tube compresses when driven
        checkRange ("Drive -24 dB, Intensity 0, 8 kHz small signal, dB", db (levels (8000.0, 0.03, 0.5, 0.0, -24.0).high), -0.5, 0.3);
        checkRange ("Drive +6 dB, Intensity 0, 8 kHz small signal, dB", db (levels (8000.0, 0.03, 0.5, 0.0, 6.0).high), -0.6, 0.3);
        checkRange ("Drive +6 dB, Intensity max, full scale: swing narrowed, dB", db (levels (3000.0, 1.0, 0.5, 1.0, 6.0).high
                                                                                   / levels (3000.0, 1.0, 0.5, 1.0, 6.0).low), 3.0, 12.0);

        checkRange ("Drive +18 dB, Intensity 0, 8 kHz small signal, dB", db (levels (8000.0, 0.03, 0.5, 0.0, 18.0).high), -1.0, 0.3);

        // Aliasing: a full-scale 4.4 kHz tone; its 7th and 8th harmonics fold back to 17.2 and
        // 13.2 kHz at 48 kHz
        for (double driveDb : { 6.0, 18.0 })
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.intensity = 0.0; a.driveDb = driveDb; h.setControls (a); h.reset();
            const double f0 = 4400.0;
            std::vector<float> x ((size_t) rate);
            for (size_t n = 0; n < x.size(); ++n)
                x[n] = (float) std::sin (2.0 * pi * f0 * (double) n / rate);
            float* ch[] = { x.data() };
            h.process (ch, 1, (int) x.size());
            const auto bin = [&] (double hz)
            {
                const size_t start = x.size() / 2, count = x.size() / 2;
                double re = 0.0, im = 0.0;
                for (size_t n = 0; n < count; ++n)
                {
                    const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) n / (double) count);
                    re += w * x[start + n] * std::cos (2.0 * pi * hz * (double) n / rate);
                    im -= w * x[start + n] * std::sin (2.0 * pi * hz * (double) n / rate);
                }
                return std::sqrt (re * re + im * im);
            };
            const double fundamental = bin (f0);
            std::printf ("Drive %+.0f dB, full-scale 4.4 kHz:\n", driveDb);
            checkRange ("... 2nd harmonic, dB", db (bin (2.0 * f0) / fundamental), driveDb > 6.0 ? -25.0 : -15.0, -5.0);
            checkRange ("... 7th harmonic's alias (17.2 kHz), dB", db (bin (7.0 * f0 - rate) / fundamental), -200.0, -55.0);
            checkRange ("... 8th harmonic's alias (13.2 kHz), dB", db (bin (8.0 * f0 - rate) / fundamental), -200.0, -55.0);
        }

        // A cycle starts with the high band at its loudest
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.speed = 0.5; a.intensity = 1.0; h.setControls (a); h.reset();
            std::vector<float> block (16, 0.0f);
            float* ch[] = { block.data() };
            std::vector<double> top;
            for (int n = 0; n < (int) (rate / Harmonic::speedHz (0.5)) / 16; ++n)
            {
                h.process (ch, 1, 16);
                top.push_back (h.getTopGridVolts());
            }
            checkRange ("Reset: the top grid's LFO at the cycle's start, against its peak", top.front() / maxOf (top), 0.95, 1.0);
        }
    }

    std::printf ("\nAmp models: Sync\n");
    {
        // The phase lock: the cycle's start against the division's grid, after some seconds
        const auto lock = [&] (auto model, double bpm, int division, double startPpq, double seconds)
        {
            model.prepare (rate, 1);
            AmpControls a; a.speed = 0.5; a.intensity = 1.0; a.syncHz = syncHz (division, bpm);
            model.setControls (a);
            model.reset();
            SongPosition song;
            song.playing = true; song.division = division; song.ppq = startPpq; song.ppqPerSample = bpm / 60.0 / rate;
            std::vector<float> block (256, 0.0f);
            float* ch[] = { block.data() };
            for (int n = 0; n < (int) (seconds * rate) / 256; ++n)
            {
                model.process (ch, 1, 256, song);
                song.ppq += 256 * song.ppqPerSample;
            }
            return std::abs (model.phaseError());
        };
        checkRange ("Optical, 1/8 at 120 bpm, started a third of a cycle off: error after 5 s, cycles", lock (Optical(), 120.0, 6, 0.33, 5.0), 0.0, 0.01);
        checkRange ("Optical, 1/16 at 90 bpm, started on the grid: error after 1 s, cycles", lock (Optical(), 90.0, 9, 0.0, 1.0), 0.0, 0.01);
        checkRange ("Harmonic, 1/8 at 120 bpm, started a third of a cycle off: error after 5 s, cycles", lock (Harmonic(), 120.0, 6, 0.33, 5.0), 0.0, 0.01);
        checkRange ("Harmonic, 1/8T at 100 bpm, started on the grid: error after 1 s, cycles", lock (Harmonic(), 100.0, 7, 0.0, 1.0), 0.0, 0.01);

        Optical o; o.prepare (rate, 1);
        AmpControls a; a.syncHz = syncHz (0, 60.0);   // 1/1 at 60 bpm: 0.25 Hz, below the circuit
        o.setControls (a);
        check ("Optical: a division slower than the circuit isn't locked", ! o.syncInRange());
        checkRange ("... and runs at the circuit's slowest, Hz", o.currentHz(), Optical::minHz() * 0.999, Optical::minHz() * 1.001);
        a.syncHz = syncHz (11, 200.0);                // 1/32 at 200 bpm: 26.7 Hz
        o.setControls (a);
        checkRange ("Optical: a division faster than the circuit runs at its fastest, Hz", o.currentHz(), Optical::maxHz() * 0.999, Optical::maxHz() * 1.001);
    }

    std::printf ("\nAmp models: resets and bad input\n");
    {
        // Synced, a reset starts from the state for Sync's rate, not the Speed knob's
        {
            Optical o; o.prepare (rate, 1);
            AmpControls a; a.speed = 0.0; a.intensity = 1.0; a.syncHz = 8.0;
            o.setControls (a);
            o.reset();
            std::vector<float> block (16, 0.0f);
            float* ch[] = { block.data() };
            std::vector<double> g;
            for (int n = 0; n < (int) (1.0 * rate) / 16; ++n)
            {
                o.process (ch, 1, 16);
                g.push_back (o.getGain());
            }
            checkRange ("Optical, Speed min, synced to 8 Hz: rate over the first second after a reset, Hz",
                        1.0 / periodOf (g, rate / 16.0), 7.6, 8.4);
        }

        // At Intensity 0 the grids carry microvolts: no cycle starts are timed from them
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.intensity = 0.0; a.syncHz = syncHz (6, 120.0);
            h.setControls (a);
            h.reset();
            SongPosition song;
            song.playing = true; song.division = 6; song.ppq = 0.3; song.ppqPerSample = 2.0 / rate;
            std::vector<float> block (256, 0.0f);
            float* ch[] = { block.data() };
            for (int n = 0; n < (int) (4.0 * rate) / 256; ++n)
            {
                h.process (ch, 1, 256, song);
                song.ppq += 256 * song.ppqPerSample;
            }
            checkRange ("Harmonic, Intensity 0, synced: phase error (none measured)", h.phaseError(), 0.0, 0.0);
        }

        // A reset at Intensity 0 doesn't start with the full-Intensity swing on the grids
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.intensity = 0.0; h.setControls (a); h.reset();
            std::vector<float> x ((size_t) (0.5 * rate), 0.0f);
            float* ch[] = { x.data() };
            h.process (ch, 1, (int) x.size());
            double peak = 0.0, grid = 0.0;
            for (const float v : x)
                peak = std::max (peak, (double) std::abs (v));
            grid = std::abs (h.getTopGridVolts());
            checkRange ("Harmonic, Intensity 0, silence after a reset: peak out over 0.5 s, dBFS",
                        20.0 * std::log10 (std::max (peak, 1e-12)), -240.0, -80.0);
            checkRange ("... the top grid's LFO, V", grid, 0.0, 1e-3);
        }

        // Synced at Intensity 0, the transport starting on the beat restarts the cycle without the
        // full-Intensity swing on the grids
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.intensity = 0.0; a.syncHz = syncHz (6, 120.0);
            h.setControls (a);
            h.reset();
            std::vector<float> block (256, 0.0f);
            float* ch[] = { block.data() };
            h.process (ch, 1, 256);    // stopped
            SongPosition song;
            song.playing = true; song.division = 6; song.ppq = 0.0; song.ppqPerSample = 2.0 / rate;
            h.process (ch, 1, 1, song);
            checkRange ("Harmonic, Intensity 0, synced: the top grid's LFO as the transport starts on the beat, V",
                        std::abs (h.topGridNow()), 0.0, 1e-3);
        }

        // The phase lock starts over for a new division, rather than carrying the old one's trim
        {
            Optical o; o.prepare (rate, 1);
            AmpControls a; a.intensity = 1.0; a.syncHz = syncHz (6, 120.0);
            o.setControls (a);
            o.reset();
            SongPosition song;
            song.playing = true; song.division = 6; song.ppq = 0.3; song.ppqPerSample = 2.0 / rate;
            std::vector<float> block (256, 0.0f);
            float* ch[] = { block.data() };
            for (int n = 0; n < (int) (2.0 * rate) / 256; ++n)
            {
                o.process (ch, 1, 256, song);
                song.ppq += 256 * song.ppqPerSample;
            }
            const double during = o.phaseError();
            a.syncHz = syncHz (4, 120.0);
            o.setControls (a);
            check ("Optical, synced: a phase error measured while playing", std::abs (during) > 0.0);
            checkRange ("... cleared when the division changes", o.phaseError(), 0.0, 0.0);
        }

        // At full Intensity it starts at the top of the cycle without a step on the grids: the
        // first 0.1 s no louder than the LFO's settled thump
        {
            Harmonic h; h.prepare (rate, 1);
            AmpControls a; a.speed = 0.0; a.intensity = 1.0; h.setControls (a); h.reset();
            std::vector<float> x ((size_t) (0.1 * rate), 0.0f);
            float* ch[] = { x.data() };
            h.process (ch, 1, (int) x.size());
            double peak = 0.0;
            for (const float v : x)
                peak = std::max (peak, (double) std::abs (v));
            checkRange ("Harmonic, Intensity max, silence after a reset: peak out over 0.1 s, dBFS",
                        20.0 * std::log10 (std::max (peak, 1e-12)), -240.0, -38.0);
        }

        // A non-finite sample doesn't stick: the next sound comes through
        const auto recovers = [&] (auto model)
        {
            model.prepare (rate, 1);
            AmpControls a; a.intensity = 0.5; model.setControls (a); model.reset();
            std::vector<float> x ((size_t) (0.25 * rate));
            for (size_t n = 0; n < x.size(); ++n)
                x[n] = (float) (0.1 * std::sin (2.0 * pi * 1000.0 * (double) n / rate));
            x[100] = std::numeric_limits<float>::quiet_NaN();
            x[101] = std::numeric_limits<float>::infinity();
            float* ch[] = { x.data() };
            model.process (ch, 1, (int) x.size());
            double peak = 0.0;
            bool finite = true;
            for (size_t n = x.size() / 2; n < x.size(); ++n)
            {
                finite = finite && std::isfinite (x[n]);
                peak = std::max (peak, (double) std::abs (x[n]));
            }
            return finite && peak > 0.01;
        };
        check ("Optical: a NaN and an infinity in, then sound again", recovers (Optical()));
        check ("Harmonic: a NaN and an infinity in, then sound again", recovers (Harmonic()));
        {
            Vca v; setUp (v, 0.5, 0.5, 0.5, rate);
            std::vector<float> x ((size_t) (0.25 * rate));
            for (size_t n = 0; n < x.size(); ++n)
                x[n] = (float) (0.1 * std::sin (2.0 * pi * 1000.0 * (double) n / rate));
            x[100] = std::numeric_limits<float>::quiet_NaN();
            float* ch[] = { x.data() };
            v.process (ch, 1, (int) x.size());
            check ("VCA: a NaN in, then sound again", std::isfinite (x.back()) && std::abs (x[x.size() - 12]) + std::abs (x[x.size() - 24]) > 0.001);
        }
    }

    std::printf ("\nAmp models: sample rates\n");
    {
        for (const double sr : { 44100.0, 96000.0, 192000.0 })
        {
            Harmonic h; h.prepare (sr, 1);
            AmpControls a; a.speed = 0.5; a.intensity = 1.0; h.setControls (a); h.reset();
            std::vector<float> block (64, 0.0f);
            float* ch[] = { block.data() };
            std::vector<double> top;
            for (int n = 0; n < (int) (3.0 * sr) / 64; ++n)
            {
                h.process (ch, 1, 64);
                if (n * 64 >= (int) sr)
                    top.push_back (h.getTopGridVolts());
            }
            char name[96];
            std::snprintf (name, sizeof (name), "%.0f Hz: harmonic LFO rate / table's", sr);
            checkRange (name, 1.0 / periodOf (top, sr / 64.0) / Harmonic::speedHz (0.5), 0.98, 1.02);
        }
    }

    std::printf ("\nCost\n");
    {
        const double seconds = 20.0;
        std::vector<float> left ((size_t) (seconds * rate)), right (left.size());
        for (size_t n = 0; n < left.size(); ++n)
            left[n] = right[n] = (float) (0.3 * std::sin (2.0 * pi * 220.0 * (double) n / rate));
        Vca vca; setUp (vca, 0.7, 0.6, 0.8, rate);
        const auto start = std::chrono::steady_clock::now();
        for (size_t p = 0; p < left.size(); p += 512)
        {
            float* channels[] = { left.data() + p, right.data() + p };
            vca.process (channels, 2, (int) std::min<size_t> (512, left.size() - p));
        }
        const double speed = seconds / std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        checkCost ("VCA pedal, stereo, x real time (sanitized build)", speed, 50.0, 1e9);

        const auto ampSpeed = [&] (auto model)
        {
            model.prepare (rate, 2);
            AmpControls a; a.speed = 0.6; a.intensity = 0.8; model.setControls (a); model.reset();
            const auto t0 = std::chrono::steady_clock::now();
            for (size_t p = 0; p < left.size(); p += 512)
            {
                float* channels[] = { left.data() + p, right.data() + p };
                model.process (channels, 2, (int) std::min<size_t> (512, left.size() - p));
            }
            return seconds / std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        };
        checkCost ("Optical, stereo, x real time (sanitized build)", ampSpeed (Optical()), 30.0, 1e9);
        checkCost ("Harmonic, stereo, x real time (sanitized build)", ampSpeed (Harmonic()), 3.0, 1e9);
    }

    // The editor's picture: the level the whole model gives a steady tone, over 4 s
    {
        const auto spread = [] (const std::vector<float>& v, size_t from)
        {
            const auto [lo, hi] = std::minmax_element (v.begin() + (long) from, v.end());
            return std::make_pair (*lo, *hi);
        };
        VcaControls still;
        still.depth = 0.0;
        const auto flat = previewLevels<Vca> (still, { 1000.0 }, 4.0, 400)[0];
        const auto [flatLow, flatHigh] = spread (flat, 20);
        checkRange ("picture: VCA at no depth holds its level (max/min)", flatHigh / flatLow, 1.0, 1.02);

        VcaControls chop;
        chop.depth = 1.0;
        chop.wave = 1.0;
        chop.rate = 0.3;
        const auto chopped = previewLevels<Vca> (chop, { 1000.0 }, 4.0, 400)[0];
        const auto [chopLow, chopHigh] = spread (chopped, 20);
        checkRange ("picture: VCA square at full depth mutes between (min/max)", chopLow / chopHigh, 0.0, 0.05);

        // Harmonic's swing in the picture follows Intensity
        double swings[3] {};
        for (int i = 0; i < 3; ++i)
        {
            AmpControls a;
            a.intensity = 0.5 * i;
            const auto highs = previewLevels<Harmonic> (a, { 200.0, 2000.0 }, 4.0, 400)[1];
            const auto [low, high] = spread (highs, 100);
            swings[i] = 20.0 * std::log10 (high / low);
        }
        checkRange ("picture: harmonic highs' swing at Intensity 0, dB", swings[0], 0.0, 0.1);
        checkRange ("picture: ... at 50%, dB", swings[1], 3.0, 6.0);
        checkRange ("picture: ... at 100%, dB", swings[2], 11.0, 18.0);

        AmpControls swing;
        swing.intensity = 1.0;
        const auto bands = previewLevels<Harmonic> (swing, { 200.0, 2000.0 }, 4.0, 400);
        double ml = 0.0, mh = 0.0;
        for (size_t i = 100; i < 400; ++i) { ml += bands[0][i]; mh += bands[1][i]; }
        ml /= 300.0; mh /= 300.0;
        double c = 0.0, vl = 0.0, vh = 0.0;
        for (size_t i = 100; i < 400; ++i)
        {
            const double a = bands[0][i] - ml, h = bands[1][i] - mh;
            c += a * h; vl += a * a; vh += h * h;
        }
        checkRange ("picture: harmonic lows and highs move in turn (correlation)", c / std::sqrt (vl * vh + 1e-30), -1.0, -0.5);
    }

    // Drive turned right down at once: what the filters held isn't made louder
    {
        Harmonic h;
        AmpControls loud;
        loud.driveDb = 18.0;
        loud.intensity = 0.0;
        h.setControls (loud);
        h.prepare (rate, 1);
        std::vector<float> block (128);
        double t = 0.0, before = 0.0, jump = 0.0;
        for (int b = 0; b < 750; ++b)
        {
            if (b == 375) { loud.driveDb = -24.0; h.setControls (loud); }
            for (auto& x : block) { x = (float) (0.2 * std::sin (2.0 * 3.14159265358979 * 110.0 * t)); t += 1.0 / rate; }
            float* data[1] = { block.data() };
            h.process (data, 1, (int) block.size());
            for (auto x : block) (b < 375 ? before : jump) = std::max (b < 375 ? (b > 200 ? before : 0.0) : jump, (double) std::abs (x));
        }
        checkRange ("Harmonic: Drive +18 to -24 dB at once: loudest after re before, dB", 20.0 * std::log10 (jump / before), -3.0, 4.0);
    }

    std::printf ("\n%s\n", failures == 0 ? "All tremolo tests passed" : "Some tremolo tests FAILED");
    return failures == 0 ? 0 : 1;
}
