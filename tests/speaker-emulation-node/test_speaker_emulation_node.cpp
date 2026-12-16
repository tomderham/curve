/*  The Headphone Speaker Emulation node: its parameters' text; what it plays, against the responses
    SpeakerEmulationDsp makes; a preset from before it had settings; its saved state; a change of
    setting rebuilding the responses and crossfading to them without a click; the tail length; another
    sample rate; and bypass.

    Built against Curve's own SpeakerEmulationNode.cpp (see run.sh). The responses themselves are
    tested in tests/speaker-emulation-dsp, the convolution in tests/convolution-dsp.
*/

#include "../../Source/Plugins/SpeakerEmulationNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* SpeakerEmulationNode::createEditor() { return nullptr; }
juce::PropertiesFile* getUserSettings() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void run (SpeakerEmulationNode& node, juce::AudioBuffer<float>& buffer)
{
    juce::MidiBuffer midi;
    node.processBlock (buffer, midi);
}

/** Silence for `seconds` (letting new responses fade in), then an impulse on the left; what comes out. */
static juce::AudioBuffer<float> impulseResponse (SpeakerEmulationNode& node, double rate, int length, double seconds = 0.2)
{
    juce::AudioBuffer<float> buffer (2, 64);
    for (int i = 0; i < (int) (seconds * rate / 64.0); ++i)
    {
        buffer.clear();
        run (node, buffer);
    }

    juce::AudioBuffer<float> result (2, length);
    result.clear();
    for (int start = 0; start < length; start += 64)
    {
        buffer.clear();
        if (start == 0)
            buffer.setSample (0, 0, 1.0f);
        run (node, buffer);
        for (int ch = 0; ch < 2; ++ch)
            result.copyFrom (ch, start, buffer, ch, 0, juce::jmin (64, length - start));
    }
    return result;
}

/** The largest difference from the left speaker's responses (LL on the left, LR on the right). */
static double errorAgainst (const juce::AudioBuffer<float>& out, const ConvolutionDsp::Matrix& m)
{
    double err = 0.0;
    for (int i = 0; i < out.getNumSamples(); ++i)
    {
        const float ll = i < (int) m[0][0].size() ? m[0][0][(size_t) i] : 0.0f;
        const float lr = i < (int) m[0][1].size() ? m[0][1][(size_t) i] : 0.0f;
        err = std::max ({ err, (double) std::abs (out.getSample (0, i) - ll), (double) std::abs (out.getSample (1, i) - lr) });
    }
    return err;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    // Parameters' text
    {
        SpeakerEmulationNode node;
        auto& a = node.getAmbienceParameter();
        check ("Ambience all the way down reads Off", a.getText (0.0f, 20) == "Off");
        a.set (3.0f);
        check ("Ambience +3 reads +3.0 dB", a.getText (a.getValue(), 20) == "+3.0 dB");
        a.set (0.0f);
        check ("Ambience 0 reads 0.0 dB", a.getText (a.getValue(), 20) == "0.0 dB");
        check ("Size's default reads 100%", node.getSizeParameter().getText (node.getSizeParameter().getDefaultValue(), 20) == "100%");
        check ("Size's default is the middle of the knob", std::abs (node.getSizeParameter().getDefaultValue() - 0.5f) < 0.01f);
    }

    const double rate = 48000.0;
    const int length = (int) (0.3 * rate);

    // Plays what SpeakerEmulationDsp makes, with no latency; a preset from before it had settings
    // (no state) gets the room as it was
    {
        SpeakerEmulationNode node;
        node.setStateInformation (nullptr, 0);
        node.prepareToPlay (rate, 64);
        const auto out = impulseResponse (node, rate, length);
        check ("Default: plays Classic's responses (LL left, LR right)", errorAgainst (out, SpeakerEmulationDsp::makeClassic (rate)) < 1.0e-5);
        check ("Default: tail is 256 ms", std::abs (node.getTailLengthSeconds() - 0.256) < 1.0e-9);
    }

    // Saved state round trip
    {
        SpeakerEmulationNode a;
        a.getAmbienceParameter().set (-4.5f);
        a.getSizeParameter().set (150.0f);
        a.getDampingParameter().set (40.0f);
        a.getBypassParam().set (1.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);
        SpeakerEmulationNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        check ("State: Ambience, Size, Damping and bypass come back",
               std::abs (b.getAmbienceParameter().get() + 4.5f) < 0.01f && std::abs (b.getSizeParameter().get() - 150.0f) < 0.01f
               && std::abs (b.getDampingParameter().get() - 40.0f) < 0.01f && b.getBypassParam().isOn());
    }

    // A change rebuilds the responses, off the audio thread, and crossfades to them
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        node.getAmbienceParameter().set (-6.0f);
        node.getDampingParameter().set (50.0f);
        check ("A change: rebuilt within 2 s", node.waitUntilBuilt (2000));
        SpeakerEmulationDsp::Settings s;
        s.ambienceDb = -6.0;
        s.damping = 0.5;
        const auto out = impulseResponse (node, rate, length);
        check ("A change: then plays the new responses", errorAgainst (out, SpeakerEmulationDsp::makeClassic (rate, s)) < 1.0e-5);
        node.getSizeParameter().set (200.0f);
        node.waitUntilBuilt (2000);
        check ("Size 200%: tail is 512 ms", std::abs (node.getTailLengthSeconds() - 0.512) < 1.0e-9);
        node.getAmbienceParameter().set (-30.0f);
        check ("Ambience off: tail is the crossfeed's", std::abs (node.getTailLengthSeconds() - CrossfeedDsp::tailSeconds) < 1.0e-9);
    }

    // No click: a steady tone while Size changes; the change crossfades over 50 ms
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        juce::AudioBuffer<float> buffer (2, 64);
        double phase = 0.0, steadyStep = 0.0, changeStep = 0.0, steadyPeak = 0.0, changePeak = 0.0;
        float last = 0.0f;
        const auto block = [&] (double& step, double& peak)
        {
            for (int i = 0; i < 64; ++i)
            {
                const float v = (float) (0.5 * std::sin (phase));
                phase += 2.0 * juce::MathConstants<double>::pi * 440.0 / rate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }
            run (node, buffer);
            for (int i = 0; i < 64; ++i)
            {
                const float y = buffer.getSample (0, i);
                step = std::max (step, (double) std::abs (y - last));
                peak = std::max (peak, (double) std::abs (y));
                last = y;
            }
        };
        for (int b = 0; b < (int) (1.0 * rate / 64); ++b)
            block (b < (int) (0.5 * rate / 64) ? changeStep : steadyStep, b < (int) (0.5 * rate / 64) ? changePeak : steadyPeak);
        changeStep = changePeak = 0.0;
        node.getSizeParameter().set (180.0f);
        node.waitUntilBuilt (2000);
        for (int b = 0; b < (int) (0.5 * rate / 64); ++b)
            block (changeStep, changePeak);
        std::printf ("        steady: step %.4f peak %.4f; while changing: step %.4f peak %.4f\n", steadyStep, steadyPeak, changeStep, changePeak);
        check ("Changing Size: no step larger than the tone's own (+50%)", changeStep < 1.5 * steadyStep);
        check ("Changing Size: no peak above the steady level (+50%)", changePeak < 1.5 * steadyPeak);
    }

    // Another rate: the responses for it
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        node.prepareToPlay (96000.0, 128);
        const auto out = impulseResponse (node, 96000.0, (int) (0.3 * 96000.0));
        check ("96 kHz after 48 kHz: plays the 96 kHz responses", errorAgainst (out, SpeakerEmulationDsp::makeClassic (96000.0)) < 1.0e-5);
    }

    // Bypass: after its 15 ms fade, the input passes through untouched
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        node.getBypassParam().set (1.0f);
        juce::AudioBuffer<float> buffer (2, 64);
        bool same = true;
        juce::Random random (3);
        for (int b = 0; b < 40; ++b)
        {
            juce::AudioBuffer<float> in (2, 64);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 64; ++i)
                    in.setSample (ch, i, random.nextFloat() - 0.5f);
            buffer.makeCopyOf (in);
            run (node, buffer);
            if (b >= 20)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 64; ++i)
                        same = same && buffer.getSample (ch, i) == in.getSample (ch, i);
        }
        check ("Bypassed: the input passes through untouched", same);
    }

    if (failures > 0)
    {
        std::printf ("\n%d check(s) FAILED\n", failures);
        return 1;
    }
    std::printf ("\nAll speaker emulation node checks passed\n");
    return 0;
}
