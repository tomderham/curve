/*  The Noise Gate node: its buses (main, and the optional sidechain, falling back to the main
    input when the sidechain is silent), the models' mapping (switching doesn't reset the engine),
    Lookahead's latency, bypass, Calibrate's apply, and its saved state.

    Built against Curve's own NoiseGateNode.cpp (see run.sh). The gating itself is tested in
    tests/noise-gate-dsp.
*/

#include "../../Source/Plugins/NoiseGateNode.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

juce::AudioProcessorEditor* NoiseGateNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-58s %9.2f (expected %.2f to %.2f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 480;

//==============================================================================
/** A node with stereo main and stereo Key buses, fed block by block. */
struct Rig
{
    NoiseGateNode gate;
    juce::AudioBuffer<float> buffer { 4, blockSize };
    juce::MidiBuffer midi;
    std::mt19937 random { 1 };
    std::normal_distribution<double> normal { 0.0, 1.0 };
    double phase = 0.0;

    Rig()
    {
        gate.enableAllBuses();
        gate.setRateAndBufferSizeDetails (rate, blockSize);
        gate.prepareToPlay (rate, blockSize);
    }

    /** One block: main = a tone at mainDb (or noise at -84 dBFS RMS if mainDb is very low), key = a
        tone at keyDb (0 = silent). Returns the main output's peak, dBFS. */
    double block (double mainDb, double keyDb)
    {
        const double main = std::pow (10.0, mainDb / 20.0), key = keyDb == 0.0 ? 0.0 : std::pow (10.0, keyDb / 20.0);
        for (int n = 0; n < blockSize; ++n)
        {
            phase += 2.0 * juce::MathConstants<double>::pi * 220.0 / rate;
            const float noise = (float) (std::pow (10.0, -84.0 / 20.0) * normal (random));
            const float s = (float) std::sin (phase);
            buffer.setSample (0, n, (float) (main * s) + noise);
            buffer.setSample (1, n, (float) (main * s) + noise);
            buffer.setSample (2, n, (float) (key * s));
            buffer.setSample (3, n, (float) (key * s));
        }
        gate.processBlock (buffer, midi);
        double peak = 0.0;
        for (int n = 0; n < blockSize; ++n)
            peak = std::max (peak, (double) std::abs (buffer.getSample (0, n)));
        return 20.0 * std::log10 (peak + 1.0e-12);
    }

    double run (double seconds, double mainDb, double keyDb)
    {
        double last = -240.0;
        for (int i = 0; i < (int) (seconds * rate / blockSize); ++i)
            last = block (mainDb, keyDb);
        return last;
    }
};

//==============================================================================
static void testBuses()
{
    std::printf ("\nBuses\n");
    Rig rig;
    check ("two input buses (main, sidechain) and one output", rig.gate.getBusCount (true) == 2 && rig.gate.getBusCount (false) == 1);
    check ("the sidechain bus takes mono or stereo, not more", [&]
    {
        auto layout = rig.gate.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::mono();
        const bool mono = rig.gate.checkBusesLayoutSupported (layout);
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::create5point1();
        return mono && ! rig.gate.checkBusesLayoutSupported (layout);
    }());

    // Inline (default): a tone at -20 dBFS passes; silence (noise) is muted
    checkRange ("inline: a -20 dBFS tone passes (dBFS)", rig.run (0.5, -20.0, 0.0), -20.5, -19.5);
    checkRange ("inline: noise alone is muted (dBFS)", rig.run (1.0, -200.0, 0.0), -240.0, -150.0);

    // Sidechain: the gate follows the sidechain bus, not the main input
    rig.gate.parameter ("keyInput").set (1.0f);
    checkRange ("Sidechain: a key tone at -20 dBFS opens it (dBFS)", rig.run (0.5, -20.0, -20.0), -20.5, -19.5);
    rig.run (0.3, -20.0, -120.0);   // key quiet (not zeros): closes, though the main input is loud
    checkRange ("Sidechain: a quiet key closes it under a loud main input (dBFS)", rig.run (0.3, -20.0, -120.0), -240.0, -150.0);
    check ("Sidechain: no fallback while the key has sound", ! rig.gate.isKeyFallback());

    // An all-zeros key (nothing connected): after 0.5 s, the main input is listened to instead
    rig.run (0.7, -20.0, 0.0);
    check ("Sidechain with an all-zeros key: falls back to the main input", rig.gate.isKeyFallback());
    checkRange ("Sidechain with an all-zeros key: the main input's tone passes (dBFS)", rig.run (0.2, -20.0, 0.0), -20.5, -19.5);
}

static void testModels()
{
    std::printf ("\nModels\n");
    Rig rig;
    rig.run (0.5, -20.0, 0.0);
    // Switching model while open: the next block's level doesn't dip (no reset)
    rig.gate.parameter ("model").set (1.0f);
    checkRange ("switching to Studio while open: the next block's peak (dBFS)", rig.block (-20.0, 0.0), -20.5, -19.5);
    rig.gate.parameter ("model").set (0.0f);
    checkRange ("switching back to Guitar: the next block's peak (dBFS)", rig.block (-20.0, 0.0), -20.5, -19.5);

    // Studio's Range: -20 dB leaves the noise 20 dB down, not muted
    rig.gate.parameter ("model").set (1.0f);
    rig.gate.parameter ("range").set (-20.0f);
    rig.gate.parameter ("release").set (20.0f);
    rig.gate.parameter ("threshold").set (-40.0f);
    const double noise = rig.run (0.5, -50.0, 0.0);
    checkRange ("Studio, Range -20 dB: a tone below the threshold comes out 20 dB down (dBFS)", noise, -71.0, -69.0);
}

static void testLatency()
{
    std::printf ("\nLatency\n");
    Rig rig;
    check ("Lookahead off: no latency", rig.gate.getLatencySamples() == 0);
    rig.gate.parameter ("lookahead").set (1.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    checkRange ("Lookahead on: the latency (samples)", rig.gate.getLatencySamples(), 240, 240);
    rig.gate.parameter ("lookaheadAmount").set (0.5f);
    rig.gate.parameter ("model").set (1.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    checkRange ("Lookahead on, another amount and model: the same latency (samples)", rig.gate.getLatencySamples(), 240, 240);
}

static void testBypass()
{
    std::printf ("\nBypass\n");
    Rig rig;
    rig.gate.parameter ("bypass").set (1.0f);
    rig.run (0.1, -200.0, 0.0);
    checkRange ("bypassed: the noise passes (dBFS)", rig.run (0.2, -200.0, 0.0), -80.0, -60.0);
    rig.gate.parameter ("bypass").set (0.0f);
    checkRange ("on again: the noise is muted (dBFS)", rig.run (0.5, -200.0, 0.0), -240.0, -150.0);
}

/** With Lookahead, bypassing drops the latency, or keeps it as a Curve FX plug-in does, and neither
    switch clicks. */
static void testBypassWithLookahead (bool keepsLatency)
{
    std::printf ("\nBypass with Lookahead%s\n", keepsLatency ? ", keeping the latency" : "");
    const int bypassedLatency = keepsLatency ? 240 : 0;
    const auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (50); };
    NoiseGateNode gate;
    gate.setKeepsLatencyWhenBypassed (keepsLatency);
    gate.setRateAndBufferSizeDetails (rate, blockSize);
    gate.prepareToPlay (rate, blockSize);
    juce::MidiBuffer midi;
    std::vector<float> in, out;
    const auto play = [&] (double seconds)
    {
        const size_t from = out.size();
        for (int i = 0; i < (int) (seconds * rate / blockSize); ++i)
        {
            juce::AudioBuffer<float> b (gate.getTotalNumInputChannels(), blockSize);
            b.clear();
            for (int n = 0; n < blockSize; ++n)
            {
                in.push_back (0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (double) in.size() / rate));
                b.setSample (0, n, in.back());
                b.setSample (1, n, in.back());
            }
            gate.processBlock (b, midi);
            out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + blockSize);
        }
        return from;
    };
    // The largest difference from the input that many samples earlier, over the last 0.1 s
    const auto differs = [&] (int late)
    {
        float largest = 0.0f;
        for (size_t n = out.size() - 4800; n < out.size(); ++n)
            largest = std::max (largest, std::abs (out[n] - in[n - (size_t) late]));
        return largest;
    };
    const auto step = [&] (size_t from)
    {
        float largest = 0.0f;
        for (size_t n = std::max<size_t> (1, from); n < out.size(); ++n)
            largest = std::max (largest, std::abs (out[n] - out[n - 1]));
        return largest;
    };
    const float usual = 0.1f * 2.0f * juce::MathConstants<float>::pi * 220.0f / (float) rate;
    const auto expect = [&] (const char* what, int latency)
    {
        const auto from = play (0.5);
        pump();
        std::printf ("  %s\n", what);
        checkRange ("reports (samples)", gate.getLatencySamples(), latency, latency);
        checkRange ("takes it: the difference from the input that late", differs (latency), 0.0, 0.001);
        checkRange ("the largest step, re the tone's own", step (from) / usual, 0.0, 1.3);
    };
    play (0.5);
    gate.parameter ("lookahead").set (1.0f);
    expect ("Lookahead switched on", 240);
    gate.parameter ("bypass").set (1.0f);
    expect ("Bypassed", bypassedLatency);
    if (keepsLatency)
        checkRange ("exactly the input", differs (240), 0.0, 0.0);
    gate.parameter ("bypass").set (0.0f);
    expect ("On again", 240);
    gate.parameter ("lookahead").set (0.0f);
    expect ("Lookahead switched off", 0);
    gate.parameter ("bypass").set (1.0f);
    expect ("Bypassed without Lookahead", 0);
    gate.parameter ("lookahead").set (1.0f);
    expect ("Lookahead switched on while bypassed", bypassedLatency);
}

static void testCalibrationAndState()
{
    std::printf ("\nCalibrate and state\n");
    Rig rig;
    NoiseGateDsp::CalibrationResult r;
    r.status = NoiseGateDsp::CalibrationStatus::tight;
    r.thresholdDb = -61.5;
    r.hysteresisDb = 3.0;
    r.fadeDb = 4.0;
    r.floorDb = -72.0;
    r.softestDb = -58.0;
    rig.gate.applyCalibration (r);
    checkRange ("Guitar: the threshold set (dBFS)", rig.gate.parameter ("threshold").get(), -61.6, -61.4);
    checkRange ("Guitar: the inside hysteresis narrowed (dB)", rig.gate.getGuitarHysteresisDb(), 3.0, 3.0);
    checkRange ("Guitar: the inside fade narrowed (dB)", rig.gate.getGuitarFadeDb(), 4.0, 4.0);

    rig.gate.parameter ("model").set (1.0f);
    rig.gate.parameter ("ratio").set (2.0f);
    rig.gate.parameter ("range").set (-30.0f);
    checkRange ("Studio: the fade from Ratio and Range (dB)", rig.gate.currentFadeDb(), 29.99, 30.01);

    juce::MemoryBlock state;
    rig.gate.getStateInformation (state);
    Rig other;
    other.gate.setStateInformation (state.getData(), (int) state.getSize());
    check ("restored: model, ratio, range, threshold", other.gate.getModel() == NoiseGateNode::Model::studio
                                                      && std::abs (other.gate.parameter ("ratio").get() - 2.0f) < 0.01f
                                                      && std::abs (other.gate.parameter ("range").get() + 30.0f) < 0.01f
                                                      && std::abs (other.gate.parameter ("threshold").get() + 61.5f) < 0.01f);
    check ("restored: the Guitar inside settings and the calibration's floor and softest note",
           other.gate.getGuitarHysteresisDb() == 3.0 && other.gate.getGuitarFadeDb() == 4.0
           && other.gate.getCalibratedFloorDb() == -72.0 && other.gate.getCalibratedSoftestDb() == -58.0);

    // Each model's default preset puts its controls back
    auto& presets = other.gate.getEffectPresets();
    const auto load = [&presets] (const juce::String& name)
    {
        for (int i = 0; i < presets.getNumFactory(); ++i)
            if (presets.getFactoryName (i) == name)
                return presets.loadFactory (i), true;
        return false;
    };
    other.gate.parameter ("lookaheadAmount").set (4.0f);
    check ("Studio Default: Studio, with its controls at their defaults",
           load ("Studio Default") && other.gate.getModel() == NoiseGateNode::Model::studio
           && std::abs (other.gate.parameter ("range").get() - (float) NoiseGateDsp::muteDb) < 0.01f
           && std::abs (other.gate.parameter ("lookaheadAmount").get() - 2.0f) < 0.01f);
    check ("a Studio preset leaves Guitar's inside settings as calibrated",
           other.gate.getGuitarHysteresisDb() == 3.0 && other.gate.getGuitarFadeDb() == 4.0);
    check ("Guitar Default: Guitar, with its inside settings back to their defaults",
           load ("Guitar Default") && other.gate.getModel() == NoiseGateNode::Model::guitar
           && other.gate.getGuitarHysteresisDb() == NoiseGateNode::guitarHysteresisDb
           && other.gate.getGuitarFadeDb() == NoiseGateNode::guitarFadeDb);
    check ("the factory presets name only controls there are, in range", presets.findProblems().isEmpty());
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    testBuses();
    testModels();
    testLatency();
    testBypass();
    testBypassWithLookahead (false);
    testBypassWithLookahead (true);
    testCalibrationAndState();
    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
