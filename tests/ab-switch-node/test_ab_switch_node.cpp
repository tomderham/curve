/*  The A/B Switch node: A passes untouched, a switch crossfades over 5 ms without a jump and
    then plays the chosen input exactly, a change of mind halfway is as smooth, inputs can be
    added (to D) and removed (to B), an input left unconnected is silence, Space's "the one
    before", and its saved state, an A/B one's too.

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

/** Each input k's level: A 0.5, B 0.25, C 0.125, D 0.0625; the right channel the left's negative. */
static float level (int k) { return 0.5f / (float) (1 << k); }

/** A block through the node, every input at its level. Returns the output. */
static juce::AudioBuffer<float> run (ABSwitchNode& node)
{
    const int inputs = node.getNumInputs();
    juce::AudioBuffer<float> buffer (2 * inputs, blockSize);
    for (int k = 0; k < inputs; ++k)
        for (int i = 0; i < blockSize; ++i)
        {
            buffer.setSample (2 * k, i, level (k));
            buffer.setSample (2 * k + 1, i, -level (k));
        }
    juce::MidiBuffer midi;
    node.processBlock (buffer, midi);
    return buffer;
}

/** Whether a block plays input k exactly, on both channels. */
static bool plays (ABSwitchNode& node, int k)
{
    const auto out = run (node);
    bool exact = true;
    for (int i = 0; i < blockSize; ++i)
        exact = exact && out.getSample (0, i) == level (k) && out.getSample (1, i) == -level (k);
    return exact;
}

/** The left channel over some blocks. */
static std::vector<float> left (ABSwitchNode& node, int blocks)
{
    std::vector<float> v;
    for (int b = 0; b < blocks; ++b)
    {
        const auto out = run (node);
        for (int i = 0; i < blockSize; ++i)
            v.push_back (out.getSample (0, i));
    }
    return v;
}

static double largestStep (const std::vector<float>& v)
{
    double largest = 0.0;
    for (size_t i = 1; i < v.size(); ++i)
        largest = std::max (largest, (double) std::abs (v[i] - v[i - 1]));
    return largest;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    ABSwitchNode node;
    node.enableAllBuses();
    node.setRateAndBufferSizeDetails (rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    check ("Buses: A and B stereo in, stereo out", node.getNumInputs() == 2 && node.getTotalNumInputChannels() == 4 && node.getTotalNumOutputChannels() == 2);
    check ("A: passes untouched", plays (node, 0));

    // Switch to B: from A to B over 5 ms, smoothly
    node.select (1);
    {
        const auto v = left (node, 4);
        int settled = -1;
        for (size_t i = 0; i < v.size() && settled < 0; ++i)
            if (v[i] == level (1))
                settled = (int) i;
        checkRange ("Switch: reaches B after (ms)", 1000.0 * settled / rate, 4.9, 5.1);
        checkRange ("Switch: largest step between samples (re the jump)", largestStep (v) / (level (0) - level (1)), 0.0, 0.01);
    }
    check ("B: plays exactly", plays (node, 1));
    node.select (0);
    left (node, 3);
    check ("Back to A", plays (node, 0));

    // Up to four inputs, A's and B's connections kept, the new ones as wide
    node.setNumInputs (4);
    check ("Inputs: four, each stereo", node.getNumInputs() == 4 && node.getTotalNumInputChannels() == 8
                                        && node.getBus (true, 3)->getName() == "D");
    check ("Inputs: no more than four", ! node.canAddBus (true));
    node.select (3);
    left (node, 3);
    check ("D: plays exactly", plays (node, 3));

    // A change of mind halfway: D to C, then to A 2 ms in, as smooth and on to A
    node.select (2);
    {
        auto v = left (node, 0);
        const auto first = run (node);   // 2.7 ms toward C
        for (int i = 0; i < blockSize; ++i)
            v.push_back (first.getSample (0, i));
        node.select (0);
        const auto rest = left (node, 4);
        v.insert (v.end(), rest.begin(), rest.end());
        checkRange ("Change of mind: largest step between samples (re A from D)", largestStep (v) / (level (0) - level (3)), 0.0, 0.01);
    }
    check ("Change of mind: then A exactly", plays (node, 0));

    // Space: the one before
    node.select (2);
    node.select (1);
    check ("Space: the one before is C", node.getPrevious() == 2);

    // Back to two: D chosen moves to B
    node.select (3);
    node.setNumInputs (2);
    check ("Inputs: back to two", node.getNumInputs() == 2 && node.getTotalNumInputChannels() == 4);
    check ("Inputs: the choice past the last moves to it (B)", node.getSelected() == 1 && node.getSelectParameter().getIndex() == 1);
    check ("Inputs: no fewer than two", ! node.canRemoveBus (true));
    left (node, 3);
    check ("B after removing C and D", plays (node, 1));

    // The state, and an A/B Switch's from before C and D
    {
        juce::MemoryBlock state;
        ABSwitchNode four;
        four.setNumInputs (4);
        four.select (2);
        four.getStateInformation (state);
        ABSwitchNode restored;
        restored.setNumInputs (4);
        restored.setStateInformation (state.getData(), (int) state.getSize());
        check ("State: C is restored", restored.getSelected() == 2);

        juce::XmlElement old ("AB_SWITCH");
        old.setAttribute ("version", 1);
        old.setAttribute ("select", "B");
        juce::MemoryBlock oldState;
        juce::AudioProcessor::copyXmlToBinary (old, oldState);
        ABSwitchNode fromOld;
        fromOld.setStateInformation (oldState.getData(), (int) oldState.getSize());
        check ("State: an A/B Switch's B is restored", fromOld.getSelected() == 1);
    }

    // B unconnected: silence
    {
        ABSwitchNode single;
        auto layout = single.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::disabled();
        check ("Buses: B may be off", single.setBusesLayout (layout));
        single.setRateAndBufferSizeDetails (rate, blockSize);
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
