/*  The Graphic EQ node: its parameters' ids and names, the sliders' text both ways, each voicing
    keeping its own settings, bypass (and its fade), any number of channels, and its saved state.

    Built against Curve's own GraphicEqNode.cpp (see run.sh). The circuit itself is tested in
    tests/graphic-eq-dsp.
*/

#include "../../Source/Plugins/GraphicEqNode.h"
#include <cmath>
#include <cstdio>
#include <set>

juce::AudioProcessorEditor* GraphicEqNode::createEditor() { return nullptr; }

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

/** The next block of a sine that carries on from the last (from 0 with start = 0). */
static void fillSine (juce::AudioBuffer<float>& b, double hz, double rate, long start = 0)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int n = 0; n < b.getNumSamples(); ++n)
            b.setSample (ch, n, (float) (0.1 * std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) (start + n) / rate)));
}

using Voicing = GraphicEqDsp::Voicing;

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    std::printf ("Parameters\n");
    {
        GraphicEqNode node;
        std::set<juce::String> ids;
        for (auto* p : node.getParameters())
            if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p))
                ids.insert (hosted->getParameterID());
        check ("model, 14 bands, 2 levels and bypass: 18 ids, all different", ids.size() == 18 && node.getParameters().size() == 18);
        check ("band ids: guitar100, guitar1k6, guitar6k4, bass62, bass1k, bass4k",
               ids.count ("guitar100") && ids.count ("guitar1k6") && ids.count ("guitar6k4")
                   && ids.count ("bass62") && ids.count ("bass1k") && ids.count ("bass4k"));
        check ("level ids: guitarLevel, bassLevel", ids.count ("guitarLevel") && ids.count ("bassLevel"));
        auto& band = node.getBandParameter (Voicing::guitar, 4);
        check ("a band's name says its voicing and frequency", band.getName (64) == "Guitar 1.6 kHz");
        check ("the bass's 62 Hz is named", node.getBandParameter (Voicing::bass, 0).getName (64) == "Bass 62 Hz");
        check ("and its 1 kHz", node.getBandParameter (Voicing::bass, 4).getName (64) == "Bass 1 kHz");
        check ("a slider shows +6.0 dB", band.getText (band.getRange().convertTo0to1 (6.0f), 16) == "+6.0 dB");
        check ("and 0.0 dB at the center", band.getText (band.getRange().convertTo0to1 (0.0f), 16) == "0.0 dB");
        check ("typing -4.5 sets -4.5", std::abs (band.getRange().convertFrom0to1 (band.getValueForText ("-4.5")) + 4.5f) < 1e-4f);
        check ("typing past the range is clamped", std::abs (band.getRange().convertFrom0to1 (band.getValueForText ("40")) - 15.0f) < 1e-4f);
    }

    const double rate = 48000.0;
    std::printf ("Processing\n");
    {
        GraphicEqNode node;
        node.setPlayConfigDetails (2, 2, rate, 512);
        node.prepareToPlay (rate, 512);
        juce::MidiBuffer midi;

        juce::AudioBuffer<float> b (2, 512);
        fillSine (b, 800.0, rate);
        juce::AudioBuffer<float> in (b);
        node.processBlock (b, midi);
        double worst = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < 512; ++n)
                worst = juce::jmax (worst, (double) std::abs (b.getSample (ch, n) - in.getSample (ch, n)));
        check ("every slider centered: the input passes unchanged", worst < 1e-6);

        node.getBandParameter (Voicing::guitar, 3).set (15.0f);
        double boosted = 0.0;
        long at = 512;
        for (int i = 0; i < 40; ++i, at += 512)
        {
            fillSine (b, 800.0, rate, at);
            node.processBlock (b, midi);
            boosted = rms (b, 0, 0, 512) / rms (in, 0, 0, 512);
        }
        check ("800 Hz up: 800 Hz comes out 13 to 17 dB louder", 20.0 * std::log10 (boosted) > 13.0 && 20.0 * std::log10 (boosted) < 17.0);
        check ("on both channels", std::abs (rms (b, 1, 0, 512) - rms (b, 0, 0, 512)) < 1e-6);

        // The bass voicing's own sliders are still centered: switching leaves 800 Hz flat
        node.getModelParameter().set (1.0f);
        for (int i = 0; i < 40; ++i, at += 512)
        {
            fillSine (b, 800.0, rate, at);
            node.processBlock (b, midi);
        }
        check ("switched to Bass: its own sliders, all centered, so 800 Hz is flat",
               std::abs (20.0 * std::log10 (rms (b, 0, 0, 512) / rms (in, 0, 0, 512))) < 0.05);
        check ("and the guitar's slider is kept", std::abs (node.getBandParameter (Voicing::guitar, 3).get() - 15.0f) < 1e-4f);

        node.getLevelParameter (Voicing::bass).set (-6.0f);
        for (int i = 0; i < 40; ++i, at += 512)
        {
            fillSine (b, 800.0, rate, at);
            node.processBlock (b, midi);
        }
        check ("Level at -6, the circuit's gain there", std::abs (20.0 * std::log10 (rms (b, 0, 0, 512) / rms (in, 0, 0, 512))
                                                                  - GraphicEqDsp::levelGainDb (-6.0)) < 0.02);

        node.getBypassParam().set (1.0f);
        for (int i = 0; i < 2; ++i, at += 512)    // the fade, 15 ms
        {
            fillSine (b, 800.0, rate, at);
            node.processBlock (b, midi);
        }
        fillSine (b, 800.0, rate, at);
        juce::AudioBuffer<float> dry (b);
        node.processBlock (b, midi);
        worst = 0.0;
        for (int n = 0; n < 512; ++n)
            worst = juce::jmax (worst, (double) std::abs (b.getSample (0, n) - dry.getSample (0, n)));
        check ("bypassed: after its fade, the input passes unchanged", worst == 0.0);
    }

    std::printf ("Channels\n");
    {
        GraphicEqNode node;
        juce::AudioProcessor::BusesLayout mono, stereo, six, mismatched;
        mono.inputBuses.add (juce::AudioChannelSet::mono());        mono.outputBuses.add (juce::AudioChannelSet::mono());
        stereo.inputBuses.add (juce::AudioChannelSet::stereo());    stereo.outputBuses.add (juce::AudioChannelSet::stereo());
        six.inputBuses.add (juce::AudioChannelSet::create5point1()); six.outputBuses.add (juce::AudioChannelSet::create5point1());
        mismatched.inputBuses.add (juce::AudioChannelSet::mono());  mismatched.outputBuses.add (juce::AudioChannelSet::stereo());
        check ("mono, stereo and 5.1, in as out", node.checkBusesLayoutSupported (mono) && node.checkBusesLayoutSupported (stereo)
                                                      && node.checkBusesLayoutSupported (six));
        check ("not mono in, stereo out", ! node.checkBusesLayoutSupported (mismatched));

        node.setBusesLayout (six);
        node.setPlayConfigDetails (6, 6, rate, 256);
        node.prepareToPlay (rate, 256);
        node.getBandParameter (Voicing::guitar, 0).set (-15.0f);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b (6, 256);
        for (int i = 0; i < 80; ++i)
        {
            fillSine (b, 95.0, rate, 256L * i);
            node.processBlock (b, midi);
        }
        bool same = true;
        for (int ch = 1; ch < 6; ++ch)
            same = same && std::abs (rms (b, ch, 0, 256) - rms (b, 0, 0, 256)) < 1e-6;
        check ("5.1: every channel cut the same", same && rms (b, 5, 0, 256) < 0.1 * 0.707 * 0.3);
    }

    std::printf ("Before it's prepared\n");
    {
        GraphicEqNode node;
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b (2, 64);
        fillSine (b, 440.0, rate);
        juce::AudioBuffer<float> in (b);
        node.processBlock (b, midi);
        bool same = true;
        for (int n = 0; n < 64; ++n)
            same = same && b.getSample (0, n) == in.getSample (0, n);
        check ("the input passes through", same);
    }

    std::printf ("Saved state\n");
    {
        GraphicEqNode a;
        a.getModelParameter().set (1.0f);
        a.getBandParameter (Voicing::guitar, 2).set (7.5f);
        a.getBandParameter (Voicing::bass, 6).set (-12.0f);
        a.getLevelParameter (Voicing::guitar).set (3.0f);
        a.getLevelParameter (Voicing::bass).set (-2.5f);
        a.getBypassParam().set (1.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);

        GraphicEqNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        check ("the voicing", b.getVoicing() == Voicing::bass);
        check ("both voicings' sliders", std::abs (b.getBandParameter (Voicing::guitar, 2).get() - 7.5f) < 1e-4f
                                             && std::abs (b.getBandParameter (Voicing::bass, 6).get() + 12.0f) < 1e-4f
                                             && std::abs (b.getBandParameter (Voicing::bass, 0).get()) < 1e-4f);
        check ("both levels", std::abs (b.getLevelParameter (Voicing::guitar).get() - 3.0f) < 1e-4f
                                  && std::abs (b.getLevelParameter (Voicing::bass).get() + 2.5f) < 1e-4f);
        check ("bypass", b.getBypassParam().isOn());

        GraphicEqNode c;
        c.getBandParameter (Voicing::guitar, 0).set (9.0f);
        c.setStateInformation ("nonsense", 8);
        check ("a state it doesn't know leaves it as it was", std::abs (c.getBandParameter (Voicing::guitar, 0).get() - 9.0f) < 1e-4f);
    }

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
