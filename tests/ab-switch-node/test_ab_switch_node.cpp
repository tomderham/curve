/*  The A/B Switch node: A passes untouched, a switch crossfades over 5 ms without a jump and
    then plays B exactly, B left unconnected is silence, its buses, and its saved state.

    Built against Curve's own ABSwitchNode.cpp (see run.sh).
*/

#include "../../Source/Plugins/ABSwitchNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* ABSwitchNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-58s %9.4f (expected %.4f to %.4f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 128;

/** A block: A = 0.5 on the left, -0.5 on the right; B = 0.25, -0.25. Returns the output. */
static juce::AudioBuffer<float> run (ABSwitchNode& node)
{
    juce::AudioBuffer<float> buffer (4, blockSize);
    for (int i = 0; i < blockSize; ++i)
    {
        buffer.setSample (0, i, 0.5f);
        buffer.setSample (1, i, -0.5f);
        buffer.setSample (2, i, 0.25f);
        buffer.setSample (3, i, -0.25f);
    }
    juce::MidiBuffer midi;
    node.processBlock (buffer, midi);
    return buffer;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    ABSwitchNode node;
    node.enableAllBuses();
    node.setRateAndBufferSizeDetails (rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    check ("Buses: A and B stereo in, stereo out", node.getTotalNumInputChannels() == 4 && node.getTotalNumOutputChannels() == 2);

    {
        const auto out = run (node);
        bool exact = true;
        for (int i = 0; i < blockSize; ++i)
            exact = exact && out.getSample (0, i) == 0.5f && out.getSample (1, i) == -0.5f;
        check ("A: passes untouched", exact);
    }

    // Switch to B: from A to B over 5 ms, smoothly
    node.select (true);
    std::vector<float> left;
    for (int b = 0; b < 4; ++b)
    {
        const auto out = run (node);
        for (int i = 0; i < blockSize; ++i)
            left.push_back (out.getSample (0, i));
    }
    int settled = -1;
    double largestStep = 0.0;
    for (size_t i = 0; i < left.size(); ++i)
    {
        if (settled < 0 && left[i] == 0.25f)
            settled = (int) i;
        if (i > 0)
            largestStep = std::max (largestStep, (double) std::abs (left[i] - left[i - 1]));
    }
    checkRange ("Switch: reaches B after (ms)", 1000.0 * settled / rate, 4.9, 5.1);
    checkRange ("Switch: largest step between samples (re a jump)", largestStep / 0.25, 0.0, 0.01);
    {
        const auto out = run (node);
        bool exact = true;
        for (int i = 0; i < blockSize; ++i)
            exact = exact && out.getSample (0, i) == 0.25f && out.getSample (1, i) == -0.25f;
        check ("B: plays exactly", exact);
    }

    // And back, then the state
    node.select (false);
    for (int b = 0; b < 3; ++b)
        run (node);
    check ("Back to A", run (node).getSample (0, 0) == 0.5f);

    juce::MemoryBlock state;
    node.select (true);
    node.getStateInformation (state);
    ABSwitchNode restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check ("State: B is restored", restored.isB());
    node.select (false);
    node.getStateInformation (state);
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check ("State: A is restored", ! restored.isB());

    // B unconnected: silence
    {
        ABSwitchNode single;
        auto layout = single.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::disabled();
        check ("Buses: B may be off", single.setBusesLayout (layout));
        single.setRateAndBufferSizeDetails (rate, blockSize);
        single.prepareToPlay (rate, blockSize);
        single.getSelectParameter().set (1.0f);
        single.prepareToPlay (rate, blockSize);
        juce::AudioBuffer<float> buffer (2, blockSize);
        buffer.clear();
        buffer.setSample (0, 0, 1.0f);
        juce::MidiBuffer midi;
        single.processBlock (buffer, midi);
        check ("B off: silence", buffer.getMagnitude (0, blockSize) == 0.0f);

        layout = single.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::mono();
        check ("Buses: B must be as wide as A", ! single.checkBusesLayoutSupported (layout));
    }

    std::printf (failures == 0 ? "All A/B Switch node tests passed\n" : "%d A/B Switch node test(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
