/*  The Meter node: one input until it compares, then a second as wide; its audio passed through
    untouched, the first input's only; how much louder the second is; its buses restored as a preset
    restores them; and its settings, those saved before it could compare too.

    Built against Curve's own MeterNode.cpp (see run.sh).
*/

#include "../../Source/Plugins/MeterNode.h"
#include <cstdio>

juce::AudioProcessorEditor* MeterNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 256;

/** Seconds of a sine, into every input: the second at a gain to the first. Whether the first
    channels came through exactly, and the rest weren't written to. */
static bool play (MeterNode& node, double seconds, float secondGain)
{
    static int clock = 0;
    const int channels = node.getTotalNumInputChannels(), width = node.getMainBusNumInputChannels();
    juce::AudioBuffer<float> buffer (channels, blockSize), sent (channels, blockSize);
    juce::MidiBuffer midi;
    bool untouched = true;

    for (int b = 0; b < (int) (seconds * rate / blockSize); ++b)
    {
        for (int i = 0; i < blockSize; ++i, ++clock)
            for (int c = 0; c < channels; ++c)
                sent.setSample (c, i, (c < width ? 0.1f : 0.1f * secondGain) * (float) std::sin (clock * 2.0 * juce::MathConstants<double>::pi * 1000.0 / rate));

        buffer.makeCopyOf (sent);
        node.processBlock (buffer, midi);

        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < blockSize; ++i)
                untouched = untouched && juce::exactlyEqual (buffer.getSample (c, i), sent.getSample (c, i));
    }

    return untouched;
}

static bool isNear (float a, float b, float tolerance)    { return std::abs (a - b) <= tolerance; }

int main()
{
    juce::ScopedJuceInitialiser_GUI juceRuntime;

    {
        MeterNode node;
        node.setRateAndBufferSizeDetails (rate, blockSize);
        node.prepareToPlay (rate, blockSize);
        node.addMeasurer();

        check ("starts with one stereo input, and its output off", ! node.isComparing() && node.getTotalNumInputChannels() == 2 && node.getTotalNumOutputChannels() == 0);
        check ("its pins: Input", node.getBusDisplayName (true, 0) == "Input");
        check ("no second output can be added", ! node.canAddBus (false) && node.canAddBus (true));
        check ("audio untouched", play (node, 1.0, 1.0f));
        check ("nothing to compare", node.getLoudnessOffset() <= MeterNode::noOffset);

        node.setComparing (true);
        check ("comparing: two stereo inputs, A and B", node.isComparing() && node.getTotalNumInputChannels() == 4
                                                            && node.getBusDisplayName (true, 0) == "A" && node.getBusDisplayName (true, 1) == "B");
        check ("no third input", ! node.canAddBus (true));
        check ("audio untouched, comparing", play (node, 4.0, 2.0f));
        check ("B is 6 dB louder", isNear (node.getLoudnessOffset(), 6.02f, 0.05f));
        check ("each input's own levels", isNear (node.getDsp (1).getRms (0) / node.getDsp (0).getRms (0), 2.0f, 0.01f));

        node.setAverageSeconds (3);
        play (node, 3.5, 0.5f);
        check ("over 3 s, it follows a change", isNear (node.getLoudnessOffset(), -6.02f, 0.05f));

        node.resetComparison();
        check ("reset: no difference until there's more", node.getLoudnessOffset() <= MeterNode::noOffset);

        // Copied for the views only when they ask
        node.setSpectrumWanted (true);
        play (node, 0.1, 1.0f);
        std::vector<float> l (blockSize), r (blockSize);
        check ("samples of both inputs copied", node.getSpectrumFifo (0).pop (l.data(), r.data(), blockSize) == blockSize
                                                    && node.getSpectrumFifo (1).pop (l.data(), r.data(), blockSize) == blockSize);

        node.setComparing (false);
        check ("back to one input", ! node.isComparing() && node.getTotalNumInputChannels() == 2);
        play (node, 1.0, 1.0f);
        check ("and nothing to compare", node.getLoudnessOffset() <= MeterNode::noOffset);
        node.removeMeasurer();
    }

    // Not measured while nothing shows it
    {
        MeterNode node;
        node.setRateAndBufferSizeDetails (rate, blockSize);
        node.setComparing (true);
        node.prepareToPlay (rate, blockSize);
        play (node, 2.0, 2.0f);
        check ("closed: not measured", node.getLoudnessOffset() <= MeterNode::noOffset && node.getDsp (1).getBlocksProcessed() == 0);
    }

    // As a preset restores it: the buses, then their layouts, then the state
    {
        MeterNode saved;
        saved.setComparing (true);
        auto layout = saved.getBusesLayout();
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        check ("inline and comparing", saved.setBusesLayout (layout));
        saved.setMode (MeterNode::Mode::stereo);
        saved.setSpectrumStyle (MeterNode::SpectrumStyle::spectrogram);
        saved.setMatchLevels (false);
        saved.setAverageSeconds (30);
        juce::MemoryBlock state;
        saved.getStateInformation (state);

        MeterNode node;
        check ("restored: B added, then the layout", node.addBus (true) && node.setBusesLayout (layout) && node.isComparing());
        node.setStateInformation (state.getData(), (int) state.getSize());
        check ("restored: its settings", node.getMode() == MeterNode::Mode::stereo && node.getSpectrumStyle() == MeterNode::SpectrumStyle::spectrogram
                                             && ! node.getMatchLevels() && node.getAverageSeconds() == 30);
        node.setRateAndBufferSizeDetails (rate, blockSize);
        node.prepareToPlay (rate, blockSize);
        node.addMeasurer();
        check ("inline: A comes through", play (node, 0.5, 2.0f));

        layout.inputBuses.getReference (1) = juce::AudioChannelSet::mono();
        check ("B must be as wide as A", ! node.checkBusesLayoutSupported (layout));
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::disabled();
        check ("or off", node.setBusesLayout (layout));
        node.prepareToPlay (rate, blockSize);
        check ("B off: A comes through still", play (node, 0.5, 1.0f));
    }

    // Mono
    {
        MeterNode node;
        auto layout = node.getBusesLayout();
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        check ("mono", node.setBusesLayout (layout));
        node.setComparing (true);
        check ("mono: B's mono too", node.getTotalNumInputChannels() == 2 && node.getMainBusNumInputChannels() == 1);
        node.setRateAndBufferSizeDetails (rate, blockSize);
        node.prepareToPlay (rate, blockSize);
        node.addMeasurer();
        play (node, 2.0, 2.0f);
        check ("mono: B is 6 dB louder", isNear (node.getLoudnessOffset(), 6.02f, 0.05f));
    }

    // Saved before it had a spectrogram, or could compare
    {
        juce::XmlElement xml ("METER_SETTINGS");
        xml.setAttribute ("mode", 3);
        xml.setAttribute ("spectrumSplit", true);
        xml.setAttribute ("width", 390);
        xml.setAttribute ("height", 200);
        juce::MemoryBlock state;
        juce::AudioProcessor::copyXmlToBinary (xml, state);
        MeterNode node;
        node.setStateInformation (state.getData(), (int) state.getSize());
        check ("an older preset", node.getMode() == MeterNode::Mode::spectrum && node.getSpectrumStyle() == MeterNode::SpectrumStyle::split
                                      && node.getEditorSize().x == 390 && node.getEditorSize().y == 200 && node.getMatchLevels());
    }

    std::printf (failures == 0 ? "All Meter node tests passed\n" : "%d Meter node test(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
