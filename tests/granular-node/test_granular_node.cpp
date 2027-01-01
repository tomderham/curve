/*  The Granular node: what Density and Repeats say in each mode, and typing it back; Sync's time, and
    loops on the song's beats; a mono input reaching both sides; bypass, and switching back on with
    nothing from before; Hold; its saved state; its factory presets.

    Built against Curve's own GranularNode.cpp (see run.sh). The engine is tested in tests/granular-dsp.
*/

#include "../../Source/Plugins/GranularNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* GranularNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

struct Song final : juce::AudioPlayHead
{
    double bpm = 120.0, quarters = 0.0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (quarters);
        info.setIsPlaying (playing);
        return info;
    }
};

constexpr double rate = 48000.0;
constexpr int block = 256;

/** Plays plucks half a second apart (or silence) into the left, and gives back the loudest of each side. */
static std::pair<float, float> play (GranularNode& node, double seconds, bool plucks, juce::int64& clock, Song* song = nullptr)
{
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    float left = 0.0f, right = 0.0f;
    for (int b = 0; b < (int) (seconds * rate / block); ++b)
    {
        for (int n = 0; n < block; ++n, ++clock)
        {
            const double t = std::fmod ((double) clock / rate, 0.5);
            const auto x = plucks ? (float) (0.3 * std::exp (-t / 0.2) * std::sin (2.0 * 3.14159265 * 220.0 * t)) : 0.0f;
            buffer.setSample (0, n, x);
            buffer.setSample (1, n, node.getTotalNumInputChannels() == 1 ? 0.0f : x);
        }
        node.processBlock (buffer, midi);
        left = juce::jmax (left, buffer.getMagnitude (0, 0, block));
        right = juce::jmax (right, buffer.getMagnitude (1, 0, block));
        if (song != nullptr && song->playing)
            song->quarters += block / rate * song->bpm / 60.0;
    }
    return { left, right };
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    std::printf ("Text\n");
    {
        GranularNode node;
        for (int mode = 0; mode < GranularNode::modeNames.size(); ++mode)
        {
            node.getControl ("mode").set ((float) mode);
            for (const auto* id : { "density", "repeats", "envelope" })
            {
                auto& p = node.getControl (id);
                bool same = true;
                for (int i = 0; i <= 20; ++i)
                {
                    const auto text = p.getText ((float) i / 20.0f, 32);
                    same = same && p.getText (p.getValueForText (text), 32) == text;
                }
                check ((juce::String (id) + " in " + GranularNode::modeNames[mode] + ": typed as it reads, it stays").toRawUTF8(), same);
            }
        }
        const std::pair<const char*, const char*> middles[] { { "5 loops", "9x" }, { "8.9/s", "2.1 s" }, { "9 steps", "5x" }, { "5 notes", "7x" }, { "50%", "2.1 s" }, { "50%", "50%" } };
        for (int mode = 0; mode < GranularNode::modeNames.size(); ++mode)
        {
            node.getControl ("mode").set ((float) mode);
            const auto density = node.getControl ("density").getText (0.5f, 32), repeats = node.getControl ("repeats").getText (0.5f, 32);
            check (("Density and Repeats half way in " + GranularNode::modeNames[mode] + ": " + density + ", " + repeats).toRawUTF8(),
                   density == middles[mode].first && repeats == middles[mode].second);
        }
        // Slicer's and Trails' are as many as the memory has room for at this Time, a quarter note at 120 bpm
        node.getControl ("mode").set (2.0f);
        node.getControl ("division").set (0.0f);
        check ("Slicer at a whole note, 9 steps at most", node.getControl ("density").getText (1.0f, 32) == "9 steps");
        node.getControl ("division").set (3.0f);
        node.getControl ("mode").set (0.0f);
        check ("Density at the top: 8 loops", node.getControl ("density").getText (1.0f, 32) == "8 loops");
        check ("and at the bottom: 1 loop", node.getControl ("density").getText (0.0f, 32) == "1 loop");
        check ("no problems in the factory presets", node.getEffectPresets().findProblems().isEmpty());
        for (int i = 0; i < node.getNumPrograms(); ++i)
        {
            node.setCurrentProgram (i);
            check (("preset: " + node.getProgramName (i)).toRawUTF8(), node.getControls().speeds != 0 && ! node.getEffectPresets().isModified());
        }
    }

    std::printf ("Sync\n");
    {
        GranularNode node;
        Song song;
        node.setPlayHead (&song);
        node.prepareToPlay (rate, block);
        juce::int64 clock = 0;
        play (node, 0.1, false, clock);
        check ("1/4 at 120 bpm: 500 ms", std::abs (node.getSyncedSeconds() - 0.5) < 1e-9 && ! node.isSyncTooLong());
        song.bpm = 40.0;
        node.getControl ("division").set (0.0f);
        play (node, 0.1, false, clock);
        check ("1/1 at 40 bpm: limited to 4 s, and flagged", std::abs (node.getSyncedSeconds() - 4.0) < 1e-9 && node.isSyncTooLong());

        // Not in step with the song when it starts, then on its beats: a loop's first sound comes on one
        song.bpm = 100.0;
        node.getControl ("division").set (3.0f);
        node.getControl ("mix").set (100.0f);
        node.getControl ("density").set (0.0f);
        node.getControl ("double").set (0.0f);
        play (node, 0.73, false, clock);
        song.playing = true;
        clock = 0;
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;
        double heard = -1.0;
        for (int b = 0; b < 1000 && heard < 0.0; ++b)
        {
            for (int n = 0; n < block; ++n, ++clock)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, n, (float) (0.3 * std::sin (2.0 * 3.14159265 * 220.0 * (double) clock / rate)));
            node.processBlock (buffer, midi);
            for (int n = 0; n < block && heard < 0.0; ++n)
                if (std::abs (buffer.getSample (0, n)) > 1.0e-5f)
                    heard = song.quarters + n / rate * song.bpm / 60.0;
            song.quarters += block / rate * song.bpm / 60.0;
        }
        check ("the first loop comes in on a beat", heard > 0.0 && std::abs (heard - std::round (heard)) < 0.01);
        node.setPlayHead (nullptr);
    }

    std::printf ("Processing\n");
    {
        GranularNode node;
        check ("mono and stereo in, stereo out", node.setBusesLayout ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } })
                   && ! node.checkBusesLayoutSupported ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::mono() } })
                   && node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } }));
        juce::int64 clock = 0;
        play (node, 0.1, true, clock);
        check ("not prepared: nothing goes wrong", true);
        node.prepareToPlay (rate, block);
        node.getControl ("mix").set (0.0f);
        play (node, 0.5, true, clock);
        const auto dry = play (node, 1.0, true, clock);
        check ("mono in, Mix 0: the same on both sides", dry.first > 0.1f && juce::approximatelyEqual (dry.first, dry.second));

        node.getControl ("mix").set (100.0f);
        node.getControl ("mode").set (1.0f);
        play (node, 2.0, true, clock);
        node.getControl ("hold").set (1.0f);
        play (node, 1.0, true, clock);
        check ("Hold holds", node.isHolding());
        play (node, 6.0, false, clock);
        const auto held = play (node, 4.0, false, clock);
        check ("and sounds 10 s later", held.first > 0.01f && held.second > 0.01f);

        node.getControl ("bypass").set (1.0f);
        play (node, 0.2, false, clock);
        const auto off = play (node, 0.5, false, clock);
        check ("bypassed: silence in, silence out", off.first <= 0.0f && off.second <= 0.0f);
        const auto through = play (node, 0.5, true, clock);
        check ("bypassed: mono in reaches both sides", through.first > 0.1f && juce::approximatelyEqual (through.first, through.second));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        check ("bypassed: Hold goes off", ! node.getControl ("hold").isOn());
        node.getControl ("bypass").set (0.0f);
        const auto again = play (node, 2.0, false, clock);
        check ("back on: nothing from before", again.first < 1.0e-4f);
    }

    std::printf ("Saved state\n");
    {
        GranularNode a;
        int i = 0;
        for (auto* p : a.getParameters())
            p->setValueNotifyingHost ((float) ((i++ * 37) % 100) / 100.0f);
        a.getControl ("hold").set (1.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);
        GranularNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        bool same = true;
        for (int k = 0; k < a.getParameters().size(); ++k)
            same = same && (a.getParameters()[k] == &a.getControl ("hold")
                            || std::abs (a.getParameters()[k]->getValue() - b.getParameters()[k]->getValue()) < 1.0e-5f);
        check ("every parameter but Hold comes back", same);
        check ("Hold comes back off", ! b.getControl ("hold").isOn());

        juce::XmlElement partial ("GRANULAR_SETTINGS");
        partial.setAttribute ("mode", "Texture");
        juce::MemoryBlock partialState;
        juce::AudioProcessor::copyXmlToBinary (partial, partialState);
        b.setStateInformation (partialState.getData(), (int) partialState.getSize());
        check ("what's missing takes its default", b.getControl ("mode").getIndex() == 1 && b.getControl ("sync").isOn()
                   && std::abs (b.getControl ("mix").get() - 50.0f) < 0.01f);
    }

    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
