/*  The Tape Echo node: its two models, what was saved before there were two, switching between
    them, Sync, bypass, its saved state, and its factory presets with their levels.

    Built against Curve's own TapeEchoNode.cpp (see run.sh). The echoes themselves are tested in
    tests/tape-echo-dsp and tests/tape-echo-slide-dsp.
*/

#include "../../Source/Plugins/TapeEchoNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* TapeEchoNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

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

/** Short bursts of a 220 Hz tone, twice a second. */
static juce::AudioBuffer<float> bursts (double seconds)
{
    juce::AudioBuffer<float> b (2, (int) (seconds * 48000.0));
    for (int n = 0; n < b.getNumSamples(); ++n)
    {
        const double t = std::fmod (n / 48000.0, 0.5);
        const auto v = (float) (0.25 * std::exp (-t * 30.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t));
        b.setSample (0, n, v);
        b.setSample (1, n, v);
    }
    return b;
}

template <typename Before>
static juce::AudioBuffer<float> through (juce::AudioProcessor& node, juce::AudioBuffer<float> audio, Before before)
{
    juce::MidiBuffer midi;
    for (int start = 0; start < audio.getNumSamples(); start += 256)
    {
        before (start);
        juce::AudioBuffer<float> part (audio.getArrayOfWritePointers(), 2, start, juce::jmin (256, audio.getNumSamples() - start));
        node.processBlock (part, midi);
    }
    return audio;
}

static juce::AudioBuffer<float> through (juce::AudioProcessor& node, const juce::AudioBuffer<float>& audio)
{
    return through (node, audio, [] (int) {});
}

static double levelDb (const juce::AudioBuffer<float>& b)
{
    return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (0, 0, b.getNumSamples()));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto input = bursts (2.0);

    std::printf ("Saved before there were two models\n");
    {
        juce::XmlElement old ("TAPE_ECHO_SETTINGS");
        old.setAttribute ("input", 62.0);
        old.setAttribute ("mode", "2+3");
        old.setAttribute ("repeatRate", 70.0);
        old.setAttribute ("intensity", 35.0);
        old.setAttribute ("echo", 66.0);
        juce::MemoryBlock state;
        juce::AudioProcessor::copyXmlToBinary (old, state);

        TapeEchoNode node;
        node.getModelParameter().set (1.0f);
        node.setStateInformation (state.getData(), (int) state.getSize());
        check ("is Three Heads", node.getModel() == TapeEchoNode::threeHeads);
        node.prepareToPlay (48000.0, 256);
        const auto out = through (node, input);

        // The engine alone, with those settings
        TapeEchoDsp::TapeEcho engine;
        TapeEchoDsp::Controls c;
        c.input = 0.62; c.mode = 3; c.repeatRate = 0.7; c.intensity = 0.35; c.echo = (float) 66.0 / 100.0;
        engine.setControls (c);
        engine.prepare (48000.0, 2);
        auto wanted = input;
        for (int start = 0; start < wanted.getNumSamples(); start += 256)
        {
            float* p[] = { wanted.getWritePointer (0, start), wanted.getWritePointer (1, start) };
            engine.process (p, 2, juce::jmin (256, wanted.getNumSamples() - start));
        }
        float most = 0.0f;
        for (int n = 0; n < out.getNumSamples(); ++n)
            most = std::max (most, std::abs (out.getSample (0, n) - wanted.getSample (0, n)));
        std::printf ("       largest difference from its engine %g\n", (double) most);
        check ("and sounds as it did", most < 1.0e-5f);
    }

    std::printf ("Switching models\n");
    {
        TapeEchoNode node;
        node.prepareToPlay (48000.0, 256);
        const auto out = through (node, input, [&] (int start)
        {
            node.getModelParameter().set ((start / 9600) % 2 == 1 ? 1.0f : 0.0f);
        });
        bool finite = true;
        float jump = 0.0f, inputJump = 0.0f;
        for (int n = 1; n < out.getNumSamples(); ++n)
        {
            finite = finite && std::isfinite (out.getSample (0, n));
            jump = std::max (jump, std::abs (out.getSample (0, n) - out.getSample (0, n - 1)));
            inputJump = std::max (inputJump, std::abs (input.getSample (0, n) - input.getSample (0, n - 1)));
        }
        std::printf ("       largest step %.4f, the input's %.4f\n", (double) jump, (double) inputJump);
        check ("no clicks, as it goes back and forth", finite && jump < 3.0f * inputJump);
    }

    std::printf ("Sliding Head\n");
    {
        TapeEchoNode node;
        Tempo tempo;
        node.setPlayHead (&tempo);
        node.getModelParameter().set (1.0f);
        auto& delay = node.getSlideDelayParameter();
        check ("typing 420 ms sets it", std::abs (delay.getRange().convertFrom0to1 (delay.getValueForText ("420 ms")) - 420.0f) < 0.5f);
        delay.set (250.0f);
        node.getEchoVolumeParameter().set (100.0f);
        node.getSustainParameter().set (0.0f);
        node.getWearParameter().set (0.0f);
        node.prepareToPlay (48000.0, 256);

        juce::AudioBuffer<float> click (2, 48000);
        click.clear();
        click.setSample (0, 100, 0.5f);
        click.setSample (1, 100, 0.5f);
        const auto loudest = [&]
        {
            node.reset();
            const auto out = through (node, click);
            int at = 0;
            for (int n = 0; n < out.getNumSamples(); ++n)
                if (std::abs (out.getSample (0, n)) > std::abs (out.getSample (0, at)))
                    at = n;
            return (at - 100) / 48.0;
        };
        const double set = loudest();
        node.getSyncParameter().set (1.0f);
        node.getDivisionParameter().set (6.0f);    // 1/8
        tempo.bpm = 100.0;
        juce::AudioBuffer<float> silence (2, 256);
        silence.clear();
        through (node, silence);
        const double synced = loudest();
        std::printf ("       the echo at %.1f ms for 250, at %.1f for an eighth at 100 bpm\n", set, synced);
        check ("the echo's where Echo Delay puts it", std::abs (set - 250.0) < 2.0);
        check ("and where Sync does", std::abs (synced - 300.0) < 2.0 && std::abs (node.getSlideDelayMs() - 300.0) < 0.01 && ! node.isSyncHeld());
        tempo.bpm = 50.0;
        node.getDivisionParameter().set (0.0f);    // 1/1, 4.8 s
        silence.clear();
        through (node, silence);
        check ("a note too long is held at 2 s, and flagged", std::abs (node.getSlideDelayMs() - 2000.0) < 0.01 && node.getSyncLimit() == 1);
        tempo.bpm = 300.0;
        node.getDivisionParameter().set ((float) (TremoloDsp::syncDivisions().size() - 1));    // the shortest
        silence.clear();
        through (node, silence);
        check ("one too short at 40 ms, and flagged as that", std::abs (node.getSlideDelayMs() - 40.0) < 0.01 && node.getSyncLimit() == -1);

        node.getBypassParam().set (1.0f);
        through (node, input);
        const auto passed = through (node, input);
        bool same = true;
        for (int n = 0; n < input.getNumSamples(); ++n)
            same = same && juce::exactlyEqual (passed.getSample (0, n), input.getSample (0, n));
        check ("bypassed, the input passes through", same);
        node.setPlayHead (nullptr);
    }

    std::printf ("Saved state\n");
    {
        TapeEchoNode a, b;
        for (int i = 0; i < a.getParameters().size(); ++i)
        {
            auto* p = a.getParameters()[i];
            p->setValueNotifyingHost (p->isBoolean() || p == &a.getModelParameter() ? 1.0f : 0.3f + 0.02f * (float) i);
        }
        juce::MemoryBlock state;
        a.getStateInformation (state);
        b.setStateInformation (state.getData(), (int) state.getSize());
        bool same = true;
        for (int i = 0; i < a.getParameters().size(); ++i)
            same = same && std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) < 1.0e-6f;
        check ("every parameter comes back", same);
    }

    std::printf ("Factory presets\n");
    {
        TapeEchoNode node;
        node.prepareToPlay (48000.0, 256);
        const auto problems = node.getEffectPresets().findProblems();
        for (const auto& p : problems)
            std::printf ("       %s\n", p.toRawUTF8());
        check ("name controls and values the effect has", problems.isEmpty());

        const auto longer = bursts (5.0);
        double lowest = 100.0, highest = -100.0;
        for (int i = 0; i < node.getNumPrograms(); ++i)
        {
            node.setCurrentProgram (i);
            node.prepareToPlay (48000.0, 256);
            const auto out = through (node, longer);
            const double over = levelDb (out) - levelDb (longer);
            if (node.getModel() == TapeEchoNode::slidingHead)
            {
                lowest = std::min (lowest, over);
                highest = std::max (highest, over);
            }
            std::printf ("       %-22s %+5.1f dB over the input, peak %5.1f dBFS\n", node.getProgramName (i).toRawUTF8(), over,
                         juce::Decibels::gainToDecibels ((double) out.getMagnitude (0, out.getNumSamples())));
        }
        check ("Sliding Head's stay within a few dB of the input", lowest > -2.0 && highest < 6.0);
    }

    std::printf ("%s\n", failures == 0 ? "All Tape Echo node tests passed" : "Some Tape Echo node tests FAILED");
    return failures == 0 ? 0 : 1;
}
