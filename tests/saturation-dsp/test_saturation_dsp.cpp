// Checks the Saturation node's processing: the half-band oversampler and
// the latency it reports, Tape's curve and head against a tape's data sheet,
// Transformer's frequency dependence and harmonics, the pedals' quiet
// responses against their circuits, Overdrive's even harmonics and
// Distortion's slew and rails, and for every model the small-signal level,
// DC, aliasing, stability and cost.
// Build and run: tests/saturation-dsp/run.sh

#include "../../Source/Plugins/SaturationDsp.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

using namespace SaturationDsp;
using cd = std::complex<double>;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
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
    std::printf ("     %-66s %10.4f\n", name, actual);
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

std::vector<float> sine (double hz, double amplitude, size_t length, double rate)
{
    std::vector<float> v (length);
    for (size_t n = 0; n < v.size(); ++n)
        v[n] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) n / rate));
    return v;
}

/** The complex amplitude at hz over the last half of the signal, relative to amplitude. */
cd phasorAt (const std::vector<double>& out, double hz, double amplitude, double rate)
{
    cd sum = 0.0;
    const size_t start = out.size() / 2;
    const size_t cycles = (size_t) ((double) (out.size() - start) * hz / rate);
    const size_t end = start + (size_t) ((double) cycles * rate / hz);
    for (size_t n = start; n < end; ++n)
        sum += out[n] * std::polar (1.0, -2.0 * pi * hz * (double) n / rate);
    return 2.0 * sum / (double) (end - start) / amplitude;
}

double gainAt (const std::vector<float>& out, double hz, double amplitude, double rate)
{
    return std::abs (phasorAt (std::vector<double> (out.begin(), out.end()), hz, amplitude, rate));
}

/** Harmonic h's level relative to the fundamental, in dB. */
double harmonicDb (const std::vector<float>& out, double hz, int h, double rate)
{
    return dbOf (gainAt (out, hz * h, 1.0, rate) / gainAt (out, hz, 1.0, rate));
}

/** The drive pedals' level reference at 48 kHz: every other sample of it (its period is odd, so two
    periods go by before it repeats). */
std::vector<float> guitarReference (int length)
{
    std::vector<float> x ((size_t) length);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (float) Pedal::guitar.samples[2 * i % (size_t) Pedal::GuitarReference::period];
    return x;
}

/** The loudness of a 48 kHz signal's last half, dB. */
double loudnessDb (const std::vector<float>& x)
{
    Pedal::LoudnessWeighting weighting (48000.0);
    double sum = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double y = weighting.process (x[i]);
        if (i >= x.size() / 2)
            sum += y * y;
    }
    return dbOf (std::sqrt (sum / (double) (x.size() / 2)));
}

double rmsDb (const std::vector<float>& out)
{
    double sum = 0.0;
    const size_t start = out.size() / 2;
    for (size_t n = start; n < out.size(); ++n)
        sum += (double) out[n] * out[n];
    return 10.0 * std::log10 (sum / (double) (out.size() - start));
}

double thdDb (const std::vector<float>& out, double hz, double rate)
{
    double power = 0.0;
    for (int h = 2; h <= 9 && hz * h < 0.5 * rate; ++h)
        power += std::pow (gainAt (out, hz * h, 1.0, rate), 2.0);
    return 10.0 * std::log10 (std::max (power, 1e-30)) - dbOf (gainAt (out, hz, 1.0, rate));
}

/**
    The worst product that isn't a harmonic, relative to the fundamental, in dB: a tone on an exact
    FFT bin, so harmonics and anything folded from above Nyquist land on bins, with no leakage.
*/
template <typename Model>
double worstAliasDb (Model& model, double nominalHz, double amplitude, double rate)
{
    constexpr size_t size = 65536;
    const size_t bin = (size_t) std::lround (nominalHz * (double) size / rate);
    const double hz = (double) bin * rate / (double) size;

    model.reset();
    auto out = run (model, sine (hz, amplitude, 2 * size, rate));

    std::vector<cd> a (size);
    for (size_t n = 0; n < size; ++n)
        a[n] = out[size + n];
    fft (a, false);

    const double fundamental = std::abs (a[bin]);
    double worst = 0.0;
    for (size_t k = 4; k < size / 2; ++k)
        if (k % bin != 0)
            worst = std::max (worst, std::abs (a[k]));
    return dbOf (worst / fundamental);
}

cd biquadResponse (const Biquad& b, double hz, double rate)
{
    const cd z1 = std::polar (1.0, -2.0 * pi * hz / rate);
    return (b.b0 + b.b1 * z1 + b.b2 * z1 * z1) / (1.0 + b.a1 * z1 + b.a2 * z1 * z1);
}

template <typename Model>
double nsPerSample (Model& model, double rate)
{
    auto signal = sine (440.0, 0.5, (size_t) rate, rate);
    std::vector<float> right (signal);
    model.reset();
    const auto start = std::chrono::steady_clock::now();
    for (int pass = 0; pass < 4; ++pass)
    {
        for (size_t position = 0; position < signal.size(); position += 512)
        {
            float* channels[] = { signal.data() + position, right.data() + position };
            model.process (channels, 2, (int) std::min<size_t> (512, signal.size() - position));
        }
    }
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    return 1e9 * seconds / (4.0 * (double) signal.size() * 2.0);
}

template <typename Model>
bool allFinite (Model& model, const std::vector<float>& signal, double& peak)
{
    auto out = run (model, signal);
    peak = 0.0;
    for (float v : out)
    {
        if (! std::isfinite (v))
            return false;
        peak = std::max (peak, (double) std::abs (v));
    }
    return true;
}

std::vector<float> torture (double rate)
{
    std::mt19937 random (7);
    std::normal_distribution<float> noise (0.0f, 0.7f);
    std::vector<float> v;
    for (float x : sine (20000.0, 1.0, (size_t) rate / 2, rate)) v.push_back (x);
    for (int i = 0; i < (int) rate / 2; ++i) v.push_back (std::clamp (noise (random), -1.0f, 1.0f));
    for (int i = 0; i < (int) rate / 4; ++i) v.push_back (0.0f);
    for (int i = 0; i < (int) rate / 2; ++i) v.push_back ((i / 200) % 2 ? 1.0f : -1.0f);   // square bursts
    for (int i = 0; i < (int) rate / 4; ++i) v.push_back (0.0f);
    return v;
}

//==============================================================================
// The pedal circuits solved in the frequency domain, independently of the models' state equations
cd onePoleHighPass (double hz, double corner) { const cd s (0.0, hz / corner); return s / (1.0 + s); }

cd overdriveCircuit (const Overdrive::Circuit& k, double gain, double tone, double hz)
{
    const cd s (0.0, 2.0 * pi * hz);
    // The diodes conduct a little even at rest: Is / (n Vt) each way, about 9 MΩ across the feedback
    const double diodes = Pedal::diodeSaturationCurrent / (Pedal::diodeEmission * Pedal::thermalVoltage) * (1.0 / k.forward + 1.0 / k.reverse);
    const double rf = 1.0 / (1.0 / k.feedbackR (gain) + diodes);
    const cd zf = rf / (1.0 + s * rf * k.feedbackCap());
    const cd stage = 1.0 + zf / (k.rg + 1.0 / (s * k.cg));

    // Tone: nodes P (the low-pass) and W (the wiper), with the op-amp's - input following P
    const double x = k.wiper (tone);
    const double ra = std::max (x * k.tonePot, 1.0), rb = std::max ((1.0 - x) * k.tonePot, 1.0);
    const cd zw = k.rw + 1.0 / (s * k.cw);
    const cd yp = (k.rShunt > 0.0 ? 1.0 / k.rShunt : 0.0) + s * k.cp;
    const cd zfb = k.rfb / (1.0 + s * k.rfb * k.toneFeedbackCap());
    const cd a11 = 1.0 / k.rin + yp + 1.0 / ra, a12 = -1.0 / ra, a21 = 1.0 / ra + 1.0 / rb, a22 = -(1.0 / ra + 1.0 / rb + 1.0 / zw);
    const cd det = a11 * a22 - a12 * a21;
    const cd vp = (1.0 / k.rin) * a22 / det, vw = -a21 * (1.0 / k.rin) / det;
    const cd toneResponse = vp + zfb * (vp - vw) / rb;

    return onePoleHighPass (hz, k.inputHz1()) * onePoleHighPass (hz, k.inputHz2()) * stage * toneResponse;
}

cd distortionCircuit (double gain, double tone, double hz)
{
    using D = Distortion;
    const cd s (0.0, 2.0 * pi * hz);
    const double rd = D::feedbackR (gain);
    const cd zf = rd / (1.0 + s * rd * D::c5);
    const cd zg = 1.0 / (1.0 / (D::r8 + 1.0 / (s * D::c7)) + 1.0 / (D::r7 + 1.0 / (s * D::c6)));
    const cd openLoop = 2.0 * pi * D::gbwHz / s;
    const cd opAmp = openLoop / (1.0 + openLoop * zg / (zg + zf));
    const cd zc = 1.0 / (s * D::c12), load = D::filterR (tone) + zc;   // diodes off
    const cd filter = load / (D::r9 + 1.0 / (s * D::c11) + load) * zc / load;
    return onePoleHighPass (hz, D::inputHz) * opAmp * filter * onePoleHighPass (hz, D::outputHz1) * onePoleHighPass (hz, D::outputHz2);
}
/** A level match that's measured over several blocks: from controls a to b, a steady tone
    doesn't jump up in level, and ends where a model prepared at b has it. */
template <typename Model, typename Controls>
void checkSpreadMatch (const char* name, const Controls& a, const Controls& b)
{
    constexpr double rate = 48000.0;
    constexpr size_t block = 64;
    const auto tone = sine (1000.0, 0.125, 48000, rate);
    const auto label = [name] (const char* what) { return std::string (name) + ": " + what; };

    // A second of it, as each cycle's level
    const auto levels = [&] (Model& model)
    {
        auto out = tone;
        for (size_t at = 0; at < out.size(); at += block)
        {
            float* channels[] = { out.data() + at };
            model.process (channels, 1, (int) block);
        }
        std::vector<double> db;
        for (size_t at = 0; at + 48 <= out.size(); at += 48)
        {
            double sum = 0.0;
            for (size_t i = 0; i < 48; ++i)
                sum += (double) out[at + i] * out[at + i];
            db.push_back (dbOf (std::sqrt (sum / 48.0)));
        }
        return db;
    };
    const auto prepared = [&] (const Controls& c)
    {
        auto model = std::make_unique<Model>();
        model->setControls (c);
        model->prepare (rate, 1);
        return model;
    };
    const auto highest = [] (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); };
    const double endA = levels (*prepared (a)).back(), endB = levels (*prepared (b)).back();

    auto model = prepared (a);
    levels (*model);
    model->setControls (b);
    const auto moved = levels (*model);
    // The pedals' Gain and Drive glide at their own pace, all the way at once: some louder on the way
    checkRange (label ("moved, its loudest over both ends, dB").c_str(), highest (moved) - std::max (endA, endB), -1.0, 6.0);
    checkRange (label ("... ends as if prepared there, dB apart").c_str(), moved.back() - endB, -0.05, 0.05);
    size_t settled = moved.size();
    while (settled > 0 && std::abs (moved[settled - 1] - endB) < 0.5)
        --settled;
    checkRange (label ("... within 0.5 dB of it after, ms").c_str(), (double) settled, 0.0, 200.0);

    model = prepared (a);
    levels (*model);
    model->setControls (b);
    model->reset();
    const auto fresh = levels (*model);
    checkRange (label ("moved and reset, starts quiet, dB").c_str(), fresh[0] - endB, -1000.0, -30.0);
    checkRange (label ("... its loudest over where it ends, dB").c_str(), highest (fresh) - endB, -0.1, 1.0);

    model = prepared (b);
    const auto first = levels (*model);
    model->reset();
    checkRange (label ("only reset, as when prepared (1: not)").c_str(), levels (*model) == first ? 0.0 : 1.0, 0.0, 0.0);
}
}

int main()
{
    //==============================================================================
    std::printf ("\nLevel matches measured over several blocks\n");
    checkSpreadMatch<Transformer> ("Transformer up", TransformerControls { 0.5, 0.0 }, TransformerControls { 0.5, 24.0 });
    checkSpreadMatch<Transformer> ("Transformer down", TransformerControls { 0.5, 24.0 }, TransformerControls { 0.0, 0.0 });
    {
        OverdriveControls low, high;
        low.gain = 0.0;
        high.gain = 1.0;
        high.driveDb = 24.0;
        checkSpreadMatch<Overdrive> ("Overdrive up", low, high);
        high.variant = 1;
        checkSpreadMatch<Overdrive> ("Overdrive down, other circuit", high, low);
    }
    {
        DistortionControls low, high;
        low.gain = 0.0;
        high.gain = 1.0;
        high.driveDb = 24.0;
        checkSpreadMatch<Distortion> ("Distortion up", low, high);
        checkSpreadMatch<Distortion> ("Distortion down", high, low);
    }

    // One control moved at once, short of end to end for Gain: hardly any louder on the way
    {
        const auto checkMove = [] (const char* name, auto model, double gainA, double driveA, double gainB, double driveB)
        {
            double worst = -1000.0;
            for (const double dBFS : { -50.0, -40.0, -30.0, -18.0 })
            {
                auto controls = model.controls();
                controls.gain = gainA;
                controls.driveDb = driveA;
                model.setControls (controls);
                model.prepare (48000.0, 1);
                std::vector<double> levels;
                const auto run = [&]
                {
                    levels.clear();
                    auto out = sine (1000.0, std::pow (10.0, dBFS / 20.0), 24000, 48000.0);
                    for (size_t at = 0; at + 64 <= out.size(); at += 64)
                    {
                        float* channels[] = { out.data() + at };
                        model.process (channels, 1, 64);
                    }
                    for (size_t at = 0; at + 48 <= out.size() - 64; at += 48)
                    {
                        double sum = 0.0;
                        for (size_t i = 0; i < 48; ++i)
                            sum += (double) out[at + i] * out[at + i];
                        levels.push_back (dbOf (std::sqrt (sum / 48.0)));
                    }
                };
                run();
                const double before = levels.back();
                controls.gain = gainB;
                controls.driveDb = driveB;
                model.setControls (controls);
                run();
                worst = std::max (worst, *std::max_element (levels.begin(), levels.end()) - std::max (before, levels.back()));
            }
            checkRange ((std::string (name) + ", its loudest over both ends, dB").c_str(), worst, -0.1, 2.0);
        };
        Overdrive asymmetric;
        OverdriveControls c;
        c.variant = 1;
        asymmetric.setControls (c);
        checkMove ("Overdrive: Drive 0 to 24 dB", Overdrive(), 0.5, 0.0, 0.5, 24.0);
        checkMove ("Overdrive: Drive 24 to 0 dB", Overdrive(), 0.5, 24.0, 0.5, 0.0);
        checkMove ("Overdrive, Asymmetric: Drive 24 to 0 dB", asymmetric, 0.5, 24.0, 0.5, 0.0);
        checkMove ("Overdrive, Asymmetric: Gain 10% to 0", asymmetric, 0.1, 0.0, 0.0, 0.0);
        checkMove ("Distortion: Gain 10% to 0", Distortion(), 0.1, 0.0, 0.0, 0.0);
        checkMove ("Distortion: Gain 0 to 10%", Distortion(), 0.0, 0.0, 0.1, 0.0);
    }

    //==============================================================================
    std::printf ("Oversampler\n");
    auto oversamplerChecks = [] (auto os, int factor, double rate)
    {
        const size_t length = (size_t) rate;
        auto roundTrip = [&] (double hz)
        {
            auto o = os;
            o.reset();
            std::vector<double> out (length), fast ((size_t) factor);
            for (size_t n = 0; n < length; ++n)
            {
                o.up (std::cos (2.0 * pi * hz * (double) n / rate), fast.data());   // cos: phasorAt's reference
                out[n] = o.down (fast.data());
            }
            return phasorAt (out, hz, 1.0, rate);
        };

        char name[96];
        double worstDeviation = 0.0;
        for (double hz : { 50.0, 1000.0, 5000.0, 10000.0, 15000.0, 18000.0 })
            worstDeviation = std::max (worstDeviation, std::abs (dbOf (std::abs (roundTrip (hz)))));
        std::snprintf (name, sizeof name, "%dx round trip within 0.01 dB to 18 kHz at %.1f kHz", factor, rate / 1000.0);
        checkRange (name, worstDeviation, 0.0, 0.01);

        const double delay = -std::arg (roundTrip (100.0)) * rate / (2.0 * pi * 100.0);
        std::snprintf (name, sizeof name, "%dx round-trip delay at 100 Hz, samples, at %.1f kHz", factor, rate / 1000.0);
        report (name, delay);
        if (factor == oversampling)
            checkRange ("latency reported is that delay, rounded", std::abs (delay - latencySamples), 0.0, 0.5);

        // Images of an 18 kHz tone: every one between 26 kHz and the fast rate's Nyquist
        {
            auto o = os;
            o.reset();
            const double fastRate = factor * rate;
            std::vector<double> out ((size_t) factor * length);
            for (size_t n = 0; n < length; ++n)
                o.up (std::sin (2.0 * pi * 18000.0 * (double) n / rate), out.data() + (size_t) factor * n);
            double worst = 0.0;
            for (int k = 1; k <= factor / 2; ++k)
                for (double image : { k * rate - 18000.0, k * rate + 18000.0 })
                    if (image < 0.5 * fastRate)
                        worst = std::max (worst, std::abs (phasorAt (out, image, 1.0, fastRate)));
            std::snprintf (name, sizeof name, "%dx worst image of 18 kHz at %.1f kHz, dB", factor, rate / 1000.0);
            checkRange (name, dbOf (worst), -300.0, -88.0);
        }
    };
    for (double rate : { 44100.0, 48000.0 })
    {
        oversamplerChecks (Oversampler<2>(), 2, rate);
        oversamplerChecks (Oversampler<4>(), 4, rate);
        oversamplerChecks (Oversampler<8>(), 8, rate);
    }

    //==============================================================================
    std::printf ("\nTape: head\n");
    for (double headRate : { 44100.0, 96000.0 })
        for (double ips : Tape::speedsIps)
        {
            TapeHead head;
            head.prepare (ips, headRate);
            auto db = [&] (double hz) { return dbOf (std::abs (biquadResponse (head.bump, hz, headRate) * biquadResponse (head.dip, hz, headRate)
                                                                * biquadResponse (head.rollOff, hz, headRate))); };
            double peakHz = 0.0, peak = -100.0;
            for (double hz = 10.0; hz < 1000.0; hz *= 1.01)
                if (db (hz) > peak) { peak = db (hz); peakHz = hz; }
            char name[96];
            std::snprintf (name, sizeof name, "head bump at %.1f ips, %.0f kHz: its frequency over 45 Hz x speed / 15", ips, headRate / 1000.0);
            checkRange (name, peakHz / (45.0 * ips / 15.0), 0.85, 1.15);
            std::snprintf (name, sizeof name, "head bump at %.1f ips, %.0f kHz, dB", ips, headRate / 1000.0);
            checkRange (name, peak, 1.2, 2.2);
            std::snprintf (name, sizeof name, "flat from 6 times the bump up, %.1f ips, dB", ips);
            checkRange (name, std::abs (db (42.0 * 6.0 * ips / 15.0)), 0.0, 0.25);
        }

    //==============================================================================
    std::printf ("\nTape: curve\n");
    {
        double worst = 0.0;
        for (double u : { 0.0, 0.45 })
            for (double q = -40.0; q < 40.0; q += 0.0371)
            {
                const double slope = (TapeCurve::integralOf (q + 1e-4, u) - TapeCurve::integralOf (q - 1e-4, u)) / 2e-4;
                worst = std::max (worst, std::abs (slope - TapeCurve::value (q, u)));
            }
        checkRange ("the integral's slope is the curve", worst, 0.0, 1e-6);
    }

    const double rate = 48000.0;
    const size_t second = (size_t) rate;

    {
        Tape tape;
        tape.prepare (rate, 1);

        std::printf ("\nTape: level and distortion (1 kHz, 15 ips)\n");
        for (double drive : { -24.0, 0.0, 12.0, 24.0 })
            for (double bias : { 0.0, 0.5, 1.0 })
            {
                TapeControls c;
                c.driveDb = drive;
                c.bias = bias;
                tape.setControls (c);
                tape.reset();
                const auto out = run (tape, sine (referenceHz, referenceAmplitude, second, rate));
                const double level = rmsDb (out) - dbOf (referenceAmplitude / std::sqrt (2.0));
                char name[96];
                std::snprintf (name, sizeof name, "reference (-12 dBFS) level, Drive %+.0f, Bias %.0f%%, dB", drive, 100 * bias);
                checkRange (name, level, -0.5, 0.5);
            }

        TapeControls c;
        tape.setControls (c);
        tape.reset();
        auto out = run (tape, sine (1000.0, 1.0, second, rate));
        report ("THD at 0 dBFS, defaults, dB", thdDb (out, 1000.0, rate));
        report ("2nd harmonic at 0 dBFS, defaults, dBc", harmonicDb (out, 1000.0, 2, rate));
        report ("3rd harmonic at 0 dBFS, defaults, dBc", harmonicDb (out, 1000.0, 3, rate));
        checkRange ("mostly odd: 3rd over 2nd at 0 dBFS, dB", harmonicDb (out, 1000.0, 3, rate) - harmonicDb (out, 1000.0, 2, rate), 20.0, 400.0);

        tape.reset();
        out = run (tape, sine (1000.0, 0.1, second, rate));
        const double thdLow = thdDb (out, 1000.0, rate);
        report ("THD at -20 dBFS, defaults, dB", thdLow);
        c.driveDb = 12.0;
        tape.setControls (c);
        tape.reset();
        out = run (tape, sine (1000.0, 0.1, second, rate));
        checkRange ("Drive +12 dB raises THD at -20 dBFS, dB", thdDb (out, 1000.0, rate) - thdLow, 6.0, 100.0);

        // The tape's data sheet, at its proper bias: the 3rd harmonic 14 dB under the maximum output (3%
        // at 1 kHz), and the most that comes out at higher frequencies against it. The level match is the
        // same throughout, as it's set at one Drive
        auto levelAndThird = [&] (int speed, double bias, double hz, double inDb)
        {
            TapeControls s;
            s.speed = speed;
            s.bias = bias;
            s.driveDb = 0.0;
            tape.setControls (s);
            tape.reset();
            const auto y = run (tape, sine (hz, gainFor (inDb), second / 4, rate));
            return std::make_pair (dbOf (gainAt (y, hz, 1.0, rate)), 3.0 * hz < 0.45 * rate ? harmonicDb (y, hz, 3, rate) : -300.0);
        };
        auto maximumOutput = [&] (int speed, double bias, double& inDb)
        {
            double low = -20.0, high = 20.0;
            for (int i = 0; i < 16; ++i)
            {
                inDb = 0.5 * (low + high);
                (levelAndThird (speed, bias, 1000.0, inDb).second < -30.5 ? low : high) = inDb;
            }
            return levelAndThird (speed, bias, 1000.0, inDb).first;
        };
        struct Sheet { int speed; double maximum10k, highHz, maximumHigh; };
        for (const Sheet& sheet : { Sheet { 0, -7.5, 12500.0, -9.5 }, Sheet { 1, -1.5, 16000.0, -4.0 }, Sheet { 2, -1.0, 16000.0, -3.0 } })
        {
            char name[96];
            double inDb = 0.0;
            const double maximum = maximumOutput (sheet.speed, 0.5, inDb);
            const double ips = Tape::speedsIps[sheet.speed];
            std::snprintf (name, sizeof name, "maximum output at 10 kHz over 1 kHz's, %.1f ips, dB (sheet %.1f)", ips, sheet.maximum10k);
            checkRange (name, levelAndThird (sheet.speed, 0.5, 10000.0, 30.0).first - maximum, sheet.maximum10k - 1.0, sheet.maximum10k + 1.0);
            std::snprintf (name, sizeof name, "maximum output at %.1f kHz over 1 kHz's, %.1f ips, dB (sheet %.1f)", sheet.highHz / 1000.0, ips, sheet.maximumHigh);
            checkRange (name, levelAndThird (sheet.speed, 0.5, sheet.highHz, 30.0).first - maximum, sheet.maximumHigh - 1.5, sheet.maximumHigh + 1.5);

            double low = -60.0, high = inDb;
            for (int i = 0; i < 14; ++i)
            {
                const double mid = 0.5 * (low + high);
                (levelAndThird (sheet.speed, 0.5, 1000.0, mid).first < maximum - 14.0 ? low : high) = mid;
            }
            std::snprintf (name, sizeof name, "3rd harmonic 14 dB under it, %.1f ips, dB", ips);
            checkRange (name, levelAndThird (sheet.speed, 0.5, 1000.0, low).second, -61.0, -56.0);
        }

        // Bias: too little distorts sooner and brightens, too much dulls the highs
        auto quiet = [&] (double bias, double hz, int speed)
        {
            TapeControls s;
            s.bias = bias;
            s.speed = speed;
            s.driveDb = -24.0;
            tape.setControls (s);
            tape.reset();
            return dbOf (gainAt (run (tape, sine (hz, 0.01, second / 2, rate)), hz, 0.01, rate));
        };
        checkRange ("Bias 0%: 10 kHz over 1 kHz, dB", quiet (0.0, 10000.0, 1) - quiet (0.0, 1000.0, 1), 3.0, 5.5);
        checkRange ("Bias 50%: 10 kHz over 1 kHz, dB", quiet (0.5, 10000.0, 1) - quiet (0.5, 1000.0, 1), -0.5, 0.1);
        checkRange ("Bias 100%: 10 kHz over 1 kHz, dB", quiet (1.0, 10000.0, 1) - quiet (1.0, 1000.0, 1), -3.0, -1.8);
        checkRange ("7.5 ips: 10 kHz over 1 kHz, dB", quiet (0.5, 10000.0, 0) - quiet (0.5, 1000.0, 0), -1.3, -0.7);
        const double under = levelAndThird (1, 0.0, 1000.0, -12.0).second, proper = levelAndThird (1, 0.5, 1000.0, -12.0).second,
                     over = levelAndThird (1, 1.0, 1000.0, -12.0).second;
        checkRange ("3rd harmonic at -12 dBFS, Bias 0% over 50%, dB", under - proper, 6.0, 16.0);
        checkRange ("3rd harmonic at -12 dBFS, Bias 100% over 50%, dB", over - proper, -5.0, -1.0);
    }

    //==============================================================================
    std::printf ("\nTransformer\n");
    {
        Transformer transformer;
        transformer.prepare (rate, 1);
        TransformerControls c;

        report ("saturation onset at Core Size 0%, Hz", Transformer::onsetHz (0.0));
        report ("saturation onset at Core Size 50%, Hz", Transformer::onsetHz (0.5));
        report ("saturation onset at Core Size 100%, Hz", Transformer::onsetHz (1.0));

        // Quiet: the resting inductance's high-pass, then the resonance and the DC blocker
        for (double drive : { -24.0, 0.0 })
            for (double size : { 0.0, 0.5, 1.0 })
                for (double hz : { 20.0, 100.0, 1000.0, 15000.0 })
                {
                    c.driveDb = drive;
                    c.coreSize = size;
                    transformer.setControls (c);
                    transformer.reset();
                    const double amplitude = 0.0001;
                    const auto out = run (transformer, sine (hz, amplitude, 2 * second, rate));
                    const double corner = Transformer::cornerHz (Transformer::onsetHz (size));
                    Biquad dc, resonance;
                    setDcBlocker (dc, rate);
                    resonance.setLowPass (Transformer::resonanceHz, Transformer::resonanceQ, oversampling * rate);
                    // The level match is made on the reference tones, the low one of which the core thins
                    const double matched = levelMatchFor (transformer.referenceGainFor (c));
                    const double expected = dbOf (hz / std::hypot (hz, corner) * std::abs (biquadResponse (dc, hz, rate))
                                                  * std::abs (biquadResponse (resonance, hz, oversampling * rate)) * matched);
                    char name[112];
                    std::snprintf (name, sizeof name, "quiet response, Drive %+.0f, Core %.0f%%, %.0f Hz (%+.2f dB)", drive, 100 * size, hz, expected);
                    checkRange (name, dbOf (gainAt (out, hz, amplitude, rate)) - expected, -0.5, 0.5);
                }

        // The level match: the reference and a low tone at the same level, averaged in dB
        for (double drive : { -24.0, 0.0, 12.0, 24.0 })
            for (double size : { 0.0, 0.5, 1.0 })
            {
                c.driveDb = drive;
                c.coreSize = size;
                transformer.setControls (c);
                double sum = 0.0;
                for (double hz : { referenceHz, Transformer::lowReferenceHz })
                {
                    transformer.reset();
                    sum += rmsDb (run (transformer, sine (hz, referenceAmplitude, second, rate))) - dbOf (referenceAmplitude / std::sqrt (2.0));
                }
                char name[112];
                std::snprintf (name, sizeof name, "reference and low tone (-12 dBFS), average level, Drive %+.0f, Core %.0f%%, dB", drive, 100 * size);
                checkRange (name, 0.5 * sum, -1.0, 0.5);   // a small core at +24 reaches the match's bound
            }

        // Saturated, the core keeps some inductance: the lows aren't lost against the mids
        c = {};
        c.driveDb = 24.0;
        transformer.setControls (c);
        transformer.reset();
        const double lowLevel = dbOf (gainAt (run (transformer, sine (110.0, referenceAmplitude, second, rate)), 110.0, referenceAmplitude, rate));
        transformer.reset();
        const double midLevel = dbOf (gainAt (run (transformer, sine (1000.0, referenceAmplitude, second, rate)), 1000.0, referenceAmplitude, rate));
        checkRange ("Drive +24: 110 Hz against 1 kHz, dB", lowLevel - midLevel, -6.0, 0.0);

        // The amplifier's limit: the mids distort too, driven hard
        transformer.reset();
        checkRange ("Drive +24: THD at 1 kHz, -12 dBFS, dB", thdDb (run (transformer, sine (1000.0, referenceAmplitude, second, rate)), 1000.0, rate), -20.0, -6.0);
        c.driveDb = 0.0;
        transformer.setControls (c);
        transformer.reset();
        checkRange ("Drive 0: THD at 100 Hz, -12 dBFS, dB", thdDb (run (transformer, sine (100.0, referenceAmplitude, second, rate)), 100.0, rate), -32.0, -18.0);

        // The lows saturate first, and more the lower they go
        for (double size : { 0.0, 0.5, 1.0 })
            for (double drive : { 0.0, 12.0, 24.0 })
            {
                c = {};
                c.coreSize = size;
                c.driveDb = drive;
                transformer.setControls (c);
                char line[160];
                int used = std::snprintf (line, sizeof line, "THD at -6 dBFS, Core %3.0f%%, Drive %+3.0f:", 100 * size, drive);
                for (double hz : { 40.0, 100.0, 300.0, 1000.0 })
                {
                    transformer.reset();
                    used += std::snprintf (line + used, sizeof line - (size_t) used, "  %4.0f Hz %6.1f dB", hz,
                                           thdDb (run (transformer, sine (hz, 0.5, second, rate)), hz, rate));
                }
                std::printf ("     %s\n", line);
            }

        c = {};
        transformer.setControls (c);
        transformer.reset();
        const double thd40 = thdDb (run (transformer, sine (40.0, 0.5, second, rate)), 40.0, rate);
        transformer.reset();
        const double thd400 = thdDb (run (transformer, sine (400.0, 0.5, second, rate)), 400.0, rate);
        checkRange ("Core 50%, Drive 0: 40 Hz distorts far more than 400 Hz, dB", thd40 - thd400, 30.0, 400.0);
        transformer.reset();
        const auto low = run (transformer, sine (40.0, 0.5, second, rate));
        checkRange ("mostly odd harmonics: 3rd over 2nd at 40 Hz, dB", harmonicDb (low, 40.0, 3, rate) - harmonicDb (low, 40.0, 2, rate), 15.0, 60.0);
        checkRange ("some even: 2nd at 40 Hz, dBc", harmonicDb (low, 40.0, 2, rate), -60.0, -25.0);

        c.coreSize = 1.0;
        transformer.setControls (c);
        transformer.reset();
        const double large = thdDb (run (transformer, sine (100.0, 0.5, second, rate)), 100.0, rate);
        c.coreSize = 0.0;
        transformer.setControls (c);
        transformer.reset();
        const double small = thdDb (run (transformer, sine (100.0, 0.5, second, rate)), 100.0, rate);
        checkRange ("a small core saturates sooner: THD at 100 Hz, Small over Large, dB", small - large, 20.0, 400.0);
    }

    //==============================================================================
    std::printf ("\nPedals: tapers and level\n");
    checkRange ("audio taper at half a turn", Pedal::audioTaper (0.5), 0.15, 0.15);
    checkRange ("W taper at a third of a turn", Pedal::wTaper (1.0 / 3.0), 0.444, 0.445);
    checkRange ("W taper at the middle", Pedal::wTaper (0.5), 0.5, 0.5);
    checkRange ("W taper at two thirds of a turn", Pedal::wTaper (2.0 / 3.0), 0.555, 0.556);
    {
        // The bias resistors and couplings, from the circuits
        checkRange ("Symmetric: input coupling into the follower, Hz", Overdrive::symmetric.inputHz1(), 23.0, 24.0);
        checkRange ("Asymmetric: high-pass before the clipping, Hz", Overdrive::asymmetric.inputHz2(), 88.0, 89.0);
        checkRange ("Asymmetric: Drive max, small-signal gain above 720 Hz, dB", dbOf (1.0 + Overdrive::asymmetric.feedbackR (1.0) / Overdrive::asymmetric.rg), 46.8, 47.0);
        checkRange ("Distortion: Gain max, ideal gain, dB", dbOf (1.0 + Distortion::feedbackR (1.0) / (1.0 / (1.0 / Distortion::r7 + 1.0 / Distortion::r8))), 67.2, 67.4);
    }

    auto smallSignal = [&] (auto& model, auto circuit, const char* label)
    {
        // Normalized at 1 kHz: the level match sets the absolute level
        const double amplitude = 0.0005;   // with Drive -24: 32 µV at the pedal, far below the diodes
        auto at = [&] (double hz)
        {
            model.reset();
            return gainAt (run (model, sine (hz, amplitude, 2 * second, rate)), hz, amplitude, rate);
        };
        Biquad dc;
        setDcBlocker (dc, rate);
        const bool blocker = std::is_same_v<std::decay_t<decltype (model)>, Overdrive>;
        auto expected = [&] (double hz) { return std::abs (circuit (hz)) * (blocker ? std::abs (biquadResponse (dc, hz, rate)) : 1.0); };
        const double reference = at (1000.0), expectedReference = expected (1000.0);
        double worst = 0.0;
        for (double hz : { 30.0, 100.0, 300.0, 700.0, 3000.0, 8000.0, 15000.0 })
            worst = std::max (worst, std::abs (dbOf (at (hz) / reference) - dbOf (expected (hz) / expectedReference)));
        char name[112];
        std::snprintf (name, sizeof name, "%s: quiet response against the circuit, 30 Hz-15 kHz, worst dB", label);
        checkRange (name, worst, 0.0, 0.15);
    };

    std::printf ("\nOverdrive\n");
    {
        Overdrive overdrive;
        overdrive.prepare (rate, 1);
        for (int variant : { 0, 1 })
            for (double gain : { 0.0, 0.5, 1.0 })
                for (double tone : { 0.0, 0.5, 1.0 })
                {
                    OverdriveControls c;
                    c.variant = variant; c.gain = gain; c.tone = tone; c.driveDb = -24.0;
                    overdrive.setControls (c);
                    char label[96];
                    std::snprintf (label, sizeof label, "%s, Gain %.0f%%, Tone %.0f%%", variant ? "Asymmetric" : "Symmetric", 100 * gain, 100 * tone);
                    smallSignal (overdrive, [&] (double hz) { return overdriveCircuit (Overdrive::circuitFor (variant), gain, tone, hz); }, label);
                }

        for (int variant : { 0, 1 })
            for (double drive : { -24.0, 0.0, 12.0, 24.0 })
                for (double gain : { 0.0, 1.0 })
                    {
                        OverdriveControls c;
                        c.variant = variant; c.gain = gain; c.driveDb = drive;
                        overdrive.setControls (c);
                        overdrive.reset();
                        const auto out = run (overdrive, guitarReference (second));
                        char name[112];
                        std::snprintf (name, sizeof name, "%s: reference level, Drive %+.0f, Gain %.0f%%, Tone 50%%, dB", variant ? "Asymmetric" : "Symmetric", drive, 100 * gain);
                        checkRange (name, loudnessDb (out) - loudnessDb (guitarReference (second)), -0.5, 0.5);
                    }

        // Level is a flat gain after the level match: the same change at every frequency, clipping or not
        for (double drive : { -24.0, 12.0 })
        {
            auto levels = [&] (double levelDb)
            {
                OverdriveControls c;
                c.variant = 1; c.driveDb = drive; c.levelDb = levelDb;
                overdrive.setControls (c);
                std::vector<double> out;
                for (double hz : { 100.0, 1000.0, 5000.0 })
                {
                    overdrive.reset();
                    out.push_back (rmsDb (run (overdrive, sine (hz, referenceAmplitude, second, rate))));
                }
                return out;
            };
            const auto flat = levels (0.0), down = levels (-12.0);
            double worst = 0.0;
            for (size_t i = 0; i < flat.size(); ++i)
                worst = std::max (worst, std::abs (down[i] - flat[i] + 12.0));
            char name[112];
            std::snprintf (name, sizeof name, "Asymmetric, Drive %+.0f: Level -12 dB, worst error at 100 Hz, 1 kHz, 5 kHz, dB", drive);
            checkRange (name, worst, 0.0, 0.01);
        }

        // Tone isn't level-matched: it changes the level as the circuit's tone stage does
        for (int variant : { 0, 1 })
            for (double gain : { 0.0, 1.0 })
                for (double tone : { 0.0, 0.25, 0.75, 1.0 })
                {
                    auto levelAt = [&] (double t)
                    {
                        OverdriveControls c;
                        c.variant = variant; c.gain = gain; c.tone = t; c.driveDb = -24.0;
                        overdrive.setControls (c);
                        overdrive.reset();
                        return gainAt (run (overdrive, sine (1000.0, 0.0005, second, rate)), 1000.0, 0.0005, rate);
                    };
                    const auto& k = Overdrive::circuitFor (variant);
                    const double change = dbOf (levelAt (tone) / levelAt (0.5));
                    const double expected = dbOf (std::abs (overdriveCircuit (k, gain, tone, 1000.0)) / std::abs (overdriveCircuit (k, gain, 0.5, 1000.0)));
                    char name[112];
                    std::snprintf (name, sizeof name, "%s, Gain %.0f%%: Tone %.0f%% level at 1 kHz against Tone 50%% (circuit %+.1f), dB",
                                   variant ? "Asymmetric" : "Symmetric", 100 * gain, 100 * tone, expected);
                    checkRange (name, change - expected, -0.15, 0.15);
                }

        // Asymmetric clipping adds even harmonics; symmetric barely any
        auto second2nd = [&] (int variant)
        {
            OverdriveControls c;
            c.variant = variant;
            overdrive.setControls (c);
            overdrive.reset();
            return harmonicDb (run (overdrive, sine (200.0, 0.25, second, rate)), 200.0, 2, rate);
        };
        const double sym = second2nd (0), asym = second2nd (1);
        report ("Symmetric: 2nd harmonic, 200 Hz at -12 dBFS, dBc", sym);
        report ("Asymmetric: 2nd harmonic, 200 Hz at -12 dBFS, dBc", asym);
        checkRange ("Asymmetric's 2nd harmonic over Symmetric's, dB", asym - sym, 20.0, 400.0);

        // The gain leg's 720 Hz high-pass: at low Gain the bass passes nearly clean while the mids clip
        OverdriveControls c;
        c.gain = 0.0;
        c.driveDb = -12.0;
        overdrive.setControls (c);
        overdrive.reset();
        const double low = thdDb (run (overdrive, sine (60.0, 0.25, second, rate)), 60.0, rate);
        overdrive.reset();
        const double mid = thdDb (run (overdrive, sine (1000.0, 0.25, second, rate)), 1000.0, rate);
        report ("Symmetric, Gain 0%, Drive -12: THD at 60 Hz, -12 dBFS, dB", low);
        report ("Symmetric, Gain 0%, Drive -12: THD at 1 kHz, -12 dBFS, dB", mid);
        checkRange ("Symmetric, Gain 0%, Drive -12: 1 kHz distorts more than 60 Hz, dB", mid - low, 20.0, 400.0);

        // Gain moves smoothly
        double worstStep = 0.0, previous = 0.0;
        for (int i = 0; i <= 100; ++i)
        {
            OverdriveControls g;
            g.gain = i / 100.0;
            g.driveDb = -12.0;
            overdrive.setControls (g);
            overdrive.reset();
            const double thd = thdDb (run (overdrive, sine (1000.0, 0.25, second / 4, rate)), 1000.0, rate);
            if (i > 0)
                worstStep = std::max (worstStep, std::abs (thd - previous));
            previous = thd;
        }
        checkRange ("Symmetric: largest THD change per 1% of Gain, Drive -12, dB", worstStep, 0.0, 1.5);
    }

    std::printf ("\nDistortion\n");
    {
        Distortion distortion;
        distortion.prepare (rate, 1);
        for (double gain : { 0.0, 0.5, 1.0 })
            for (double tone : { 0.0, 0.5, 1.0 })
            {
                DistortionControls c;
                c.gain = gain; c.tone = tone; c.driveDb = -24.0;
                distortion.setControls (c);
                char label[96];
                std::snprintf (label, sizeof label, "Distortion, Gain %.0f%%, Tone %.0f%%", 100 * gain, 100 * tone);
                smallSignal (distortion, [&] (double hz) { return distortionCircuit (gain, tone, hz); }, label);
            }

        for (double drive : { -24.0, 0.0, 12.0, 24.0 })
            for (double gain : { 0.0, 0.5, 1.0 })
                {
                    DistortionControls c;
                    c.gain = gain; c.driveDb = drive;
                    distortion.setControls (c);
                    distortion.reset();
                    const auto out = run (distortion, guitarReference (second));
                    char name[112];
                    std::snprintf (name, sizeof name, "Distortion: reference level, Drive %+.0f, Gain %.0f%%, Tone 50%%, dB", drive, 100 * gain);
                    checkRange (name, loudnessDb (out) - loudnessDb (guitarReference (second)), -0.5, 0.5);
                }

        // Volume is a flat gain after the level match
        for (double drive : { -24.0, 12.0 })
        {
            auto levels = [&] (double levelDb)
            {
                DistortionControls c;
                c.driveDb = drive; c.levelDb = levelDb;
                distortion.setControls (c);
                std::vector<double> out;
                for (double hz : { 100.0, 1000.0, 5000.0 })
                {
                    distortion.reset();
                    out.push_back (rmsDb (run (distortion, sine (hz, referenceAmplitude, second, rate))));
                }
                return out;
            };
            const auto flat = levels (0.0), down = levels (6.0);
            double worst = 0.0;
            for (size_t i = 0; i < flat.size(); ++i)
                worst = std::max (worst, std::abs (down[i] - flat[i] - 6.0));
            char name[112];
            std::snprintf (name, sizeof name, "Distortion, Drive %+.0f: Volume +6 dB, worst error at 100 Hz, 1 kHz, 5 kHz, dB", drive);
            checkRange (name, worst, 0.0, 0.01);
        }

        // Tone isn't level-matched: it changes the level as the circuit's filter does
        for (double gain : { 0.0, 1.0 })
            for (double tone : { 0.0, 0.25, 0.75, 1.0 })
            {
                auto levelAt = [&] (double t)
                {
                    DistortionControls c;
                    c.gain = gain; c.tone = t; c.driveDb = -24.0;
                    distortion.setControls (c);
                    distortion.reset();
                    return gainAt (run (distortion, sine (1000.0, 0.0005, second, rate)), 1000.0, 0.0005, rate);
                };
                const double change = dbOf (levelAt (tone) / levelAt (0.5));
                const double expected = dbOf (std::abs (distortionCircuit (gain, tone, 1000.0)) / std::abs (distortionCircuit (gain, 0.5, 1000.0)));
                char name[112];
                std::snprintf (name, sizeof name, "Distortion, Gain %.0f%%: Tone %.0f%% level at 1 kHz against Tone 50%% (circuit %+.1f), dB", 100 * gain, 100 * tone, expected);
                checkRange (name, change - expected, -0.15, 0.15);
            }

        // The op-amp: slew-limited, and it stops at its rails
        {
            Distortion::Coefficients co;
            const double fast = oversampling * rate;
            co.setRate (fast);
            co.setGain (1.0);
            co.setTone (1.0);
            Distortion::State s;
            double fastest = 0.0, highest = 0.0, previousVo = 0.0;
            for (int n = 0; n < (int) fast / 10; ++n)
            {
                s.step (0.5 * std::sin (2.0 * pi * 2000.0 * n / fast), co);
                if (n > 0)
                    fastest = std::max (fastest, std::abs (s.vo - previousVo) * fast);
                highest = std::max (highest, std::abs (s.vo));
                previousVo = s.vo;
            }
            checkRange ("op-amp's fastest swing, over its slew rate", fastest / Distortion::slewRate, 0.9, 1.0001);
            checkRange ("op-amp's highest output, V", highest, 3.0, Pedal::opAmpSwing);

            // The bandwidth: full Gain's response falls above about 400 Hz, with a peak near 700 Hz
            report ("op-amp stage at Gain 100%, 700 Hz over 100 Hz, dB", dbOf (std::abs (distortionCircuit (1.0, 1.0, 700.0) / distortionCircuit (1.0, 1.0, 100.0))));
        }

        // Hard clipping: far more distortion than the overdrive at the same settings
        DistortionControls c;
        distortion.setControls (c);
        distortion.reset();
        const auto out = run (distortion, sine (1000.0, 0.25, second, rate));
        report ("THD at -12 dBFS, defaults, dB", thdDb (out, 1000.0, rate));
        checkRange ("symmetric: 3rd over 2nd at -12 dBFS, defaults, dB", harmonicDb (out, 1000.0, 3, rate) - harmonicDb (out, 1000.0, 2, rate), 20.0, 400.0);

        // Gain moves smoothly: the THD only rises with it. Hard diodes go from clean to clipped
        // within a few percent of the knob (about 10 dB per 1% there), so the steps aren't bounded.
        double worstFall = 0.0, previous = 0.0;
        for (int i = 0; i <= 100; ++i)
        {
            DistortionControls g;
            g.gain = i / 100.0;
            g.driveDb = -24.0;
            distortion.setControls (g);
            distortion.reset();
            const double thd = thdDb (run (distortion, sine (1000.0, 0.25, second / 4, rate)), 1000.0, rate);
            if (i > 0)
                worstFall = std::max (worstFall, previous - thd);
            previous = thd;
        }
        checkRange ("largest fall in THD per 1% rise of Gain, Drive -24, dB", worstFall, -400.0, 0.2);
    }

    //==============================================================================
    std::printf ("\nAll models\n");
    {
        Tape tape;
        Transformer transformer;
        Overdrive overdrive;
        Distortion distortion;
        tape.prepare (rate, 2);
        transformer.prepare (rate, 2);
        overdrive.prepare (rate, 2);
        distortion.prepare (rate, 2);

        // DC: an asymmetric model hard-driven, the mean over the last half second
        auto mean = [&] (auto& model)
        {
            auto out = run (model, sine (200.0, 1.0, 2 * second, rate));
            double sum = 0.0;
            for (size_t n = out.size() - second / 2; n < out.size(); ++n)
                sum += out[n];
            return std::abs (sum / (double) (second / 2));
        };
        {
            TapeControls c; c.driveDb = 12.0; tape.setControls (c); tape.reset();
            checkRange ("Tape: DC at Drive +12, 0 dBFS", mean (tape), 0.0, 1e-3);
            TransformerControls t; t.driveDb = 12.0; transformer.setControls (t); transformer.reset();
            checkRange ("Transformer: DC at Drive +12, 0 dBFS", mean (transformer), 0.0, 1e-3);
            OverdriveControls o; o.variant = 1; o.gain = 1.0; overdrive.setControls (o); overdrive.reset();
            checkRange ("Overdrive Asymmetric: DC at Gain 100%, 0 dBFS", mean (overdrive), 0.0, 1e-3);
        }

        // Aliasing: 5 kHz at 0 dBFS, at 44.1 kHz, at each oversampling factor
        // The pedals clip hard: the Distortion's op-amp leaves its rails at full slew, and its diodes
        // clip those edges, so their harmonics fall slowly and the high ones fold back even at 8x
        auto overdriveLimit = [] (double drive) { return drive > 12.0 ? -43.0 : drive > 0.0 ? -47.0 : -51.0; };
        auto distortionLimit = [] (double) { return -31.0; };
        auto aliasing = [] (auto model, const char* label, int factor, double drive)
        {
            model.prepare (44100.0, 1);
            using Controls = std::decay_t<decltype (model.controls())>;
            Controls c;
            c.driveDb = drive;
            model.setControls (c);
            char name[96];
            std::snprintf (name, sizeof name, "%s at %dx: worst alias, 5 kHz 0 dBFS Drive %+.0f at 44.1 kHz, dBc", label, factor, drive);
            const double db = worstAliasDb (model, 5000.0, 1.0, 44100.0);
            report (name, db);
            return db;
        };
        for (double drive : { 0.0, 12.0, 24.0 })
        {
            char name[96];
            aliasing (TapeModel<2>(), "Tape", 2, drive);
            aliasing (TapeModel<4>(), "Tape", 4, drive);
            const double tapeDb = aliasing (TapeModel<oversampling>(), "Tape", oversampling, drive);
            aliasing (TransformerModel<2>(), "Transformer", 2, drive);
            aliasing (TransformerModel<4>(), "Transformer", 4, drive);
            const double transformerDb = aliasing (TransformerModel<oversampling>(), "Transformer", oversampling, drive);
            std::snprintf (name, sizeof name, "Transformer aliasing at Drive %+.0f, dBc", drive);
            checkRange (name, transformerDb, -300.0, drive > 12.0 ? -60.0 : drive > 0.0 ? -75.0 : -100.0);
            // Tape at Drive +24 goes past H's limit, which is clipped at the oversampled rate
            std::snprintf (name, sizeof name, "Tape aliasing at Drive %+.0f, dBc", drive);
            checkRange (name, tapeDb, -300.0, drive > 12.0 ? -65.0 : -75.0);
            aliasing (OverdriveModel<2>(), "Overdrive", 2, drive);
            const double overdriveDb = aliasing (OverdriveModel<oversampling>(), "Overdrive", oversampling, drive);
            std::snprintf (name, sizeof name, "Overdrive aliasing at Drive %+.0f, dBc", drive);
            checkRange (name, overdriveDb, -300.0, overdriveLimit (drive));
            aliasing (DistortionModel<2>(), "Distortion", 2, drive);
            const double distortionDb = aliasing (DistortionModel<oversampling>(), "Distortion", oversampling, drive);
            std::snprintf (name, sizeof name, "Distortion aliasing at Drive %+.0f, dBc", drive);
            checkRange (name, distortionDb, -300.0, distortionLimit (drive));
        }

        // Stability: everything up, a 20 kHz sine, noise, square bursts and silence
        {
            const auto signal = torture (rate);
            double peak = 0.0;
            for (int speed = 0; speed < 3; ++speed)
                for (double bias : { 0.0, 1.0 })
                {
                    TapeControls c; c.driveDb = 24.0; c.speed = speed; c.bias = bias;
                    tape.setControls (c); tape.reset();
                    const bool finite = allFinite (tape, signal, peak);
                    char name[96];
                    std::snprintf (name, sizeof name, "Tape stable at Drive +24, %.1f ips, Bias %.0f%% (peak)", Tape::speedsIps[speed], 100 * bias);
                    checkRange (name, finite ? peak : 1e9, 0.0, 2.0);
                }

            for (double size : { 0.0, 1.0 })
            {
                TransformerControls c; c.driveDb = 24.0; c.coreSize = size;
                transformer.setControls (c); transformer.reset();
                const bool finite = allFinite (transformer, signal, peak);
                // The inductance's high-pass overshoots a full-scale square's steps, as any AC coupling does
                checkRange (size > 0.5 ? "Transformer stable at Drive +24, Large (peak)" : "Transformer stable at Drive +24, Small (peak)", finite ? peak : 1e9, 0.0, 4.0);
            }

            // Bad input: NaN and infinity for a block, then a tone; and a huge finite input. Each model
            // must come back finite.
            auto recovers = [&] (auto& model, const char* label)
            {
                model.reset();
                std::vector<float> bad (256, std::numeric_limits<float>::quiet_NaN());
                for (size_t n = 0; n < bad.size(); n += 2) bad[n] = std::numeric_limits<float>::infinity();
                for (size_t n = 128; n < 160; ++n) bad[n] = 1e30f;
                for (float x : sine (100.0, 0.5, second / 4, rate)) bad.push_back (x);
                double badPeak = 0.0;
                const bool ok = allFinite (model, bad, badPeak);
                char name[96];
                std::snprintf (name, sizeof name, "%s: finite after NaN, infinity and 1e30 input", label);
                checkRange (name, ok ? 1.0 : 0.0, 1.0, 1.0);
            };
            // Bias 0%: quiet sounds drop away, but must keep their polarity (c never goes negative)
            for (double biasValue : { 0.0, 0.0001, 0.01 })
            {
                TapeControls t; t.bias = biasValue; tape.setControls (t); tape.reset();
                const auto in = sine (1000.0, 0.01, second / 2, rate);
                const auto out = run (tape, in);
                double dotProduct = 0.0, energy = 0.0;
                for (size_t n = out.size() / 2; n + SaturationDsp::latencySamples < out.size(); ++n)
                {
                    dotProduct += (double) out[n + SaturationDsp::latencySamples] * in[n];
                    energy += (double) in[n] * in[n];
                }
                char name[96];
                std::snprintf (name, sizeof name, "Tape at Bias %g%%: quiet 1 kHz keeps its polarity (gain)", 100.0 * biasValue);
                checkRange (name, dotProduct / energy, 0.0, 10.0);
            }

            {
                TapeControls t; tape.setControls (t); recovers (tape, "Tape");
                TransformerControls f; f.coreSize = 0.0; f.driveDb = 24.0; transformer.setControls (f); recovers (transformer, "Transformer");
                OverdriveControls o; o.variant = 1; overdrive.setControls (o); recovers (overdrive, "Overdrive");
                DistortionControls d; d.gain = 1.0; distortion.setControls (d); recovers (distortion, "Distortion");
            }

            for (int variant : { 0, 1 })
                for (double gain : { 0.0, 1.0 })
                    for (double tone : { 0.0, 1.0 })
                    {
                        OverdriveControls c; c.driveDb = 24.0; c.variant = variant; c.gain = gain; c.tone = tone;
                        overdrive.setControls (c); overdrive.reset();
                        const bool finite = allFinite (overdrive, signal, peak);
                        char name[96];
                        std::snprintf (name, sizeof name, "Overdrive stable at Drive +24, %s, Gain %.0f%%, Tone %.0f%% (peak)", variant ? "Asym" : "Sym", 100 * gain, 100 * tone);
                        checkRange (name, finite ? peak : 1e9, 0.0, 2.0);
                    }
            for (double gain : { 0.0, 1.0 })
                for (double tone : { 0.0, 1.0 })
                {
                    DistortionControls c; c.driveDb = 24.0; c.gain = gain; c.tone = tone;
                    distortion.setControls (c); distortion.reset();
                    const bool finite = allFinite (distortion, signal, peak);
                    char name[96];
                    std::snprintf (name, sizeof name, "Distortion stable at Drive +24, Gain %.0f%%, Tone %.0f%% (peak)", 100 * gain, 100 * tone);
                    checkRange (name, finite ? peak : 1e9, 0.0, 2.0);
                }

            // Switching speed while playing: finite, no jumps beyond the signal's own
            TapeControls c;
            tape.setControls (c); tape.reset();
            auto tone = sine (440.0, 0.5, second, rate);
            float* channels[2] = { nullptr, nullptr };
            std::vector<float> right (tone.size());
            bool finite = true;
            double jump = 0.0, last = 0.0;
            for (size_t position = 0; position < tone.size(); position += 256)
            {
                c.speed = (int) (position / 256) % 3;
                tape.setControls (c);
                channels[0] = tone.data() + position;
                channels[1] = right.data() + position;
                const size_t length = std::min<size_t> (256, tone.size() - position);
                tape.process (channels, 2, (int) length);
                for (size_t n = position; n < position + length; ++n)
                {
                    finite = finite && std::isfinite (tone[n]);
                    if (n > 0) jump = std::max (jump, (double) std::abs (tone[n] - last));
                    last = tone[n];
                }
            }
            checkRange ("Tape switching speed every 256 samples: largest step", finite ? jump : 1e9, 0.0, 0.1);
        }

        // Cost, per channel at 48 kHz
        std::printf ("\nCost\n");
        TapeControls tc; tape.setControls (tc);
        TransformerControls xc; transformer.setControls (xc);
        OverdriveControls oc; overdrive.setControls (oc);
        DistortionControls dc; distortion.setControls (dc);
        const double tapeNs = nsPerSample (tape, rate), transformerNs = nsPerSample (transformer, rate);
        const double overdriveNs = nsPerSample (overdrive, rate), distortionNs = nsPerSample (distortion, rate);
        report ("Tape, ns per sample per channel", tapeNs);
        report ("Transformer, ns per sample per channel", transformerNs);
        report ("Overdrive, ns per sample per channel", overdriveNs);
        report ("Distortion, ns per sample per channel", distortionNs);
        checkCost ("Tape: share of one core per channel at 48 kHz, %", 100.0 * tapeNs * rate * 1e-9, 0.0, 5.0);
        checkCost ("Transformer: share of one core per channel at 48 kHz, %", 100.0 * transformerNs * rate * 1e-9, 0.0, 6.0);
        checkCost ("Overdrive: share of one core per channel at 48 kHz, %", 100.0 * overdriveNs * rate * 1e-9, 0.0, 5.0);
        checkCost ("Distortion: share of one core per channel at 48 kHz, %", 100.0 * distortionNs * rate * 1e-9, 0.0, 5.0);
    }

    //==========================================================================
    std::printf ("\nThe editor's picture\n");
    {
        const auto maxError = [] (const std::array<std::vector<float>, 2>& c)
        {
            double e = 0.0;
            for (size_t i = 0; i < c[0].size(); ++i)
                e = std::max (e, (double) std::abs (c[0][i] - c[1][i]));
            return e;
        };
        const auto through = previewCycle ([] (float*, int) {}, 48000.0, 110.0, -12.0, 200);
        checkRange ("picture: passed through, out matches in (largest difference)", maxError (through), 0.0, 1e-3);

        // A 2 ms delay and an inversion: the shape lines up with the input all the same
        std::vector<float> ring (96, 0.0f);
        size_t at = 0;
        const auto delayed = previewCycle ([&] (float* data, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const float x = data[i];
                data[i] = -ring[at];
                ring[at] = x;
                at = (at + 1) % ring.size();
            }
        }, 48000.0, 110.0, -12.0, 200);
        checkRange ("picture: delayed and inverted, lined up with in (largest difference)", maxError (delayed), 0.0, 2e-3);

        const auto clipped = previewCycle ([] (float* data, int n)
        {
            for (int i = 0; i < n; ++i)
                data[i] = std::clamp (4.0f * data[i], -0.5f, 0.5f);
        }, 48000.0, 110.0, -12.0, 200);
        checkRange ("picture: a hard clipper's flat top, a quarter cycle in", clipped[1][50], 0.4999, 0.5001);

        const auto five = previewCycle ([] (float*, int) {}, 48000.0, 110.0, -12.0, 600, 5);
        checkRange ("picture: five cycles passed through, out matches in (largest difference)", maxError (five), 0.0, 1e-3);
    }

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "passed" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
