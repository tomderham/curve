/*  The Saturation and Drive nodes: switching the model, circuit, Turbo or oversampling as sound plays, which
    dips rather than clicks; at once while bypassed; and the sound the same whatever the block size.

    Built against Curve's own SaturationNode.cpp (see run.sh). The processing itself is tested in
    tests/saturation-dsp and tests/saturation-circuit.
*/

#include "../../Source/Plugins/SaturationNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* SaturationNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const juce::String& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.toRawUTF8());
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;

/** A low tone, whose own steps from sample to sample are small, run through it. */
struct Rig
{
    explicit Rig (juce::AudioProcessor& p, int blockSize = 64) : node (p), block (blockSize)    { node.prepareToPlay (rate, block); }

    std::vector<float> run (int numSamples)
    {
        std::vector<float> out;
        juce::MidiBuffer midi;
        while ((int) out.size() < numSamples)
        {
            juce::AudioBuffer<float> b (2, block);
            for (int n = 0; n < block; ++n, ++at)
                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, n, (float) (0.1 * std::sin (juce::MathConstants<double>::twoPi * 60.0 * (double) at / rate)));
            node.processBlock (b, midi);
            out.insert (out.end(), b.getReadPointer (1), b.getReadPointer (1) + block);
        }
        return out;
    }

    juce::AudioProcessor& node;
    int block;
    long long at = 0;
};

static float largestStep (const std::vector<float>& v)
{
    float most = 0.0f;
    for (size_t i = 1; i < v.size(); ++i)
        most = std::max (most, std::abs (v[i] - v[i - 1]));
    return most;
}

static juce::AudioProcessorParameter* find (juce::AudioProcessor& node, const juce::String& name)
{
    for (auto* p : node.getParameters())
        if (p->getName (100) == name)
            return p;
    return nullptr;
}

/** Switches a parameter through its choices, at the tone's peak: no step larger than the sound's own. */
static void testSwitch (juce::AudioProcessor& node, const juce::String& name)
{
    auto* p = find (node, name);
    check (name + ": there", p != nullptr);
    if (p == nullptr)
        return;

    const int choices = p->getNumSteps();
    for (int c = 1; c <= choices; ++c)
    {
        const float to = (float) (c % choices) / (float) juce::jmax (1, choices - 1);
        Rig rig (node);
        rig.run (48000);
        rig.run (192);      // 60 Hz: a cycle is 800 samples, its peak at 200
        const auto before = rig.run (4800);
        rig.run (800 * 3 - 4800 % 2400);
        p->setValueNotifyingHost (to);
        const auto during = rig.run (2400);
        rig.run (48000);
        const auto after = rig.run (4800);
        const float own = std::max (largestStep (before), largestStep (after)), step = largestStep (during);
        std::printf ("        largest step %.4f, the sound's own %.4f\n", (double) step, (double) own);
        check (name + " to " + p->getCurrentValueAsText() + ": no click", step < 1.6f * own + 0.004f);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    std::printf ("Saturation\n");
    {
        SaturationNode node (SaturationNode::Kind::saturation);
        testSwitch (node, "Model");
        testSwitch (node, "Oversampling");
    }

    std::printf ("Drive\n");
    {
        DriveNode node;
        testSwitch (node, "Model");
        testSwitch (node, "Overdrive Circuit");
    }

    std::printf ("Bypassed\n");
    {
        SaturationNode node (SaturationNode::Kind::saturation);
        find (node, "Bypass")->setValueNotifyingHost (1.0f);
        Rig rig (node);
        rig.run (4800);
        find (node, "Model")->setValueNotifyingHost (1.0f);
        const auto out = rig.run (4800);
        check ("a model switched to isn't heard", largestStep (out) < 0.001f && *std::max_element (out.begin(), out.end()) > 0.099f);
    }

    std::printf ("Block sizes\n");
    {
        SaturationNode a (SaturationNode::Kind::saturation), b (SaturationNode::Kind::saturation);
        Rig small (a, 32), large (b, 960);
        const auto x = small.run (9600), y = large.run (9600);
        float most = 0.0f;
        for (size_t i = 0; i < 9600; ++i)
            most = std::max (most, std::abs (x[i] - y[i]));
        check ("the same sound in blocks of 32 and 960", most < 1.0e-3f);
    }

    std::printf ("%s\n", failures == 0 ? "All Saturation node tests passed" : "Some Saturation node tests FAILED");
    return failures == 0 ? 0 : 1;
}
