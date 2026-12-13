// Checks the Noise Gate node's processing: no chatter on low notes decaying through the threshold;
// tails that fade with the note, and abrupt stops that close fast; clicks; opening speed with and
// without lookahead; hysteresis; Calibrate's placement of the thresholds and its refusals; the Key
// input and its fallback; stereo links; latency; stability and cost.
// Build and run: tests/noise-gate-dsp/run.sh

#include "../../Source/Plugins/NoiseGateDsp.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace NoiseGateDsp;

namespace
{
int failures = 0;
constexpr double rate = 48000.0;

size_t samples (double seconds) { return (size_t) std::lround (seconds * rate); }

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-70s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkTrue (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-66s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}


//==============================================================================
// Signals

/** Noise at an RMS level (dBFS), with 60 Hz hum and its 3rd harmonic 6 dB below the noise. */
std::vector<float> noise (double rmsDb, size_t length, unsigned seed = 1)
{
    std::mt19937 random (seed);
    std::normal_distribution<double> normal (0.0, 1.0);
    const double sigma = std::pow (10.0, rmsDb / 20.0);
    std::vector<float> v (length);
    for (size_t n = 0; n < length; ++n)
    {
        const double t = (double) n / rate;
        const double hum = 0.5 * sigma * (std::sin (2.0 * pi * 60.0 * t) + 0.5 * std::sin (2.0 * pi * 180.0 * t));
        v[n] = (float) (sigma * normal (random) + hum);
    }
    return v;
}

/** A plucked string: harmonics of f0 falling as 1/k, starting over 1 ms at `start` with a peak near
    peakDb, decaying at decayDbPerSecond (upper harmonics faster); stopped (muted at once) at `stop`
    if given. Added to v. */
double pluckSample (double f0, double decayDbPerSecond, double t)
{
    const double onset = std::min (1.0, t / 0.001);
    double x = 0.0;
    for (int k = 1; k <= 8; ++k)
    {
        const double decay = std::pow (10.0, -decayDbPerSecond * (1.0 + 0.15 * (k - 1)) * t / 20.0);
        x += decay / k * std::sin (2.0 * pi * f0 * k * t + 0.3 * k);
    }
    return onset * x;
}

void pluck (std::vector<float>& v, double f0, double peakDb, double decayDbPerSecond, size_t start, size_t stop = 0)
{
    // Scaled so its largest sample (in its first 50 ms) is peakDb
    double largest = 0.0;
    for (size_t n = 0; n < samples (0.05); ++n)
        largest = std::max (largest, std::abs (pluckSample (f0, decayDbPerSecond, (double) n / rate)));
    const double amplitude = std::pow (10.0, peakDb / 20.0) / largest;
    const size_t end = stop > 0 ? std::min (stop, v.size()) : v.size();
    for (size_t n = start; n < end; ++n)
        v[n] += (float) (amplitude * pluckSample (f0, decayDbPerSecond, (double) (n - start) / rate));
}

//==============================================================================
// Running

/** The Guitar model's controls, as the node maps them. */
Controls guitar (double thresholdDb)
{
    Controls c;
    c.thresholdDb = thresholdDb;
    c.hysteresisDb = 4.0;
    c.ratio = ratioForFade (6.7);
    c.rangeDb = muteDb;
    c.attackMs = 0.25;
    c.holdMs = 10.0;
    c.releaseMs = 120.0;
    c.keyHighPassHz = 30.0;
    c.keyLowPassHz = 0.0;
    c.steepKeyFilter = false;
    return c;
}

/** The Studio model's defaults, as a gate. */
Controls studio (double thresholdDb)
{
    Controls c;
    c.thresholdDb = thresholdDb;
    c.hysteresisDb = 4.0;
    c.ratio = gateRatio;
    c.rangeDb = muteDb;
    c.attackMs = 0.3;
    c.holdMs = 20.0;
    c.releaseMs = 200.0;
    c.keyHighPassHz = 0.0;
    c.keyLowPassHz = 0.0;
    c.steepKeyFilter = true;
    return c;
}

struct Trace
{
    std::vector<float> out;
    std::vector<float> gainDb;       // per block
    std::vector<int> state;          // per block
    std::vector<float> levelDb;      // per block
    int block = 1;
};

/** Runs mono signal through a gate in blocks of `block`, recording the readings per block. */
Trace run (Gate& gate, const std::vector<float>& signal, int block = 16, const std::vector<float>* key = nullptr)
{
    Trace t;
    t.out = signal;
    t.block = block;
    for (size_t pos = 0; pos < signal.size(); pos += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, signal.size() - pos);
        float* p[] = { t.out.data() + pos };
        if (key != nullptr)
        {
            const float* k[] = { key->data() + pos };
            gate.process (p, 1, n, k, 1);
        }
        else
        {
            gate.process (p, 1, n);
        }
        t.gainDb.push_back ((float) gate.getGainDb());
        t.state.push_back ((int) gate.getState());
        t.levelDb.push_back ((float) gate.getLevelDb());
    }
    return t;
}

/** Openings: the gain rising above -20 dB after being below -60 dB (or at the start). */
int openings (const Trace& t)
{
    int count = 0;
    bool low = true;
    for (float g : t.gainDb)
    {
        if (low && g > -20.0f)
        {
            ++count;
            low = false;
        }
        else if (! low && g < -60.0f)
        {
            low = true;
        }
    }
    return count;
}

/** The first block index at or after `from` where pred holds, or -1. */
template <typename Pred>
long firstBlock (const Trace& t, size_t from, Pred pred)
{
    for (size_t i = from; i < t.gainDb.size(); ++i)
        if (pred (i))
            return (long) i;
    return -1;
}

double seconds (const Trace& t, long blocks) { return (double) blocks * t.block / rate; }

std::vector<Frame> record (Gate& gate, const std::vector<float>& signal)
{
    FrameRecorder recorder (40000);
    gate.reset();   // each recording on its own, as Calibrate's steps follow silence
    gate.setRecorder (&recorder);
    recorder.start();
    run (gate, signal, 128);
    recorder.stop();
    gate.setRecorder (nullptr);
    return recorder.copy();
}

//==============================================================================
void testSlidingMax()
{
    std::printf ("\nSliding peak\n");
    SlidingMax window;
    window.prepare (37);
    std::mt19937 random (7);
    std::uniform_real_distribution<float> uniform (0.0f, 1.0f);
    std::vector<float> history;
    bool same = true;
    for (int n = 0; n < 5000; ++n)
    {
        const float v = n % 500 < 100 ? 0.0f : uniform (random);
        history.push_back (v);
        const float got = window.push (v);
        float want = 0.0f;
        for (int k = std::max (0, n - 36); k <= n; ++k)
            want = std::max (want, history[(size_t) k]);
        same = same && got == want;
    }
    checkTrue ("matches a brute-force maximum over the window", same);
}

void testChatter()
{
    std::printf ("\nChatter: low notes decaying through the threshold\n");
    const double floorRms = -84.0;    // peaks near -72 dBFS
    for (const double f0 : { 82.4, 30.9 })
        for (const double threshold : { -62.0, -56.0, -50.0 })
            for (const bool isGuitar : { true, false })
            {
                auto signal = noise (floorRms, samples (6.0), 3);
                pluck (signal, f0, -12.0, 15.0, samples (0.5));
                Gate gate;
                gate.prepare (rate, 1);
                gate.setControls (isGuitar ? guitar (threshold) : studio (threshold));
                const auto t = run (gate, signal);
                char name[160];
                std::snprintf (name, sizeof name, "%s, %.1f Hz pluck, threshold %.0f dBFS: openings", isGuitar ? "Guitar" : "Studio gate", f0, threshold);
                checkRange (name, openings (t), 1, 1);
                std::snprintf (name, sizeof name, "%s, %.1f Hz pluck, threshold %.0f dBFS: closed at the end", isGuitar ? "Guitar" : "Studio gate", f0, threshold);
                checkTrue (name, t.state.back() == (int) State::closed);
            }
}

void testTails()
{
    std::printf ("\nTails: a slow decay is faded with the note; an abrupt stop closes fast\n");
    const double threshold = -50.0;
    const double closeThreshold = threshold - 4.0;

    {
        auto signal = noise (-90.0, samples (8.0), 5);
        pluck (signal, 110.0, -10.0, 10.0, samples (0.2));
        Gate gate;
        gate.prepare (rate, 1);
        gate.setControls (guitar (threshold));
        const auto t = run (gate, signal);
        // From the level passing the close threshold to the gain reaching -60 dB
        const long crossing = firstBlock (t, samples (0.3) / 16, [&] (size_t i) { return t.levelDb[i] < closeThreshold; });
        const long faded = firstBlock (t, (size_t) std::max (0L, crossing), [&] (size_t i) { return t.gainDb[i] < -60.0f; });
        // The fade covers 6.7 dB of the note's fall: at 10 dB/s (the fundamental's rate; the
        // close path follows the sliding peak, the upper harmonics fall faster) about 0.4-0.7 s
        checkRange ("10 dB/s decay: seconds from the close threshold to -60 dB", seconds (t, faded - crossing), 0.25, 0.8);
        // Halfway through, the gain is part way down, not open or shut
        const long half = crossing + (faded - crossing) / 2;
        checkRange ("10 dB/s decay: gain halfway through the fade (dB)", t.gainDb[(size_t) half], -55.0, -5.0);
    }

    {
        auto signal = noise (-90.0, samples (3.0), 6);
        pluck (signal, 110.0, -10.0, 3.0, samples (0.2), samples (1.2));
        Gate gate;
        gate.prepare (rate, 1);
        gate.setControls (guitar (threshold));
        const auto t = run (gate, signal);
        const long muted = firstBlock (t, samples (1.2) / 16, [&] (size_t i) { return t.gainDb[i] < -60.0f; });
        // Window (16 ms) + hold (10 ms) + the fall to -60 dB at 60 dB per 120 ms
        checkRange ("abrupt stop: seconds to -60 dB (Decay 120 ms)", seconds (t, muted) - 1.2, 0.05, 0.2);
    }
}

void testClicks()
{
    std::printf ("\nClicks: energy above 8 kHz as the gate opens and closes, against a hard switch\n");
    // A 200 Hz tone switched on at once (the gate's key sees it at once), then off
    const auto highEnergy = [] (const std::vector<float>& v, size_t from, size_t to)
    {
        // A crude 8 kHz high-pass: the 4th difference, normalized
        double e = 0.0;
        for (size_t n = from + 4; n < to; ++n)
        {
            const double d = v[n] - 4.0 * v[n - 1] + 6.0 * v[n - 2] - 4.0 * v[n - 3] + v[n - 4];
            e += d * d;
        }
        return e;
    };

    for (const double attackMs : { 0.02, 0.25, 1.0 })
    {
        const size_t start = samples (0.1), length = samples (0.4);
        std::vector<float> tone (length, 0.0f);
        // A key that switches at `start`; the main signal is a steady tone, so any HF in the output is the gain's
        std::vector<float> key (length, 0.0f);
        for (size_t n = 0; n < length; ++n)
        {
            tone[n] = (float) (0.3 * std::sin (2.0 * pi * 200.0 * (double) n / rate));
            if (n >= start && n < samples (0.25))
                key[n] = tone[n];
        }
        auto controls = studio (-40.0);
        controls.attackMs = attackMs;
        controls.releaseMs = 5.0;
        controls.holdMs = 0.0;
        Gate gate;
        gate.prepare (rate, 1);
        gate.setControls (controls);
        const auto t = run (gate, tone, 16, &key);

        std::vector<float> hard (length, 0.0f);
        for (size_t n = start; n < samples (0.25); ++n)
            hard[n] = tone[n];
        const double ratioOpen = highEnergy (t.out, start - 100, start + samples (0.01)) / highEnergy (hard, start - 100, start + samples (0.01));
        char name[120];
        std::snprintf (name, sizeof name, "opening, Attack %.2f ms: HF energy against a hard switch (dB)", attackMs);
        checkRange (name, 10.0 * std::log10 (ratioOpen + 1e-30), -200.0, attackMs < 0.1 ? -6.0 : -15.0);
        const size_t stop = samples (0.25);
        const double ratioClose = highEnergy (t.out, stop, stop + samples (0.05)) / highEnergy (hard, stop - 100, stop + samples (0.01));
        std::snprintf (name, sizeof name, "closing (Release 5 ms), Attack %.2f ms: HF energy against a hard switch (dB)", attackMs);
        checkRange (name, 10.0 * std::log10 (ratioClose + 1e-30), -200.0, -15.0);
    }
}

void testOpening()
{
    std::printf ("\nOpening speed\n");
    const double threshold = -40.0;
    const size_t start = samples (0.2);
    auto signal = noise (-90.0, samples (0.5), 9);
    pluck (signal, 196.0, -12.0, 3.0, start);

    // The first sample above the threshold
    size_t crossing = start;
    while (std::abs (signal[crossing]) < std::pow (10.0, threshold / 20.0))
        ++crossing;

    {
        Gate gate;
        gate.prepare (rate, 1);
        gate.setControls (guitar (threshold));
        const auto t = run (gate, signal, 1);
        const long open = firstBlock (t, crossing, [&] (size_t i) { return t.gainDb[i] > -1.0f; });
        checkRange ("no lookahead: ms from crossing the threshold to within 1 dB of open", (double) (open - (long) crossing) * 1000.0 / rate, 0.0, 0.8);
        checkTrue ("no lookahead: no latency", gate.getLatency() == 0);
    }

    {
        auto controls = guitar (threshold);
        controls.lookahead = true;
        controls.lookaheadMs = guitarLookaheadMs;
        Gate gate;
        gate.prepare (rate, 1);
        gate.setControls (controls);
        const auto t = run (gate, signal, 1);
        const int latency = gate.getLatency();
        checkRange ("lookahead: latency (samples at 48 kHz)", latency, 240, 240);
        // The output at the delayed crossing, against the input there
        double worst = 1.0;
        for (size_t n = crossing; n < crossing + samples (0.002); ++n)
            if (std::abs (signal[n]) > 1e-4)
                worst = std::min (worst, (double) (t.out[n + (size_t) latency] / signal[n]));
        checkRange ("lookahead 2 ms: gain over the first 2 ms of the transient", worst, 0.97, 1.001);
    }
}

void testHysteresis()
{
    std::printf ("\nHysteresis and hold\n");
    // A pluck opens it; then a 100 Hz tone wobbling ±1 dB at 5 Hz, its peaks 2 dB below the open threshold
    const double threshold = -50.0;
    auto signal = noise (-90.0, samples (4.0), 11);
    pluck (signal, 147.0, -15.0, 40.0, samples (0.1), samples (0.5));
    const double peak = std::pow (10.0, (threshold - 2.0) / 20.0);
    for (size_t n = samples (0.45); n < samples (3.5); ++n)
    {
        const double t = (double) n / rate;
        const double wobble = std::pow (10.0, std::sin (2.0 * pi * 5.0 * t) / 20.0);
        signal[n] += (float) (peak * wobble * std::sin (2.0 * pi * 100.0 * t));
    }
    for (const bool isGuitar : { true, false })
    {
        Gate gate;
        gate.prepare (rate, 1);
        gate.setControls (isGuitar ? guitar (threshold) : studio (threshold));
        const auto t = run (gate, signal);
        checkRange (isGuitar ? "Guitar: openings with the level hovering below the threshold" : "Studio gate: openings with the level hovering below the threshold",
                    openings (t), 1, 1);
        float lowest = 0.0f;
        for (size_t i = samples (0.6) / 16; i < samples (3.4) / 16; ++i)
            lowest = std::min (lowest, t.gainDb[i]);
        checkRange (isGuitar ? "Guitar: lowest gain while it hovers (dB)" : "Studio gate: lowest gain while it hovers (dB)", lowest, -1.0, 0.0);
    }
}

void testCalibrate()
{
    std::printf ("\nCalibrate\n");
    const double hysteresis = 4.0, fade = 6.7;
    const double floorRms = -82.0;

    // The silence, measured through the gate as the node does
    Gate meter;
    meter.prepare (rate, 1);
    meter.setControls (guitar (-60.0));
    const auto silence = record (meter, noise (floorRms, samples (3.0), 21));

    for (const double nominalGap : { 25.0, 14.0, 5.0 })
    {
        // Four soft plucks over the floor, one `nominalGap` dB over it on the raw signal, the others 3 dB more
        const auto measuredFloor = calibrate (silence, {}, hysteresis, fade, true).floorDb;
        auto playing = noise (floorRms, samples (8.0), 22);
        std::vector<float> softestAlone (samples (0.2), 0.0f);
        for (int i = 0; i < 4; ++i)
            pluck (playing, 110.0 * (1 + i % 2), measuredFloor + nominalGap + (i == 2 ? 0.0 : 3.0), 20.0, samples (0.3 + 1.8 * i));
        pluck (softestAlone, 110.0, measuredFloor + nominalGap, 20.0, samples (0.05));
        const auto played = record (meter, playing);
        const auto r = calibrate (silence, played, hysteresis, fade, true);

        // The gap on the key the gate sees (its 30 Hz high-pass reshapes a pick's attack)
        double softestPeak = -120.0;
        for (const auto& f : record (meter, softestAlone))
            softestPeak = std::max (softestPeak, (double) f.peakDb);
        const double gap = softestPeak - r.floorDb;

        char name[160];
        std::snprintf (name, sizeof name, "gap %.1f dB: notes found", gap);
        checkRange (name, r.notes, 4, 4);
        std::snprintf (name, sizeof name, "gap %.1f dB: measured gap (dB)", gap);
        // Noise adds to the pick's peak: at most its own peak, which is the floor
        checkRange (name, r.gapDb, gap - 0.5, gap + 20.0 * std::log10 (1.0 + std::pow (10.0, -gap / 20.0)) + 0.5);

        const auto expected = gap >= 19.7 ? CalibrationStatus::roomToSpare : gap >= 9.0 ? CalibrationStatus::tight : CalibrationStatus::tooClose;
        std::snprintf (name, sizeof name, "gap %.1f dB: %s", gap,
                       expected == CalibrationStatus::roomToSpare ? "room to spare" : expected == CalibrationStatus::tight ? "tight" : "too close");
        checkTrue (name, r.status == expected);

        if (expected == CalibrationStatus::roomToSpare)
        {
            checkRange ("room to spare: threshold = floor + 3 + fade + hysteresis (dB from it)", r.thresholdDb - (r.floorDb + 3.0 + fade + hysteresis), -0.01, 0.01);
            checkTrue ("room to spare: some ring time measured", r.ringSeconds > 0.1);
        }
        if (expected == CalibrationStatus::tight)
        {
            checkRange ("tight: threshold below the softest note by at least 3 dB", r.softestDb - r.thresholdDb, 3.0, 6.0);
            checkRange ("tight: fully closed at least 2 dB above the floor", r.thresholdDb - r.hysteresisDb - r.fadeDb - r.floorDb, 2.0, 3.0);
        }

        if (expected != CalibrationStatus::tooClose)
        {
            // Applied: never opens on the noise; opens on every soft pluck
            auto controls = guitar (r.thresholdDb);
            controls.hysteresisDb = r.hysteresisDb;
            controls.ratio = ratioForFade (r.fadeDb);
            Gate gate;
            gate.prepare (rate, 1);
            gate.setControls (controls);
            const auto quiet = run (gate, noise (floorRms, samples (10.0), 23));
            std::snprintf (name, sizeof name, "gap %.1f dB applied: openings on 10 s of noise", gap);
            checkRange (name, openings (quiet), 0, 0);
            gate.reset();
            const auto plucks = run (gate, playing);
            std::snprintf (name, sizeof name, "gap %.1f dB applied: openings on the 4 soft plucks", gap);
            checkRange (name, openings (plucks), 4, 4);
        }
    }

    {
        auto played = noise (floorRms, samples (3.0), 24);
        pluck (played, 110.0, -30.0, 20.0, samples (1.0));
        const auto r = calibrate (record (meter, played), {}, hysteresis, fade, true);
        checkTrue ("refuses silence that was played over", r.status == CalibrationStatus::notQuiet && ! r.canApply());
    }
    {
        const auto r = calibrate (silence, record (meter, noise (floorRms, samples (5.0), 25)), hysteresis, fade, true);
        checkTrue ("refuses playing with no notes", r.status == CalibrationStatus::noNotes && ! r.canApply());
    }
    {
        const auto r = calibrate (silence, {}, hysteresis, fade, true);
        checkTrue ("Skip: silence only", r.status == CalibrationStatus::silenceOnly);
        checkRange ("Skip: threshold = floor + 3 + fade + hysteresis (dB from it)", r.thresholdDb - (r.floorDb + 3.0 + fade + hysteresis), -0.01, 0.01);
    }
    {
        // Studio: the fade is the user's, and isn't narrowed
        const double studioFade = fadeDepthDb (2.0, -20.0);
        checkRange ("Studio fade at 2:1, Range -20 dB (dB)", studioFade, 19.99, 20.01);
        auto playing = noise (floorRms, samples (4.0), 26);
        const auto measuredFloor = calibrate (silence, {}, hysteresis, studioFade, false).floorDb;
        pluck (playing, 110.0, measuredFloor + 22.0, 20.0, samples (0.5));
        const auto r = calibrate (silence, record (meter, playing), hysteresis, studioFade, false);
        checkRange ("Studio: the fade kept as set (dB)", r.fadeDb, studioFade - 0.01, studioFade + 0.01);
    }
}

void testKeyInput()
{
    std::printf ("\nKey input\n");
    // Gating a distorted copy, keyed by the clean signal, gates as the clean signal alone would
    auto clean = noise (-84.0, samples (4.0), 31);
    pluck (clean, 82.4, -12.0, 25.0, samples (0.3));
    pluck (clean, 110.0, -20.0, 30.0, samples (2.5), samples (3.0));
    std::vector<float> distorted (clean.size());
    for (size_t n = 0; n < clean.size(); ++n)
        distorted[n] = (float) std::tanh (300.0 * clean[n]) * 0.5f;   // the noise comes up 40 dB and more

    Gate keyed, alone, unkeyed;
    for (auto* g : { &keyed, &alone, &unkeyed })
    {
        g->prepare (rate, 1);
        g->setControls (guitar (-60.0));
    }
    const auto a = run (keyed, distorted, 16, &clean);
    const auto b = run (alone, clean, 16);
    double worst = 0.0;
    for (size_t i = 0; i < a.gainDb.size(); ++i)
        worst = std::max (worst, (double) std::abs (std::max (a.gainDb[i], -100.0f) - std::max (b.gainDb[i], -100.0f)));
    checkRange ("keyed by the clean signal: largest gain difference from gating it (dB)", worst, 0.0, 0.001);
    const auto c = run (unkeyed, distorted, 16);
    checkTrue ("detecting on the distorted signal itself never closes (it's all noise)", openings (c) <= 1 && c.state.back() != (int) State::closed);
    checkTrue ("keyed: closed at the end", a.state.back() == (int) State::closed);

    // An unconnected Key input (all zeros) hands detection to the main input after 0.5 s
    Gate gate;
    gate.prepare (rate, 1);
    gate.setControls (guitar (-60.0));
    std::vector<float> zeros (samples (2.0), 0.0f);
    auto main = noise (-84.0, samples (2.0), 32);
    pluck (main, 110.0, -12.0, 20.0, samples (1.0));
    bool fellBackEarly = false, fellBack = false, opened = false;
    for (size_t pos = 0; pos < main.size(); pos += 480)
    {
        float* p[] = { main.data() + pos };
        const float* k[] = { zeros.data() + pos };
        gate.process (p, 1, 480, k, 1);
        if (pos + 480 < samples (0.45) && gate.isKeyFallback())
            fellBackEarly = true;
        if (pos + 480 >= samples (0.55))
            fellBack = fellBack || gate.isKeyFallback();
        if (pos >= samples (1.0))
            opened = opened || gate.getState() == State::open;
    }
    checkTrue ("silent Key input: not before 0.5 s", ! fellBackEarly);
    checkTrue ("silent Key input: falls back to the main input after 0.5 s", fellBack);
    checkTrue ("silent Key input: the pluck on the main input opened it", opened);
    std::vector<float> one (480, 0.0f);
    one[10] = 0.001f;
    std::vector<float> m (480, 0.0f);
    float* p[] = { m.data() };
    const float* k[] = { one.data() };
    gate.process (p, 1, 480, k, 1);
    checkTrue ("sound on the Key input switches back", ! gate.isKeyFallback());
}

void testStereo()
{
    std::printf ("\nStereo\n");
    auto left = noise (-84.0, samples (2.0), 41);
    pluck (left, 110.0, -12.0, 20.0, samples (0.3));
    const auto right = noise (-84.0, samples (2.0), 42);

    for (const bool link : { true, false })
    {
        auto controls = guitar (-60.0);
        controls.link = link;
        Gate gate;
        gate.prepare (rate, 2);
        gate.setControls (controls);
        auto l = left, r = right;
        for (size_t pos = 0; pos < l.size(); pos += 64)
        {
            float* p[] = { l.data() + pos, r.data() + pos };
            gate.process (p, 2, 64);
        }
        // At 0.5 s the left is ringing: the right's gain is the left's when linked, shut when not
        double rightGain = 0.0;
        for (size_t n = samples (0.5); n < samples (0.6); ++n)
            rightGain = std::max (rightGain, (double) std::abs (r[n] / (right[n] + 1e-12f)));
        if (link)
            checkRange ("linked: the quiet channel's gain while the other rings", rightGain, 0.999, 1.001);
        else
            checkRange ("unlinked: the quiet channel's gain while the other rings", rightGain, 0.0, 0.001);
    }
}

void testLatency()
{
    std::printf ("\nLatency\n");
    Gate gate;
    gate.prepare (rate, 2);
    auto c = guitar (-60.0);
    checkRange ("Lookahead off (samples)", gate.getLatency(), 0, 0);
    c.lookahead = true;
    bool constant = true;
    for (const double amount : { 0.0, 1.0, 2.0, 5.0 })
    {
        c.lookaheadMs = amount;
        gate.setControls (c);
        constant = constant && gate.getLatency() == latencySamples (rate, true);
    }
    checkTrue ("Lookahead on: the same latency whatever the amount", constant);
    checkRange ("Lookahead on (samples at 48 kHz)", latencySamples (rate, true), 240, 240);
}

void testRobustness()
{
    std::printf ("\nRobustness\n");
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Gate gate;
        gate.prepare (sampleRate, 2);
        auto c = studio (-40.0);
        c.lookahead = true;
        c.keyHighPassHz = 100.0;
        c.keyLowPassHz = 5000.0;
        gate.setControls (c);
        std::mt19937 random (5);
        std::normal_distribution<double> normal (0.0, 1.0);
        bool finite = true;
        std::vector<float> a (512), b (512);
        for (int block = 0; block < 2000; ++block)
        {
            for (size_t n = 0; n < 512; ++n)
            {
                const int kind = block / 400;
                const float x = kind == 0 ? 0.0f
                              : kind == 1 ? (n == 0 ? 1.0f : 0.0f)
                              : kind == 2 ? 0.5f
                              : kind == 3 ? (float) (16.0 * normal (random))
                                          : (float) (1e-30 * normal (random));
                a[n] = x;
                b[n] = -x;
            }
            float* p[] = { a.data(), b.data() };
            gate.process (p, 2, 512);
            for (size_t n = 0; n < 512; ++n)
                finite = finite && std::isfinite (a[n]) && std::isfinite (b[n]) && std::abs (a[n]) < 100.0f;
        }
        char name[80];
        std::snprintf (name, sizeof name, "%.1f kHz: silence, impulses, DC, +24 dBFS noise, tiny noise: finite", sampleRate / 1000.0);
        checkTrue (name, finite);
    }
}

void testCost()
{
    std::printf ("\nCost\n");
    auto left = noise (-80.0, samples (10.0), 51);
    for (int i = 0; i < 20; ++i)
        pluck (left, 110.0, -12.0, 20.0, samples (0.5 * i));
    auto right = left;
    Gate gate;
    gate.prepare (rate, 2);
    auto c = studio (-50.0);
    c.lookahead = true;
    c.keyHighPassHz = 80.0;
    c.keyLowPassHz = 8000.0;
    c.ratio = 4.0;
    c.rangeDb = -40.0;
    c.kneeDb = 6.0;
    gate.setControls (c);
    const auto begin = std::chrono::steady_clock::now();
    for (size_t pos = 0; pos + 256 <= left.size(); pos += 256)
    {
        float* p[] = { left.data() + pos, right.data() + pos };
        gate.process (p, 2, 256);
    }
    const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count();
    checkCost ("stereo, 10 s at 48 kHz: percent of real time (sanitized build)", 100.0 * elapsed / 10.0, 0.0, 5.0);
}
}

int main()
{
    testSlidingMax();
    testChatter();
    testTails();
    testClicks();
    testOpening();
    testHysteresis();
    testCalibrate();
    testKeyInput();
    testStereo();
    testLatency();
    testRobustness();
    testCost();

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
