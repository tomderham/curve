/*  The A/B Switch node: A passes untouched, a switch crossfades over 5 ms without a jump and
    then plays the chosen input exactly, a change of mind halfway is as smooth, inputs can be
    added (to D) and removed (to B), an input left unconnected is silence, Space's "the one
    before", and its saved state, an A/B one's too. Outputs mode: the input to the chosen
    output exactly and silence on the others, a crossfade whose gains add up to one, the mode
    kept by the buses (main pins and count kept across a change, and a preset's buses restored
    one at a time), and the pins' names.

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
    const int inputs = node.getNumChoices();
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

//==============================================================================
/** A block through a node in Outputs mode, the input a ramp on the left and its negative on the
    right. Returns the buffer: output k at channels 2k and 2k + 1. */
static juce::AudioBuffer<float> runOutputs (ABSwitchNode& node, int& clock)
{
    juce::AudioBuffer<float> buffer (2 * node.getNumChoices(), blockSize);
    buffer.clear();
    for (int i = 0; i < blockSize; ++i, ++clock)
    {
        const float x = 0.25f + 0.5f * (float) ((clock % 97) / 97.0);
        buffer.setSample (0, i, x);
        buffer.setSample (1, i, -x);
        for (int c = 2; c < buffer.getNumChannels(); ++c)
            buffer.setSample (c, i, 9.0f);   // garbage, to be overwritten
    }
    juce::MidiBuffer midi;
    node.processBlock (buffer, midi);
    return buffer;
}

static float inputAt (int clock) { return 0.25f + 0.5f * (float) ((clock % 97) / 97.0); }

/** Whether a block sends the input to output k exactly and silence to the others. */
static bool sendsTo (ABSwitchNode& node, int k, int& clock)
{
    const int start = clock;
    const auto out = runOutputs (node, clock);
    bool exact = true;
    for (int o = 0; o < node.getNumChoices(); ++o)
        for (int i = 0; i < blockSize; ++i)
        {
            const float x = o == k ? inputAt (start + i) : 0.0f;
            exact = exact && out.getSample (2 * o, i) == x && out.getSample (2 * o + 1, i) == -x;
        }
    return exact;
}

/** Match Levels, with each input a sine at its level: A 0.5, B 0.25, C unconnected. */
static void testMatch()
{
    using Match = ABSwitchNode::Match;

    ABSwitchNode node;
    node.setNumChoices (3);
    node.setRateAndBufferSizeDetails (rate, blockSize);
    node.prepareToPlay (rate, blockSize);

    int clock = 0;
    bool inputsUntouched = true;
    std::vector<float> out;

    // Some seconds, of B alone or both; returns the output's peak over the last block
    const auto play = [&] (double seconds, bool withA = true)
    {
        juce::AudioBuffer<float> buffer (6, blockSize);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        for (int b = 0; b < (int) (seconds * rate / blockSize); ++b)
        {
            buffer.clear();
            const int start = clock;
            const auto sine = [] (int i) { return (float) std::sin (2.0 * juce::MathConstants<double>::pi * 750.0 * i / rate); };
            for (int i = 0; i < blockSize; ++i, ++clock)
                for (int c = 0; c < 2; ++c)
                {
                    buffer.setSample (c, i, withA ? 0.5f * sine (clock) : 0.0f);
                    buffer.setSample (2 + c, i, 0.25f * sine (clock));
                }
            node.processBlock (buffer, midi);
            for (int i = 0; i < blockSize; ++i)
            {
                inputsUntouched = inputsUntouched && buffer.getSample (2, i) == 0.25f * sine (start + i);
                out.push_back (buffer.getSample (0, i));
            }
            peak = buffer.getMagnitude (0, 0, blockSize);
        }
        return peak;
    };

    checkRange ("Match: off, A as it is", play (0.1), 0.499, 0.501);
    node.startMatching();
    check ("Match: listening", node.getMatch() == Match::listening);

    // Reported once it's matched, some seconds later, so the preset's marked as edited
    struct Reports final : public juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { count += d.nonParameterStateChanged ? 1 : 0; }
        int count = 0;
    } reports;
    node.addListener (&reports);
    play (2.0);
    check ("Match: not until there's enough", node.getMatch() == Match::listening);
    out.clear();
    checkRange ("Match: A turned down to B", play (4.0), 0.249, 0.251);
    check ("Match: matched", node.getMatch() == Match::matched);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    check ("Match: reported, once", reports.count == 1);
    node.removeListener (&reports);
    checkRange ("Match: no jump as it's turned down", largestStep (out), 0.0, 0.05);
    checkRange ("Match: A's trim", node.getTrimDb (0), -6.1, -5.95);
    check ("Match: B and C, which isn't heard, left as they are", node.getTrimDb (1) == 0.0f && node.getTrimDb (2) == 0.0f);

    node.select (1);
    out.clear();
    checkRange ("Match: B as it was", play (0.1), 0.2499, 0.2501);
    checkRange ("Match: no jump on the way to B", largestStep (out), 0.0, 0.05);
    check ("Match: other inputs' pins never written to", inputsUntouched);
    node.select (0);

    juce::MemoryBlock state;
    node.getStateInformation (state);
    const auto matched = state;
    ABSwitchNode restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check ("Match: saved", restored.getMatch() == Match::matched && std::abs (restored.getTrimDb (0) - node.getTrimDb (0)) < 0.01f);

    node.getBypassParam().set (1.0f);
    checkRange ("Match: bypassed, A as it is", play (0.2), 0.499, 0.501);
    node.getBypassParam().set (0.0f);

    node.stopMatching();
    checkRange ("Match: undone", play (0.2), 0.499, 0.501);
    node.getStateInformation (state);
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check ("Match: and saved so", restored.getMatch() == Match::off && restored.getTrimDb (0) == 0.0f);

    node.startMatching();
    play (7.0, false);
    check ("Match: with only one heard, goes on listening", node.getMatch() == Match::listening);

    node.setMode (ABSwitchNode::Mode::outputs);
    check ("Match: over once it switches outputs", node.getMatch() == Match::off);
    node.setMode (ABSwitchNode::Mode::inputs);
    restored.setStateInformation (matched.getData(), (int) matched.getSize());
    restored.setMode (ABSwitchNode::Mode::outputs);
    restored.setMode (ABSwitchNode::Mode::inputs);
    check ("Match: and its trims gone, back to inputs", restored.getMatch() == Match::off && restored.getTrimDb (0) == 0.0f);

    ABSwitchNode outputs (ABSwitchNode::Mode::outputs);
    outputs.startMatching();
    check ("Match: not for outputs", outputs.getMatch() == Match::off);
}

static void testOutputs()
{
    using Mode = ABSwitchNode::Mode;

    ABSwitchNode node;
    node.setRateAndBufferSizeDetails (rate, blockSize);
    node.setNumChoices (3);
    node.select (1);
    node.setMode (Mode::outputs);
    check ("Outputs: mode follows the buses", node.getMode() == Mode::outputs);
    check ("Outputs: one stereo input, three stereo outputs, B chosen still",
           node.getBusCount (true) == 1 && node.getBusCount (false) == 3 && node.getTotalNumInputChannels() == 2
           && node.getTotalNumOutputChannels() == 6 && node.getSelected() == 1);
    check ("Outputs: the main pins' names", node.getBusDisplayName (true, 0) == "Input" && node.getBusDisplayName (false, 0) == "A"
                                            && node.getBusDisplayName (false, 2) == "C");
    check ("Outputs: the new outputs' buses are B and C", node.getBus (false, 1)->getName() == "B" && node.getBus (false, 2)->getName() == "C");
    check ("Outputs: no input can be added", ! node.canAddBus (true));

    int clock = 0;
    check ("Outputs: B gets the input exactly, A and C silence", sendsTo (node, 1, clock));

    // Switch to A: the gains cross over 5 ms, adding up to one all the way
    node.select (0);
    {
        double worstSum = 0.0, largest = 0.0, previousA = -1.0;
        int settled = -1;
        for (int b = 0; b < 4; ++b)
        {
            const int start = clock;
            const auto out = runOutputs (node, clock);
            for (int i = 0; i < blockSize; ++i)
            {
                const double x = inputAt (start + i);
                const double a = out.getSample (0, i) / x, bGain = out.getSample (2, i) / x;
                worstSum = std::max (worstSum, std::abs (a + bGain - 1.0) + std::abs (out.getSample (4, i)));
                if (previousA >= 0.0)
                    largest = std::max (largest, std::abs (a - previousA));
                previousA = a;
                if (settled < 0 && a == 1.0 && bGain == 0.0)
                    settled = b * blockSize + i;
            }
        }
        checkRange ("Outputs switch: gains add up to one (worst error)", worstSum, 0.0, 1.0e-6);
        checkRange ("Outputs switch: reaches A after (ms)", 1000.0 * settled / rate, 4.9, 5.1);
        checkRange ("Outputs switch: largest gain step between samples", largest, 0.0, 0.01);
    }
    check ("Outputs: A gets the input exactly", sendsTo (node, 0, clock));
    node.select (2);
    runOutputs (node, clock);
    runOutputs (node, clock);
    check ("Outputs: C, A silent", sendsTo (node, 2, clock));

    // Bypassed: every output gets the input, faded to without a step, then only the choice again
    {
        node.getBypassParam().set (1.0f);
        double largest = 0.0, previousA = 0.0;
        for (int b = 0; b < 4; ++b)
        {
            const int start = clock;
            const auto out = runOutputs (node, clock);
            for (int i = 0; i < blockSize; ++i)
            {
                const double a = out.getSample (0, i) / inputAt (start + i);
                largest = std::max (largest, std::abs (a - previousA));
                previousA = a;
            }
        }
        checkRange ("Outputs bypassed: largest gain step between samples", largest, 0.0, 0.01);

        const int start = clock;
        const auto out = runOutputs (node, clock);
        bool exact = true;
        for (int o = 0; o < 3; ++o)
            for (int i = 0; i < blockSize; ++i)
                exact = exact && out.getSample (2 * o, i) == inputAt (start + i) && out.getSample (2 * o + 1, i) == -inputAt (start + i);
        check ("Outputs bypassed: every output gets the input exactly", exact);

        juce::MemoryBlock state;
        node.getStateInformation (state);
        ABSwitchNode restored;
        restored.setStateInformation (state.getData(), (int) state.getSize());
        check ("Bypass is in the state", restored.getBypassParam().isOn());

        node.getBypassParam().set (0.0f);
        for (int b = 0; b < 4; ++b)
            runOutputs (node, clock);
        check ("Outputs: on again, only C", sendsTo (node, 2, clock));
    }

    // Four outputs, then back to two: C moves to B
    node.setNumChoices (4);
    check ("Outputs: four", node.getBusCount (false) == 4 && node.getBusCount (true) == 1 && node.getBus (false, 3)->getName() == "D");
    node.setNumChoices (2);
    check ("Outputs: back to two, the choice moves to B", node.getBusCount (false) == 2 && node.getSelected() == 1);

    // Back to Inputs: two inputs, the count and choice kept
    node.setMode (Mode::inputs);
    check ("Inputs again: two inputs and an output, B chosen", node.getMode() == Mode::inputs && node.getBusCount (true) == 2
                                                               && node.getBusCount (false) == 1 && node.getSelected() == 1);
    check ("Inputs again: the main pins' names", node.getBusDisplayName (true, 0) == "A" && node.getBusDisplayName (false, 0) == "Output");

    // A preset's buses, restored as PluginGraph does, inputs first, one bus at a time, into a new node
    {
        ABSwitchNode fresh;
        bool ok = fresh.removeBus (true);                          // to one input and one output
        ok = ok && fresh.getMode() == Mode::inputs;
        for (int k = 1; k < 4; ++k)
            ok = ok && fresh.addBus (false);                       // outputs B to D
        auto layout = fresh.getBusesLayout();
        ok = ok && fresh.setBusesLayout (layout);
        check ("Restore: a new node takes an Outputs node's buses", ok && fresh.getMode() == Mode::outputs && fresh.getNumChoices() == 4);

        juce::MemoryBlock state;
        node.getStateInformation (state);
        fresh.setStateInformation (state.getData(), (int) state.getSize());
        check ("Restore: the state doesn't change the mode", fresh.getMode() == Mode::outputs && fresh.getSelected() == 1);
    }

    // Layouts
    {
        ABSwitchNode n;
        auto mixed = n.getBusesLayout();
        mixed.outputBuses.add (juce::AudioChannelSet::stereo());   // two in, two out
        check ("Layout: two inputs and two outputs refused", ! n.checkBusesLayoutSupported (mixed));

        n.setMode (Mode::outputs);
        auto narrow = n.getBusesLayout();
        narrow.outputBuses.getReference (1) = juce::AudioChannelSet::mono();
        check ("Layout: outputs as wide as the input", ! n.checkBusesLayoutSupported (narrow));

        // Mono throughout: B chosen gets the input, A silence
        auto mono = n.getBusesLayout();
        for (auto* buses : { &mono.inputBuses, &mono.outputBuses })
            for (auto& set : *buses)
                set = juce::AudioChannelSet::mono();
        check ("Layout: mono throughout", n.setBusesLayout (mono));
        n.setRateAndBufferSizeDetails (rate, blockSize);
        n.getSelectParameter().set (1.0f);
        n.prepareToPlay (rate, blockSize);
        juce::AudioBuffer<float> buffer (2, blockSize);
        buffer.clear();
        for (int i = 0; i < blockSize; ++i)
            buffer.setSample (0, i, 0.5f);
        juce::MidiBuffer midi;
        n.processBlock (buffer, midi);
        check ("Mono: B gets the input, A silence", buffer.getMagnitude (0, 0, blockSize) == 0.0f
                                                     && buffer.getMagnitude (1, 0, blockSize) == 0.5f);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    ABSwitchNode node;
    node.enableAllBuses();
    node.setRateAndBufferSizeDetails (rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    check ("Buses: A and B stereo in, stereo out", node.getNumChoices() == 2 && node.getTotalNumInputChannels() == 4 && node.getTotalNumOutputChannels() == 2);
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
    node.setNumChoices (4);
    check ("Inputs: four, each stereo", node.getNumChoices() == 4 && node.getTotalNumInputChannels() == 8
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

    // Bypassed: A, whatever's chosen
    node.select (2);
    node.getBypassParam().set (1.0f);
    for (int b = 0; b < 4; ++b)
        run (node);
    check ("Inputs bypassed: A plays", plays (node, 0));
    node.getBypassParam().set (0.0f);
    for (int b = 0; b < 4; ++b)
        run (node);
    check ("Inputs: on again, C plays", plays (node, 2));

    // Back to two: D chosen moves to B
    node.select (3);
    node.setNumChoices (2);
    check ("Inputs: back to two", node.getNumChoices() == 2 && node.getTotalNumInputChannels() == 4);
    check ("Inputs: the choice past the last moves to it (B)", node.getSelected() == 1 && node.getSelectParameter().getIndex() == 1);
    node.setNumChoices (1);
    check ("Inputs: no fewer than two", node.getNumChoices() == 2);
    left (node, 3);
    check ("B after removing C and D", plays (node, 1));

    // The state, and an A/B Switch's from before C and D
    {
        juce::MemoryBlock state;
        ABSwitchNode four;
        four.setNumChoices (4);
        four.select (2);
        four.getStateInformation (state);
        ABSwitchNode restored;
        restored.setNumChoices (4);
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

    // Added as Outputs, and turned round a bus at a time, as Configure Audio I/O does
    {
        ABSwitchNode node (ABSwitchNode::Mode::outputs);
        check ("Added as Outputs: an input and two outputs", node.getMode() == ABSwitchNode::Mode::outputs && node.getBusCount (true) == 1
                                                                 && node.getNumChoices() == 2 && node.getTotalNumOutputChannels() == 4);
        check ("Turned round: no input to add yet", ! node.canAddBus (true));
        check ("Turned round: to Inputs", node.removeBus (false) && node.addBus (true) && node.getMode() == ABSwitchNode::Mode::inputs
                                              && node.getNumChoices() == 2 && node.getBusCount (false) == 1);
        check ("Turned round: and back", node.removeBus (true) && node.addBus (false) && node.getMode() == ABSwitchNode::Mode::outputs);
    }

    // Names of the user's own
    {
        ABSwitchNode named;
        named.setCustomName (1, "  Lead ");
        check ("Names: B's own, A's its letter", named.getDisplayName (1) == "Lead" && named.getDisplayName (0) == "A");
        check ("Names: on the pins", named.getBusDisplayName (true, 1) == "Lead" && named.getBusDisplayName (true, 0) == "A");
        named.setMode (ABSwitchNode::Mode::outputs);
        check ("Names: kept from Inputs to Outputs", named.getBusDisplayName (false, 1) == "Lead");

        named.select (1);
        juce::MemoryBlock state;
        named.getStateInformation (state);
        ABSwitchNode restored;
        restored.setCustomName (0, "Old");
        restored.setStateInformation (state.getData(), (int) state.getSize());
        check ("Names: restored with the choice, and one not saved cleared",
               restored.getDisplayName (1) == "Lead" && restored.getDisplayName (0) == "A" && restored.getSelected() == 1);

        named.setCustomName (1, "");
        check ("Names: emptied, its letter again", named.getDisplayName (1) == "B");
        named.setCustomName (1, juce::String::repeatedString ("x", 60));
        check ("Names: cut to the longest allowed", named.getDisplayName (1).length() == ABSwitchNode::maxNameLength);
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

    testOutputs();
    testMatch();

    std::printf (failures == 0 ? "All A/B Switch node tests passed\n" : "%d A/B Switch node test(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
