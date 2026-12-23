// Checks the Modulation node's models against their circuits' analysis.
// Build and run: tests/modulation-dsp/run.sh

#include "../../Source/Plugins/ModulationDsp.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace ModulationDsp;

namespace
{
int failures = 0;

void check (const char* name, double actual, double expected, double tolerance)
{
    const bool ok = std::abs (actual - expected) <= tolerance;
    std::printf ("%-4s %-52s %10.4f (expected %.4f +/- %.4f)\n", ok ? "ok" : "FAIL", name, actual, expected, tolerance);
    failures += ok ? 0 : 1;
}

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-52s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-20)); }

double identity (double x) { return x; }

// A tone's level in x between two times, Hann-windowed
double toneLevel (const std::vector<float>& x, double from, double to, double hz, double sampleRate)
{
    const auto a = (size_t) (from * sampleRate), b = (size_t) (to * sampleRate);
    Complex sum = 0.0;
    for (size_t n = a; n < b; ++n)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) (n - a) / (double) (b - a));
        sum += w * (double) x[n] * std::polar (1.0, -2.0 * pi * hz * (double) n / sampleRate);
    }
    return std::abs (sum);
}

Controls controls (double manual, double depth, double rate, double resonance, double driveDb = 0.0, double noise = 0.0)
{
    Controls c;
    c.manual = manual; c.depth = depth; c.rate = rate; c.resonance = resonance; c.driveDb = driveDb; c.noise = noise;
    return c;
}

// Runs a mono signal through a freshly prepared flanger, in uneven blocks
std::vector<float> run (const Controls& c, std::vector<float> signal, double sampleRate, int channels = 1)
{
    Flanger flanger;
    flanger.setControls (c);
    flanger.prepare (sampleRate, channels);

    std::vector<std::vector<float>> buffers ((size_t) channels, signal);
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    size_t position = 0;

    for (int block = 0; position < signal.size(); ++block)
    {
        const auto n = std::min<size_t> (signal.size() - position, (size_t) sizes[block % 5]);
        std::vector<float*> pointers;
        for (auto& b : buffers)
            pointers.push_back (b.data() + position);

        flanger.process (pointers.data(), channels, (int) n);
        position += n;
    }

    return buffers[0];
}

std::vector<float> impulse (double sampleRate, double seconds, float amplitude)
{
    std::vector<float> x ((size_t) (sampleRate * seconds), 0.0f);
    x[0] = amplitude;
    return x;
}

double magnitudeAt (const std::vector<float>& h, double hz, double sampleRate, double scale)
{
    Complex sum = 0.0;
    for (size_t n = 0; n < h.size(); ++n)
        sum += (double) h[n] * std::polar (1.0, -2.0 * pi * hz * (double) n / sampleRate);

    return std::abs (sum) / scale;
}

double rms (const std::vector<float>& x, double from, double to, double sampleRate)
{
    double sum = 0.0;
    const auto a = (size_t) (from * sampleRate), b = std::min (x.size(), (size_t) (to * sampleRate));
    for (size_t i = a; i < b; ++i)
        sum += (double) x[i] * x[i];

    return std::sqrt (sum / (double) std::max<size_t> (1, b - a));
}

// The comb's strongest and weakest response between two frequencies
std::pair<double, double> combExtremes (const std::vector<float>& h, double sampleRate, double scale, double from, double to,
                                        double* weakestAt = nullptr, double step = 5.0)
{
    double high = -1e9, low = 1e9;
    for (double f = from; f <= to; f += step)
    {
        const double m = db (magnitudeAt (h, f, sampleRate, scale));
        high = std::max (high, m);
        if (m < low)
        {
            low = m;
            if (weakestAt != nullptr)
                *weakestAt = f;
        }
    }

    return { high, low };
}

// Runs a mono signal into both channels of a chorus (left gives output A, right output B)
std::vector<std::vector<float>> runChorus (const ChorusControls& c, const std::vector<float>& signal, double sampleRate)
{
    Chorus chorus;
    chorus.setControls (c);
    chorus.prepare (sampleRate, 2);

    std::vector<std::vector<float>> buffers (2, signal);
    for (size_t position = 0; position < signal.size(); position += 300)
    {
        const auto n = std::min<size_t> (signal.size() - position, 300);
        float* pointers[] = { buffers[0].data() + position, buffers[1].data() + position };
        chorus.process (pointers, 2, (int) n);
    }

    return buffers;
}

ChorusControls chorusControls (double rate, double depth, int mode, double driveDb = 0.0, double noise = 0.0, double width = 1.0)
{
    ChorusControls c;
    c.rate = rate; c.depth = depth; c.mode = mode; c.driveDb = driveDb; c.noise = noise; c.width = width;
    return c;
}

// Runs a mono signal through an analog delay
std::vector<float> runDelay (const DelayControls& c, std::vector<float> signal, double sampleRate)
{
    AnalogDelay d;
    d.setControls (c);
    d.prepare (sampleRate, 1);

    for (size_t position = 0; position < signal.size(); position += 300)
    {
        float* pointers[] = { signal.data() + position };
        d.process (pointers, 1, (int) std::min<size_t> (signal.size() - position, 300));
    }

    return signal;
}

DelayControls delayControls (double repeatRate, double echo, double intensity, double driveDb = 0.0, double noise = 0.0)
{
    DelayControls c;
    c.repeatRate = repeatRate; c.echo = echo; c.intensity = intensity; c.driveDb = driveDb; c.noise = noise;
    return c;
}

std::vector<float> burst (double sampleRate, double seconds, double hz, double amplitude, double length)
{
    std::vector<float> x ((size_t) (sampleRate * seconds), 0.0f);
    for (size_t n = 0; n < (size_t) (sampleRate * length); ++n)
        x[n] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) n / sampleRate));
    return x;
}

size_t strongestAfter (const std::vector<float>& h, size_t from, size_t to)
{
    size_t at = from;
    for (size_t i = from; i < std::min (to, h.size()); ++i)
        if (std::abs (h[i]) > std::abs (h[at]))
            at = i;

    return at;
}

// Runs a mono signal through a bass chorus
std::vector<float> runBass (const BassChorusControls& c, std::vector<float> signal, double sampleRate)
{
    BassChorus b;
    b.setControls (c);
    b.prepare (sampleRate, 1);

    for (size_t position = 0; position < signal.size(); position += 300)
    {
        float* pointers[] = { signal.data() + position };
        b.process (pointers, 1, (int) std::min<size_t> (signal.size() - position, 300));
    }

    return signal;
}

BassChorusControls bassControls (double rate, double depth, double level, double lowFilter, double driveDb = 0.0, double noise = 0.0)
{
    BassChorusControls c;
    c.rate = rate; c.depth = depth; c.level = level; c.lowFilter = lowFilter; c.driveDb = driveDb; c.noise = noise;
    return c;
}

// The Low Filter's response straight from the nodal equations: C58 through R71 into the node, which
// has Rg to ground, C59 to the output and C60 to the inverting input; Rf is the feedback
Complex lowFilterNodal (double knob, double hz)
{
    const double t = audioTaper (knob);
    const double Rg = 2.2e3 + 100e3 * t, Rf = 22e3 + 1e6 * t, Cin = 22e-9, Cfb = 22e-9, Cinv = 22e-9, Rs = 1e3;
    const Complex s (0.0, 2.0 * pi * hz);
    const Complex in = s * Cin / (1.0 + s * Cin * Rs);
    return in * s * Cinv * Rf / (in + 1.0 / Rg + s * (Cinv + Cfb) + s * s * Cinv * Cfb * Rf);   // inversion left out
}
}

int main()
{
    // Diode limiter, against the exact Shockley solution
    check ("limiter at 0.5 V", DiodeLimiter::solve (0.5), 0.3418, 0.0005);
    check ("limiter at 1 V", DiodeLimiter::solve (1.0), 0.4393, 0.0005);
    check ("limiter at 2 V", DiodeLimiter::solve (2.0), 0.5688, 0.0005);
    check ("limiter table matches the solution at 0.37 V", DiodeLimiter::transfer (0.37), DiodeLimiter::solve (0.37), 1e-5);
    check ("limiter is odd", DiodeLimiter::transfer (-0.8), -DiodeLimiter::transfer (0.8), 1e-12);
    check ("limiter small-signal gain", DiodeLimiter::smallSignalGain(), 0.9948, 0.001);

    // The 2x stage, with a straight line for its curve: a pure delay of `delay` samples in the audio band
    {
        Oversampled<identity> stage;
        double worst = 0.0;
        for (int n = 0; n < 4000; ++n)
        {
            const auto x = [] (int i) { return i < 0 ? 0.0 : 0.5 * std::sin (2.0 * pi * 1000.0 * i / 44100.0) + 0.3 * std::sin (2.0 * pi * 9000.0 * i / 44100.0); };
            const double y = stage.process (x (n));
            if (n > 100)
                worst = std::max (worst, std::abs (y - x (n - Oversampled<identity>::delay)));
        }
        checkRange ("2x stage: error against the input 15 samples back", worst, 0.0, 2e-4);
        check ("2x stage gain at 14 kHz, 44.1 kHz (dB)", 10.0 * std::log10 (Oversampled<identity>::response (14000.0, 44100.0)), 0.0, 0.002);
        checkRange ("2x stage gain at 30 kHz on the 2x side (dB)", 10.0 * std::log10 (Oversampled<identity>::response (30000.0, 44100.0)), -400.0, -70.0);
    }

    // Linear stages at 48 kHz
    {
        Flanger f;
        f.prepare (48000.0, 1);
        const auto flat = [&] (double hz) { return db (std::abs (f.getPreEmphasis().response (hz, 48000.0) * f.getDeEmphasis().response (hz, 48000.0))); };
        check ("pre x de-emphasis at 100 Hz (dB)", flat (100.0), 0.0, 0.1);
        check ("pre x de-emphasis at 1 kHz (dB)", flat (1000.0), -0.08, 0.1);
        check ("pre x de-emphasis at 10 kHz (dB)", flat (10000.0), -0.46, 0.4);
        check ("pre-emphasis shelf at 8 kHz (dB)", db (std::abs (f.getPreEmphasis().response (8000.0, 48000.0))), 14.3, 0.8);
        check ("summer input at 1 kHz (dB)", db (std::abs (f.getSummerInput().response (1000.0, 48000.0))), -4.85, 0.1);
        check ("summer input at 194 Hz, rel. 1 kHz (dB)", db (std::abs (f.getSummerInput().response (194.0, 48000.0) / f.getSummerInput().response (1000.0, 48000.0))), -3.1, 0.3);
        check ("summer input at 10 kHz, rel. 1 kHz (dB)", db (std::abs (f.getSummerInput().response (10000.0, 48000.0) / f.getSummerInput().response (1000.0, 48000.0))), 2.55, 0.3);
    }

    // Controls
    check ("LFO at Rate 1 (Hz)", Flanger::lfoHz (1.0), 1.0 / 0.0810, 0.1);
    check ("LFO at Rate 0 (Hz)", Flanger::lfoHz (0.0), 1.0 / 13.58, 0.002);
    checkRange ("Manual 0, Q8 emitter (V)", Flanger::manualVolts (0.0), 1.8, 2.0);
    checkRange ("Manual 1, Q8 emitter (V)", Flanger::manualVolts (1.0), 7.2, 7.5);

    for (const double manual : { 0.0, 1.0 })
    {
        Flanger f;
        f.setControls (controls (manual, 0.0, 0.5, 0.0));
        f.prepare (48000.0, 1);
        if (manual == 0.0)
            check ("clock at Manual 0 (kHz)", f.getClockHz() / 1000.0, 40.0, 0.05);
        else
            check ("clock at Manual 1 (kHz)", f.getClockHz() / 1000.0, 500.0, 0.5);
    }

    // Out of bypass (reset), the sweep starts at its highest frequency and moves down, at slow and fast rates
    for (const double rateKnob : { 0.3, 1.0 })
    {
        Flanger f;
        f.setControls (controls (0.5, 1.0, rateKnob, 0.0));
        f.prepare (48000.0, 1);

        const double start = f.getClockHz();
        const auto samples = (int) (2.5 * 48000.0 / Flanger::lfoHz (rateKnob));
        double highest = 0.0, after5ms = 0.0;
        float x = 0.0f;
        float* p[] = { &x };

        for (int n = 0; n < samples; ++n)
        {
            f.process (p, 1, 1);
            highest = std::max (highest, f.getClockHz());
            if (n == 240)
                after5ms = f.getClockHz();
        }

        char name[80];
        std::snprintf (name, sizeof name, "Rate %.0f%%: starting clock rel. sweep's highest", 100.0 * rateKnob);
        check (name, start / highest, 1.0, 0.002);
        std::snprintf (name, sizeof name, "Rate %.0f%%: clock falling after 5 ms", 100.0 * rateKnob);
        checkRange (name, after5ms / start, 0.0, 0.99999);
    }

    // Static comb, Resonance 0: the delayed copy and the notches
    const double rate = 48000.0;
    const float amplitude = 0.01f;
    {
        const auto h = run (controls (0.0, 0.0, 0.5, 0.0), impulse (rate, 0.1, amplitude), rate);
        size_t at = (size_t) (0.002 * rate);
        for (size_t i = at; i < (size_t) (0.02 * rate); ++i)
            if (std::abs (h[i]) > std::abs (h[at]))
                at = i;

        checkRange ("wet arrival at Manual 0 (ms)", 1000.0 * (double) at / rate, 6.4, 6.8);

        const auto [high, low] = combExtremes (h, rate, amplitude, 400.0, 3000.0);
        checkRange ("comb peaks, 400 Hz to 3 kHz (dB)", high, 4.0, 7.0);
        checkRange ("comb notches, 400 Hz to 3 kHz (dB)", low, -60.0, -12.0);
    }
    {
        const auto h = run (controls (1.0, 0.0, 0.5, 0.0), impulse (rate, 0.05, amplitude), rate);
        size_t at = (size_t) (0.0003 * rate);
        for (size_t i = at; i < (size_t) (0.005 * rate); ++i)
            if (std::abs (h[i]) > std::abs (h[at]))
                at = i;

        checkRange ("wet arrival at Manual 1 (ms)", 1000.0 * (double) at / rate, 0.5, 0.8);
    }

    // The notches don't move with the sample rate (they're 156 Hz apart at 6.4 ms, so search one spacing)
    {
        double at44 = 0.0, at96 = 0.0;
        combExtremes (run (controls (0.0, 0.0, 0.5, 0.0), impulse (44100.0, 0.1, amplitude), 44100.0), 44100.0, amplitude, 1000.0, 1150.0, &at44, 0.5);
        combExtremes (run (controls (0.0, 0.0, 0.5, 0.0), impulse (96000.0, 0.1, amplitude), 96000.0), 96000.0, amplitude, 1000.0, 1150.0, &at96, 0.5);
        check ("notch near 1 kHz, 96 kHz minus 44.1 kHz (Hz)", at96 - at44, 0.0, 3.0);
    }

    // VR5: the loop is on the edge of oscillation at Manual 0, Depth 0, Resonance 1
    {
        Flanger f;
        f.prepare (rate, 1);
        std::printf ("     R10 + VR5 from the calibration: %.1f k\n", f.getSeriesResistance() / 1000.0);

        double peakSlow = 0.0, peakFast = 0.0;
        for (double hz = 50.0; hz < 20000.0; hz *= 1.002)
        {
            peakSlow = std::max (peakSlow, f.loopGain (hz, 40e3, 1.0));
            peakFast = std::max (peakFast, f.loopGain (hz, 500e3, 1.0));
        }

        check ("loop gain peak at 40 kHz clock", peakSlow, 1.0, 1e-3);
        checkRange ("loop gain peak at 500 kHz clock (dB)", db (peakFast), 0.05, 2.0);

        const auto full = run (controls (0.0, 0.0, 0.5, 1.0), impulse (rate, 2.0, amplitude), rate);
        const double change = db (rms (full, 1.5, 1.9, rate) / rms (full, 0.3, 0.7, rate));
        checkRange ("Resonance 1: change over 1.2 s (dB)", change, -10.0, 1.0);

        const auto lower = run (controls (0.0, 0.0, 0.5, 0.7), impulse (rate, 2.0, amplitude), rate);
        checkRange ("Resonance 0.7: change over 1.2 s (dB)", db (rms (lower, 1.5, 1.9, rate) / rms (lower, 0.3, 0.7, rate)), -1000.0, -20.0);
    }

    // An intermediate Resonance rings down as its loop gain says: at the position where the loop's
    // peak gain is 0.9, the ring loses 20 log10 (0.9) dB each time round (6.4 ms at Manual 0)
    {
        Flanger f;
        f.prepare (rate, 1);
        const auto peakGain = [&] (double resonance)
        {
            double peak = 0.0;
            for (double hz = 50.0; hz < 20000.0; hz *= 1.002)
                peak = std::max (peak, f.loopGain (hz, 40e3, resonance));
            return peak;
        };

        double low = 0.0, high = 1.0;
        for (int i = 0; i < 40; ++i)
            (peakGain (0.5 * (low + high)) < 0.9 ? low : high) = 0.5 * (low + high);
        const double resonance = 0.5 * (low + high);
        std::printf ("     Resonance for a loop gain of 0.9: %.1f%%\n", 100.0 * resonance);

        // Late in the ring, where the loop's peak dominates (the old double-counted wiper made it
        // about 77 dB/s faster)
        const auto ring = run (controls (0.0, 0.0, 0.5, resonance), impulse (rate, 0.7, amplitude), rate);
        const double perSecond = db (rms (ring, 0.55, 0.6, rate) / rms (ring, 0.3, 0.35, rate)) / 0.25;
        const double expected = db (0.9) / (256.0 / 40e3);
        check ("Resonance at loop gain 0.9: decay (dB/s)", perSecond, expected, 10.0);
    }

    // Shorter delays self-oscillate at full Resonance, bounded by the limiter
    {
        const auto x = run (controls (1.0, 0.0, 0.5, 1.0), impulse (rate, 4.0, 1e-4f), rate);
        double peak = 0.0;
        for (auto v : x)
            peak = std::max (peak, (double) std::abs (v));

        checkRange ("self-oscillation level, last 0.5 s (dBFS)", db (rms (x, 3.5, 4.0, rate)), -40.0, 0.0);
        checkRange ("self-oscillation peak (FS)", peak, 0.0, 2.0);
    }

    // A hot input clips the limiter hard. At 44.1 kHz a 5 kHz tone's 9th harmonic (45 kHz) would
    // fold to 900 Hz; with the limiter at 2x it's gone (it was -28 dB at the host rate)
    for (const double level : { 0.5, 1.0 })
    {
        std::vector<float> x ((size_t) (44100.0 * 1.0));
        for (size_t n = 0; n < x.size(); ++n)
            x[n] = (float) (level * std::sin (2.0 * pi * 5000.0 * (double) n / 44100.0));
        const auto y = run (controls (0.0, 0.0, 0.5, 0.85), x, 44100.0);
        char name[96];
        std::snprintf (name, sizeof name, "flanger: 5 kHz at %.0f dBFS, folded to 900 Hz (dB)", db (level));
        checkRange (name, db (toneLevel (y, 0.4, 0.9, 900.0, 44100.0) / toneLevel (y, 0.4, 0.9, 5000.0, 44100.0)), -200.0, -55.0);
    }

    // Finite and bounded under a full fast sweep, full-scale noise, hot input and noise on
    for (const double sr : { 32000.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::vector<float> noise ((size_t) (sr * 1.5));
        uint32_t state = 12345;
        for (auto& v : noise)
        {
            state ^= state << 13; state ^= state >> 17; state ^= state << 5;
            v = (float) (state * (2.0 / 4294967296.0) - 1.0);
        }

        const auto y = run (controls (0.5, 1.0, 1.0, 1.0, 12.0, true), noise, sr, 2);
        double peak = 0.0;
        bool finite = true;
        for (auto v : y)
        {
            finite = finite && std::isfinite (v);
            peak = std::max (peak, (double) std::abs (v));
        }

        char name[64];
        std::snprintf (name, sizeof name, "finite and bounded at %.0f Hz (peak FS)", sr);
        checkRange (name, finite ? peak : 1e9, 0.0, 8.0);
    }

    // BBD noise: about the pedal's -95 dBm (-92 dBFS here) at Manual 0 and Noise 0 dB, whatever Drive
    {
        const auto at0 = run (controls (0.0, 0.0, 0.5, 0.0, 0.0, true), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        const auto atLow = run (controls (0.0, 0.0, 0.5, 0.0, -18.0, true), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        checkRange ("BBD noise at Manual 0 (dBFS rms)", db (rms (at0, 1.0, 2.0, rate)), -95.0, -89.0);
        check ("BBD noise, Drive -18 dB rel. 0 dB (dB)", db (rms (atLow, 1.0, 2.0, rate) / rms (at0, 1.0, 2.0, rate)), 0.0, 0.5);
    }

    // Silence in, silence out, with noise off
    {
        const auto y = run (controls (0.3, 0.7, 0.6, 0.9), std::vector<float> (48000, 0.0f), rate, 2);
        double peak = 0.0;
        for (auto v : y)
            peak = std::max (peak, (double) std::abs (v));

        check ("silence in, silence out", peak, 0.0, 0.0);
    }

    //==============================================================================
    // Chorus
    check ("chorus LFO at Rate 0 (s)", 1.0 / Chorus::lfoHz (0.0), 3.0, 0.01);
    check ("chorus LFO at Rate 1 (ms)", 1000.0 / Chorus::lfoHz (1.0), 272.7, 1.0);
    // Clock from the oscillator's components (C25, R40, D12 and the divider), halved by the MN3102
    check ("chorus clock at the centre (kHz)", Chorus::clockForWiper (Chorus::wiperForLfo (1.0, 0.0), 0.0) / 1000.0, 111.8, 0.5);
    check ("chorus clock at full depth, LFO low (kHz)", Chorus::clockForWiper (Chorus::wiperForLfo (-1.0, 1.0), 1.0) / 1000.0, 89.0, 0.7);
    check ("chorus clock at full depth, LFO high (kHz)", Chorus::clockForWiper (Chorus::wiperForLfo (1.0, 1.0), 1.0) / 1000.0, 124.6, 0.7);
    check ("chorus clock at Depth 50%, LFO low (kHz)", Chorus::clockForWiper (Chorus::wiperForLfo (-1.0, 0.5), 0.5) / 1000.0, 98.0, 0.7);
    check ("chorus clock at Depth 50%, LFO high (kHz)", Chorus::clockForWiper (Chorus::wiperForLfo (1.0, 0.5), 0.5) / 1000.0, 117.3, 0.7);
    {
        Chorus c;
        c.setControls (chorusControls (0.3, 0.0, 0));
        c.prepare (48000.0, 2);
        check ("chorus delay at Depth 0 (ms)", 1000.0 * c.getDelaySeconds(), 4.58, 0.03);
    }

    // Mode I: A = dry + wet, B = dry - wet; Mode II: A = wet only, B = dry only
    {
        const auto amp = amplitude;
        const auto modeI = runChorus (chorusControls (0.3, 0.0, 0), impulse (rate, 0.05, amp), rate);
        const auto modeII = runChorus (chorusControls (0.3, 0.0, 1), impulse (rate, 0.05, amp), rate);
        const auto from = (size_t) (0.0035 * rate), to = (size_t) (0.007 * rate);

        const auto atA = strongestAfter (modeI[0], from, to);
        checkRange ("Mode I: wet arrival on A (ms)", 1000.0 * (double) atA / rate, 4.55, 5.1);
        checkRange ("Mode I: dry on A, first sample", modeI[0][0] / amp, 0.5, 1.5);
        checkRange ("Mode I: dry on B, first sample", modeI[1][0] / amp, 0.5, 1.5);
        checkRange ("Mode I: wet on A is positive", modeI[0][atA] / amp, 0.05, 2.0);
        checkRange ("Mode I: wet on B is inverted", modeI[1][atA] / modeI[0][atA], -1.05, -0.95);

        checkRange ("Mode II: no dry on A (first sample)", std::abs (modeII[0][0] / amp), 0.0, 1e-6);
        checkRange ("Mode II: wet on A, same as Mode I's", modeII[0][atA] / modeI[0][atA], 0.99, 1.01);
        checkRange ("Mode II: dry on B (first sample)", modeII[1][0] / modeI[1][0], 0.99, 1.01);
        double wetOnB = 0.0;
        for (size_t i = from; i < to; ++i)
            wetOnB = std::max (wetOnB, (double) std::abs (modeII[1][i]));
        checkRange ("Mode II: no wet on B", wetOnB / std::abs (modeI[0][atA]), 0.0, 0.01);

        // Width blends B toward A: at 0, A on both sides; halfway in Mode I, B has no wet
        const auto narrowI = runChorus (chorusControls (0.3, 0.0, 0, 0.0, 0.0, 0.0), impulse (rate, 0.05, amp), rate);
        const auto narrowII = runChorus (chorusControls (0.3, 0.0, 1, 0.0, 0.0, 0.0), impulse (rate, 0.05, amp), rate);
        const auto halfI = runChorus (chorusControls (0.3, 0.0, 0, 0.0, 0.0, 0.5), impulse (rate, 0.05, amp), rate);
        double differenceI = 0.0, differenceII = 0.0, wetOnHalfB = 0.0;
        for (size_t i = 0; i < narrowI[0].size(); ++i)
        {
            differenceI = std::max (differenceI, (double) std::abs (narrowI[1][i] - narrowI[0][i]));
            differenceII = std::max (differenceII, (double) std::abs (narrowII[1][i] - narrowII[0][i]));
        }
        for (size_t i = from; i < to; ++i)
            wetOnHalfB = std::max (wetOnHalfB, (double) std::abs (halfI[1][i]));
        checkRange ("Width 0, Mode I: B is A", differenceI / amp, 0.0, 1e-6);
        checkRange ("Width 0, Mode II: B is A", differenceII / amp, 0.0, 1e-6);
        checkRange ("Width 0: A unchanged", narrowI[0][atA] / modeI[0][atA], 0.999, 1.001);
        checkRange ("Width 50%, Mode I: no wet on B", wetOnHalfB / std::abs (modeI[0][atA]), 0.0, 0.01);
    }

    // The sweep starts at its highest clock and falls
    {
        Chorus c;
        c.setControls (chorusControls (0.5, 1.0, 0));
        c.prepare (48000.0, 1);
        const double start = c.getClockHz();
        float x = 0.0f;
        float* p[] = { &x };
        double highest = 0.0, after5ms = 0.0;
        for (int n = 0; n < 48000; ++n)
        {
            c.process (p, 1, 1);
            highest = std::max (highest, c.getClockHz());
            if (n == 240)
                after5ms = c.getClockHz();
        }

        check ("chorus: starting clock rel. sweep's highest", start / highest, 1.0, 0.002);
        checkRange ("chorus: clock falling after 5 ms", after5ms / start, 0.0, 0.99999);
    }

    // Pitch swing, from how fast the delay changes, as the circuit gives it
    {
        const auto peakCents = [] (double rate, double depth)
        {
            Chorus c;
            c.setControls (chorusControls (rate, depth, 0));
            c.prepare (48000.0, 1);
            float x = 0.0f;
            float* p[] = { &x };
            double previous = c.getDelaySeconds(), steepest = 0.0;
            for (int n = 0; n < 4 * 48000; ++n)
            {
                c.process (p, 1, 1);
                const double delay = c.getDelaySeconds();
                if (n > 48000)
                    steepest = std::max (steepest, std::abs (delay - previous) * 48000.0);
                previous = delay;
            }
            return 1200.0 * std::log2 (1.0 + steepest);
        };

        checkRange ("chorus pitch swing, Rate 30% Depth 50% (cents)", peakCents (0.3, 0.5), 2.0, 8.0);
        checkRange ("chorus pitch swing, Rate 0 Depth 100% (cents)", peakCents (0.0, 1.0), 1.0, 5.0);
        checkRange ("chorus pitch swing, Rate 100% Depth 100% (cents)", peakCents (1.0, 1.0), 12.0, 50.0);
    }

    // Noise about -95 dBm (-91 dBFS) at Noise 0 dB, whatever Drive; silence otherwise
    {
        const auto at0 = runChorus (chorusControls (0.3, 0.0, 0, 0.0, true), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        const auto atLow = runChorus (chorusControls (0.3, 0.0, 0, -18.0, true), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        checkRange ("chorus noise (dBFS rms)", db (rms (at0[0], 1.0, 2.0, rate)), -94.0, -88.0);
        check ("chorus noise, Drive -18 dB rel. 0 dB (dB)", db (rms (atLow[0], 1.0, 2.0, rate) / rms (at0[0], 1.0, 2.0, rate)), 0.0, 0.5);

        const auto atMinus20 = runChorus (chorusControls (0.3, 0.0, 0, 0.0, 0.1), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        check ("chorus noise, Noise -20 dB rel. 0 dB (dB)", db (rms (atMinus20[0], 1.0, 2.0, rate) / rms (at0[0], 1.0, 2.0, rate)), -20.0, 0.5);

        const auto quiet = runChorus (chorusControls (0.7, 0.8, 0), std::vector<float> (48000, 0.0f), rate);
        double peak = 0.0;
        for (const auto& b : quiet)
            for (auto v : b)
                peak = std::max (peak, (double) std::abs (v));
        check ("chorus: silence in, silence out", peak, 0.0, 0.0);
    }

    // Finite and bounded under a full fast sweep and full-scale noise
    for (const double sr : { 44100.0, 96000.0, 192000.0 })
    {
        std::vector<float> noise ((size_t) (sr * 1.0));
        uint32_t state = 777;
        for (auto& v : noise)
        {
            state ^= state << 13; state ^= state >> 17; state ^= state << 5;
            v = (float) (state * (2.0 / 4294967296.0) - 1.0);
        }

        const auto y = runChorus (chorusControls (1.0, 1.0, 0, 12.0, true), noise, sr);
        double peak = 0.0;
        bool finite = true;
        for (const auto& b : y)
            for (auto v : b)
            {
                finite = finite && std::isfinite (v);
                peak = std::max (peak, (double) std::abs (v));
            }

        char name[64];
        std::snprintf (name, sizeof name, "chorus finite and bounded at %.0f Hz (peak FS)", sr);
        checkRange (name, finite ? peak : 1e9, 0.0, 8.0);
    }

    //==============================================================================
    // Analog delay
    check ("delay clock at Repeat Rate 0 (Hz)", AnalogDelay::clockForRate (0.0), 6849.3, 1.0);
    check ("delay at Repeat Rate 0 (ms)", 1000.0 * AnalogDelay::delaySecondsForRate (0.0), 299.0, 0.2);
    check ("delay at Repeat Rate 100% (ms)", 1000.0 * AnalogDelay::delaySecondsForRate (1.0), 20.0, 0.05);
    check ("delay at Repeat Rate 50% (ms), VR6 against R47 + VR3", 1000.0 * AnalogDelay::delaySecondsForRate (0.5), 240.7, 0.5);

    // Dry: flat through the pre- and de-emphasis, with Echo off
    for (double hz : { 100.0, 1000.0, 10000.0 })
    {
        const auto x = burst (rate, 1.0, hz, 0.1, 1.0);
        const auto y = runDelay (delayControls (0.5, 0.0, 0.0), x, rate);
        char name[64];
        std::snprintf (name, sizeof name, "delay dry at %.0f Hz, Echo 0 (dB)", hz);
        checkRange (name, db (rms (y, 0.5, 0.9, rate) / rms (x, 0.5, 0.9, rate)), hz > 5000.0 ? -1.5 : -0.5, 0.5);
    }

    // First echo against the dry, 300 Hz at -20 dBFS: the filters' DC loss counted twice by the
    // expander (about -1.1 dB); and the compander as a whole linear, from -20 to -40 dBFS
    {
        const double d = AnalogDelay::delaySecondsForRate (0.8);
        const auto loud = runDelay (delayControls (0.8, 1.0, 0.0), burst (rate, 1.0, 300.0, 0.1, 0.1), rate);
        const auto quiet = runDelay (delayControls (0.8, 1.0, 0.0), burst (rate, 1.0, 300.0, 0.01, 0.1), rate);
        const double dry = rms (loud, 0.03, 0.08, rate), echo = rms (loud, d + 0.03, d + 0.08, rate);
        checkRange ("delay first echo rel. dry, 300 Hz (dB)", db (echo / dry), -2.0, -0.5);
        check ("delay echo, input -20 dB rel. 0 dB (dB)", db (rms (quiet, d + 0.03, d + 0.08, rate) / echo), -20.0, 1.0);
        checkRange ("delay: nothing before the echo", db (rms (loud, 0.12, d - 0.005, rate) / dry), -400.0, -40.0);
    }

    // Intensity: repeats decay at 50%, die out at 60%; at full Intensity the 1.6 kHz hump
    // between compressor and expander runs away, bounded by the chip and the NE570
    {
        const double d = AnalogDelay::delaySecondsForRate (0.8);
        const auto half = runDelay (delayControls (0.8, 1.0, 0.5), burst (rate, 1.0, 300.0, 0.1, 0.1), rate);
        checkRange ("delay repeat 2 rel. 1 at Intensity 50% (dB)",
                    db (rms (half, 2 * d + 0.03, 2 * d + 0.08, rate) / rms (half, d + 0.03, d + 0.08, rate)), -14.0, -9.0);

        const auto sixty = runDelay (delayControls (0.8, 1.0, 0.6), burst (rate, 12.0, 300.0, 0.1, 0.1), rate);
        checkRange ("delay at Intensity 60%, after 12 s (dBFS)", db (rms (sixty, 11.0, 11.9, rate)), -400.0, -100.0);

        const auto full = runDelay (delayControls (0.8, 1.0, 1.0), burst (rate, 12.0, 300.0, 0.1, 0.1), rate);
        checkRange ("delay at Intensity 100%, after 12 s (dBFS)", db (rms (full, 11.0, 11.9, rate)), -20.0, 0.0);
    }

    // Turning Drive doesn't make the echoes already on their way jump: they're compensated by
    // the Drive they went in with
    {
        AnalogDelay d;
        DelayControls k = delayControls (0.6, 1.0, 0.4);
        d.setControls (k);
        d.prepare (rate, 1);
        std::vector<float> x ((size_t) (rate * 2.0));
        for (size_t n = 0; n < x.size(); ++n)
            x[n] = (float) (0.1 * std::sin (2.0 * pi * 300.0 * (double) n / rate));

        for (size_t position = 0; position < x.size(); position += 256)
        {
            if (position >= (size_t) rate)
            {
                k.driveDb = -12.0;
                d.setControls (k);
            }

            float* pointers[] = { x.data() + position };
            d.process (pointers, 1, (int) std::min<size_t> (x.size() - position, 256));
        }

        const double before = rms (x, 0.8, 0.95, rate);
        double worst = 0.0;
        for (double t = 1.0; t < 1.9; t += 0.05)
            worst = std::max (worst, std::abs (db (rms (x, t, t + 0.05, rate) / before)));
        checkRange ("delay: Drive 0 to -12 dB, largest level change after (dB)", worst, 0.0, 1.0);
    }

    // Smooth (Curve's image filter). At the longest delay the clock is 6.85 kHz, so a 1.4 kHz echo
    // carries an image at 5.45 kHz: about -37 dB through the pedal's own filters, removed with
    // Smooth on. The echo itself is unchanged, and at the shortest delay Smooth does nothing
    {
        const auto toneIn = [&] (const std::vector<float>& y, double from, double to, double hz)
        {
            const auto a = (size_t) (from * rate), b = (size_t) (to * rate);
            Complex sum = 0.0;
            for (size_t n = a; n < b; ++n)
            {
                const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) (n - a) / (double) (b - a));
                sum += w * (double) y[n] * std::polar (1.0, -2.0 * pi * hz * (double) n / rate);
            }
            return std::abs (sum);
        };

        const auto smooth = [] (DelayControls c) { c.imageFilter = 1.0; return c; };
        const double d = AnalogDelay::delaySecondsForRate (0.0), image = AnalogDelay::clockForRate (0.0) - 1400.0;
        const auto x = burst (rate, 1.0, 1400.0, 0.1, 0.1);
        const auto off = runDelay (delayControls (0.0, 1.0, 0.0), x, rate);
        const auto on = runDelay (smooth (delayControls (0.0, 1.0, 0.0)), x, rate);
        checkRange ("delay image of 1.4 kHz at 5.45 kHz, Smooth off (dB)",
                    db (toneIn (off, d + 0.02, d + 0.09, image) / toneIn (off, d + 0.02, d + 0.09, 1400.0)), -45.0, -28.0);
        checkRange ("delay image of 1.4 kHz at 5.45 kHz, Smooth on (dB)",
                    db (toneIn (on, d + 0.02, d + 0.09, image) / toneIn (on, d + 0.02, d + 0.09, 1400.0)), -200.0, -70.0);

        for (const double r : { 0.0, 1.0 })
            for (const double hz : { 1000.0, 2500.0 })
            {
                if (r > 0.5 && hz > 2000.0)
                    continue;

                // A burst that ends before its echo starts, so the echo is measured alone
                const double dr = AnalogDelay::delaySecondsForRate (r), length = std::min (0.1, 0.75 * dr);
                const auto y = burst (rate, 1.0, hz, 0.1, length);
                const auto a = runDelay (delayControls (r, 1.0, 0.0), y, rate);
                const auto b = runDelay (smooth (delayControls (r, 1.0, 0.0)), y, rate);
                const double from = dr + 0.25 * length, to = dr + 0.9 * length;
                char name[96];
                std::snprintf (name, sizeof name, "delay echo at %.0f Hz, Repeat Rate %.0f%%, Smooth on rel. off (dB)", hz, 100.0 * r);
                check (name, db (rms (b, from, to, rate) / rms (a, from, to, rate)), 0.0, r > 0.5 ? 0.05 : 0.3);
            }
    }

    // Noise: the expander shuts the chip's hiss down with nothing playing; silence otherwise
    {
        const auto idle = runDelay (delayControls (0.5, 1.0, 0.3, 0.0, 1.0), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        checkRange ("delay idle noise, Noise 0 dB (dBFS rms)", db (rms (idle, 1.0, 2.0, rate)), -400.0, -100.0);
        const auto quiet = runDelay (delayControls (0.5, 1.0, 0.5), std::vector<float> ((size_t) rate, 0.0f), rate);
        double peak = 0.0;
        for (auto v : quiet)
            peak = std::max (peak, (double) std::abs (v));
        check ("delay: silence in, silence out", peak, 0.0, 0.0);
    }

    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        std::vector<float> noise ((size_t) (sr * 2.0));
        uint32_t state = 4242;
        for (auto& v : noise)
        {
            state ^= state << 13; state ^= state >> 17; state ^= state << 5;
            v = (float) (state * (2.0 / 4294967296.0) - 1.0);
        }

        const auto y = runDelay (delayControls (1.0, 1.0, 1.0, 12.0, 1.0), noise, sr);
        double peak = 0.0;
        bool finite = true;
        for (auto v : y)
        {
            finite = finite && std::isfinite (v);
            peak = std::max (peak, (double) std::abs (v));
        }

        char name[64];
        std::snprintf (name, sizeof name, "delay finite and bounded at %.0f Hz (peak FS)", sr);
        checkRange (name, finite ? peak : 1e9, 0.0, 8.0);
    }

    //==============================================================================
    // Vibrato
    {
        const auto runVibrato = [] (const VibratoControls& c, std::vector<float> x, double sr, Vibrato* v = nullptr)
        {
            Vibrato local;
            auto& vib = v != nullptr ? *v : local;
            vib.setControls (c);
            vib.prepare (sr, 1);
            for (size_t i = 0; i < x.size(); i += 256)
            {
                float* p[] = { x.data() + i };
                vib.process (p, 1, (int) std::min<size_t> (256, x.size() - i));
            }
            return x;
        };
        const auto vibratoControls = [] (double rate, double depth, double rise, double driveDb = 0.0, double noise = 0.0)
        {
            VibratoControls c;
            c.rate = rate; c.depth = depth; c.riseTime = rise; c.driveDb = driveDb; c.noise = noise;
            return c;
        };

        checkRange ("vibrato R32 + VR4 from the calibration (k)", Vibrato::chargeResistance() / 1000.0, 47.0, 517.0);
        check ("vibrato clock with the effect off (kHz)", Vibrato::effectOffClockHz() / 1000.0, 120.48, 0.05);
        check ("vibrato LFO at Rate 0 (Hz), documented 2", Vibrato::lfoHz (0.0), 2.17, 0.02);
        check ("vibrato LFO at Rate 1 (Hz), documented 15", Vibrato::lfoHz (1.0), 14.29, 0.02);

        // The running circuit: its frequency against the formula, and its level
        for (const double rate : { 0.0, 0.5, 1.0 })
        {
            const double sr = 48000.0;
            Vibrato v;
            v.setControls (vibratoControls (rate, 0.5, 0.0));
            v.prepare (sr, 1);
            float sample = 0.0f;
            float* p[] = { &sample };
            double previous = 0.0, low = 0.0, high = 0.0;
            std::vector<int> rising;
            for (int i = 0; i < (int) (sr * 5.0); ++i)
            {
                sample = 0.0f;
                v.process (p, 1, 1);
                const double l = v.getLfoVolts();
                if (i > (int) (sr * 2.0))
                {
                    if (previous < 0.0 && l >= 0.0)
                        rising.push_back (i);
                    low = std::min (low, l);
                    high = std::max (high, l);
                }
                previous = l;
            }

            const double hz = (double) (rising.size() - 1) / ((rising.back() - rising.front()) / sr);
            char name[96];
            std::snprintf (name, sizeof name, "vibrato running LFO at Rate %.0f%% rel. formula", 100.0 * rate);
            check (name, hz / Vibrato::lfoHz (rate), 1.0, 0.012);
            std::snprintf (name, sizeof name, "vibrato LFO level at Rate %.0f%% (V peak)", 100.0 * rate);
            checkRange (name, 0.5 * (high - low), 2.3, 2.45);
        }

        // The clock's sweep, and how long the depth takes to come up after switching on
        const auto sweep = [&] (double rate, double depth, double rise, double from, double to)
        {
            const double sr = 48000.0;
            Vibrato v;
            v.setControls (vibratoControls (rate, depth, rise));
            v.prepare (sr, 1);
            std::vector<float> x (64, 0.0f);
            double low = 1e12, high = 0.0;
            for (int i = 0; i < (int) (to * sr); i += 64)
            {
                float* p[] = { x.data() };
                v.process (p, 1, 64);
                if (i >= (int) (from * sr))
                {
                    low = std::min (low, v.getClockHz());
                    high = std::max (high, v.getClockHz());
                }
            }
            return std::pair<double, double> { low, high };
        };

        {
            const auto [low, high] = sweep (0.5, 0.0, 0.0, 1.0, 2.0);
            check ("vibrato: Depth 0 doesn't move the clock (kHz)", (high - low) / 1000.0, 0.0, 0.01);
            const auto [halfLow, halfHigh] = sweep (0.0, 0.5, 0.0, 1.0, 3.0);
            checkRange ("vibrato clock, Depth 50%, lowest (kHz)", halfLow / 1000.0, 85.0, 105.0);
            checkRange ("vibrato clock, Depth 50%, highest (kHz)", halfHigh / 1000.0, 150.0, 200.0);
        }
        {
            const auto full = sweep (1.0, 1.0, 0.0, 6.0, 7.0);
            const auto quick = sweep (1.0, 1.0, 0.0, 0.3, 0.5);
            check ("vibrato: Rise Time 0, sweep at 0.3 s rel. settled", (quick.second - quick.first) / (full.second - full.first), 1.0, 0.1);
            const auto early = sweep (1.0, 1.0, 1.0, 0.9, 1.1);
            const auto late = sweep (1.0, 1.0, 1.0, 4.0, 4.2);
            checkRange ("vibrato: Rise Time 100%, sweep at 1 s rel. settled", (early.second - early.first) / (full.second - full.first), 0.0, 0.5);
            checkRange ("vibrato: Rise Time 100%, sweep at 4 s rel. settled", (late.second - late.first) / (full.second - full.first), 0.8, 1.05);
        }

        // With Depth at 0 the circuit is flat (the emphasis cancels), and wet only
        for (const auto [hz, expected] : { std::pair { 1000.0, -0.6 }, std::pair { 10000.0, 0.2 } })
        {
            const double sr = 48000.0;
            std::vector<float> x ((size_t) sr);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = (float) (0.1 * std::sin (2.0 * pi * hz * (double) i / sr));
            const auto y = runVibrato (vibratoControls (0.5, 0.0, 0.0), x, sr);
            char name[96];
            std::snprintf (name, sizeof name, "vibrato at Depth 0, %.0f Hz (dB)", hz);
            check (name, db (rms (y, 0.5, 1.0, sr) / rms (x, 0.5, 1.0, sr)), expected, 0.5);
        }

        {
            const auto y = runVibrato (vibratoControls (1.0, 1.0, 0.0), std::vector<float> (48000, 0.0f), 48000.0);
            double peak = 0.0;
            for (auto v : y)
                peak = std::max (peak, (double) std::abs (v));
            check ("vibrato: silence in, silence out", peak, 0.0, 0.0);
        }

        for (double sr : { 32000.0, 44100.0, 96000.0, 192000.0 })
        {
            std::vector<float> noise ((size_t) (sr * 1.5));
            uint32_t state = 777;
            for (auto& v : noise)
            {
                state ^= state << 13; state ^= state >> 17; state ^= state << 5;
                v = (float) (state * (2.0 / 4294967296.0) - 1.0);
            }

            const auto y = runVibrato (vibratoControls (1.0, 1.0, 0.0, 12.0, 1.0), noise, sr);
            double peak = 0.0;
            bool finite = true;
            for (auto v : y)
            {
                finite = finite && std::isfinite (v);
                peak = std::max (peak, (double) std::abs (v));
            }

            char name[64];
            std::snprintf (name, sizeof name, "vibrato finite and bounded at %.0f Hz (peak FS)", sr);
            checkRange (name, finite ? peak : 1e9, 0.0, 4.0);
        }
    }

    //==============================================================================
    // Bass chorus
    // LFO: RATE and R31 divide the Schmitt trigger's square into R32 and C19; the pot's own resistance
    // adds to R32
    check ("bass LFO at Rate 0 (Hz)", BassChorus::lfoHz (0.0), (10.0 / 110.0) * (1e6 / (1e6 + 10e3 * 100e3 / 110e3)) / (4.0 * (33.0 / 47.0) * 0.1), 1e-6);
    check ("bass LFO at Rate 1 (Hz)", BassChorus::lfoHz (1.0), 1.0 / (4.0 * (33.0 / 47.0) * 0.1), 1e-6);
    checkRange ("bass LFO at Rate 50% (Hz)", BassChorus::lfoHz (0.5), 1.85, 1.95);

    // The same clock oscillator as the chorus, from a triangle 2.1 V each way about 4.5 V
    check ("bass triangle's swing (V)", BassChorus::wiperForLfo (1.0, 1.0) - 4.5, 3.0 * 33.0 / 47.0, 1e-9);
    check ("bass clock at the centre (kHz)", Chorus::clockForWiper (BassChorus::wiperForLfo (0.0, 1.0), 1.0) / 1000.0, 111.8, 0.5);
    check ("bass clock at full depth, LFO low (kHz)", Chorus::clockForWiper (BassChorus::wiperForLfo (-1.0, 1.0), 1.0) / 1000.0, 94.0, 0.7);
    check ("bass clock at full depth, LFO high (kHz)", Chorus::clockForWiper (BassChorus::wiperForLfo (1.0, 1.0), 1.0) / 1000.0, 144.3, 0.7);

    // E.LEVEL: 47k / (47k + VR4) against the dry, and C14's corner into R20 || (R22 + VR4)
    check ("bass E.Level 0: wet (dB)", db (BassChorus::wetGainFor (0.0)), db (47.0 / 297.0), 1e-9);
    check ("bass E.Level 1: wet (dB)", db (BassChorus::wetGainFor (1.0)), 0.0, 1e-9);
    check ("bass E.Level 50%: wet (dB)", db (BassChorus::wetGainFor (0.5)), db (47.0 / (47.0 + 250.0 * 0.15)), 1e-9);
    check ("bass E.Level 0: wet coupling (Hz)", BassChorus::couplingHz (0.0), 1.0 / (2.0 * pi * 12e-9 * (1e6 * 297e3 / 1297e3)), 1e-6);
    check ("bass E.Level 1: wet coupling (Hz)", BassChorus::couplingHz (1.0), 1.0 / (2.0 * pi * 12e-9 * (1e6 * 47e3 / 1047e3)), 1e-6);

    // Low Filter: the factored sections against the nodal equations, its corners, and its Q
    {
        double worst = 0.0;
        for (double knob : { 0.0, 0.2, 0.5, 0.8, 1.0 })
            for (double hz = 5.0; hz < 20000.0; hz *= 1.3)
                worst = std::max (worst, std::abs (db (std::abs (BassChorus::lowFilterResponse (knob, hz)))
                                                   - db (std::abs (lowFilterNodal (knob, hz)))));
        check ("bass Low Filter: sections vs nodal (dB)", worst, 0.0, 1e-6);

        check ("bass Low Filter at 0 (Hz)", BassChorus::lowFilterHz (0.0), 1.0 / (2.0 * pi * 22e-9 * std::sqrt (2.2e3 * 22e3)), 1e-6);
        check ("bass Low Filter at 1 (Hz)", BassChorus::lowFilterHz (1.0), 1.0 / (2.0 * pi * 22e-9 * std::sqrt (102.2e3 * 1022e3)), 1e-6);
        checkRange ("bass Low Filter at 50% (Hz)", BassChorus::lowFilterHz (0.5), 125.0, 140.0);

        // Q = sqrt(Rf/Rg)/3 at every setting: an octave below the corner, about -11 dB
        for (double knob : { 0.0, 0.5, 1.0 })
        {
            const double fc = BassChorus::lowFilterHz (knob);
            char name[64];
            std::snprintf (name, sizeof name, "bass Low Filter %.1f: an octave below (dB)", knob);
            check (name, db (std::abs (lowFilterNodal (knob, fc / 2.0))), -11.0, 0.2);
        }

        // R71 (with C58 into C59 and C60) takes about 1.7 dB off the wet at 5 kHz
        check ("bass Low Filter 1 at 5 kHz (dB)", db (std::abs (BassChorus::lowFilterResponse (1.0, 5000.0))), -1.69, 0.05);
    }

    {
        BassChorus b;
        b.setControls (bassControls (0.3, 0.0, 1.0, 1.0));
        b.prepare (48000.0, 1);
        check ("bass delay at Depth 0 (ms)", 1000.0 * b.getDelaySeconds(), 4.58, 0.03);
    }

    // The whole circuit at Depth 0: the comb shows the wet. With the Low Filter at its top the wet
    // reaches down to C14's corner; at its bottom the lows have no comb. E.Level 0 leaves a shallow comb.
    {
        const auto amp = amplitude;
        const auto open = runBass (bassControls (0.3, 0.0, 1.0, 1.0), impulse (rate, 0.5, amp), rate);
        const auto cut = runBass (bassControls (0.3, 0.0, 1.0, 0.0), impulse (rate, 0.5, amp), rate);
        const auto quietWet = runBass (bassControls (0.3, 0.0, 0.0, 1.0), impulse (rate, 0.5, amp), rate);

        const auto at = strongestAfter (open, (size_t) (0.0035 * rate), (size_t) (0.007 * rate));
        checkRange ("bass: wet arrival (ms)", 1000.0 * (double) at / rate, 4.55, 5.1);
        checkRange ("bass: wet is positive", open[at] / amp, 0.02, 2.0);

        const auto lowsOpen = combExtremes (open, rate, amp, 60.0, 400.0, nullptr, 2.0);
        const auto lowsCut = combExtremes (cut, rate, amp, 60.0, 400.0, nullptr, 2.0);
        checkRange ("bass: comb below 400 Hz, Low Filter 1 (dB)", lowsOpen.first - lowsOpen.second, 6.0, 60.0);
        checkRange ("bass: comb below 400 Hz, Low Filter 0 (dB)", lowsCut.first - lowsCut.second, 0.0, 2.5);

        const auto highsCut = combExtremes (cut, rate, amp, 1500.0, 3000.0, nullptr, 2.0);
        checkRange ("bass: comb at 1.5-3 kHz, Low Filter 0 (dB)", highsCut.first - highsCut.second, 15.0, 80.0);

        // -16 dB of wet: a ripple of (1 + g) / (1 - g), g = 0.158, less the wet's own losses
        const auto highsQuiet = combExtremes (quietWet, rate, amp, 1500.0, 3000.0, nullptr, 2.0);
        checkRange ("bass: comb at 1.5-3 kHz, E.Level 0 (dB)", highsQuiet.first - highsQuiet.second, 1.8, 2.8);
    }

    // MN3007 at 9 V: the datasheet's maximum input, +1.5 dBm (0.92 V rms), gives 2.5% THD
    {
        const double g = BassChorusCircuit::saturationGain, peakVolts = 0.775 * std::pow (10.0, 1.5 / 20.0) * std::sqrt (2.0);
        const int n = 4096;
        Complex h1 = 0.0, h3 = 0.0, h5 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double phase = 2.0 * pi * i / n, y = std::tanh (g * peakVolts * std::sin (phase)) / g;
            h1 += y * std::polar (1.0, -phase);
            h3 += y * std::polar (1.0, -3.0 * phase);
            h5 += y * std::polar (1.0, -5.0 * phase);
        }
        check ("bass BBD THD at +1.5 dBm (%)", 100.0 * std::sqrt (std::norm (h3) + std::norm (h5)) / std::abs (h1), 2.5, 0.1);
    }

    // Noise at 0 dB: the pedal's residual noise, -100 dBm IHF-A (-96 dBFS A-weighted; about -95 dBFS unweighted)
    {
        const auto at0 = runBass (bassControls (0.3, 0.0, 1.0, 1.0, 0.0, 1.0), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        const auto atMinus20 = runBass (bassControls (0.3, 0.0, 1.0, 1.0, 0.0, 0.1), std::vector<float> ((size_t) (rate * 2.0), 0.0f), rate);
        checkRange ("bass noise (dBFS rms)", db (rms (at0, 1.0, 2.0, rate)), -97.0, -93.5);
        check ("bass noise, Noise -20 dB rel. 0 dB (dB)", db (rms (atMinus20, 1.0, 2.0, rate) / rms (at0, 1.0, 2.0, rate)), -20.0, 0.5);
    }

    // It starts at the top of the sweep; silence in, silence out; finite when driven hard
    {
        BassChorus b;
        b.setControls (bassControls (0.5, 1.0, 1.0, 1.0));
        b.prepare (48000.0, 1);
        check ("bass: starting clock (kHz)", b.getClockHz() / 1000.0, 144.3, 0.7);

        const auto quiet = runBass (bassControls (0.7, 0.8, 1.0, 0.5), std::vector<float> (48000, 0.0f), rate);
        double peak = 0.0;
        for (auto v : quiet)
            peak = std::max (peak, (double) std::abs (v));
        check ("bass: silence in, silence out", peak, 0.0, 0.0);

        for (double sr : { 44100.0, 96000.0 })
        {
            std::vector<float> noise ((size_t) sr);
            uint32_t state = 12345;
            for (auto& v : noise)
                v = (float) (0.5 * gaussian (state));

            const auto y = runBass (bassControls (1.0, 1.0, 1.0, 0.0, 12.0, 1.0), noise, sr);
            bool finite = true;
            double top = 0.0;
            for (auto v : y)
            {
                finite = finite && std::isfinite (v);
                top = std::max (top, (double) std::abs (v));
            }

            char name[64];
            std::snprintf (name, sizeof name, "bass finite and bounded at %.0f Hz (peak FS)", sr);
            checkRange (name, finite ? top : 1e9, 0.0, 4.0);
        }
    }

    // The editor's picture of the sweep runs the model's own sweep: it must match a model
    // processing audio at the same rate, sample for sample, over a few seconds
    {
        const auto compare = [] (const char* label, auto model, const auto& controls)
        {
            constexpr double rate = 4000.0, seconds = 3.0;
            constexpr int points = 61;
            const auto preview = previewDelays<std::remove_reference_t<decltype (*model)>> (controls, seconds, points);
            model->setControls (controls);
            model->prepare (rate, 1);
            std::vector<float> silence (1, 0.0f);
            float* channel = silence.data();
            double worst = 0.0;
            const double perPoint = seconds * rate / (points - 1);
            double done = 0.0;
            for (int i = 0; i < points; ++i)
            {
                for (; done < i * perPoint; done += 1.0)
                {
                    silence[0] = 0.0f;
                    model->process (&channel, 1, 1);
                }
                worst = std::max (worst, std::abs (model->getDelaySeconds() - preview[(size_t) i]));
            }
            char name[120];
            std::snprintf (name, sizeof name, "%s preview matches the running model (s)", label);
            check (name, worst, 0.0, 1e-12);
        };

        Controls f;
        f.manual = 0.3;
        f.depth = 0.8;
        f.rate = 0.7;
        compare ("flanger", std::make_unique<Flanger>(), f);
        ChorusControls c;
        c.depth = 0.9;
        c.rate = 0.6;
        compare ("chorus", std::make_unique<Chorus>(), c);
        DelayControls d;
        d.repeatRate = 0.42;
        compare ("analog delay", std::make_unique<AnalogDelay>(), d);
        check ("analog delay preview is Repeat Rate's delay (s)", previewDelays<AnalogDelay> (d, 0.1, 2)[1], AnalogDelay::delaySecondsForRate (0.42), 1e-12);
        // The echoes' picture: echoes a Repeat Rate's delay apart, each quieter and duller
        for (double repeatRate : { 0.0, 0.5, 1.0 })
        {
            DelayControls e;
            e.repeatRate = repeatRate;
            e.intensity = 0.6;
            const double delay = AnalogDelay::delaySecondsForRate (repeatRate);
            const auto echoes = previewEchoes (e);
            const auto& r = echoes.repeats;
            const auto db = [] (double ratio) { return 20.0 * std::log10 (ratio + 1e-9); };
            check ("echo picture: four echoes or more fit", r.size() >= 4 ? 1.0 : 0.0, 1.0, 0.0);
            if (r.size() < 4)
                continue;
            check ("echo picture: the first echo's time (s)", r[0].at, delay, 1e-9);
            check ("echo picture: the third echo's time (s)", r[2].at, 3.0 * delay, 1e-9);
            check ("echo picture: first echo, under the burst (dB)", db (r[0].level / echoes.played), -9.0, 6.0);
            check ("echo picture: second echo, under the first (dB)", db (r[1].level / r[0].level), -6.5, 4.5);
            // Each pass takes some lows and some highs from a sound as dull as a guitar: little change
            check ("echo picture: brightness, third echo against the first", r[2].bright - r[0].bright, 0.0, 0.1);
        }

        VibratoControls v;
        v.depth = 0.7;
        v.rate = 0.4;
        v.riseTime = 0.5;
        compare ("vibrato", std::make_unique<Vibrato>(), v);
        BassChorusControls b;
        b.depth = 0.8;
        b.rate = 0.5;
        compare ("bass chorus", std::make_unique<BassChorus>(), b);
    }

    std::printf (failures == 0 ? "all modulation tests passed\n" : "%d modulation tests FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
