/*  The Digital Delay node: its parameters' text, Sync's time from the tempo (and its limit),
    buses, a mono input reaching both sides, bypass (and switching back on with no repeats), and
    its saved state.

    Built against Curve's own DigitalDelayNode.cpp (see run.sh). The delay itself is tested in
    tests/digital-delay-dsp.
*/

#include "../../Source/Plugins/DigitalDelayNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* DigitalDelayNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static double rms (const juce::AudioBuffer<float>& b, int ch)
{
    double sum = 0.0;
    for (int n = 0; n < b.getNumSamples(); ++n)
        sum += (double) b.getSample (ch, n) * b.getSample (ch, n);
    return std::sqrt (sum / b.getNumSamples());
}

/** A play head at a fixed tempo. */
struct Tempo final : juce::AudioPlayHead
{
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        return info;
    }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    std::printf ("Text\n");
    {
        DigitalDelayNode node;
        auto& time = node.getTimeParameter();
        check ("Time shows 375 ms", time.getText (time.getValue(), 16) == "375 ms");
        check ("typing 1.2 s sets 1200 ms", std::abs (time.getRange().convertFrom0to1 (time.getValueForText ("1.2 s")) - 1200.0f) < 0.5f);
        auto& high = node.getHighCutParameter();
        check ("High Cut at the top shows Off", high.getText (high.getValue(), 16) == "Off");
        check ("typing 8k sets 8 kHz", std::abs (high.getRange().convertFrom0to1 (high.getValueForText ("8k")) - 8000.0f) < 20.0f);
        auto& low = node.getLowCutParameter();
        check ("Low Cut at the bottom shows Off", low.getText (low.getValue(), 16) == "Off");
        auto& duck = node.getDuckParameter();
        check ("Duck at 0 shows Off", duck.getText (duck.getValue(), 16) == "Off");
        check ("typing 12 dB sets 12", std::abs (duck.getRange().convertFrom0to1 (duck.getValueForText ("12 dB")) - 12.0f) < 0.05f);
        check ("16-bit and Mono by default", node.getModelParameter().getIndex() == 1 && node.getModeParameter().getIndex() == 0);
    }

    std::printf ("Sync\n");
    {
        constexpr double sr = 48000.0;
        DigitalDelayNode node;
        Tempo tempo;
        node.setPlayHead (&tempo);
        node.prepareToPlay (sr, 256);
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;
        node.getSyncParameter().set (1.0f);
        buffer.clear();
        node.processBlock (buffer, midi);
        check ("1/8. at 120 bpm: 375 ms", std::abs (node.getSyncedSeconds() - 0.375) < 1e-9 && ! node.isSyncTooLong());
        tempo.bpm = 40.0;
        node.getDivisionParameter().set (0.0f);   // 1/1: 6 s at 40 bpm
        node.processBlock (buffer, midi);
        check ("1/1 at 40 bpm: limited to 4 s, and flagged", std::abs (node.getSyncedSeconds() - 4.0) < 1e-9 && node.isSyncTooLong());
        node.getSyncParameter().set (0.0f);
        node.getTimeParameter().set (3000.0f);
        node.getRightParameter().set (50.0f);
        check ("Right at 50% of 3 s: 1.5 s", std::abs (node.getRightSeconds() - 1.5) < 1e-6);
        node.getRightParameter().set (200.0f);
        check ("Right at 200% of 3 s: limited to 4 s", std::abs (node.getRightSeconds() - 4.0) < 1e-9);
        node.setPlayHead (nullptr);
    }

    std::printf ("Saved state\n");
    {
        DigitalDelayNode a;
        a.getModelParameter().set (0.0f);
        a.getModeParameter().set (3.0f);
        a.getTimeParameter().set (812.5f);
        a.getSyncParameter().set (1.0f);
        a.getDivisionParameter().set (7.0f);
        a.getRightParameter().set (150.0f);
        a.getTapsParameter().set (5.0f);
        a.getFeedbackParameter().set (62.0f);
        a.getHoldParameter().set (1.0f);
        a.getLowCutParameter().set (120.0f);
        a.getHighCutParameter().set (6000.0f);
        a.getDriveParameter().set (9.5f);
        a.getRateParameter().set (2.5f);
        a.getDepthParameter().set (1.25f);
        a.getMixParameter().set (44.0f);
        a.getDuckParameter().set (7.5f);
        a.getBypassParam().set (1.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);

        DigitalDelayNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        bool same = true;
        for (int i = 0; i < a.getParameters().size(); ++i)
            same = same && (a.getParameters()[i] == &a.getHoldParameter()
                            || std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) < 1e-6f);
        check ("every parameter but Hold comes back", same);
        check ("Hold comes back off, as what it held isn't saved", ! b.getHoldParameter().isOn());

        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        check ("Model, Mode and the note are saved by name", xml != nullptr && xml->getStringAttribute ("model") == "12-bit"
                   && xml->getStringAttribute ("mode") == "Multi-Tap" && xml->getStringAttribute ("division") == "1/8T");

        juce::XmlElement partial ("DIGITAL_DELAY_SETTINGS");
        partial.setAttribute ("mode", "Ping-Pong");
        juce::MemoryBlock partialState;
        juce::AudioProcessor::copyXmlToBinary (partial, partialState);
        DigitalDelayNode c;
        c.getMixParameter().set (90.0f);
        c.getModelParameter().set (2.0f);
        c.setStateInformation (partialState.getData(), (int) partialState.getSize());
        check ("missing attributes take defaults", c.getModeParameter().getIndex() == 2 && c.getModelParameter().getIndex() == 1
                   && std::abs (c.getMixParameter().get() - 35.0f) < 0.01f);
    }

    std::printf ("Processing\n");
    {
        constexpr double sr = 48000.0;
        constexpr int block = 256;
        DigitalDelayNode node;
        check ("stereo and mono inputs are allowed, mono output is not",
               node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } })
                   && node.setBusesLayout ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } })
                   && ! node.checkBusesLayoutSupported ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::mono() } }));

        node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } });
        node.getMixParameter().set (100.0f);
        node.getTimeParameter().set (50.0f);
        node.getFeedbackParameter().set (50.0f);
        node.prepareToPlay (sr, block);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (2, block);

        double left = 0.0, right = 0.0;
        for (int b = 0; b < 40; ++b)
        {
            buffer.clear();
            if (b == 0)
                buffer.setSample (0, 0, 0.5f);
            node.processBlock (buffer, midi);
            left += rms (buffer, 0);
            right += rms (buffer, 1);
        }
        check ("a mono input repeats on both sides", left > 1e-4 && std::abs (left - right) < 1e-6 * left);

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

        node.getBypassParam().set (0.0f);
        buffer.clear();
        node.processBlock (buffer, midi);
        check ("switched back on, it starts with no repeats", rms (buffer, 0) == 0.0 && rms (buffer, 1) == 0.0);

        check ("the tail covers the repeats at Feedback 50% (17 x 50 ms)", std::abs (node.getTailLengthSeconds() - 0.05 * 18.0) < 0.01);
    }

    std::printf ("One wire to a stereo input\n");
    {
        // The right side alone, as the graph would have it, against the same on both
        DigitalDelayNode one, both;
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

    std::printf (failures == 0 ? "\nAll Digital Delay node tests passed.\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
