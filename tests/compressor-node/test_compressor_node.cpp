/*  The Compressor node's latency: what each model reports is what it takes, bypassed or not, and it
    changes, without a click, only when switching to or from the Limiter.

    Built against Curve's own CompressorNode.cpp (see run.sh). The processing itself is tested in
    tests/compressor-dsp and tests/tube-compressors.
*/

#include "../../Source/Plugins/CompressorNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* CompressorNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const juce::String& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.toRawUTF8());
    failures += ok ? 0 : 1;
}

constexpr double sr = 48000.0;
constexpr int block = 256;
static const char* names[] = { "OTA", "VCA", "Optical", "Limiter", "FET", "Variable-Mu", "Tube Opto" };

static juce::AudioProcessorParameter& parameter (CompressorNode& node, const juce::String& id)
{
    for (auto* p : node.getParameters())
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p); hosted != nullptr && hosted->getParameterID() == id)
            return *p;
    std::printf ("FAILED no parameter %s\n", id.toRawUTF8());
    std::exit (1);
}

static void setModel (CompressorNode& node, int model)
{
    parameter (node, "model").setValueNotifyingHost ((float) model / 6.0f);
}

/** Runs the input through; returns the left output. */
static std::vector<float> run (CompressorNode& node, const std::vector<float>& input)
{
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (size_t at = 0; at + block <= input.size(); at += block)
    {
        juce::AudioBuffer<float> b (2, block);
        for (int ch = 0; ch < 2; ++ch)
            b.copyFrom (ch, 0, input.data() + at, block);
        node.processBlock (b, midi);
        out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + block);
    }
    return out;
}

static std::vector<float> tone (double seconds, float level)
{
    std::vector<float> v ((size_t) (seconds * sr));
    for (size_t n = 0; n < v.size(); ++n)
        v[n] = level * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 200.0 * (double) n / sr);
    return v;
}

static float largestStep (const std::vector<float>& v)
{
    float largest = 0.0f;
    for (size_t n = 1; n < v.size(); ++n)
        largest = std::max (largest, std::abs (v[n] - v[n - 1]));
    return largest;
}

/** Where a quiet impulse peaks. */
static int impulseDelay (CompressorNode& node)
{
    run (node, std::vector<float> (48000, 0.0f));
    std::vector<float> v (4096, 0.0f);
    v[1000] = 0.001f;
    const auto out = run (node, v);
    size_t at = 0;
    for (size_t n = 0; n < out.size(); ++n)
        if (std::abs (out[n]) > std::abs (out[at]))
            at = n;
    return (int) at - 1000;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); };

    std::printf ("Each model's latency\n");
    for (int model = 0; model < 7; ++model)
    {
        CompressorNode node;
        node.setPlayConfigDetails (2, 2, sr, block);
        setModel (node, model);
        node.prepareToPlay (sr, block);
        const int expected = model == 3 ? 96 : 4;
        const int delay = impulseDelay (node);
        check (juce::String (names[model]) + ": reports " + juce::String (node.getLatencySamples()) + ", takes " + juce::String (delay),
               node.getLatencySamples() == expected && std::abs (delay - expected) <= 1);
        parameter (node, "bypass").setValueNotifyingHost (1.0f);
        const int bypassed = impulseDelay (node);
        pump();
        check ("  bypassed, the same", bypassed == expected && node.getLatencySamples() == expected);
    }

    std::printf ("Switching models\n");
    for (const bool bypassed : { false, true })
    {
        CompressorNode node;
        node.setPlayConfigDetails (2, 2, sr, block);
        setModel (node, 1);
        parameter (node, "bypass").setValueNotifyingHost (bypassed ? 1.0f : 0.0f);
        node.prepareToPlay (sr, block);
        const juce::String when = bypassed ? "Bypassed, " : "Running, ";
        const auto sound = tone (1.0, 0.1f);
        run (node, sound);
        for (const int to : { 2, 3, 1 })
        {
            const auto before = run (node, sound);
            setModel (node, to);
            const auto during = run (node, sound), after = run (node, sound);
            pump();
            const float usual = std::max (largestStep (before), largestStep (after));
            check (when + "to " + names[to] + ": reports " + juce::String (node.getLatencySamples()), node.getLatencySamples() == (to == 3 ? 96 : 4));
            check ("  without a click", largestStep (during) < 1.3f * usual);
        }
        if (bypassed)
        {
            const int delay = impulseDelay (node);
            check ("  and back at 4 samples", delay == 4);
        }
    }

    std::printf ("Changed while nothing runs, then reset\n");
    {
        CompressorNode node;
        node.setPlayConfigDetails (2, 2, sr, block);
        setModel (node, 1);
        node.prepareToPlay (sr, block);
        for (const int to : { 3, 2 })
        {
            setModel (node, to);
            node.reset();
            check (juce::String ("To ") + names[to] + ": reported at once", node.getLatencySamples() == (to == 3 ? 96 : 4));
        }
    }

    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
