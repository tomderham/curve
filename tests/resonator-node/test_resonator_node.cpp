/*  The Resonator node: note names both ways, the Chord menu's notes, bypass (and its fade), a mono
    input reaching both sides, and its saved state.

    Built against Curve's own ResonatorNode.cpp (see run.sh). The resonators themselves are tested
    in tests/resonator-dsp.
*/

#include "../../Source/Plugins/ResonatorNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* ResonatorNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static double rms (const juce::AudioBuffer<float>& b, int ch, int from, int to)
{
    double sum = 0.0;
    for (int n = from; n < to; ++n)
        sum += (double) b.getSample (ch, n) * b.getSample (ch, n);
    return std::sqrt (sum / juce::jmax (1, to - from));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    std::printf ("Note names\n");
    check ("60 is C4", ResonatorNode::noteName (60) == "C4");
    check ("54 is F#3", ResonatorNode::noteName (54) == "F#3");
    check ("24 is C1", ResonatorNode::noteName (24) == "C1");
    check ("F#3, Gb3 and 54 all read as 54",
           ResonatorNode::noteFromText ("F#3", 0) == 54 && ResonatorNode::noteFromText ("Gb3", 0) == 54
               && ResonatorNode::noteFromText ("54", 0) == 54);
    check ("lower case, A0", ResonatorNode::noteFromText ("a0", 0) == 21);
    check ("nonsense falls back", ResonatorNode::noteFromText ("H2", 7) == 7 && ResonatorNode::noteFromText ("C", 7) == 7);
    {
        ResonatorNode node;
        auto& p = node.getNoteParameter (0);
        check ("the knob shows a name", p.getText (p.getValue(), 16) == "C3");
        check ("typing a name sets it", juce::roundToInt (p.getRange().convertFrom0to1 (p.getValueForText ("E2"))) == 40);
        check ("typing past the range is clamped", juce::roundToInt (p.getRange().convertFrom0to1 (p.getValueForText ("C8"))) == 84);
    }

    std::printf ("Chords\n");
    {
        ResonatorNode node;
        size_t eleven = 0;
        for (size_t i = 0; i < ResonatorDsp::chords().size(); ++i)
            if (juce::String (ResonatorDsp::chords()[i].name) == "11")
                eleven = i;
        node.setChord (40, eleven);   // E2 11
        const int expected[] { 40, 47, 50, 54, 57 };
        bool ok = true;
        for (int i = 0; i < 5; ++i)
            ok = ok && node.getNoteParameter (i).getIndex() == expected[i];
        check ("E2 11 sets E2 B2 D3 F#3 A3", ok);
    }

    std::printf ("Saved state\n");
    {
        ResonatorNode a;
        a.setChord (45, 1);
        a.getTransposeParameter().set (-3.0f);
        a.getDecayParameter().set (12.5f);
        a.getToneParameter().set (20.0f);
        a.getSpreadParameter().set (90.0f);
        a.getMixParameter().set (75.0f);
        a.getBypassParam().set (1.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);

        ResonatorNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        bool notes = true;
        for (int i = 0; i < 5; ++i)
            notes = notes && b.getNoteParameter (i).getIndex() == a.getNoteParameter (i).getIndex();
        check ("notes come back", notes);
        check ("the other controls come back",
               b.getTransposeParameter().get() == -3.0f && std::abs (b.getDecayParameter().get() - 12.5f) < 0.01f
                   && b.getToneParameter().get() == 20.0f && b.getSpreadParameter().get() == 90.0f
                   && b.getMixParameter().get() == 75.0f && b.getBypassParam().isOn());

        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        check ("notes are saved by name", xml != nullptr && xml->getStringAttribute ("note1") == "A2");

        juce::XmlElement partial ("RESONATOR_SETTINGS");
        partial.setAttribute ("note2", "D4");
        juce::MemoryBlock partialState;
        juce::AudioProcessor::copyXmlToBinary (partial, partialState);
        ResonatorNode c;
        c.getMixParameter().set (10.0f);
        c.setStateInformation (partialState.getData(), (int) partialState.getSize());
        check ("missing attributes take defaults",
               c.getNoteParameter (1).getIndex() == 62 && c.getNoteParameter (0).getIndex() == 48
                   && c.getMixParameter().get() == 50.0f);
    }

    std::printf ("Processing\n");
    {
        constexpr double sr = 48000.0;
        constexpr int block = 256;
        ResonatorNode node;
        check ("stereo and mono inputs are allowed, mono output is not",
               node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } })
                   && node.setBusesLayout ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } })
                   && ! node.checkBusesLayoutSupported ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::mono() } }));

        node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } });
        node.getMixParameter().set (100.0f);
        node.prepareToPlay (sr, block);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (2, block);

        // A click in the left (mono) channel only: both sides ring
        double left = 0.0, right = 0.0;
        for (int b = 0; b < 40; ++b)
        {
            buffer.clear();
            if (b == 0)
                buffer.setSample (0, 0, 1.0f);
            node.processBlock (buffer, midi);
            if (b > 4)
            {
                left += rms (buffer, 0, 0, block);
                right += rms (buffer, 1, 0, block);
            }
        }
        check ("a mono input rings on both sides", left > 1e-4 && right > 1e-4);

        // Bypassed: after the fade, the input passes straight through
        node.getBypassParam().set (1.0f);
        for (int b = 0; b < 6; ++b)
        {
            buffer.clear();
            node.processBlock (buffer, midi);
        }
        for (int n = 0; n < block; ++n)
            buffer.setSample (0, n, std::sin (n * 0.1f) * 0.5f);
        buffer.clear (1, 0, block);
        juce::AudioBuffer<float> in (buffer);
        node.processBlock (buffer, midi);
        bool through = true;
        for (int n = 0; n < block; ++n)
            through = through && buffer.getSample (0, n) == in.getSample (0, n) && buffer.getSample (1, n) == in.getSample (0, n);
        check ("bypassed, the mono input passes through to both sides", through);

        // Back on: nothing is left ringing from before
        node.getBypassParam().set (0.0f);
        buffer.clear();
        node.processBlock (buffer, midi);
        check ("switched back on, it starts silent", rms (buffer, 0, 0, block) == 0.0 && rms (buffer, 1, 0, block) == 0.0);

        check ("the tail follows Decay", std::abs (node.getTailLengthSeconds() - 5.0) < 0.01);
    }

    std::printf ("One wire to a stereo input\n");
    {
        // The right side alone, as the graph would have it, against the same on both
        ResonatorNode one, both;
        one.setSingleInput (1);
        double different = 0.0, left = 0.0;
        juce::MidiBuffer midi;
        for (auto* node : { &one, &both })
            node->prepareToPlay (48000.0, 256);
        for (int b = 0; b < 100; ++b)
        {
            juce::AudioBuffer<float> x (2, 256), y (2, 256);
            for (int n = 0; n < 256; ++n)
            {
                const float v = 0.3f * std::sin ((float) (b * 256 + n) * 0.05f);
                x.setSample (0, n, 0.0f);
                x.setSample (1, n, v);
                y.setSample (0, n, v);
                y.setSample (1, n, v);
            }
            one.processBlock (x, midi);
            both.processBlock (y, midi);
            for (int n = 0; n < 256; ++n)
            {
                left = juce::jmax (left, (double) std::abs (x.getSample (0, n)));
                for (int ch = 0; ch < 2; ++ch)
                    different = juce::jmax (different, (double) std::abs (x.getSample (ch, n) - y.getSample (ch, n)));
            }
        }
        check ("sounds as it would on both sides", left > 1e-3 && different == 0.0);
    }

    std::printf (failures == 0 ? "\nAll Resonator node tests passed.\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
