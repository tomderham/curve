/*  The Loop Player node: outputs only; auditioning a WAV file plays it, round and round, through
    the output; stopping; a file that can't be read; its level; and its saved state (the level and
    the browser's state, without starting to play).

    Built against Curve's own LoopPlayerNode.cpp (see run.sh). The library it browses is tested in
    tests/loop-library.
*/

#include "../../Source/Plugins/LoopPlayerNode.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* LoopPlayerNode::createEditor() { return nullptr; }
juce::PropertiesFile* getUserSettings() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

/** Writes a stereo WAV file of a steady value, `length` samples long. */
static void writeWav (const juce::File& f, int length, float value, double rate)
{
    f.deleteFile();
    juce::AudioBuffer<float> buffer (2, length);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < length; ++i)
            buffer.setSample (c, i, value);

    std::unique_ptr<juce::OutputStream> stream (f.createOutputStream().release());
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (rate)
                                                         .withNumChannels (2)
                                                         .withBitsPerSample (32)
                                                         .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    if (auto writer = juce::WavAudioFormat().createWriterFor (stream, options))
        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

/** Runs `blocks` blocks, giving the read-ahead thread time, and returns the peak of the last half. */
static float run (LoopPlayerNode& node, int blocks)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, 256);
    float peak = 0.0f;

    for (int i = 0; i < blocks; ++i)
    {
        buffer.clear();
        node.processBlock (buffer, midi);
        if (i >= blocks / 2)
            peak = juce::jmax (peak, buffer.getMagnitude (0, 0, 256), buffer.getMagnitude (1, 0, 256));
        juce::Thread::sleep (1);
    }

    return peak;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::createTempFile ("loop-player-test");
    folder.createDirectory();

    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, 48000.0, 256);
    node.prepareToPlay (48000.0, 256);

    juce::PluginDescription d;
    node.fillInPluginDescription (d);
    check ("outputs only, stereo", d.numInputChannels == 0 && d.numOutputChannels == 2 && d.name == "Loop Player");
    check ("silent before anything plays", run (node, 20) == 0.0f);

    // A loop a tenth of a second long, played for longer: it goes round
    const auto loop = folder.getChildFile ("loop.wav");
    writeWav (loop, 4800, 0.5f, 48000.0);
    check ("auditions a readable file", node.audition (loop));
    check ("says what's playing", node.isAuditioning() && node.getAuditionFile() == loop);
    const auto peak = run (node, 200);   // a second: ten times round
    check ("plays it through the output, still playing after going round", std::abs (peak - 0.5f) < 0.02f && node.isAuditioning());

    node.getLevelParameter().setValueNotifyingHost (0.0f);
    check ("level down: silent", run (node, 40) < 1.0e-4f);
    node.getLevelParameter().setValueNotifyingHost (node.getLevelParameter().getDefaultValue());

    node.stopAudition();
    check ("stops", ! node.isAuditioning() && run (node, 40) < 1.0e-4f);

    const auto notAudio = folder.getChildFile ("notes.wav");
    notAudio.replaceWithText ("not audio");
    check ("a file that isn't audio isn't played", ! node.audition (notAudio) && ! node.isAuditioning());
    check ("a missing file isn't played", ! node.audition (folder.getChildFile ("missing.wav")) && ! node.isAuditioning());

    // Saved state: the level and the browser's state; opening it doesn't start playing
    node.audition (loop);
    node.getLevelParameter().setValueNotifyingHost (0.25f);
    node.getBrowserState().setProperty ("search", "kick", nullptr);
    node.getBrowserState().setProperty ("path", "Pack/loop.wav", nullptr);
    juce::MemoryBlock saved;
    node.getStateInformation (saved);

    LoopPlayerNode other;
    other.setStateInformation (saved.getData(), (int) saved.getSize());
    check ("state: the level", std::abs (other.getLevelParameter().getValue() - 0.25f) < 1.0e-4f);
    check ("state: the browser's state", other.getBrowserState()["search"] == "kick" && other.getBrowserState()["path"] == "Pack/loop.wav");
    check ("state: doesn't start playing", ! other.isAuditioning());

    node.releaseResources();
    folder.deleteRecursively();

    if (failures == 0)
        std::printf ("All passed\n");
    else
        std::printf ("%d failed\n", failures);

    return failures == 0 ? 0 : 1;
}
