/*  The Bass Amp node: every factory preset plays a finite sound, all about as loud as each other; the
    settings come back from a saved state; a stereo input is averaged and both sides play the same;
    bypass passes the sound through as late as the latency reported; and a change of amp, switch,
    oversampling or preset while it plays doesn't click.

    Run with a part's name (presets, with a share of them such as 2/4; sound; tube; solidstate), or with
    none for all of it. With a share, run.sh compares the presets' levels.

    Its circuits are tested in tests/bass-amp-dsp.
*/

#include "../../Source/Plugins/BassAmpNode.h"
#include <cmath>
#include <cstdio>
#include <functional>

juce::AudioProcessorEditor* BassAmpNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const juce::String& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.toRawUTF8());
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 128;

/** Plays a note of this level through the node; change is called half way. */
static juce::AudioBuffer<float> play (BassAmpNode& node, double seconds, float level, float left = 1.0f, float right = 1.0f,
                                      const std::function<void()>& change = {}, juce::AudioBuffer<float>* played = nullptr)
{
    const int blocks = (int) (seconds * rate / blockSize);
    juce::AudioBuffer<float> out (2, blocks * blockSize);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
        for (int n = 0; n < blockSize; ++n)
        {
            const double t = (b * blockSize + n) / rate;
            const auto x = level * (float) (0.6 * std::sin (345.6 * t) + 0.4 * std::sin (518.4 * t));
            out.setSample (0, b * blockSize + n, x * left);
            out.setSample (1, b * blockSize + n, x * right);
        }
    if (played != nullptr)
        played->makeCopyOf (out);
    for (int b = 0; b < blocks; ++b)
    {
        if (b == blocks / 2 && change != nullptr)
            change();
        juce::AudioBuffer<float> block (out.getArrayOfWritePointers(), 2, b * blockSize, blockSize);
        node.processBlock (block, midi);
    }
    return out;
}

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int n = 0; n < b.getNumSamples(); ++n)
            if (! std::isfinite (b.getSample (ch, n)) || std::abs (b.getSample (ch, n)) > 2.0f)
                return false;
    return true;
}

static float sharpestBend (const juce::AudioBuffer<float>& b, int from, int to)
{
    float most = 0.0f;
    for (int n = from; n < to; ++n)
        most = juce::jmax (most, std::abs (b.getSample (0, n) - 2.0f * b.getSample (0, n - 1) + b.getSample (0, n - 2)));
    return most;
}

int main (int argc, char** argv)
{
    const juce::String part (argc > 1 ? argv[1] : "");
    const auto wanted = [&part] (const char* name) { return part.isEmpty() || part == name; };
    const juce::String share (argc > 2 ? argv[2] : "1/1");
    const int shares = juce::jmax (1, share.fromFirstOccurrenceOf ("/", false, false).getIntValue()), mine = share.getIntValue() - 1;
    juce::ScopedJuceInitialiser_GUI juceInit;

    double quietest = 100.0, loudest = -100.0;
    BassAmpNode node;
    node.setRateAndBufferSizeDetails (rate, blockSize);
    for (int i = wanted ("presets") ? mine : node.getNumPrograms(); i < node.getNumPrograms(); i += shares)
    {
        node.setCurrentProgram (i);
        node.prepareToPlay (rate, blockSize);
        const auto out = play (node, 0.5, 0.15f);
        const int half = out.getNumSamples() / 2;
        const double level = juce::Decibels::gainToDecibels ((double) out.getRMSLevel (0, half, half));
        quietest = juce::jmin (quietest, level);
        loudest = juce::jmax (loudest, level);
        check (node.getProgramName (i) + ": finite, plays at " + juce::String (level, 1) + " dBFS", finite (out));

        juce::MemoryBlock state;
        node.getStateInformation (state);
        BassAmpNode restored;
        restored.setStateInformation (state.getData(), (int) state.getSize());
        bool same = restored.getParameters().size() == node.getParameters().size();
        for (int p = 0; same && p < node.getParameters().size(); ++p)
            same = std::abs (node.getParameters()[p]->getValue() - restored.getParameters()[p]->getValue()) < 1.0e-4f;
        check (node.getProgramName (i) + ": saved and loaded, every control the same", same);
    }
    if (wanted ("presets") && shares == 1)
        check ("The presets are within 7 dB of each other: " + juce::String (loudest - quietest, 1), loudest - quietest < 7.0);
    node.setCurrentProgram (0);

    if (wanted ("sound"))
    {
        node.prepareToPlay (rate, blockSize);
        const auto both = play (node, 0.3, 0.1f, 0.5f, 0.5f);
        node.prepareToPlay (rate, blockSize);
        const auto one = play (node, 0.3, 0.1f, 1.0f, 0.0f);
        float apart = 0.0f, sides = 0.0f;
        for (int n = 0; n < both.getNumSamples(); ++n)
        {
            apart = juce::jmax (apart, std::abs (both.getSample (0, n) - one.getSample (0, n)));
            sides = juce::jmax (sides, std::abs (one.getSample (0, n) - one.getSample (1, n)));
        }
        check ("A stereo input is averaged, and the sides are the same", apart < 1.0e-5f && sides <= 0.0f);
    }
    if (wanted ("sound"))
    {
        node.getBypassParam().setValueNotifyingHost (1.0f);
        node.prepareToPlay (rate, blockSize);
        juce::AudioBuffer<float> in;
        const auto out = play (node, 0.2, 0.3f, 1.0f, -0.5f, {}, &in);
        float apart = 0.0f;
        const int late = node.getLatencySamples();
        for (int ch = 0; ch < 2; ++ch)
            for (int n = late; n < out.getNumSamples(); ++n)
                apart = juce::jmax (apart, std::abs (out.getSample (ch, n) - in.getSample (ch, n - late)));
        check ("Bypassed: the input, " + juce::String (late) + " samples late", late > 0 && apart <= 0.0f);
        node.getBypassParam().setValueNotifyingHost (0.0f);
    }

    // Clean, so that a click shows against the note
    const auto quietly = [&] (const char* what, const std::function<void()>& change, float limit)
    {
        node.setCurrentProgram (0);
        node.prepareToPlay (rate, blockSize);
        const auto out = play (node, 0.6, 0.002f, 1.0f, 1.0f, change);
        const int half = out.getNumSamples() / 2;
        const float before = sharpestBend (out, half / 2, half - 8), during = sharpestBend (out, half, out.getNumSamples());
        check (juce::String (what) + " while playing: sharpest bend " + juce::String (during, 5) + ", before " + juce::String (before, 5), during < limit);
    };
    const auto choose = [&] (const char* id, float index) { node.getParameterFor (id).set (index); };
    if (wanted ("sound"))
    {
        quietly ("Nothing changed", {}, 0.002f);
        quietly ("To the other oversampling", [&] { choose ("oversampling", 0.0f); }, 0.004f);
        quietly ("Bypassed", [&] { node.getBypassParam().setValueNotifyingHost (1.0f); }, 0.004f);
        node.getBypassParam().setValueNotifyingHost (0.0f);
        quietly ("To another preset", [&] { node.setCurrentProgram (1); }, 0.01f);
    }

    // The switches, and from one amp to the other. The sharpest bend goes by how loud and bright each is
    const auto between = [&] (const char* what, const std::function<void()>& before, const std::function<void()>& change)
    {
        const auto sharpest = [&] (const std::function<void()>& start, const std::function<void()>& during)
        {
            node.setCurrentProgram (0);
            start();
            node.prepareToPlay (rate, blockSize);
            const auto out = play (node, 0.8, 0.002f, 1.0f, 1.0f, during);
            const int half = out.getNumSamples() / 2;
            check (juce::String (what) + ": finite, and plays after", finite (out) && out.getRMSLevel (0, half + half / 2, half / 2) > 1.0e-4f);
            return sharpestBend (out, half / 2, out.getNumSamples());
        };
        const float steady = juce::jmax (sharpest (before, {}), sharpest ([&] { before(); change(); }, {})), moved = sharpest (before, change);
        check (juce::String (what) + " while playing: sharpest bend " + juce::String (moved, 5) + ", at either " + juce::String (steady, 5), moved < 2.0f * steady + 0.0005f);
    };
    const auto playing = [&] (float model)
    {
        return [&choose, &node, model]
        {
            choose ("model", model);
            node.getParameterFor ("input").set (12.0f);
        };
    };
    if (wanted ("tube"))
    {
        between ("Tube 300 to Solid-State 400", playing (0.0f), [&] { choose ("model", 1.0f); });
        for (const auto* id : { "ultraLow", "ultraHigh" })
            between ((juce::String ("Tube 300's ") + id).toRawUTF8(), playing (0.0f), [&, id] { choose (id, 1.0f); });
        between ("Tube 300's bright input", playing (0.0f), [&] { choose ("jack", 0.5f); });
        between ("Tube 300's -15 dB input", playing (0.0f), [&] { choose ("jack", 1.0f); });
        between ("Tube 300's clamp", playing (0.0f), [&] { choose ("clamp", 0.0f); });
        between ("Tube 300's middle to 220 Hz", playing (0.0f), [&] { choose ("frequency", 0.0f); });
    }
    if (wanted ("solidstate"))
    {
        between ("Solid-State 400 to Tube 300", playing (1.0f), [&] { choose ("model", 0.0f); });
        for (const auto* id : { "lowCut", "contour", "highBoost", "pad", "biAmp" })
            between ((juce::String ("Solid-State 400's ") + id).toRawUTF8(), playing (1.0f), [&, id] { choose (id, 1.0f); });
        between ("Solid-State 400's boost", playing (1.0f), [&] { choose ("boostOn", 0.0f); });
        auto& crossover = node.getParameterFor ("crossover");
        check ("The crossover goes from " + crossover.getText (0.0f, 20) + " to " + crossover.getText (1.0f, 20),
               crossover.getText (0.0f, 20).getIntValue() < 100 && crossover.getText (1.0f, 20) == "1.0k");
        check ("and takes one typed in", std::abs (crossover.getText (crossover.getValueForText ("300 Hz"), 20).getIntValue() - 300) <= 2);
        check ("in kHz too", std::abs (crossover.getText (crossover.getValueForText ("0.9k"), 20).getIntValue() - 900) <= 4);
    }

    std::printf (failures == 0 ? "All Bass Amp node tests passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
