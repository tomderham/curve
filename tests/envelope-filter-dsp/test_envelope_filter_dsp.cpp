// Checks the Envelope Filter node's processing against its design: the 2x half-bands; the Optical
// model's circuit (the envelope amplifier's gain at both Level ends, the resting frequency across
// Range, the peak against the cells, the sweep on a note and the cell's slow recovery); the Synth
// model's 24 dB/oct slope, resonance and self-oscillation, its follower's Attack, Release and
// Gate, the VCA, the Key input, linked envelopes and the inverted LFO; the Trigger model's sweep
// (and no sweep with a slow Attack and a short Decay), ranges, filter modes, Blend's polarities,
// Down and Off; the Wah model's operating point and sweep; Position's smoothing; and the cost.
// Build and run: tests/envelope-filter-dsp/run.sh

#include "../../Source/Plugins/EnvelopeFilterDsp.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

using namespace EnvelopeFilterDsp;

namespace
{
int failures = 0;
constexpr double rate = 48000.0;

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

double db (double gain) { return 20.0 * std::log10 (std::max (gain, 1e-12)); }

/** Runs a model over one or two channels of audio, in blocks. */
template <class Model>
void run (Model& m, std::vector<float>& left, std::vector<float>* right = nullptr, int block = 256)
{
    for (size_t start = 0; start < left.size(); start += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, left.size() - start);
        float* data[] = { left.data() + start, right != nullptr ? right->data() + start : nullptr };
        m.process (data, right != nullptr ? 2 : 1, n);
    }
}

std::vector<float> sine (double hz, double amplitude, double seconds)
{
    std::vector<float> v ((size_t) (seconds * rate));
    for (size_t i = 0; i < v.size(); ++i)
        v[i] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) i / rate));
    return v;
}

double rms (const std::vector<float>& v, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i)
        sum += (double) v[i] * v[i];
    return std::sqrt (sum / (double) std::max<size_t> (1, to - from));
}

/** A fresh model's gain for a small sine, over the second half of a run. */
template <class Model, class Setup>
double gainAt (Setup setup, double hz, double amplitude = 0.01, double seconds = 0.2)
{
    Model m;
    setup (m);
    auto v = sine (hz, amplitude, seconds);
    run (m, v);
    return rms (v, v.size() / 2, v.size()) / (amplitude / std::sqrt (2.0));
}

/** The frequency of the largest gain between two frequencies, in 1% steps. */
template <class Model, class Setup>
double peakBetween (Setup setup, double low, double high, double& peakGain)
{
    double best = 0.0, bestHz = low;
    for (double hz = low; hz <= high; hz *= 1.01)
    {
        const double g = gainAt<Model> (setup, hz);
        if (g > best)
        {
            best = g;
            bestHz = hz;
        }
    }
    peakGain = best;
    return bestHz;
}

/** A signal's frequency from its upward zero crossings. */
double frequencyOf (const std::vector<float>& v, size_t from)
{
    long first = -1, last = -1;
    int crossings = 0;
    for (size_t i = from + 1; i < v.size(); ++i)
    {
        if (v[i - 1] < 0.0f && v[i] >= 0.0f)
        {
            if (first < 0)
                first = (long) i;
            last = (long) i;
            ++crossings;
        }
    }
    return crossings > 1 ? (crossings - 1) * rate / (double) (last - first) : 0.0;
}

//==============================================================================
void testHalfBand()
{
    std::printf ("\nHalf-band filters\n");
    for (double hz : { 1000.0, 15000.0 })
    {
        HalfBand::Up up;
        HalfBand::Down down;
        double in = 0.0, out = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            const double x = std::sin (2.0 * pi * hz * i / rate);
            double a, b;
            up.process (x, a, b);
            const double y = down.process (a, b);
            if (i >= 24000)
            {
                in += x * x;
                out += y * y;
            }
        }
        char name[80];
        std::snprintf (name, sizeof (name), "up and down, gain at %.0f Hz (dB)", hz);
        checkRange (name, 10.0 * std::log10 (out / in), -0.05, 0.05);
    }

    // The image of a 3 kHz tone at 2x lies at 45 kHz (48 kHz less 3)
    HalfBand::Up up;
    std::complex<double> tone = 0.0, image = 0.0;
    for (int i = 0; i < 48000; ++i)
    {
        double a, b;
        up.process (std::sin (2.0 * pi * 3000.0 * i / rate), a, b);
        if (i < 4800)
            continue;
        for (int k = 0; k < 2; ++k)
        {
            const double t = (2.0 * i + k) / (2.0 * rate), v = k == 0 ? a : b;
            tone += v * std::polar (1.0, -2.0 * pi * 3000.0 * t);
            image += v * std::polar (1.0, -2.0 * pi * 45000.0 * t);
        }
    }
    checkRange ("up: the image of 3 kHz, below the tone (dB)", db (std::abs (image) / std::abs (tone)), -200.0, -70.0);
}

//==============================================================================
void testOptical()
{
    std::printf ("\nOptical\n");
    checkRange ("envelope amplifier's gain, Level 0 (dB)", db (Optical::envelopeGain (0.0)), 26.0, 27.0);
    checkRange ("envelope amplifier's gain, Level 100% (dB)", db (Optical::envelopeGain (1.0)), 46.5, 47.5);
    checkRange ("envelope amplifier's gain, Level 50% (dB)", db (Optical::envelopeGain (0.5)), 37.0, 41.0);

    const auto resting = [] (double range)
    {
        Optical m;
        OpticalControls c;
        c.range = range;
        m.setControls (c);
        m.prepare (rate, 1);
        return m.getFilterHz();
    };
    checkRange ("resting peak, Range 0 (Hz): the LED dark, 220k alone", resting (0.0), 35.0, 37.0);
    checkRange ("resting peak, Range 50% (Hz)", resting (0.5), 180.0, 300.0);
    checkRange ("resting peak, Range 100% (Hz): the LED dimly lit", resting (1.0), 380.0, 520.0);

    // The circuit's peak, against the bridge's frequency for the cells' resistances
    for (double position : { 0.0, 0.5, 1.0 })
    {
        const auto setup = [position] (Optical& m)
        {
            OpticalControls c;
            c.source.source = Source::pedal;
            c.source.position = position;
            m.setControls (c);
            m.prepare (rate, 1);
        };
        Optical probe;
        setup (probe);
        auto quiet = sine (1000.0, 1e-4, 0.05);
        run (probe, quiet);
        const double predicted = probe.getFilterHz();

        double peakGain;
        const double peak = peakBetween<Optical> (setup, 0.85 * predicted, 1.18 * predicted, peakGain);
        const double below = gainAt<Optical> (setup, peak / 4.0);
        char name[96];
        std::snprintf (name, sizeof (name), "pedal %.0f%%: the circuit's peak over the bridge's frequency", position * 100.0);
        checkRange (name, peak / predicted, 0.95, 1.05);
        std::snprintf (name, sizeof (name), "pedal %.0f%%: the peak over the level 2 octaves below (dB)", position * 100.0);
        checkRange (name, db (peakGain / below), 12.0, 24.0);
        if (position == 0.0)
            checkRange ("pedal heel: the resting frequency (Hz)", predicted, 180.0, 300.0);
        if (position == 1.0)
            checkRange ("pedal toe: as high as the envelope reaches (Hz)", predicted, 3500.0, 5000.0);
    }

    // How hard you play sets how far the peak sweeps (Input +12 dB, Level 50%); the cell's slow part
    // lets it down slowly
    {
        const auto sweptTo = [] (double dbfs, double level, double& rest)
        {
            Optical m;
            OpticalControls c;
            c.level = level;
            c.range = 0.3;
            m.setControls (c);
            m.prepare (rate, 1);
            rest = m.getFilterHz();
            auto note = sine (196.0, std::pow (10.0, dbfs / 20.0), 0.3);
            double top = 0.0;
            for (size_t start = 0; start < note.size(); start += 240)
            {
                float* data[] = { note.data() + start };
                m.process (data, 1, (int) std::min<size_t> (240, note.size() - start));
                top = std::max (top, m.getFilterHz());
            }
            return top;
        };
        double rest;
        checkRange ("a -45 dBFS note barely moves the peak (x rest)", sweptTo (-45.0, 0.5, rest) / rest, 0.99, 1.2);
        checkRange ("a -35 dBFS note sweeps it part way (Hz)", sweptTo (-35.0, 0.5, rest), 1000.0, 2800.0);
        checkRange ("a -25 dBFS note sweeps it near the top (Hz)", sweptTo (-25.0, 0.5, rest), 3000.0, 5000.0);
        checkRange ("Level 0: a -35 dBFS note doesn't move it (x rest)", sweptTo (-35.0, 0.0, rest) / rest, 0.99, 1.05);
    }
    {
        Optical m;
        OpticalControls c;
        c.level = 1.0;
        m.setControls (c);
        m.prepare (rate, 1);
        const double rest = m.getFilterHz();
        auto note = sine (220.0, 0.03, 0.3);
        run (m, note);
        checkRange ("Level 100%: the detector's capacitor on a -30 dBFS note (V)", m.getDetectorVolts(), 3.5, 5.0);

        std::vector<float> silence ((size_t) (0.1 * rate), 0.0f);
        run (m, silence);
        const double after100 = m.getFilterHz();
        run (m, silence);
        run (m, silence);
        const double after300 = m.getFilterHz();
        std::vector<float> more ((size_t) (1.7 * rate), 0.0f);
        run (m, more);
        checkRange ("100 ms after the note, the peak (x rest): the cell lags", after100 / rest, 1.4, 10.0);
        check ("300 ms after the note, lower still, but not yet at rest", after300 < after100 && after300 > 1.05 * rest);
        checkRange ("2 s after the note, back at rest (x rest)", m.getFilterHz() / rest, 0.99, 1.02);
    }

    // The Input control: the output level stays the same
    {
        double out[2];
        for (int i = 0; i < 2; ++i)
        {
            Optical m;
            OpticalControls c;
            c.inputDb = i == 0 ? 0.0 : 24.0;
            c.source.source = Source::pedal;
            c.source.position = 0.0;
            m.setControls (c);
            m.prepare (rate, 1);
            auto v = sine (3000.0, 0.001, 0.2);
            run (m, v);
            out[i] = rms (v, v.size() / 2, v.size());
        }
        checkRange ("Input 0 and +24 dB, a quiet tone: the output level matches (dB)", db (out[1] / out[0]), -0.1, 0.1);
    }

    // A mono source into one side of a stereo node isn't halved
    {
        double top[2];
        for (int stereo = 0; stereo < 2; ++stereo)
        {
            Optical m;
            OpticalControls c;
            c.level = 0.5;
            m.setControls (c);
            m.prepare (rate, stereo + 1);
            auto l = sine (196.0, 0.018, 0.3);
            std::vector<float> r (l.size(), 0.0f);
            run (m, l, stereo == 1 ? &r : nullptr);
            top[stereo] = m.getFilterHz();
        }
        checkRange ("one side of a stereo node sweeps as far as mono (ratio)", top[1] / top[0], 0.98, 1.02);
    }

    // Loud and silent input stay finite, and the output's level is about the input's
    {
        Optical m;
        OpticalControls c;
        c.level = 1.0;
        c.range = 1.0;
        m.setControls (c);
        m.prepare (rate, 2);
        auto l = sine (110.0, 1.0, 0.5), r = sine (165.0, 1.0, 0.5);
        run (m, l, &r);
        bool finite = true;
        double largest = 0.0;
        for (size_t i = 0; i < l.size(); ++i)
        {
            finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
            largest = std::max (largest, (double) std::abs (l[i]));
        }
        check ("0 dBFS into both channels: finite", finite);
        checkRange ("0 dBFS: the op-amps' swing holds the output (peak, full scale)", largest, 0.1, 4.0);
    }
}

//==============================================================================
void testSynth()
{
    std::printf ("\nSynth\n");
    const auto fixed = [] (double cutoff, double resonance)
    {
        return [cutoff, resonance] (Synth& m)
        {
            SynthControls c;
            c.cutoffHz = cutoff;
            c.resonance = resonance;
            c.sweepOctaves = 0.0;
            c.source.lfo.depth = 0.0;
            m.setControls (c);
            m.prepare (rate, 1);
        };
    };

    for (double cutoff : { 200.0, 2000.0 })
    {
        char name[96];
        std::snprintf (name, sizeof (name), "%.0f Hz, no resonance: gain at the cutoff (dB)", cutoff);
        checkRange (name, db (gainAt<Synth> (fixed (cutoff, 0.0), cutoff)), -13.0, -11.0);
        std::snprintf (name, sizeof (name), "%.0f Hz: the slope from 2x to 4x the cutoff (dB/oct)", cutoff);
        checkRange (name, db (gainAt<Synth> (fixed (cutoff, 0.0), 4.0 * cutoff)) - db (gainAt<Synth> (fixed (cutoff, 0.0), 2.0 * cutoff)), -25.0, -20.0);
        std::snprintf (name, sizeof (name), "%.0f Hz, Resonance 90%%: gain at the cutoff (dB)", cutoff);
        checkRange (name, db (gainAt<Synth> (fixed (cutoff, 0.9), cutoff)), 15.0, 26.0);
    }

    for (double cutoff : { 100.0, 1000.0, 5000.0 })
    {
        Synth m;
        fixed (cutoff, 1.0) (m);
        std::vector<float> v ((size_t) rate, 0.0f);
        v[0] = 0.01f;
        run (m, v);
        double largest = 0.0;
        for (size_t i = v.size() / 2; i < v.size(); ++i)
            largest = std::max (largest, (double) std::abs (v[i]));
        char name[96];
        std::snprintf (name, sizeof (name), "Resonance 100%%, %.0f Hz: oscillates, at (x the cutoff)", cutoff);
        checkRange (name, frequencyOf (v, v.size() / 2) / cutoff, 0.97, 1.01);
        std::snprintf (name, sizeof (name), "Resonance 100%%, %.0f Hz: the tanhs bound it (peak)", cutoff);
        checkRange (name, largest, 0.1, 1.0);
    }

    // The follower: Attack and Release limit the slew; at 0 it follows
    {
        Follower f;
        f.prepare (rate);
        FollowerControls c;
        c.sensitivityDb = 12.0;
        c.attack = 1.0;
        c.release = 2.0;
        const auto feed = [&] (double amplitude, double seconds)
        {
            for (int i = 0; i < (int) (seconds * rate); ++i)
                f.process (std::abs (amplitude * std::sin (2.0 * pi * 220.0 * i / rate)), c);
            return f.getCv();
        };
        checkRange ("Attack 1 s: half way after 0.5 s", feed (0.5, 0.5), 0.45, 0.52);
        checkRange ("Attack 1 s: full after 1.2 s", feed (0.5, 0.7), 0.9, 1.0);
        const double top = f.getCv();
        checkRange ("Release 2 s: a quarter down after 0.5 s", top - feed (0.0, 0.5), 0.23, 0.26);

        f.reset();
        c.attack = c.release = 0.0;
        checkRange ("Attack 0: a -6 dBFS note, 50 ms in", feed (0.5, 0.05), 0.9, 1.0);
        checkRange ("Release 0: 100 ms after it stops", feed (0.0, 0.1), 0.0, 0.05);

        // Gate: opens over 0.5, closes under 0.35
        f.reset();
        c.sensitivityDb = 0.0;
        c.gate = true;
        check ("Gate: a 0.4 peak doesn't open it", feed (0.4, 0.2) < 0.5);
        check ("Gate: a 0.6 peak opens it", feed (0.6, 0.2) > 0.99 && f.isOpen());
        check ("Gate: falling to 0.4 keeps it open", feed (0.4, 0.2) > 0.99);
        check ("Gate: falling to 0.3 closes it", feed (0.3, 0.2) < 0.01 && ! f.isOpen());
    }

    // The VCA: silence between notes
    {
        Synth m;
        SynthControls c;
        c.vca = true;
        c.cutoffHz = 2000.0;
        c.follower.release = 0.05;
        c.source.lfo.depth = 0.0;
        m.setControls (c);
        m.prepare (rate, 1);
        auto v = sine (220.0, 0.25, 0.3);
        v.resize ((size_t) (0.6 * rate), 0.0f);
        // a little noise after the note, which the VCA shuts out with the envelope
        uint32_t seed = 1;
        for (size_t i = (size_t) (0.3 * rate); i < v.size(); ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            v[i] = (float) (1e-4 * ((double) (seed >> 8) / 16777216.0 - 0.5));
        }
        run (m, v);
        checkRange ("VCA: the note through (rms)", rms (v, (size_t) (0.2 * rate), (size_t) (0.3 * rate)), 0.05, 0.4);
        checkRange ("VCA: 0.2 s after, the noise floor shut out (rms)", rms (v, (size_t) (0.5 * rate), v.size()), 0.0, 1e-6);
    }

    // The Key input moves the filter while the main input is silent; without one, nothing does
    {
        SynthControls c;
        c.keyInput = true;
        c.sweepOctaves = 6.0;
        c.source.lfo.depth = 0.0;
        Synth m;
        m.setControls (c);
        m.prepare (rate, 1);
        std::vector<float> main ((size_t) (0.2 * rate), 0.0f);
        auto key = sine (220.0, 0.5, 0.2);
        for (size_t start = 0; start < main.size(); start += 256)
        {
            const int n = (int) std::min<size_t> (256, main.size() - start);
            float* data[] = { main.data() + start };
            const float* keys[] = { key.data() + start };
            m.process (data, 1, n, keys, 1);
        }
        checkRange ("Key input: the envelope from the key", m.getEnvelope(), 0.9, 1.0);
        checkRange ("Key input: the filter swept up 6 octaves (Hz)", m.getFilterHz(), 10000.0, 13500.0);

        Synth none;
        none.setControls (c);
        none.prepare (rate, 1);
        auto note = sine (220.0, 0.5, 0.2);
        run (none, note);
        checkRange ("Key input with none connected: no envelope", none.getEnvelope(), 0.0, 1e-9);
    }

    // Per channel or linked
    for (bool linked : { false, true })
    {
        SynthControls c;
        c.linked = linked;
        c.source.lfo.depth = 0.0;
        Synth m;
        m.setControls (c);
        m.prepare (rate, 2);
        auto l = sine (220.0, 0.5, 0.2);
        std::vector<float> r (l.size(), 0.0f);
        run (m, l, &r);
        if (linked)
            check ("Linked: both channels get the mix's envelope", m.getEnvelope (0) > 0.5 && std::abs (m.getEnvelope (0) - m.getEnvelope (1)) < 1e-12);
        else
            check ("Per channel: the silent channel's envelope stays at 0", m.getEnvelope (0) > 0.9 && m.getEnvelope (1) < 1e-9);
    }

    // The LFO on the level, inverted on the right: the channels rise and fall in turn
    {
        SynthControls c;
        c.sweepOctaves = 0.0;
        c.cutoffHz = 5000.0;
        c.lfoTarget = Synth::toVca;
        c.invertedStereo = true;
        c.source.lfo = { 4.0, Lfo::triangle, 1.0 };
        Synth m;
        m.setControls (c);
        m.prepare (rate, 2);
        auto l = sine (440.0, 0.25, 1.0), r = l;
        run (m, l, &r);
        std::vector<double> a, b;
        const size_t window = (size_t) (rate / 100.0);
        for (size_t start = (size_t) (0.25 * rate); start + window < l.size(); start += window)
        {
            a.push_back (rms (l, start, start + window));
            b.push_back (rms (r, start, start + window));
        }
        double meanA = 0.0, meanB = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            meanA += a[i] / (double) a.size();
            meanB += b[i] / (double) b.size();
        }
        double together = 0.0, lsum = 0.0, rsum = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            together += (a[i] - meanA) * (b[i] - meanB);
            lsum += (a[i] - meanA) * (a[i] - meanA);
            rsum += (b[i] - meanB) * (b[i] - meanB);
        }
        checkRange ("Stereo Inverted: correlation of the channels' levels", together / std::sqrt (lsum * rsum), -1.0, -0.8);
    }
}

//==============================================================================
void testTrigger()
{
    std::printf ("\nTrigger\n");
    checkRange ("Attack's law at 0 (s)", Trigger::attackFor (0.0), 0.00099, 0.00101);
    checkRange ("Attack's law at 100% (s)", Trigger::attackFor (1.0), 0.99, 1.01);
    checkRange ("Decay's law at 0 (s)", Trigger::decayFor (0.0), 0.0199, 0.0201);
    checkRange ("Decay's law at 100% (s)", Trigger::decayFor (1.0), 4.99, 5.01);
    checkRange ("Sensitivity 50%: the threshold (dBFS)", db (Trigger::thresholdFor (0.5)), -35.01, -34.99);
    checkRange ("each Range an octave above the last", Trigger::filterHzFor (3000.0, 2) / Trigger::filterHzFor (3000.0, 1), 1.9999, 2.0001);

    // The LED's current on a log scale: the filter rests within reach of a guitar's notes, and the
    // sweep spends about as long in each octave rather than jumping clear of the bottom at once
    {
        const auto hzAt = [] (double drive) { return Trigger::filterHzFor (PhaserDsp::Optical::ldrOhms (Trigger::ledMilliamps (drive)), 2); };
        checkRange ("Range 3, at rest (Hz)", hzAt (0.0), 120.0, 250.0);
        checkRange ("Range 3, at full sweep (Hz)", hzAt (1.0), 10000.0, 16000.0);
        const double octaves = std::log2 (hzAt (1.0) / hzAt (0.0));
        checkRange ("a tenth of the sweep: its share of the octaves", std::log2 (hzAt (0.1) / hzAt (0.0)) / octaves, 0.06, 0.16);
        checkRange ("half the sweep: its share of the octaves", std::log2 (hzAt (0.5) / hzAt (0.0)) / octaves, 0.4, 0.6);
    }

    const auto pluck = [] (double seconds)
    {
        auto v = sine (220.0, 0.3, seconds);
        for (size_t i = 0; i < v.size(); ++i)
            v[i] *= (float) std::exp (-(double) i / rate / 0.1);
        v.resize ((size_t) rate, 0.0f);
        return v;
    };

    // A note fires the sweep; Decay brings it back
    {
        TriggerControls c;
        c.attack = 0.0;
        c.decay = 0.5;     // 0.32 s
        Trigger m;
        m.setControls (c);
        m.prepare (rate, 1);
        const double rest = m.getFilterHz();
        auto v = pluck (0.1);
        std::vector<float> first (v.begin(), v.begin() + (long) (0.05 * rate));
        run (m, first);
        checkRange ("Attack 0: the sweep, 50 ms into a note", m.getSweep(), 0.95, 1.0);
        check ("Attack 0: the trigger is lit", m.isTriggered());
        checkRange ("Up: the filter swept up (x rest)", m.getFilterHz() / rest, 4.0, 1000.0);
        std::vector<float> rest1 (v.begin() + (long) (0.05 * rate), v.end());
        run (m, rest1);
        checkRange ("Decay 0.32 s: the sweep, about 0.8 s after the trigger", m.getSweep(), 0.02, 0.2);
    }

    // A slow Attack with a short Decay: no sweep to speak of
    {
        TriggerControls c;
        c.attack = 1.0;
        c.decay = 0.0;
        Trigger m;
        m.setControls (c);
        m.prepare (rate, 1);
        auto v = pluck (0.1);
        double most = 0.0;
        for (size_t start = 0; start < v.size(); start += 256)
        {
            float* data[] = { v.data() + start };
            m.process (data, 1, (int) std::min<size_t> (256, v.size() - start));
            most = std::max (most, m.getSweep());
        }
        checkRange ("Attack 1 s, Decay 20 ms: the sweep at most", most, 0.0, 0.05);
    }

    // Filter modes, with the trigger off: a static filter where Intensity sets it
    const auto staticFilter = [] (int mode, double blend)
    {
        return [mode, blend] (Trigger& m)
        {
            TriggerControls c;
            c.trigger = 0;
            c.intensity = 0.5;
            c.color = 0.0;
            c.mode = mode;
            c.blend = blend;
            m.setControls (c);
            m.prepare (rate, 1);
        };
    };
    Trigger probe;
    staticFilter (Trigger::lowPass, 1.0) (probe);
    const double fc = probe.getFilterHz();
    checkRange ("Off, Intensity 50%: the filter (Hz)", fc, 1000.0, 2000.0);
    checkRange ("low-pass: the passband, at fc/8 (dB)", db (gainAt<Trigger> (staticFilter (Trigger::lowPass, 1.0), fc / 8.0)), -0.5, 0.5);
    checkRange ("low-pass: slope from 2x to 4x fc (dB/oct)",
                db (gainAt<Trigger> (staticFilter (Trigger::lowPass, 1.0), 8.0 * fc / 2.0)) - db (gainAt<Trigger> (staticFilter (Trigger::lowPass, 1.0), 4.0 * fc / 2.0)), -13.0, -10.0);
    checkRange ("high-pass: slope from fc/8 to fc/4 (dB/oct)",
                db (gainAt<Trigger> (staticFilter (Trigger::highPass, 1.0), fc / 4.0)) - db (gainAt<Trigger> (staticFilter (Trigger::highPass, 1.0), fc / 8.0)), 10.0, 13.0);
    checkRange ("band-pass: slope from fc/16 to fc/8 (dB/oct)",
                db (gainAt<Trigger> (staticFilter (Trigger::bandPass, 1.0), fc / 8.0)) - db (gainAt<Trigger> (staticFilter (Trigger::bandPass, 1.0), fc / 16.0)), 5.0, 7.0);

    // Blend: the low-pass comes out inverted, so half and half cancels below fc; band-pass adds
    checkRange ("Blend 50%, low-pass, at fc/16: the dry and the inverted low-pass cancel (dB)",
                db (gainAt<Trigger> (staticFilter (Trigger::lowPass, 0.5), fc / 16.0)), -60.0, -20.0);
    // Color 0 is a Q of 0.5, so the band-pass is half the dry at fc: in phase, half and half make 3/4
    checkRange ("Blend 50%, band-pass, at fc: in phase with the dry (dB)",
                db (gainAt<Trigger> (staticFilter (Trigger::bandPass, 0.5), fc)), -2.8, -2.2);

    // Down: rests high, sweeps down
    {
        TriggerControls c;
        c.down = true;
        c.attack = 0.0;
        Trigger m;
        m.setControls (c);
        m.prepare (rate, 1);
        const double rest = m.getFilterHz();
        auto v = pluck (0.1);
        v.resize ((size_t) (0.05 * rate));
        run (m, v);
        checkRange ("Down: the filter swept down (x rest)", m.getFilterHz() / rest, 0.0, 0.25);
    }

    // The 12 V supply's headroom
    {
        double peaks[2] = {};
        for (int twelve = 0; twelve < 2; ++twelve)
        {
            TriggerControls c;
            c.trigger = 0;
            c.color = 1.0;
            c.mode = Trigger::bandPass;
            c.twelveVolts = twelve == 1;
            Trigger m;
            m.setControls (c);
            m.prepare (rate, 1);
            auto v = sine (m.getFilterHz(), 0.5, 0.2);
            run (m, v);
            for (float s : v)
                peaks[twelve] = std::max (peaks[twelve], (double) std::abs (s));
        }
        checkRange ("Color 100%, 9 V: the output clipped at the swing (full scale)", peaks[0], 6.0, 7.5);
        checkRange ("12 V over 9 V: the headroom", peaks[1] / peaks[0], 1.3, 1.5);
    }
}

//==============================================================================
void testWah()
{
    std::printf ("\nWah\n");
    {
        Wah m;
        m.prepare (rate, 1);
        checkRange ("operating point: Q1's base-emitter (V)", m.restVolts (Wah::nodeB1) - m.restVolts (Wah::nodeE1), 0.5, 0.7);
        checkRange ("operating point: Q1's collector (V)", m.restVolts (Wah::nodeC1), 3.5, 6.0);
        checkRange ("operating point: Q2's emitter (V)", m.restVolts (Wah::nodeE2), 3.0, 4.5);
    }

    for (double position : { 0.0, 1.0 })
    {
        const auto setup = [position] (Wah& m)
        {
            WahControls c;
            c.source.position = position;
            m.setControls (c);
            m.prepare (rate, 1);
        };
        const double expected = position == 0.0 ? WahCircuit::heelHz : WahCircuit::toeHz;
        double peakGain;
        const double peak = peakBetween<Wah> (setup, 0.85 * expected, 1.15 * expected, peakGain);
        char name[96];
        std::snprintf (name, sizeof (name), "%s down: the peak (x %.0f Hz)", position == 0.0 ? "heel" : "toe", expected);
        checkRange (name, peak / expected, 0.95, 1.05);
        std::snprintf (name, sizeof (name), "%s down: the peak's gain (dB)", position == 0.0 ? "heel" : "toe");
        checkRange (name, db (peakGain), 16.0, 21.0);
    }

    check ("Position to the pot: toe nearer ground than heel", Wah::potFraction (1.0) < Wah::potFraction (0.5) && Wah::potFraction (0.5) < Wah::potFraction (0.0));

    // The envelope opens it
    {
        Wah m;
        WahControls c;
        c.source.source = Source::envelope;
        m.setControls (c);
        m.prepare (rate, 1);
        auto v = sine (220.0, 0.25, 0.2);
        run (m, v);
        checkRange ("Envelope: a -12 dBFS note opens it (Position)", m.getPosition(), 0.8, 1.0);
    }
}

//==============================================================================
void testSources()
{
    std::printf ("\nSources\n");
    SourceSignal s;
    s.prepare (rate);
    s.reset (0.0);
    SourceControls c;
    c.source = Source::pedal;
    c.position = 1.0;
    for (int i = 0; i < (int) (0.001 * rate); ++i)
        s.step (c);
    checkRange ("Position, 1 ms after a step", s.position(), 0.0, 0.05);
    for (int i = 0; i < (int) (0.024 * rate); ++i)
        s.step (c);
    checkRange ("Position, 25 ms after a step", s.position(), 0.95, 1.0);

    Lfo lfo;
    lfo.prepare (rate);
    LfoControls l { 10.0, Lfo::triangle, 1.0 };
    std::vector<float> v ((size_t) rate);
    for (auto& x : v)
        x = (float) lfo.next (l);
    checkRange ("LFO at 10 Hz (Hz)", frequencyOf (v, 0), 9.99, 10.01);
    checkRange ("triangle at a quarter cycle", Lfo::shape (Lfo::triangle, 0.25), -1e-12, 1e-12);
    checkRange ("ramp down at the start", Lfo::shape (Lfo::rampDown, 0.0), 1.0, 1.0);
}

//==============================================================================
void testRobustness()
{
    std::printf ("\nRobustness\n");

    // Reset before prepare, as a host may: nothing to reset yet, and nothing touched
    {
        Optical o;
        o.reset();
        Synth s;
        s.reset();
        Trigger t;
        t.reset();
        Wah w;
        w.reset();
        check ("reset() before prepare(): no circuits touched (sanitizer clean)", true);
    }

    // A NaN or an infinity in the input is heard as silence, and doesn't stay in the state
    const auto recovers = [] (auto& m, const char* name)
    {
        m.prepare (rate, 1);
        auto v = sine (220.0, 0.25, 0.5);
        v[100] = std::numeric_limits<float>::quiet_NaN();
        v[200] = std::numeric_limits<float>::infinity();
        run (m, v);
        bool finiteAll = true;
        for (float x : v)
            finiteAll = finiteAll && std::isfinite (x);
        check (name, finiteAll && rms (v, v.size() / 2, v.size()) > 1e-3);
    };
    { Optical m; recovers (m, "Optical: NaN and infinity in, finite sound out"); }
    { Synth m; recovers (m, "Synth: NaN and infinity in, finite sound out"); }
    { Trigger m; recovers (m, "Trigger: NaN and infinity in, finite sound out"); }
    { Wah m; recovers (m, "Wah: NaN and infinity in, finite sound out"); }

    // Optical's reset starts from its last resting point and finds it again
    {
        Optical m;
        m.prepare (rate, 1);
        const double rest = m.getDetectorVolts();
        auto v = sine (220.0, 0.5, 0.3);
        run (m, v);
        m.reset();
        checkRange ("Optical: the detector after reset, from its resting point (V)", m.getDetectorVolts() - rest, -1e-6, 1e-6);
    }

    // Synth with the LFO as its source: the LFO moves the filter only through LFO to, so on the
    // level alone the filter holds still
    {
        SynthControls c;
        c.cutoffHz = 1000.0;
        c.sweepOctaves = 4.0;
        c.lfoTarget = Synth::toVca;
        c.source.source = Source::lfo;
        c.source.lfo = { 5.0, Lfo::triangle, 1.0 };
        Synth m;
        m.setControls (c);
        m.prepare (rate, 1);
        double lowest = 1e9, highest = 0.0;
        auto v = sine (220.0, 0.1, 1.0);
        for (size_t start = 0; start < v.size(); start += 64)
        {
            float* data[] = { v.data() + start };
            m.process (data, 1, (int) std::min<size_t> (64, v.size() - start));
            lowest = std::min (lowest, m.getFilterHz());
            highest = std::max (highest, m.getFilterHz());
        }
        checkRange ("Synth, LFO source, LFO to VCA: the filter's movement (oct)", std::log2 (highest / lowest), 0.0, 0.01);

        c.lfoTarget = Synth::toVcf;
        m.setControls (c);
        lowest = 1e9;
        highest = 0.0;
        v = sine (220.0, 0.1, 1.0);
        for (size_t start = 0; start < v.size(); start += 64)
        {
            float* data[] = { v.data() + start };
            m.process (data, 1, (int) std::min<size_t> (64, v.size() - start));
            lowest = std::min (lowest, m.getFilterHz());
            highest = std::max (highest, m.getFilterHz());
        }
        checkRange ("Synth, LFO source, LFO to VCF: the swing at full Depth, once (oct)", std::log2 (highest / lowest), 7.8, 8.01);
    }

    // Cut Off glides rather than stepping
    {
        SynthControls c;
        c.cutoffHz = 200.0;
        c.sweepOctaves = 0.0;
        c.source.lfo.depth = 0.0;
        Synth m;
        m.setControls (c);
        m.prepare (rate, 1);
        std::vector<float> v (1, 0.0f);
        c.cutoffHz = 3200.0;
        m.setControls (c);
        run (m, v);
        checkRange ("Synth: Cut Off 200 Hz to 3.2 kHz, one sample later (Hz)", m.getFilterHz(), 200.0, 210.0);
        std::vector<float> w ((size_t) (0.1 * rate), 0.0f);
        run (m, w);
        checkRange ("Synth: 100 ms later (Hz)", m.getFilterHz(), 3150.0, 3200.0);
    }

    // Trigger: Off, Pedal and LFO don't light the trigger
    for (int which = 0; which < 3; ++which)
    {
        TriggerControls c;
        c.attack = 0.0;
        if (which == 0) c.trigger = 0;
        if (which == 1) c.source.source = Source::pedal;
        if (which == 2) c.source.source = Source::lfo;
        Trigger m;
        m.setControls (c);
        m.prepare (rate, 1);
        auto v = sine (220.0, 0.5, 0.1);
        run (m, v);
        const char* names[] = { "Trigger Off: a loud note doesn't light it", "Pedal: a loud note doesn't light it",
                                "LFO: a loud note doesn't light it" };
        check (names[which], ! m.isTriggered());
    }
}

//==============================================================================
void testCost()
{
    std::printf ("\nCost\n");
    const auto timed = [] (auto& m)
    {
        auto l = sine (220.0, 0.25, 1.0), r = sine (330.0, 0.25, 1.0);
        const auto start = std::chrono::steady_clock::now();
        run (m, l, &r, 512);
        return 1.0 / std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    };
    Optical optical;
    optical.prepare (rate, 2);
    checkCost ("Optical, stereo, x real time (sanitized build)", timed (optical), 2.0, 1e9);

    // Input turned up drives the filter's op-amp far past its swing, rail to rail, which the
    // solver once bounced between for its every iteration: about ten times the cost, and dropouts
    for (const double inputDb : { 24.0, 36.0 })
    {
        Optical base, hot;
        OpticalControls c;
        base.setControls (c);
        c.inputDb = inputDb;
        hot.setControls (c);
        base.prepare (rate, 2);
        hot.prepare (rate, 2);
        char name[96];
        std::snprintf (name, sizeof name, "Optical at Input +%.0f dB: the cost, re at +12 dB", inputDb);
        checkCost (name, timed (base) / timed (hot), 0.0, 1.5);
    }
    Synth synth;
    synth.prepare (rate, 2);
    checkCost ("Synth, stereo, x real time (sanitized build)", timed (synth), 2.0, 1e9);
    Trigger trigger;
    trigger.prepare (rate, 2);
    checkCost ("Trigger, stereo, x real time (sanitized build)", timed (trigger), 2.0, 1e9);
    Wah wah;
    wah.prepare (rate, 2);
    checkCost ("Wah, stereo, x real time (sanitized build)", timed (wah), 2.0, 1e9);
}
}

//==============================================================================
void testPicture()
{
    std::printf ("\nThe editor's picture\n");
    const auto peakDb = [] (const std::vector<float>& v, double from, double to, double sampleRate)
    {
        float p = 0.0f;
        for (size_t n = (size_t) (from * sampleRate); n < (size_t) (to * sampleRate) && n < v.size(); ++n)
            p = std::max (p, std::abs (v[n]));
        return 20.0 * std::log10 (p + 1e-12);
    };
    const auto notes = PreviewNotes::make (24000.0, 96000);
    checkRange ("notes: the first peaks at -12 dBFS", peakDb (notes, 0.0, 2.0, 24000.0), -12.05, -11.95);
    checkRange ("notes: the second peaks at -24 dBFS", peakDb (notes, 2.0, 4.0, 24000.0), -24.05, -23.95);
    checkRange ("notes: silent before the first", peakDb (notes, 0.0, 0.24, 24000.0), -300.0, -200.0);

    // Values at seconds (401 values over 4 s)
    const auto at = [] (const std::vector<double>& v, double seconds) { return v[(size_t) std::lround (seconds * 100.0)]; };
    const auto most = [] (const std::vector<double>& v, double from, double to)
    {
        double m = 0.0;
        for (auto i = (size_t) std::lround (from * 100.0); i <= (size_t) std::lround (to * 100.0); ++i)
            m = std::max (m, v[i]);
        return m;
    };

    SynthControls s;
    s.follower.sensitivityDb = 30.0;
    s.follower.release = 0.3;
    s.source.lfo.depth = 0.0;
    const auto synth = previewFilterHz<Synth> (s, 4.0, 400);
    check ("picture: 401 values", synth.size() == 401);
    checkRange ("picture: Synth at rest at Cut Off (Hz)", at (synth, 0.2), 195.0, 205.0);
    checkRange ("picture: Synth's first note sweeps up 4 octaves (Hz)", most (synth, 0.3, 1.5), 3000.0, 3300.0);
    checkRange ("picture: Synth back at Cut Off before the second note (Hz)", at (synth, 2.2), 195.0, 210.0);

    TriggerControls t;
    const auto trigger = previewFilterHz<Trigger> (t, 4.0, 400);
    const double rest = at (trigger, 0.2), first = most (trigger, 0.3, 1.5);
    check ("picture: Trigger fires on the note", first > 5.0 * rest);
    check ("picture: Trigger falls back after the note is muted", at (trigger, 2.2) < 0.3 * first);
    check ("picture: Trigger fires again on the second note", most (trigger, 2.3, 3.5) > 0.9 * first);

    OpticalControls o;
    const auto optical = previewFilterHz<Optical> (o, 4.0, 400);
    check ("picture: Optical opens less for the softer note", most (optical, 2.3, 3.7) < 0.95 * most (optical, 0.3, 1.7)
                                                              && most (optical, 2.3, 3.7) > 2.0 * at (optical, 0.2));

    WahControls w;
    w.source.position = 0.7;
    const auto wah = previewFilterHz<Wah> (w, 4.0, 400);
    double low = 1e9, high = 0.0;
    for (auto v : wah) { low = std::min (low, v); high = std::max (high, v); }
    checkRange ("picture: Wah on Position holds its peak (max/min)", high / low, 1.0, 1.001);
}

int main()
{
    testPicture();
    testHalfBand();
    testOptical();
    testSynth();
    testTrigger();
    testWah();
    testSources();
    testRobustness();
    testCost();

    if (failures > 0)
    {
        std::printf ("\n%d envelope filter test(s) FAILED\n", failures);
        return 1;
    }
    std::printf ("\nAll envelope filter tests passed\n");
    return 0;
}
