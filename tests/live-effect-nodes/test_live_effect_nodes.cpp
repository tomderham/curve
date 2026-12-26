/*  The Rotary and De-Esser nodes: every factory preset plays a
    finite sound at a sensible level, the settings come back from a saved state, one wire or a mono
    input plays both sides, and bypass passes the sound through.

    Their engines are tested in tests/rotary-dsp and tests/de-esser-dsp.
*/

#include "../../Source/Plugins/RotaryNode.h"
#include "../../Source/Plugins/DeEsserNode.h"
#include <cmath>
#include <cstdio>
#include <random>

juce::AudioProcessorEditor* RotaryNode::createEditor() { return nullptr; }
juce::AudioProcessorEditor* DeEsserNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const juce::String& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.toRawUTF8());
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 256;

/** Plays seconds of a chord with some noise, peaking around -12 dBFS, on the inputs asked for, and
    returns the output after the first half second. */
static juce::AudioBuffer<float> play (juce::AudioProcessor& node, double seconds, bool left = true, bool right = true,
                                      juce::AudioBuffer<float>* played = nullptr)
{
    const int blocks = (int) (seconds * rate / blockSize), skip = (int) (0.5 * rate / blockSize);
    juce::AudioBuffer<float> out (2, (blocks - skip) * blockSize);
    if (played != nullptr)
        played->setSize (2, out.getNumSamples());
    juce::MidiBuffer midi;
    std::mt19937 random (3);
    std::normal_distribution<float> noise (0.0f, 0.01f);
    for (int b = 0; b < blocks; ++b)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        for (int n = 0; n < blockSize; ++n)
        {
            const double t = (b * blockSize + n) / rate;
            const auto x = (float) (0.08 * (std::sin (1382.3 * t) + std::sin (2073.5 * t) + std::sin (9000.0 * t))) + noise (random);
            buffer.setSample (0, n, left ? x : 0.0f);
            buffer.setSample (1, n, right ? x : 0.0f);
        }
        if (b >= skip && played != nullptr)
            for (int ch = 0; ch < 2; ++ch)
                played->copyFrom (ch, (b - skip) * blockSize, buffer, ch, 0, blockSize);
        node.processBlock (buffer, midi);
        if (b >= skip)
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, (b - skip) * blockSize, buffer, ch, 0, blockSize);
    }
    return out;
}

static double db (const juce::AudioBuffer<float>& b, int ch) { return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (ch, 0, b.getNumSamples()), -200.0); }

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int n = 0; n < b.getNumSamples(); ++n)
            if (! std::isfinite (b.getSample (ch, n)) || std::abs (b.getSample (ch, n)) > 2.0f)
                return false;
    return true;
}

template <typename Node>
static void testPresets()
{
    Node node;
    node.setRateAndBufferSizeDetails (rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    for (int i = 0; i < node.getNumPrograms(); ++i)
    {
        node.setCurrentProgram (i);
        juce::AudioBuffer<float> in;
        const auto out = play (node, 2.0, true, true, &in);
        const double change = db (out, 0) - db (in, 0);
        check (node.getName() + ", " + node.getProgramName (i) + ": finite, level " + juce::String (change, 1) + " dB",
               finite (out) && change > -6.0 && change < 9.0);

        // Every control as it was after a round trip through a saved state
        juce::MemoryBlock state;
        node.getStateInformation (state);
        Node restored;
        restored.setStateInformation (state.getData(), (int) state.getSize());
        bool same = restored.getParameters().size() == node.getParameters().size();
        for (int p = 0; same && p < node.getParameters().size(); ++p)
            same = std::abs (node.getParameters()[p]->getValue() - restored.getParameters()[p]->getValue()) < 1.0e-4f;
        check (node.getName() + ", " + node.getProgramName (i) + ": saved and loaded, every control the same", same);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    testPresets<RotaryNode>();
    testPresets<DeEsserNode>();

    {
        // One wire, on either side, plays both sides, as the mix of the two would
        RotaryNode both, one;
        for (auto* n : { &both, &one })
            n->prepareToPlay (rate, blockSize);
        one.setSingleInput (1);
        const auto a = play (both, 1.0), b = play (one, 1.0, false, true);
        check ("Rotary: a wire to the right input alone sounds as both", std::abs (db (a, 0) - db (b, 0)) < 0.01 && std::abs (db (a, 1) - db (b, 1)) < 0.01);
    }
    {
        RotaryNode mono;
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check ("Rotary: takes a mono input", mono.setBusesLayout (layout));
        mono.prepareToPlay (rate, blockSize);
        RotaryNode stereo;
        stereo.prepareToPlay (rate, blockSize);
        const auto a = play (stereo, 1.0), b = play (mono, 1.0, true, false);
        check ("Rotary: a mono input sounds as both sides", std::abs (db (a, 0) - db (b, 0)) < 0.01);
    }
    {
        RotaryNode node;
        node.prepareToPlay (rate, blockSize);
        play (node, 1.0);
        const float slow = node.getHornRpm();
        node.getSpeedParameter().set (1.0f);
        play (node, 12.0);
        const float fast = node.getHornRpm();
        node.getBrakeParameter().set (1.0f);
        play (node, 30.0);
        check ("Rotary: the horn's speed for the window: slow " + juce::String (slow, 0) + ", fast " + juce::String (fast, 0)
                   + ", braked " + juce::String (node.getHornRpm(), 0) + " rpm",
               std::abs (slow - 44.0f) < 2.0f && std::abs (fast - 402.0f) < 5.0f && node.getHornRpm() < 1.0f);
    }
    {
        RotaryNode node, restored;
        node.getModelParameter().set (1.0f);
        const bool ampWithSpeaker = node.hasAmp();
        node.getSpeakerParameter().set (0.0f);
        juce::MemoryBlock state;
        node.getStateInformation (state);
        restored.setStateInformation (state.getData(), (int) state.getSize());
        check ("Rotary: Drum's speaker off is saved and loaded, and leaves the amp out", ampWithSpeaker && ! restored.getSpeakerParameter().isOn() && ! restored.hasAmp());
        restored.getModelParameter().set (0.0f);
        check ("Rotary: Horn & Drum keeps its amp whatever Drum's speaker is", restored.hasAmp());
        restored.setCurrentProgram (4);
        check ("Rotary: Guitar Drum turns the speaker on", restored.getSpeakerParameter().isOn());
    }

    const auto bypassed = [] (auto& node)
    {
        node.getBypassParam().set (1.0f);
        node.prepareToPlay (rate, blockSize);
        juce::AudioBuffer<float> in;
        const auto out = play (node, 1.0, true, true, &in);
        float most = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < out.getNumSamples(); ++n)
                most = juce::jmax (most, std::abs (out.getSample (ch, n) - in.getSample (ch, n)));
        check (node.getName() + ": bypassed, the sound passes unchanged", most == 0.0f);
    };
    { RotaryNode n; bypassed (n); }
    { DeEsserNode n; bypassed (n); }

    std::printf ("\n%s\n", failures == 0 ? "All live effect node tests passed" : "FAILED");
    return failures == 0 ? 0 : 1;
}
