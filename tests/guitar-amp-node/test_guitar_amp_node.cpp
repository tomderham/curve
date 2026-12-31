/*  The Guitar Amp node: every factory preset plays a finite sound, all about as loud as each other; the
    settings come back from a saved state; a stereo input is averaged and both sides play the same;
    bypass passes the sound through as late as the latency reported; and a change of jacks, oversampling
    or preset while it plays doesn't click.

    Run with a part's name (presets, with a share of them such as 2/6; sound; heads; combos; highgain; seventies), or
    with none for all of it. With a share, run.sh compares the presets' levels.

    Its circuits are tested in tests/amp-dsp, tests/combo-dsp, tests/high-gain-dsp and
    tests/british-80-dsp.
*/

#include "../../Source/Plugins/GuitarAmpNode.h"
#include <cmath>
#include <cstdio>
#include <functional>

juce::AudioProcessorEditor* GuitarAmpNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const juce::String& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.toRawUTF8());
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 128;

/** Plays a note of this level through the node; change is called half way. */
static juce::AudioBuffer<float> play (GuitarAmpNode& node, double seconds, float level, float left = 1.0f, float right = 1.0f,
                                      const std::function<void()>& change = {}, juce::AudioBuffer<float>* played = nullptr)
{
    const int blocks = (int) (seconds * rate / blockSize);
    juce::AudioBuffer<float> out (2, blocks * blockSize);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
        for (int n = 0; n < blockSize; ++n)
        {
            const double t = (b * blockSize + n) / rate;
            const auto x = level * (float) (0.6 * std::sin (691.15 * t) + 0.4 * std::sin (1036.7 * t));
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
    GuitarAmpNode node;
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
        GuitarAmpNode restored;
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
        // A session from before the Circuit switch has the reissue, whatever this one was at
        juce::MemoryBlock state;
        node.getStateInformation (state);
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        xml->removeAttribute ("circuit");
        juce::AudioProcessor::copyXmlToBinary (*xml, state);
        GuitarAmpNode restored;
        restored.getParameterFor ("circuit").set (0.0f);
        restored.setStateInformation (state.getData(), (int) state.getSize());
        check ("Saved before the Circuit switch: the reissue", restored.getControls().circuit == AmpDsp::Circuit::reissue);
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
    if (wanted ("heads"))
    {
        quietly ("Nothing changed", {}, 0.002f);
        quietly ("To the normal channel", [&] { choose ("jacks", 1.0f); }, 0.004f);
        quietly ("To both channels, from the bright one", [&] { choose ("jacks", 2.0f); }, 0.004f);
        quietly ("To both channels, from the normal one", [&] { choose ("jacks", 2.0f); choose ("plugInto", 1.0f); }, 0.004f);
        quietly ("The attenuator down a notch", [&] { choose ("attenuator", 1.0f); }, 0.004f);
        quietly ("The attenuator all the way down", [&] { choose ("attenuator", 10.0f); }, 0.004f);
        quietly ("The 1967 circuit's attenuator", [&] { choose ("circuit", 0.0f); choose ("attenuator", 5.0f); }, 0.004f);
        quietly ("To the Low jack", [&] { choose ("sensitivity", 1.0f); }, 0.004f);
        quietly ("To the other oversampling", [&] { choose ("oversampling", 0.0f); }, 0.004f);
        quietly ("Bypassed", [&] { node.getBypassParam().setValueNotifyingHost (1.0f); }, 0.004f);
        node.getBypassParam().setValueNotifyingHost (0.0f);
        quietly ("To another preset", [&] { node.setCurrentProgram (1); }, 0.01f);
    }

    // The combos, and from one amp to another. The sharpest bend goes by how loud and bright each is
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
    const auto combo = [&] (float model) { return [&choose, model] { choose ("model", model); choose ("volume1", 2.0f); choose ("volume2", 3.0f); }; };
    if (wanted ("combos"))
    {
        between ("British 100 to its 1967 circuit", combo (0.0f), [&] { choose ("circuit", 0.0f); });
        between ("British 100 back to the reissue", [&] { combo (0.0f)(); choose ("circuit", 0.0f); }, [&] { choose ("circuit", 1.0f); });
        between ("British 100 to British 30", combo (0.0f), [&] { choose ("model", 1.0f); });
        between ("British 30 to American 85", combo (1.0f), [&] { choose ("model", 2.0f); });
        between ("American 85 to British 100", combo (2.0f), [&] { choose ("model", 0.0f); });
        for (int c = 1; c < 4; ++c)
            between (("British 30 from Bright to channel " + std::to_string (c + 1)).c_str(), combo (1.0f), [&, c] { choose ("channel30", (float) c); });
        between ("British 30 bridged, plugged into the other", [&] { combo (1.0f)(); choose ("channel30", 2.0f); }, [&] { choose ("plugInto", 1.0f); });
        between ("British 30's bypass cap", combo (1.0f), [&] { choose ("bypassCap", 0.0f); });
        between ("American 85 to Normal", combo (2.0f), [&] { choose ("channel85", 1.0f); });
        between ("American 85's Bright", combo (2.0f), [&] { choose ("bright", 1.0f); });
        between ("American 85's Tremolo", combo (2.0f), [&] { choose ("tremolo", 1.0f); });
        between ("British 30's oversampling", combo (1.0f), [&] { choose ("oversampling", 0.0f); });
    }
    if (wanted ("highgain"))
    {
        between ("American 85 to American 100", combo (2.0f), [&] { choose ("model", 3.0f); });
        between ("American 100 to British 30", combo (3.0f), [&] { choose ("model", 1.0f); });
        for (int m = 1; m < 4; ++m)
            between (("American 100 from Clean to mode " + std::to_string (m + 1)).c_str(), combo (3.0f), [&, m] { choose ("mode100", (float) m); });
        between ("American 100's rectifier", combo (3.0f), [&] { choose ("rectifier", 1.0f); });
        between ("American 100's tremolo", combo (3.0f), [&] { choose ("tremolo", 1.0f); });
    }

    if (wanted ("seventies"))
    {
        between ("American 100 to British 80", combo (3.0f), [&] { choose ("model", 4.0f); });
        between ("British 80 to British 100", combo (4.0f), [&] { choose ("model", 0.0f); });
        between ("British 80 to its 1972 circuit", combo (4.0f), [&] { choose ("circuit80", 0.0f); });
        between ("British 80's low cut, a step", combo (4.0f), [&] { choose ("lowCut", 1.0f); });
        between ("British 80's low cut, all the way", combo (4.0f), [&] { choose ("lowCut", 5.0f); });
        between ("British 80's oversampling", combo (4.0f), [&] { choose ("oversampling", 0.0f); });
    }

    std::printf (failures == 0 ? "All Guitar Amp node tests passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
