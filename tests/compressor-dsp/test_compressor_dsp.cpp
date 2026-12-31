// Checks the Compressor node's processing: each
// pedal model's quiet gain, held level, timing and response against its circuit; the Optical
// model's calibration targets; the Limiter's ceiling on true peaks and its latency; and for every
// model stability, links and cost.
// Build and run: tests/compressor-dsp/run.sh

#include "../../Source/Plugins/CompressorDsp.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <vector>

using namespace CompressorDsp;
using cd = std::complex<double>;

namespace
{
int failures = 0;
constexpr double rate = 48000.0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-70s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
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

void report (const char* name, double actual)
{
    std::printf ("     %-70s %10.4f\n", name, actual);
}

/** Runs channels through a model in uneven blocks. */
template <typename Model>
void runChannels (Model& model, std::vector<std::vector<float>>& signals)
{
    const int sizes[] = { 64, 512, 37, 256, 1024 };
    const size_t length = signals[0].size();
    std::vector<float*> pointers (signals.size());
    size_t position = 0;
    for (int block = 0; position < length; ++block)
    {
        const auto n = std::min<size_t> (length - position, (size_t) sizes[block % 5]);
        for (size_t c = 0; c < signals.size(); ++c)
            pointers[c] = signals[c].data() + position;
        model.process (pointers.data(), (int) signals.size(), (int) n);
        position += n;
    }
}

template <typename Model>
std::vector<float> run (Model& model, std::vector<float> signal)
{
    std::vector<std::vector<float>> s { std::move (signal) };
    runChannels (model, s);
    return s[0];
}

std::vector<float> sine (double hz, double amplitude, size_t length, size_t start = 0)
{
    std::vector<float> v (length);
    for (size_t n = start; n < v.size(); ++n)
        v[n] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) n / rate));
    return v;
}

/** The complex amplitude at hz over [start, end), relative to amplitude. */
cd phasorAt (const std::vector<float>& out, double hz, double amplitude, size_t start, size_t end)
{
    cd sum = 0.0;
    const size_t cycles = (size_t) ((double) (end - start) * hz / rate);
    end = start + (size_t) ((double) cycles * rate / hz);
    for (size_t n = start; n < end; ++n)
        sum += (double) out[n] * std::polar (1.0, -2.0 * pi * hz * (double) n / rate);
    return 2.0 * sum / (double) (end - start) / amplitude;
}

/** The level at hz over the last quarter, relative to amplitude, in dB. */
double gainDbAt (const std::vector<float>& out, double hz, double amplitude)
{
    return dbOf (std::abs (phasorAt (out, hz, amplitude, out.size() * 3 / 4, out.size())));
}

/** RMS over [start, end) in dB, as a sine's peak (+3 dB). */
double peakDbOver (const std::vector<float>& out, size_t start, size_t end)
{
    double sum = 0.0;
    for (size_t n = start; n < end; ++n)
        sum += (double) out[n] * out[n];
    return 10.0 * std::log10 (std::max (sum / (double) (end - start), 1e-30)) + 3.0103;
}

double thdDb (const std::vector<float>& out, double hz)
{
    const size_t start = out.size() * 3 / 4;
    double power = 0.0;
    for (int h = 2; h <= 9 && hz * h < 0.5 * rate; ++h)
        power += std::norm (phasorAt (out, hz * h, 1.0, start, out.size()));
    return 10.0 * std::log10 (std::max (power, 1e-30)) - dbOf (std::abs (phasorAt (out, hz, 1.0, start, out.size())));
}

/** The true peak, independent of the Limiter's reading (finer grid, no parabola). */
double truePeakOf (const std::vector<float>& x, size_t start)
{
    // The Meter's interpolator (a 48-point Hann-windowed sinc), on a 32x grid. Longer kernels read
    // more near Nyquist, so for full-band material the true peak depends on the reader.
    constexpr int over = 32, half = 24;
    double peak = 0.0;
    for (size_t n = std::max<size_t> (start, half); n + half < x.size(); ++n)
    {
        peak = std::max (peak, (double) std::abs (x[n]));
        for (int p = 1; p < over; ++p)
        {
            const double frac = (double) p / over;
            double sum = 0.0;
            for (int k = -half + 1; k <= half; ++k)
            {
                const double position = (double) k - frac;
                const double window = 0.5 + 0.5 * std::cos (pi * position / half);
                sum += x[n + (size_t) k] * std::sin (pi * position) / (pi * position) * window;
            }
            peak = std::max (peak, std::abs (sum));
        }
    }
    return peak;
}

template <typename Model>
bool allFinite (Model& model, std::vector<float> signal, double& peak)
{
    auto out = run (model, std::move (signal));
    peak = 0.0;
    for (auto v : out)
    {
        if (! std::isfinite (v))
            return false;
        peak = std::max (peak, (double) std::abs (v));
    }
    return true;
}

template <typename Model>
double nsPerSample (Model& model, int channels)
{
    std::vector<std::vector<float>> s ((size_t) channels, sine (440.0, 0.5, (size_t) rate));
    const auto start = std::chrono::steady_clock::now();
    runChannels (model, s);
    const auto elapsed = std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - start).count();
    return elapsed / (rate * channels);
}

}

int main()
{
    //==========================================================================
    std::printf ("OTA\n");
    {
        Ota ota;
        ota.prepare (rate, 1);

        // Quiet gain at 300 Hz (below the emphasis pair) against the circuit: Iabc / 2Vt x 140k x 2/17
        for (double sensitivity : { 0.0, 1.0 })
        {
            OtaControls c; c.sensitivity = sensitivity; c.output = 1.0;
            ota.setControls (c); ota.reset();
            const auto out = run (ota, sine (300.0, 0.0005, (size_t) rate));
            const double potR = Ota::sensitivityOhms (sensitivity);
            const double iabc = Ota::iabcFor (Ota::idleVolts (potR), potR);
            const double expected = dbOf (iabc / (2.0 * thermalVoltage) * OtaCircuit::loadR * 2.0 / 17.0
                                          * Ota::outputTrim() * Ota::outputFraction (1.0));
            char name[96];
            std::snprintf (name, sizeof name, "Quiet gain at Sensitivity %g%%, against the circuit (dB)", 100 * sensitivity);
            checkRange (name, gainDbAt (out, 300.0, 0.0005) - expected, -1.0, 1.0);
            std::snprintf (name, sizeof name, "Quiet gain in the circuit at Sensitivity %g%% (dB, before Output)", 100 * sensitivity);
            report (name, expected - dbOf (Ota::outputTrim() * Ota::outputFraction (1.0)));
        }

        // Held level at Output 50%
        for (double level : { -24.0, -12.0, 0.0 })
        {
            OtaControls c; c.sensitivity = c.output = 0.5; ota.setControls (c); ota.reset();
            const auto out = run (ota, sine (1000.0, gainFor (level), (size_t) (2 * rate)));
            char name[96];
            std::snprintf (name, sizeof name, "Held level for 1 kHz at %g dBFS, Sensitivity and Output 50%% (dBFS)", level);
            report (name, peakDbOver (out, out.size() / 2, out.size()));
            std::snprintf (name, sizeof name, "THD for 1 kHz at %g dBFS (dB)", level);
            report (name, thdDb (out, 1000.0));
        }

        // Release: C8 recovers toward its idle voltage with R13 x C8 = 1.5 s
        {
            OtaControls c; ota.setControls (c); ota.reset();
            auto signal = sine (1000.0, 0.5, (size_t) (6 * rate));
            std::fill (signal.begin() + (long) rate, signal.end(), 0.0f);
            std::vector<double> volts;
            std::vector<std::vector<float>> s { signal };
            for (size_t p = 0; p < signal.size(); p += 480)
            {
                std::vector<std::vector<float>> piece { std::vector<float> (s[0].begin() + (long) p, s[0].begin() + (long) (p + 480)) };
                runChannels (ota, piece);
                volts.push_back (ota.timingVolts());
            }
            const double low = volts[(size_t) (rate / 480)], idle = Ota::idleVolts (Ota::sensitivityOhms (0.5));
            size_t k = (size_t) (rate / 480);
            while (k < volts.size() && volts[k] < low + 0.632 * (idle - low)) ++k;
            report ("C8 when compressing a 1 kHz tone at -6 dBFS (V)", low);
            checkRange ("Release: C8's time constant after the tone stops (s)", (double) (k - (size_t) (rate / 480)) * 480.0 / rate, 1.2, 1.7);
        }
    }

    //==========================================================================
    std::printf ("\nVCA\n");
    {
        Vca vca;
        vca.prepare (rate, 1);

        // Quiet gain against the datasheet's law and the control divider (Level full: 50k / 60k)
        for (double sustain : { 0.0, 1.0 })
        {
            VcaControls c; c.sustain = sustain; c.level = 1.0;
            vca.setControls (c); vca.reset();
            const auto out = run (vca, sine (1000.0, 0.00002, (size_t) rate));
            const double law = Vca::gainDbFor (Vca::sustainVolts (sustain) + VcaCircuit::clampDrop);
            const double expected = law + dbOf (Vca::outputTrim() * Vca::levelFraction (1.0));
            char name[96];
            std::snprintf (name, sizeof name, "Quiet gain at Sustain %g%%, against the VCA's law (dB)", 100 * sustain);
            checkRange (name, gainDbAt (out, 1000.0, 0.00002) - expected, -0.5, 0.5);
            std::snprintf (name, sizeof name, "VCA's quiet gain at Sustain %g%% (dB)", 100 * sustain);
            checkRange (name, law, sustain > 0.5 ? 44.0 : 6.0, sustain > 0.5 ? 49.0 : 10.0);
        }

        for (double level : { -24.0, -12.0, 0.0 })
        {
            VcaControls c; c.sustain = c.level = 0.5; vca.setControls (c); vca.reset();
            const auto out = run (vca, sine (1000.0, gainFor (level), (size_t) (2 * rate)));
            char name[96];
            std::snprintf (name, sizeof name, "Held level for 1 kHz at %g dBFS, all 50%% (dBFS)", level);
            checkRange (name, peakDbOver (out, out.size() / 2, out.size()), -22.0, -18.0);
        }

        // The detector holds bass and treble alike (clamped, it sees the peak-to-peak swing); only
        // the Level coupling's 56 Hz high-pass takes a little off 100 Hz
        {
            double held[2];
            int i = 0;
            for (double hz : { 100.0, 1000.0 })
            {
                VcaControls c; c.sustain = c.level = 0.5; vca.setControls (c); vca.reset();
                const auto out = run (vca, sine (hz, gainFor (-12.0), (size_t) (2 * rate)));
                held[i++] = peakDbOver (out, out.size() / 2, out.size());
            }
            checkRange ("Held level, 100 Hz against 1 kHz (dB)", held[0] - held[1], -2.0, 0.5);
        }

        // Attack sets C8's recharge: R2 + VR3 against C8, 0.10 s fully up, 1.28 s fully down
        for (double attack : { 1.0, 0.0 })
        {
            VcaControls c; c.attack = attack; c.sustain = 0.5; vca.setControls (c); vca.reset();
            auto signal = sine (1000.0, 0.5, (size_t) (8 * rate));
            std::fill (signal.begin() + (long) rate, signal.end(), 0.0f);
            std::vector<double> volts;
            for (size_t p = 0; p < signal.size(); p += 240)
            {
                std::vector<std::vector<float>> piece { std::vector<float> (signal.begin() + (long) p, signal.begin() + (long) (p + 240)) };
                runChannels (vca, piece);
                volts.push_back (vca.timingVolts());
            }
            const size_t stop = (size_t) (rate / 240);
            const double low = volts[stop];
            // Toward 9 V, stopped by the clamp: time to halfway from the low point to the clamp,
            // against R x C8 x ln ((9 - low) / (9 - halfway))
            const double clamp = Vca::sustainVolts (c.sustain) + VcaCircuit::clampDrop;
            const double halfway = low + 0.5 * (clamp - low);
            size_t k = stop;
            while (k < volts.size() && volts[k] < halfway) ++k;
            const double expected = Vca::attackOhms (attack) * VcaCircuit::C8 * std::log ((VcaCircuit::supply - low) / (VcaCircuit::supply - halfway));
            char name[112];
            std::snprintf (name, sizeof name, "Attack %g%%: C8's recharge to halfway, against R x C8 (ratio)", 100 * attack);
            checkRange (name, (double) (k - stop) * 240.0 / rate / expected, 0.85, 1.15);
            std::snprintf (name, sizeof name, "Attack %g%%: R x C8 (s)", 100 * attack);
            report (name, Vca::attackOhms (attack) * VcaCircuit::C8);
        }

        // The pot is reverse log, so halfway round it's 15% of its 250k
        checkRange ("Attack 50%: recharge resistance, kohm", Vca::attackOhms (0.5) / 1000.0, 55.0, 65.0);

        // More of the pick in each note of fast picking: how far the gain falls on each, by Attack
        double falls[3] {};
        for (int i = 0; i < 3; ++i)
        {
            VcaControls c; c.attack = 0.5 * i; c.sustain = 0.5; vca.setControls (c); vca.reset();
            const size_t gap = (size_t) (0.125 * rate);
            std::vector<float> picks (gap * 24);
            for (size_t n = 0; n < picks.size(); ++n)
            {
                const double t = (double) (n % gap) / rate;
                picks[n] = (float) (0.4 * std::min (1.0, t / 0.001) * std::exp (-t / 0.6) * std::min (1.0, (0.125 - t) / 0.01) * std::sin (2.0 * pi * 440.0 * t));
            }
            double high = -1e9, low = 1e9;
            for (size_t p = 0; p < picks.size(); p += 48)
            {
                std::vector<std::vector<float>> piece { std::vector<float> (picks.begin() + (long) p, picks.begin() + (long) (p + 48)) };
                runChannels (vca, piece);
                if (p >= gap * 23)
                {
                    high = std::max (high, Vca::gainDbFor (vca.timingVolts()));
                    low = std::min (low, Vca::gainDbFor (vca.timingVolts()));
                }
            }
            falls[i] = high - low;
        }
        checkRange ("Fast picking, Attack 0%: the gain's fall on each note (dB)", falls[0], 0.5, 2.0);
        checkRange ("... Attack 50% against 0% (dB more)", falls[1] - falls[0], 0.5, 3.0);
        checkRange ("... Attack 100% against 0% (dB more)", falls[2] - falls[0], 2.5, 5.0);

        // Fast recovery rides low notes: the gain ripples within each cycle (the grit of fast settings)
        for (double attack : { 1.0, 0.0 })
        {
            VcaControls c; c.attack = attack; c.sustain = 1.0; vca.setControls (c); vca.reset();
            const auto out = run (vca, sine (80.0, gainFor (-6.0), (size_t) (2 * rate)));
            char name[96];
            std::snprintf (name, sizeof name, "THD for 80 Hz at -6 dBFS, Sustain full, Attack %g%% (dB)", 100 * attack);
            report (name, thdDb (out, 80.0));
        }

        // Tone against the network
        double worst = 0.0;
        for (double tone : { 0.0, 0.25, 0.5, 0.75, 1.0 })
        {
            VcaControls c; c.tone = tone; vca.setControls (c); vca.reset();
            for (double hz : { 100.0, 400.0, 1000.0, 3000.0, 8000.0 })
                worst = std::max (worst, std::abs (dbOf (std::abs (vca.toneResponse (hz))) - dbOf (std::abs (Vca::toneAnalog (tone, hz)))));
        }
        checkRange ("Tone: largest error against the network to 8 kHz (dB)", worst, 0.0, 0.3);
        checkRange ("Tone fully up at 8 kHz (dB)", dbOf (std::abs (Vca::toneAnalog (1.0, 8000.0))), 8.5, 10.0);
        checkRange ("Tone fully down at 8 kHz (dB)", dbOf (std::abs (Vca::toneAnalog (0.0, 8000.0))), -10.0, -8.5);
        checkRange ("Tone at 50%, 8 kHz (dB)", dbOf (std::abs (Vca::toneAnalog (0.5, 8000.0))), -1.0, 1.0);
    }

    //==========================================================================
    std::printf ("\nOptical\n");
    {
        Optical optical;
        optical.prepare (rate, 1);

        // The circuit's checks are at the original's line level, where 0 dBu = -18 dBFS; Curve puts
        // full scale 8 dB higher (OpticalCircuit::volts), so each signal is that much lower here
        const double lineShift = dbOf (8.72 / OpticalCircuit::volts);

        const auto reductionAt = [&] (double level, bool limit, double peakReduction)
        {
            OpticalControls c; c.peakReduction = peakReduction; c.limit = limit;
            optical.setControls (c); optical.reset();
            run (optical, sine (1000.0, gainFor (level + lineShift), (size_t) (3 * rate)));
            return optical.gainReductionDb();
        };

        checkRange ("Peak Reduction 0, 1 kHz at 0 dBFS: reduction (dB)", reductionAt (0.0, false, 0.0), 0.0, 0.1);
        const double compress14 = reductionAt (-14.0, false, 1.0), compress4 = reductionAt (-4.0, false, 1.0);
        const double limit14 = reductionAt (-14.0, true, 1.0), limit4 = reductionAt (-4.0, true, 1.0);
        checkRange ("Compress, Peak Reduction full, 1 kHz at +4 dBu: reduction (dB)", compress14, 17.0, 23.0);
        const double compressRatio = 10.0 / (10.0 - (compress4 - compress14));
        const double limitRatio = 10.0 / (10.0 - (limit4 - limit14));
        checkRange ("Compress: ratio from +4 to +14 dBu", compressRatio, 2.0, 3.5);
        checkRange ("Limit: ratio from +4 to +14 dBu", limitRatio, compressRatio + 1.0, 8.0);
        report ("Limit, 1 kHz at +4 dBu: reduction (dB)", limit14);
        for (double level : { -34.0, -24.0 })
        {
            char name[96];
            std::snprintf (name, sizeof name, "Compress, Peak Reduction full, 1 kHz at %+g dBu: reduction (dB)", level + 18.0);
            report (name, reductionAt (level, false, 1.0));
        }

        // The quiet level: Gain 50%, the cell dark
        {
            OpticalControls c; c.peakReduction = 0.0;
            optical.setControls (c); optical.reset();
            const auto out = run (optical, sine (1000.0, 0.01, (size_t) rate));
            report ("Gain 50%, cell dark: gain (dB)", gainDbAt (out, 1000.0, 0.01));
        }

        // Timing, from the reduction traced every 24 samples
        const auto trace = [&] (std::vector<float> signal)
        {
            std::vector<double> gr;
            for (size_t i = 0; i + 24 <= signal.size(); i += 24)
            {
                float* p[1] = { signal.data() + i };
                optical.process (p, 1, 24);
                gr.push_back (optical.gainReductionDb());
            }
            return gr;
        };

        {
            OpticalControls c; c.peakReduction = 1.0; optical.setControls (c); optical.reset();
            std::vector<float> s ((size_t) (2 * rate));
            const size_t step = (size_t) rate;
            for (size_t n = 0; n < s.size(); ++n)
                s[n] = (float) (gainFor ((n < step ? -34.0 : -14.0) + lineShift) * std::sin (2.0 * pi * 1000.0 * (double) n / rate));
            const auto gr = trace (s);
            const size_t b = step / 24;
            const double g0 = gr[b - 1], g1 = gr.back();
            size_t k = b;
            while (gr[k] < g0 + 0.632 * (g1 - g0)) ++k;
            checkRange ("Attack: -16 to +4 dBu, ms to 63% of the reduction", (double) (k - b + 1) * 24.0 / rate * 1000.0, 0.0, 1.5);
        }

        for (double seconds : { 1.0, 30.0 })
        {
            OpticalControls c; c.peakReduction = 1.0; optical.setControls (c); optical.reset();
            auto s = sine (1000.0, gainFor (-24.0 + lineShift), (size_t) ((seconds + 20.0) * rate));
            std::fill (s.begin() + (long) (seconds * rate), s.end(), 0.0f);
            const auto gr = trace (s);
            const size_t stop = (size_t) (seconds * rate / 24);
            const double g0 = gr[stop - 1];
            size_t half = stop, one = stop;
            while (half < gr.size() && gr[half] > 0.5 * g0) ++half;
            while (one < gr.size() && gr[one] > 1.0) ++one;
            char name[96];
            std::snprintf (name, sizeof name, "Release after %g s at -6 dBu (%.1f dB): ms to half", seconds, g0);
            checkRange (name, (double) (half - stop) * 24.0 / rate * 1000.0, 120.0, 280.0);   // as in recordings
            std::snprintf (name, sizeof name, "Release after %g s at -6 dBu: seconds to 1 dB", seconds);
            checkRange (name, (double) (one - stop) * 24.0 / rate, seconds > 10.0 ? 8.0 : 0.5, seconds > 10.0 ? 20.0 : 5.0);
        }
    }

    //==========================================================================
    std::printf ("\nLimiter\n");
    {
        Limiter limiter;
        limiter.prepare (rate, 1);
        checkRange ("Latency at 48 kHz (samples)", (double) limiter.latency(), 96.0, 96.0);

        // The delay: an impulse well below the ceiling comes out latencySamples later, unchanged
        {
            LimiterControls c; limiter.setControls (c); limiter.reset();
            std::vector<float> s ((size_t) rate);
            s[1000] = 0.5f;
            const auto out = run (limiter, s);
            size_t at = 0;
            for (size_t n = 0; n < out.size(); ++n)
                if (std::abs (out[n]) > std::abs (out[at])) at = n;
            checkRange ("Impulse below the ceiling: delay (samples)", (double) at - 1000.0, (double) limiter.latency(), (double) limiter.latency());
            checkRange ("Impulse below the ceiling: level", out[at], 0.5, 0.5);
        }

        // Below the ceiling, the gain stays 1
        {
            LimiterControls c; limiter.setControls (c); limiter.reset();
            const auto out = run (limiter, sine (1000.0, gainFor (-3.0), (size_t) rate));
            checkRange ("1 kHz at -3 dBFS, Ceiling -1: gain (dB)", gainDbAt (out, 1000.0, gainFor (-3.0)), -0.01, 0.01);
        }

        // The ceiling holds on true peaks
        std::mt19937 random (7);
        std::normal_distribution<double> noise (0.0, 1.0);
        struct Case { const char* name; std::vector<float> signal; double inputDb; };
        std::vector<Case> cases;
        {
            std::vector<float> isp ((size_t) rate);
            for (size_t n = 0; n < isp.size(); ++n)   // fs/4 at 45 degrees: samples at 0.707 of the peak
                isp[n] = (float) (std::sin (pi * 0.5 * (double) n + pi / 4.0));
            cases.push_back ({ "fs/4 at 45 degrees (inter-sample peaks), +6 dB", isp, 6.0 });

            std::vector<float> square ((size_t) rate);
            for (size_t n = 0; n < square.size(); ++n)
                square[n] = (n / 37) % 2 ? 1.0f : -1.0f;
            cases.push_back ({ "Square wave at full scale, +24 dB", square, 24.0 });

            std::vector<float> bursts ((size_t) (2 * rate));
            for (size_t n = 0; n < bursts.size(); ++n)
                bursts[n] = (float) (((n / 2400) % 5 == 0 ? 1.0 : 0.05) * std::sin (2.0 * pi * 3000.0 * (double) n / rate));
            cases.push_back ({ "3 kHz bursts from -26 to 0 dBFS, +24 dB", bursts, 24.0 });

            std::vector<float> white ((size_t) rate);
            for (auto& v : white)
                v = (float) std::clamp (0.3 * noise (random), -1.0, 1.0);
            cases.push_back ({ "White noise, +18 dB", white, 18.0 });

            // Pink noise (Voss-McCartney, 16 rows), clipped at full scale
            std::vector<float> pink ((size_t) rate);
            {
                std::array<double, 16> rows {};
                double sum = 0.0;
                for (size_t n = 0; n < pink.size(); ++n)
                {
                    const int row = n == 0 ? 0 : std::min (15, __builtin_ctzll ((unsigned long long) n));
                    sum -= rows[(size_t) row];
                    rows[(size_t) row] = noise (random);
                    sum += rows[(size_t) row];
                    pink[n] = (float) std::clamp (0.08 * (sum + noise (random)), -1.0, 1.0);
                }
            }
            cases.push_back ({ "Pink noise, +12 dB", pink, 12.0 });

            // Drum-like hits: a decaying 60 Hz thump plus a noise click, four a second
            std::vector<float> drums ((size_t) (2 * rate));
            for (size_t n = 0; n < drums.size(); ++n)
            {
                const double t = (double) (n % 12000) / rate;
                drums[n] = (float) std::clamp (0.9 * std::exp (-t / 0.08) * std::sin (2.0 * pi * 60.0 * t)
                                                 + 0.6 * std::exp (-t / 0.004) * noise (random), -1.0, 1.0);
            }
            cases.push_back ({ "Drum-like hits, +18 dB", drums, 18.0 });
        }

        for (const auto& cs : cases)
            for (double ceilingDb : { -1.0, -6.0 })
            {
                LimiterControls c; c.inputDb = cs.inputDb; c.ceilingDb = ceilingDb;
                limiter.setControls (c); limiter.reset();
                const auto out = run (limiter, cs.signal);
                char name[128];
                std::snprintf (name, sizeof name, "%s, Ceiling %g: true peak over the ceiling (dB)", cs.name, ceilingDb);
                checkRange (name, dbOf (truePeakOf (out, 0)) - ceilingDb, -3.0, 0.02);
            }

        // Release: after a brief peak, the gain recovers at about Release
        {
            LimiterControls c; c.releaseMs = 100.0; limiter.setControls (c); limiter.reset();
            std::vector<float> s ((size_t) rate);
            for (size_t n = 0; n < 480; ++n)
                s[n] = (float) (std::sin (2.0 * pi * 1000.0 * (double) n / rate));
            for (size_t n = 480; n < s.size(); ++n)
                s[n] = (float) (0.1 * std::sin (2.0 * pi * 1000.0 * (double) n / rate));
            std::vector<double> gr;
            for (size_t i = 0; i + 48 <= s.size(); i += 48)
            {
                float* p[1] = { s.data() + i };
                limiter.process (p, 1, 48);
                gr.push_back (limiter.gainReductionDb());
            }
            size_t peakAt = 0;
            for (size_t k = 0; k < gr.size(); ++k)
                if (gr[k] > gr[peakAt]) peakAt = k;
            size_t k = peakAt;
            while (k < gr.size() && gr[k] > gr[peakAt] * 0.368) ++k;
            checkRange ("Release 100 ms after a 10 ms peak: ms to 37% of the reduction", (double) (k - peakAt) * 48.0 / rate * 1000.0, 70.0, 160.0);
        }
    }

    //==========================================================================
    std::printf ("\nPlaying levels\n");
    {
        // Guitar-like signals: an arpeggio, a note every 250 ms ringing on under the next, scaled to
        // peak at a level; and hard low-E plucks after silence, peaking at full scale
        const auto arpeggio = [&] (double peakDb)
        {
            const size_t length = (size_t) (6 * rate);
            std::vector<double> y (length, 0.0);
            const double notes[6] = { 110.0, 165.0, 220.0, 277.0, 330.0, 220.0 };
            for (int k = 0; k < 24; ++k)
            {
                const size_t start = (size_t) (k * 0.25 * rate);
                for (size_t n = start; n < length; ++n)
                {
                    const double t = (double) (n - start) / rate;
                    double v = 0.0;
                    for (int h = 1; h <= 6; ++h)
                        v += std::sin (2.0 * pi * notes[k % 6] * h * t) / h * std::exp (-t * (1.0 + h));
                    y[n] += v * std::exp (-t * 1.5);
                }
            }
            double peak = 0.0;
            for (size_t n = length / 3; n < length; ++n)
                peak = std::max (peak, std::abs (y[n]));
            std::vector<float> x (length);
            for (size_t n = 0; n < length; ++n)
                x[n] = (float) (y[n] * gainFor (peakDb) / peak);
            return x;
        };

        std::vector<float> plucks ((size_t) (6 * rate));
        {
            double peak = 0.0;
            for (int k = 0; k < 4; ++k)
            {
                const size_t start = (size_t) ((k * 1.5 + 0.5) * rate);
                for (size_t n = start; n < start + (size_t) (0.8 * rate) && n < plucks.size(); ++n)
                {
                    const double t = (double) (n - start) / rate;
                    double v = 0.0;
                    for (int h = 1; h <= 8; ++h)
                        v += std::sin (2.0 * pi * 82.4 * h * t) / h * std::exp (-t * (1.0 + h));
                    plucks[n] = (float) v;
                    peak = std::max (peak, std::abs (v));
                }
            }
            for (auto& v : plucks)
                v = (float) (v / peak);
        }

        struct Result { double reduction, rmsDb, peakDb; };
        const auto measure = [&] (auto& model, std::vector<float> x)
        {
            model.reset();
            double reductionSum = 0.0;
            int count = 0;
            for (size_t i = 0; i < x.size(); i += 256)
            {
                float* p[1] = { x.data() + i };
                model.process (p, 1, (int) std::min<size_t> (256, x.size() - i));
                if (i > x.size() / 3) { reductionSum += model.gainReductionDb(); ++count; }
            }
            double sum = 0.0, peak = 0.0;
            for (size_t n = x.size() / 3; n < x.size(); ++n)
            {
                sum += (double) x[n] * x[n];
                peak = std::max (peak, (double) std::abs (x[n]));
            }
            for (size_t n = 0; n < x.size() / 3; ++n)
                peak = std::max (peak, (double) std::abs (x[n]));
            return Result { reductionSum / count, 10.0 * std::log10 (sum / (double) (x.size() - x.size() / 3)), dbOf (peak) };
        };

        Ota ota; Vca vca; Optical optical;
        ota.prepare (rate, 1); vca.prepare (rate, 1); optical.prepare (rate, 1);
        double defaultLevels[3];
        char name[128];

        // The defaults take about 10 dB off playing that peaks around -12 dBFS, at about the same level
        {
            ota.setControls (OtaControls {}); vca.setControls (VcaControls {}); optical.setControls (OpticalControls {});
            const Result r[3] = { measure (ota, arpeggio (-12.0)), measure (vca, arpeggio (-12.0)), measure (optical, arpeggio (-12.0)) };
            const char* names[3] = { "OTA", "VCA", "Optical" };
            for (int m = 0; m < 3; ++m)
            {
                std::snprintf (name, sizeof name, "%s defaults, arpeggio peaking at -12 dBFS: average reduction (dB)", names[m]);
                checkRange (name, r[m].reduction, 7.0, 17.0);
                defaultLevels[m] = r[m].rmsDb;
                std::snprintf (name, sizeof name, "%s defaults, arpeggio peaking at -12 dBFS: output (dBFS RMS)", names[m]);
                report (name, r[m].rmsDb);
            }
            const double spread = std::max ({ defaultLevels[0], defaultLevels[1], defaultLevels[2] })
                                - std::min ({ defaultLevels[0], defaultLevels[1], defaultLevels[2] });
            checkRange ("Defaults, arpeggio peaking at -12 dBFS: spread of the three output levels (dB)", spread, 0.0, 4.0);
        }

        // Softer playing, around -24 dBFS: the main knob at 75% takes about 9 dB off
        {
            OtaControls o; o.sensitivity = 0.75; ota.setControls (o);
            VcaControls v; v.sustain = 0.75; vca.setControls (v);
            OpticalControls p; p.peakReduction = 0.75; optical.setControls (p);
            checkRange ("OTA Sensitivity 75%, arpeggio peaking at -24 dBFS: average reduction (dB)", measure (ota, arpeggio (-24.0)).reduction, 7.0, 13.0);
            // A little less on average: at Attack 50% its gain recovers between the notes
            checkRange ("VCA Sustain 75%, arpeggio peaking at -24 dBFS: average reduction (dB)", measure (vca, arpeggio (-24.0)).reduction, 6.0, 13.0);
            checkRange ("Optical Peak Reduction 75%, arpeggio peaking at -24 dBFS: average reduction (dB)", measure (optical, arpeggio (-24.0)).reduction, 7.0, 13.0);
        }

        // A high note, hot: its harmonics that fold back under 16 kHz, against it
        {
            const auto foldedBack = [&] (auto& model, double amp)
            {
                constexpr int hz = 4999, perSecond = 48000;
                std::vector<float> x (2 * perSecond);
                for (size_t n = 0; n < x.size(); ++n)
                    x[n] = (float) (amp * std::sin (2.0 * pi * hz * (double) n / perSecond));
                model.reset();
                float* p[1] = { x.data() };
                model.process (p, 1, (int) x.size());
                const auto level = [&] (int at)
                {
                    double re = 0.0, im = 0.0;
                    for (int n = 0; n < perSecond; ++n)
                    {
                        const double window = 0.5 - 0.5 * std::cos (2.0 * pi * n / perSecond);
                        const double angle = 2.0 * pi * (double) ((long long) n * at % perSecond) / perSecond;
                        re += window * x[(size_t) (perSecond + n)] * std::cos (angle);
                        im += window * x[(size_t) (perSecond + n)] * std::sin (angle);
                    }
                    return std::sqrt (re * re + im * im);
                };
                double worst = 0.0;
                for (int h = 2; h <= 80; ++h)
                {
                    const int at = std::min (h * hz % perSecond, perSecond - h * hz % perSecond), off = at % hz;
                    if (h * hz > perSecond / 2 && at > 20 && at < 16000 && std::min (off, hz - off) > 8)
                        worst = std::max (worst, level (at));
                }
                return dbOf (worst / level (hz));
            };
            ota.setControls (OtaControls {});
            checkRange ("OTA defaults, 5 kHz at 0 dBFS: folded back (dB)", foldedBack (ota, 1.0), -300.0, -70.0);
            OpticalControls p; p.peakReduction = 0.2; p.gain = 1.0; optical.setControls (p);
            checkRange ("Optical Gain 100%, 5 kHz at -12 dBFS: folded back (dB)", foldedBack (optical, 0.25), -300.0, -80.0);
        }

        // With Output, Level and Gain at 50%, nothing else takes the output over about -1 dBFS: hard
        // plucks at full scale, the main knob fully up and Drive at +12 dB
        {
            OtaControls o; o.sensitivity = 1.0; o.driveDb = 12.0; ota.setControls (o);
            VcaControls v; v.sustain = 1.0; v.driveDb = 12.0; vca.setControls (v);
            checkRange ("OTA Sensitivity full, Drive +12, hard plucks at 0 dBFS: output peak (dBFS)", measure (ota, plucks).peakDb, -6.0, -0.8);
            checkRange ("VCA Sustain full, Drive +12, hard plucks at 0 dBFS: output peak (dBFS)", measure (vca, plucks).peakDb, -6.0, -0.9);
            for (double gain : { 0.5, 1.0 })
            {
                OpticalControls p; p.peakReduction = 0.0; p.gain = gain; optical.setControls (p);
                std::snprintf (name, sizeof name, "Optical Peak Reduction 0, Gain %g%%, hard plucks at 0 dBFS: output peak (dBFS)", 100 * gain);
                checkRange (name, measure (optical, plucks).peakDb, -6.0, gain > 0.5 ? 0.0 : -0.9);   // clipping hard: full scale
            }
        }

        // The Limiter's defaults leave such playing alone
        {
            Limiter limiter;
            limiter.prepare (rate, 1);
            limiter.setControls (LimiterControls {});
            checkRange ("Limiter defaults, arpeggio peaking at -12 dBFS: average reduction (dB)", measure (limiter, arpeggio (-12.0)).reduction, 0.0, 0.01);
        }
    }

    //==========================================================================
    std::printf ("\nFET\n");
    {
        Fet fet;
        fet.prepare (rate, 1);
        const auto steady = [&] (FetControls c, double inDb)
        {
            fet.setControls (c); fet.reset();
            const double a = std::pow (10.0, inDb / 20.0);
            return inDb + gainDbAt (run (fet, sine (1000.0, a, (size_t) (3 * rate))), 1000.0, a);
        };

        // The ratios, from about 2 to 6 dB past the threshold, as the manual's curves show them. Deeper
        // in they soften, as Q1's loss grows more slowly the more it conducts
        const char* names[5] = { "4:1", "8:1", "12:1", "20:1", "All" };
        double ratios[5];
        char text[128];
        const double lowest[5] = { 3.5, 6.5, 9.5, 15.0, 10.0 }, highest[5] = { 5.5, 10.0, 15.0, 25.0, 25.0 };
        for (int i = 0; i < 5; ++i)
        {
            FetControls c; c.ratio = i; c.inputDb = 12.0; c.outputDb = -12.0;
            ratios[i] = 4.0 / (steady (c, -21.0) - steady (c, -25.0));
            std::snprintf (text, sizeof text, "FET %s: ratio, -25 to -21 dBFS at Input 12 dB", names[i]);
            checkRange (text, ratios[i], lowest[i], highest[i]);
        }
        checkRange ("FET: the four ratios in order (1 = yes)", ratios[0] < ratios[1] && ratios[1] < ratios[2] && ratios[2] < ratios[3] ? 1.0 : 0.0, 1.0, 1.0);

        // Below the threshold it leaves the level to Input and Output
        {
            FetControls c; c.inputDb = 0.0; c.outputDb = 0.0;
            const double quiet = steady (c, -50.0) + 50.0;
            c.outputDb = 6.0;
            checkRange ("FET: Output 6 dB up, change at -50 dBFS (dB)", steady (c, -50.0) + 50.0 - quiet, 5.9, 6.1);
            c.outputDb = 0.0; c.inputDb = 6.0;
            checkRange ("FET: Input 6 dB up, change at -50 dBFS (dB)", steady (c, -50.0) + 50.0 - quiet, 5.8, 6.2);
        }

        // At the defaults, playing at -12 dBFS comes out about as loud as it went in
        checkRange ("FET defaults: -12 dBFS in, change of level (dB)", steady (FetControls {}, -12.0) + 12.0, -3.0, 3.0);

        // The time the gain takes, from a step of 20 dB: 63% of the way, down and back up
        const auto times = [&] (FetControls c, double loudSeconds, double& attackMs, double& releaseMs)
        {
            c.inputDb = 12.0;
            fet.setControls (c); fet.reset();
            const double tone = 6000.0;
            const size_t lead = (size_t) (0.5 * rate), loud = (size_t) (loudSeconds * rate), tail = (size_t) (5 * rate);
            std::vector<float> x (lead + loud + tail);
            for (size_t n = 0; n < x.size(); ++n)
                x[n] = (float) ((n >= lead && n < lead + loud ? 0.3 : 0.003) * std::sin (2.0 * pi * tone * (double) n / rate));
            const auto in = x;
            const auto out = run (fet, x);
            // The gain over each cycle of 8 samples
            const auto gain = [&] (size_t n) { return peakDbOver (out, n, n + 8) - peakDbOver (in, n, n + 8); };
            const double before = gain (lead - 400), held = gain (lead + loud - 400);
            size_t n = lead + 8;
            while (n < lead + loud && gain (n) > before + 0.63 * (held - before)) ++n;
            attackMs = 1000.0 * (double) (n - lead) / rate;
            n = lead + loud + 16;
            while (n + 8 < x.size() && gain (n) < held + 0.63 * (before - held)) n += 8;
            releaseMs = 1000.0 * (double) (n - lead - loud) / rate;
        };
        double fastAttack = 0, slowAttack = 0, fastRelease = 0, slowRelease = 0, unused = 0, held = 0;
        { FetControls c; c.attackUs = 20.0; c.releaseMs = 50.0; times (c, 0.05, fastAttack, fastRelease); }
        { FetControls c; c.attackUs = 800.0; c.releaseMs = 1100.0; times (c, 0.05, slowAttack, slowRelease); }
        { FetControls c; c.attackUs = 20.0; c.releaseMs = 50.0; times (c, 4.0, unused, held); }
        checkRange ("FET: Attack 20 us, 63% of a 40 dB step (ms)", fastAttack, 0.0, 0.5);
        checkRange ("FET: Attack 800 us, 63% (ms)", slowAttack, 0.5, 3.0);
        checkRange ("FET: Release 50 ms, 63% after a 50 ms burst (ms)", fastRelease, 25.0, 110.0);
        checkRange ("FET: Release 1100 ms, 63% after a 50 ms burst (ms)", slowRelease, 400.0, 2000.0);
        checkRange ("FET: Release 50 ms, 63% after 4 s, over that after a burst", held / fastRelease, 3.0, 30.0);
    }

    //==========================================================================
    std::printf ("\nAll models\n");
    {
        Fet fet;
        fet.prepare (rate, 2);
        Ota ota; Vca vca; Optical optical; Limiter limiter;
        ota.prepare (rate, 2); vca.prepare (rate, 2); optical.prepare (rate, 2); limiter.prepare (rate, 2);

        // Bad input: NaN, infinities and +24 dBFS don't poison the state
        std::vector<float> nasty = sine (1000.0, 16.0, (size_t) rate);
        nasty[100] = std::numeric_limits<float>::quiet_NaN();
        nasty[200] = std::numeric_limits<float>::infinity();
        nasty[300] = -std::numeric_limits<float>::infinity();
        const auto stable = [&] (auto& model, const char* name, double limit)
        {
            double peak = 0.0;
            const bool finite = allFinite (model, nasty, peak);
            char text[96];
            std::snprintf (text, sizeof text, "%s: +24 dBFS with NaN and infinities, peak out", name);
            checkRange (text, finite ? peak : 1e9, 0.0, limit);

            std::vector<float> silence ((size_t) rate);
            const auto after = run (model, silence);
            double tail = 0.0;
            for (size_t n = after.size() / 2; n < after.size(); ++n)
                tail = std::max (tail, (double) std::abs (after[n]));
            std::snprintf (text, sizeof text, "%s: silence after, peak over the last half", name);
            checkRange (text, tail, 0.0, 1e-4);
        };
        { OtaControls c; c.driveDb = 12.0; ota.setControls (c); ota.reset(); stable (ota, "OTA", 4.0); }
        { VcaControls c; c.driveDb = 12.0; c.sustain = 1.0; vca.setControls (c); vca.reset(); stable (vca, "VCA", 8.0); }
        { OpticalControls c; c.gain = 1.0; optical.setControls (c); optical.reset(); stable (optical, "Optical", 2.0); }
        { LimiterControls c; c.inputDb = 24.0; limiter.setControls (c); limiter.reset(); stable (limiter, "Limiter", 1.0); }
        { FetControls c; c.inputDb = 30.0; c.outputDb = 12.0; c.ratio = 4; fet.setControls (c); fet.reset(); stable (fet, "FET", 8.0); }

        // Link: a tone in the left channel only reduces both channels alike
        const auto linkedBalance = [&] (auto& model, auto controls, const char* name)
        {
            controls.link = true;
            model.setControls (controls); model.reset();
            std::vector<std::vector<float>> s { sine (1000.0, 0.5, (size_t) (2 * rate)), sine (1000.0, 0.02, (size_t) (2 * rate)) };
            runChannels (model, s);
            const double left = gainDbAt (s[0], 1000.0, 0.5), right = gainDbAt (s[1], 1000.0, 0.02);
            controls.link = false;
            model.setControls (controls); model.reset();
            std::vector<std::vector<float>> u { sine (1000.0, 0.5, (size_t) (2 * rate)), sine (1000.0, 0.02, (size_t) (2 * rate)) };
            runChannels (model, u);
            const double leftAlone = gainDbAt (u[0], 1000.0, 0.5), rightAlone = gainDbAt (u[1], 1000.0, 0.02);
            char text[96];
            std::snprintf (text, sizeof text, "%s linked: loud left and quiet right get the same gain (dB apart)", name);
            checkRange (text, std::abs (left - right), 0.0, 0.5);
            std::snprintf (text, sizeof text, "%s unlinked: the quiet right is reduced less (dB apart)", name);
            checkRange (text, rightAlone - leftAlone, 3.0, 60.0);
        };
        linkedBalance (vca, VcaControls {}, "VCA");
        { OpticalControls c; c.peakReduction = 1.0; linkedBalance (optical, c, "Optical"); }
        { LimiterControls c; c.inputDb = 12.0; linkedBalance (limiter, c, "Limiter"); }
        { FetControls c; c.inputDb = 12.0; linkedBalance (fet, c, "FET"); }

        // OTA: its stage saturates, so a loud and a quiet channel don't come out alike even at the
        // same bias; instead, linked, the loud left turns the quiet right down
        {
            const auto quietRight = [&] (bool link)
            {
                OtaControls c; c.link = link;
                ota.setControls (c); ota.reset();
                std::vector<std::vector<float>> s { sine (1000.0, 0.5, (size_t) (2 * rate)), sine (1000.0, 0.002, (size_t) (2 * rate)) };
                runChannels (ota, s);
                return gainDbAt (s[1], 1000.0, 0.002);
            };
            checkRange ("OTA linked: the quiet right is turned down by the loud left (dB, vs unlinked)", quietRight (false) - quietRight (true), 3.0, 60.0);
        }

        // Switching Link off while compressing: the quiet channel carries on from the linked gain
        // rather than jumping to its own
        const auto unlinkSmoothly = [&] (auto& model, auto controls, const char* name)
        {
            controls.link = true;
            model.setControls (controls); model.reset();
            const size_t half = (size_t) rate, window = (size_t) (0.005 * rate);
            std::vector<std::vector<float>> s { sine (1000.0, 0.5, 2 * half), sine (1000.0, 0.02, 2 * half) };
            std::vector<std::vector<float>> first { std::vector<float> (s[0].begin(), s[0].begin() + (long) half),
                                                    std::vector<float> (s[1].begin(), s[1].begin() + (long) half) };
            std::vector<std::vector<float>> second { std::vector<float> (s[0].begin() + (long) half, s[0].end()),
                                                     std::vector<float> (s[1].begin() + (long) half, s[1].end()) };
            runChannels (model, first);
            controls.link = false;
            model.setControls (controls);
            runChannels (model, second);
            const double before = peakDbOver (first[1], half - window, half), after = peakDbOver (second[1], 0, window);
            char text[96];
            std::snprintf (text, sizeof text, "%s: switching Link off, quiet channel's step over 5 ms (dB)", name);
            checkRange (text, std::abs (after - before), 0.0, 1.0);
        };
        unlinkSmoothly (ota, OtaControls {}, "OTA");
        unlinkSmoothly (vca, VcaControls {}, "VCA");
        { OpticalControls c; c.peakReduction = 1.0; unlinkSmoothly (optical, c, "Optical"); }
        { LimiterControls c; c.inputDb = 12.0; unlinkSmoothly (limiter, c, "Limiter"); }
        { FetControls c; c.inputDb = 12.0; unlinkSmoothly (fet, c, "FET"); }

        // Optical: switching Limit under heavy reduction moves the ratio smoothly, not in a step
        {
            OpticalControls c; c.peakReduction = 1.0;
            optical.setControls (c); optical.reset();
            const size_t half = (size_t) rate, window = (size_t) (0.001 * rate);
            std::vector<float> first = sine (1000.0, 0.5, half), second (half);
            for (size_t n = 0; n < half; ++n)
                second[n] = (float) (0.5 * std::sin (2.0 * pi * 1000.0 * (double) (n + half) / rate));
            first = run (optical, first);
            c.limit = true;
            optical.setControls (c);
            second = run (optical, second);
            checkRange ("Optical: switching Limit under heavy reduction, step over 1 ms (dB)",
                        std::abs (peakDbOver (second, 0, window) - peakDbOver (first, half - window, half)), 0.0, 0.1);
        }

        // The Limiter holds the ceiling while Link is switched back and forth, on two channels
        // whose peaks come at different times
        {
            LimiterControls c; c.inputDb = 18.0; c.ceilingDb = -1.0;
            limiter.setControls (c); limiter.reset();
            std::mt19937 random (11);
            std::normal_distribution<double> noise (0.0, 1.0);
            std::vector<std::vector<float>> s (2, std::vector<float> ((size_t) (3 * rate)));
            for (size_t n = 0; n < s[0].size(); ++n)
            {
                const double t = (double) n / rate;
                s[0][n] = (float) ((n / 3000) % 3 == 0 ? std::sin (2.0 * pi * 3000.0 * t) : 0.05 * std::sin (2.0 * pi * 440.0 * t));
                s[1][n] = (float) std::clamp (0.3 * noise (random) * ((n / 4100) % 2 == 0 ? 1.0 : 0.1), -1.0, 1.0);
            }
            std::vector<float*> pointers (2);
            const int block = 128;
            for (size_t position = 0, blocks = 0; position < s[0].size(); position += block, ++blocks)
            {
                if (blocks % 23 == 0)   // about every 60 ms, mid-fade sometimes
                {
                    c.link = ! c.link;
                    limiter.setControls (c);
                }
                const auto n = std::min<size_t> (block, s[0].size() - position);
                pointers[0] = s[0].data() + position;
                pointers[1] = s[1].data() + position;
                limiter.process (pointers.data(), 2, (int) n);
            }
            const double over = std::max (dbOf (truePeakOf (s[0], 0)), dbOf (truePeakOf (s[1], 0))) - c.ceilingDb;
            checkRange ("Limiter, Link switched every 60 ms: true peak over the ceiling (dB)", over, -3.0, 0.02);
        }

        std::printf ("\nCost, stereo at 48 kHz\n");
        { OtaControls c; ota.setControls (c); }
        const double otaNs = nsPerSample (ota, 2), vcaNs = nsPerSample (vca, 2), opticalNs = nsPerSample (optical, 2), limiterNs = nsPerSample (limiter, 2), fetNs = nsPerSample (fet, 2);
        report ("OTA, ns per sample per channel", otaNs);
        report ("VCA, ns per sample per channel", vcaNs);
        report ("Optical, ns per sample per channel", opticalNs);
        report ("Limiter, ns per sample per channel", limiterNs);
        report ("FET, ns per sample per channel", fetNs);
        checkCost ("Costliest model: share of one core per channel at 48 kHz, %", 100.0 * std::max ({ otaNs, vcaNs, opticalNs, limiterNs, fetNs }) * rate * 1e-9, 0.0, 5.0);
    }

    //==========================================================================
    std::printf ("\nThe editor's picture\n");
    {
        // The peak in dB over a stretch of each note (in 10 ms slices)
        const auto db = [] (const std::vector<float>& v, double from, double to)
        {
            float p = 0.0f;
            for (auto i = (size_t) (from * 100.0); i < (size_t) (to * 100.0); ++i)
                p = std::max (p, v[i]);
            return 20.0 * std::log10 (p + 1e-12);
        };

        const auto vca = previewLevels<Vca> (VcaControls {}, 4.0, 400);
        checkRange ("picture: the notes in, 12 dB apart (dB)", db (vca[0], 0.2, 2.0) - db (vca[0], 2.2, 4.0), 11.9, 12.1);
        checkRange ("picture: VCA brings the softer note up: 12 dB apart in, out (dB)", db (vca[1], 0.3, 1.7) - db (vca[1], 2.3, 3.7), -3.0, 3.0);
        checkRange ("picture: VCA holds the first note: its fall in 1 s, out (dB)", db (vca[1], 0.4, 0.5) - db (vca[1], 1.4, 1.5), 0.0, 2.0);
        checkRange ("picture: silent between the notes, out (dB)", db (vca[1], 1.9, 2.2), -300.0, -90.0);

        LimiterControls hot;
        hot.inputDb = 12.0;
        const auto limited = previewLevels<Limiter> (hot, 4.0, 400);
        checkRange ("picture: Limiter at +12 dB holds the first note at the ceiling (dBFS)", db (limited[1], 0.2, 2.0), -1.6, -1.0);

        const auto clean = previewLevels<Limiter> (LimiterControls {}, 4.0, 400);
        checkRange ("picture: Limiter under its ceiling leaves the notes as they are (dB)", db (clean[1], 0.2, 2.0) - db (clean[0], 0.2, 2.0), -0.01, 0.01);
    }

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "passed" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
