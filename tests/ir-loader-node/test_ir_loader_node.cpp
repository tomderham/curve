/*  The IR Loader node: its parameters' text; loading WAV files (mono, true stereo, at another
    sample rate) and playing them; a missing file passing the input through; stepping through a
    folder, round to the start; the folder's list leaving out other files; its saved state (the
    path, not the file); bypass; and a mono input.

    Built against Curve's own IRLoaderNode.cpp (see run.sh). The convolution itself is tested in
    tests/convolution-dsp.
*/

#include "../../Source/Plugins/IRLoaderNode.h"
#include "../../Source/Plugins/SavedPath.h"
#include <limits>
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* IRLoaderNode::createEditor() { return nullptr; }
juce::PropertiesFile* getUserSettings() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

/** Writes a WAV file: channels[c] at the rate given. */
static void writeWav (const juce::File& f, const std::vector<std::vector<float>>& channels, double rate)
{
    f.deleteFile();
    juce::AudioBuffer<float> buffer ((int) channels.size(), (int) channels[0].size());
    for (size_t c = 0; c < channels.size(); ++c)
        buffer.copyFrom ((int) c, 0, channels[c].data(), (int) channels[c].size());

    std::unique_ptr<juce::OutputStream> stream (f.createOutputStream().release());
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (rate)
                                                         .withNumChannels ((int) channels.size())
                                                         .withBitsPerSample (32)
                                                         .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    if (auto writer = juce::WavAudioFormat().createWriterFor (stream, options))
        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

/** An impulse response: a click of `gain` at `at`, then nothing. */
static std::vector<float> click (int length, int at, float gain)
{
    std::vector<float> v ((size_t) length, 0.0f);
    v[(size_t) at] = gain;
    return v;
}

/** Runs silence through it for `seconds` (letting a new IR fade in), then an impulse on the left
    (and right, if both), and returns what comes out. */
static juce::AudioBuffer<float> impulseResponse (IRLoaderNode& node, int length, bool both = true, double seconds = 0.2)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, 64);
    for (int i = 0; i < (int) (seconds * 48000.0 / 64.0); ++i)
    {
        buffer.clear();
        node.processBlock (buffer, midi);
    }

    juce::AudioBuffer<float> result (2, length);
    result.clear();
    for (int start = 0; start < length; start += 64)
    {
        buffer.clear();
        if (start == 0)
        {
            buffer.setSample (0, 0, 1.0f);
            if (both)
                buffer.setSample (1, 0, 1.0f);
        }
        node.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            result.copyFrom (ch, start, buffer, ch, 0, juce::jmin (64, length - start));
    }
    return result;
}

static int peakAt (const juce::AudioBuffer<float>& b, int ch)
{
    int at = 0;
    for (int n = 1; n < b.getNumSamples(); ++n)
        if (std::abs (b.getSample (ch, n)) > std::abs (b.getSample (ch, at)))
            at = n;
    return at;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    const auto folder = juce::File::createTempFile ("ir-loader-test");
    folder.createDirectory();

    std::printf ("Text\n");
    {
        IRLoaderNode node;
        auto& high = node.getHighCutParameter();
        check ("High Cut at the top shows Off", high.getText (high.getValue(), 16) == "Off");
        auto& low = node.getLowCutParameter();
        check ("Low Cut at the bottom shows Off", low.getText (low.getValue(), 16) == "Off");
        auto& pre = node.getPreDelayParameter();
        check ("Pre-delay shows 0.0 ms", pre.getText (pre.getValue(), 16) == "0.0 ms");
        auto& level = node.getLevelParameter();
        check ("Level shows 0.0 dB, and +3.0 dB", level.getText (level.getValue(), 16) == "0.0 dB"
                                                    && level.getText (level.getRange().convertTo0to1 (3.0f), 16) == "+3.0 dB");
        check ("Level goes from -48 to +48 dB, with 0 half way", level.getRange().start == -48.0f && level.getRange().end == 48.0f && level.getValue() == 0.5f);
        check ("Mix 100%, Length 100%, Auto Level on by default", node.getMixParameter().get() == 100.0f && node.getLengthParameter().get() == 100.0f
                                                                    && node.getAutoLevelParameter().isOn());
        check ("no file: nothing to show", node.getInfo().status == IRLoaderNode::Info::Status::none);
    }

    std::printf ("Not prepared\n");
    {
        IRLoaderNode node;
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (2, 64);
        buffer.clear();
        buffer.setSample (0, 0, 1.0f);
        node.processBlock (buffer, midi);
        check ("before prepareToPlay(): the input passes through", buffer.getSample (0, 0) == 1.0f);
    }

    std::printf ("No IR\n");
    {
        IRLoaderNode node;
        node.prepareToPlay (48000.0, 64);
        const auto out = impulseResponse (node, 256);
        check ("the input passes through", out.getSample (0, 0) == 1.0f && out.getSample (1, 0) == 1.0f && out.getSample (0, 1) == 0.0f);
    }

    std::printf ("A mono IR\n");
    {
        const auto file = folder.getChildFile ("b.wav");
        writeWav (file, { click (2000, 10, 0.5f) }, 48000.0);

        IRLoaderNode node;
        node.getAutoLevelParameter().set (0.0f);
        node.prepareToPlay (48000.0, 64);
        node.setFile (file);
        check ("loads", node.waitUntilLoaded (5000));
        const auto info = node.getInfo();
        check ("it says: mono, 48 kHz, as long as its sound", info.status == IRLoaderNode::Info::Status::loaded && info.numChannels == 1
                                                              && info.fileSampleRate == 48000.0 && std::abs (info.seconds - 11.0 / 48000.0) < 1.0e-9);
        const auto out = impulseResponse (node, 256);
        check ("plays it: the click 10 samples later, on both sides", std::abs (out.getSample (0, 10) - 0.5f) < 1.0e-4f && std::abs (out.getSample (1, 10) - 0.5f) < 1.0e-4f
                                                                       && std::abs (out.getSample (0, 0)) < 1.0e-5f);

// Overload, at a level that pushes the lows: none until it's on, then a 2nd harmonic; nothing in the dry sound
        const auto secondHarmonic = [&] (float amount, float mix)
        {
            node.getOverloadParameter().set (amount);
            node.getMixParameter().set (mix);
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> b (2, 64);
            double re = 0.0, im = 0.0;
            for (int n = 0; n < 96000; ++n)
            {
                if (n % 64 == 0)
                {
                    for (int k = 0; k < 64; ++k)
                        for (int ch = 0; ch < 2; ++ch)
                            b.setSample (ch, k, (float) std::sin (juce::MathConstants<double>::twoPi * 80.0 * (n + k) / 48000.0));
                    node.processBlock (b, midi);
                }
                if (n >= 48000)
                {
                    re += b.getSample (0, n % 64) * std::cos (juce::MathConstants<double>::twoPi * 160.0 * n / 48000.0);
                    im += b.getSample (0, n % 64) * std::sin (juce::MathConstants<double>::twoPi * 160.0 * n / 48000.0);
                }
            }
            return std::sqrt (re * re + im * im) / 24000.0;
        };
        auto& overload = node.getOverloadParameter();
        check ("Overload is off at first, and says so", overload.get() == 0.0f && overload.getText (overload.getValue(), 16) == "Off");
        check ("Overload off: no harmonics", secondHarmonic (0.0f, 100.0f) < 1.0e-5);
        check ("on: a 2nd harmonic", secondHarmonic (50.0f, 100.0f) > 0.01);
        check ("not in the dry sound", secondHarmonic (50.0f, 0.0f) < 1.0e-5);
        {
            juce::MemoryBlock state;
            node.getStateInformation (state);
            IRLoaderNode other;
            other.setStateInformation (state.getData(), (int) state.getSize());
            check ("and it's saved", other.getOverloadParameter().get() == 50.0f);
        }
        overload.set (0.0f);
        node.getMixParameter().set (100.0f);
        impulseResponse (node, 64, true, 1.0);

                node.getAutoLevelParameter().set (1.0f);
        const auto matched = impulseResponse (node, 256);
        check ("Auto Level brings it to 0 dB", std::abs (matched.getSample (0, 10) - 1.0f) < 1.0e-3f);

        node.getMixParameter().set (50.0f);
        const auto mixed = impulseResponse (node, 256);
        check ("Mix 50%: half the input, half the IR", std::abs (mixed.getSample (0, 0) - 0.5f) < 1.0e-3f && std::abs (mixed.getSample (0, 10) - 0.5f) < 1.0e-3f);
        node.getMixParameter().set (100.0f);

        node.getBypassParam().set (1.0f);
        const auto bypassed = impulseResponse (node, 256);
        check ("bypassed: the input", bypassed.getSample (0, 0) == 1.0f && bypassed.getSample (0, 10) == 0.0f);
        node.getBypassParam().set (0.0f);
    }

    std::printf ("True stereo, at another rate\n");
    {
        const auto file = folder.getChildFile ("c.wav");
        // LL click at 20, LR click at 40, RL nothing, RR click at 20
        writeWav (file, { click (1000, 20, 0.5f), click (1000, 40, 0.25f), click (1000, 0, 0.0f), click (1000, 20, 0.5f) }, 44100.0);

        IRLoaderNode node;
        node.getAutoLevelParameter().set (0.0f);
        node.prepareToPlay (48000.0, 64);
        node.setFile (file);
        check ("loads", node.waitUntilLoaded (5000));
        const auto info = node.getInfo();
        check ("it says: four channels, 44.1 kHz", info.numChannels == 4 && info.fileSampleRate == 44100.0);

        const auto out = impulseResponse (node, 512, false);   // the left input only
        const int left = peakAt (out, 0), right = peakAt (out, 1);
        check ("left to left, brought to 48 kHz: 20 samples at 44.1 kHz is 22 at 48", left == 22);
        check ("left to right: 40 samples is 44", right == 44);
        std::printf ("        left %.3f at %d, right %.3f at %d\n", out.getSample (0, left), left, out.getSample (1, right), right);
    }

    std::printf ("A missing file\n");
    {
        IRLoaderNode node;
        node.prepareToPlay (48000.0, 64);
        node.setFile (folder.getChildFile ("b.wav"));
        node.waitUntilLoaded (5000);
        impulseResponse (node, 256);
        node.setFile (folder.getChildFile ("gone.wav"));
        node.waitUntilLoaded (5000);
        check ("it says so", node.getInfo().status == IRLoaderNode::Info::Status::missing);
        const auto out = impulseResponse (node, 256);
        check ("and the input passes through", std::abs (out.getSample (0, 0) - 1.0f) < 1.0e-5f && std::abs (out.getSample (0, 10)) < 1.0e-5f);

        // Prepared again (a buffer size change), the same missing file isn't read again: still the input
        node.prepareToPlay (48000.0, 128);
        node.waitUntilLoaded (5000);
        const auto again = impulseResponse (node, 256);
        check ("prepared again: still the input, not silence", std::abs (again.getSample (0, 0) - 1.0f) < 1.0e-5f);

        const auto text = folder.getChildFile ("notes.txt");
        text.replaceWithText ("not audio");
        const auto fake = folder.getChildFile ("fake.wav");
        fake.replaceWithText ("not audio either");
        node.setFile (fake);
        node.waitUntilLoaded (5000);
        check ("a file that isn't audio: says it can't be read", node.getInfo().status == IRLoaderNode::Info::Status::unreadable);
        fake.deleteFile();

        const auto slow = folder.getChildFile ("slow.wav");
        writeWav (slow, { click (100, 10, 1.0f) }, 100.0);
        node.setFile (slow);
        node.waitUntilLoaded (5000);
        check ("nor one at a rate no real file has", node.getInfo().status == IRLoaderNode::Info::Status::unreadable);
        slow.deleteFile();
    }

    std::printf ("Stepping through the folder\n");
    {
        writeWav (folder.getChildFile ("a.wav"), { click (100, 0, 1.0f) }, 48000.0);
        writeWav (folder.getChildFile ("b 10.wav"), { click (100, 0, 1.0f) }, 48000.0);
        writeWav (folder.getChildFile ("b 9.wav"), { click (100, 0, 1.0f) }, 48000.0);
        folder.getChildFile ("._a.wav").replaceWithText ("macOS's");

        const auto list = IRLoaderNode::listIrs (folder);
        juce::StringArray names;
        for (const auto& f : list)
            names.add (f.getFileName());
        std::printf ("        %s\n", names.joinIntoString (",").toRawUTF8());
        check ("lists the IRs by name, numbers in order, without other files", names.joinIntoString (",") == "a.wav,b.wav,b 9.wav,b 10.wav,c.wav");

        IRLoaderNode node;
        node.setFile (folder.getChildFile ("b 10.wav"));
        node.step (1);
        check ("next", node.getFile().getFileName() == "c.wav");
        node.step (1);
        check ("next, round to the start", node.getFile().getFileName() == "a.wav");
        node.step (-1);
        check ("previous, round to the end", node.getFile().getFileName() == "c.wav");
    }

    std::printf ("Level at its ends\n");
    for (const float db : { -48.0f, 48.0f })
    {
        IRLoaderNode node;
        node.getAutoLevelParameter().set (0.0f);
        node.getLevelParameter().set (db);
        node.prepareToPlay (48000.0, 64);
        node.setFile (folder.getChildFile ("b.wav"));
        check ("loads", node.waitUntilLoaded (5000));
        const float got = impulseResponse (node, 256).getSample (0, 10), want = 0.5f * juce::Decibels::decibelsToGain (db);
        check ("as loud as it says", std::abs (got / want - 1.0f) < 1.0e-3f);
    }

    std::printf ("Saved state\n");
    {
        IRLoaderNode node;
        node.setFile (folder.getChildFile ("c.wav"));
        node.getMixParameter().set (40.0f);
        node.getLengthParameter().set (60.0f);
        node.getPreDelayParameter().set (25.0f);
        node.getAutoLevelParameter().set (0.0f);
        node.getLevelParameter().set (-24.0f);
        juce::MemoryBlock state;
        node.getStateInformation (state);

        IRLoaderNode other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        check ("the file's path", other.getFile() == folder.getChildFile ("c.wav"));
        check ("Mix, Length, Pre-delay, Auto Level", std::abs (other.getMixParameter().get() - 40.0f) < 1.0e-3f && std::abs (other.getLengthParameter().get() - 60.0f) < 1.0e-3f
                                                       && std::abs (other.getPreDelayParameter().get() - 25.0f) < 1.0e-3f && ! other.getAutoLevelParameter().isOn());
        check ("Level, in dB", std::abs (other.getLevelParameter().get() + 24.0f) < 1.0e-3f);
        check ("only the path: no audio in it", state.getSize() < 1000);

        IRLoaderNode missing;
        juce::MemoryBlock gone;
        {
            IRLoaderNode source;
            source.setFile (folder.getChildFile ("not there.wav"));
            source.getStateInformation (gone);
        }
        missing.setStateInformation (gone.getData(), (int) gone.getSize());
        check ("a missing file's path is kept", missing.getFile() == folder.getChildFile ("not there.wav"));

        // In the home folder: saved from ~, without the user's name
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        const auto atHome = home.getChildFile ("Curve test, not there/a.wav");
        IRLoaderNode sharer, receiver;
        sharer.setFile (atHome);
        juce::MemoryBlock shared;
        sharer.getStateInformation (shared);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (shared.getData(), (int) shared.getSize());
        check ("a path in the home folder is saved from ~", xml != nullptr && xml->getStringAttribute ("file") == "~/Curve test, not there/a.wav");
        receiver.setStateInformation (shared.getData(), (int) shared.getSize());
        check ("and read back in full", receiver.getFile() == atHome);
        check ("another folder starting with its name isn't in it", Curve::SavedPath::fromPath (home.getFullPathName() + "2/a.wav") == home.getFullPathName() + "2/a.wav");
    }

    std::printf ("Mono input\n");
    {
        IRLoaderNode node;
        IRLoaderNode::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check ("takes a mono input", node.setBusesLayout (layout));
        node.getAutoLevelParameter().set (0.0f);
        node.prepareToPlay (48000.0, 64);
        node.setFile (folder.getChildFile ("b.wav"));
        node.waitUntilLoaded (5000);
        const auto out = impulseResponse (node, 256, false);
        check ("both sides from it", std::abs (out.getSample (0, 10) - 0.5f) < 1.0e-4f && std::abs (out.getSample (1, 10) - 0.5f) < 1.0e-4f);
    }

    std::printf ("One wire to a stereo input, and a mono output\n");
    {
        IRLoaderNode node;
        node.getAutoLevelParameter().set (0.0f);
        node.prepareToPlay (48000.0, 64);
        node.setFile (folder.getChildFile ("b.wav"));
        node.waitUntilLoaded (5000);
        node.setSingleInput (0);
        const auto out = impulseResponse (node, 256, false);
        check ("one wire is heard on both sides", std::abs (out.getSample (0, 10) - 0.5f) < 1.0e-4f && std::abs (out.getSample (1, 10) - 0.5f) < 1.0e-4f);
        node.setSingleInput (-1);
        const auto apart = impulseResponse (node, 256, false);
        check ("both connected: each side its own", std::abs (apart.getSample (0, 10) - 0.5f) < 1.0e-4f && std::abs (apart.getSample (1, 10)) < 1.0e-6f);

        for (const auto& in : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
        {
            IRLoaderNode mono;
            check ("takes a mono output", mono.setBusesLayout ({ { in }, { juce::AudioChannelSet::mono() } }));
            mono.getAutoLevelParameter().set (0.0f);
            mono.prepareToPlay (48000.0, 64);
            mono.setFile (folder.getChildFile ("b.wav"));
            mono.waitUntilLoaded (5000);

            // One channel in the buffer from a mono input, and blocks longer than prepared for
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> buffer (in.size(), 256);
            for (int b = 0; b < 40; ++b)
            {
                buffer.clear();
                mono.processBlock (buffer, midi);
            }
            for (int ch = 0; ch < in.size(); ++ch)
                buffer.setSample (ch, 100, 1.0f);
            mono.processBlock (buffer, midi);
            check ("at the same level", std::abs (buffer.getSample (0, 110) - 0.5f) < 1.0e-4f);

            mono.getBypassParam().set (1.0f);
            for (int b = 0; b < 40; ++b)
            {
                buffer.clear();
                mono.processBlock (buffer, midi);
            }
            for (int ch = 0; ch < in.size(); ++ch)
                buffer.setSample (ch, 100, 1.0f);
            mono.processBlock (buffer, midi);
            check ("bypassed: the input passes through", buffer.getSample (0, 100) == 1.0f && buffer.getSample (0, 110) == 0.0f);
        }
    }

    std::printf ("Files asked for in quick succession, and samples that aren't numbers\n");
    {
        IRLoaderNode node;
        node.getAutoLevelParameter().set (0.0f);
        node.prepareToPlay (48000.0, 64);
        for (int i = 0; i < 200; ++i)
        {
            node.setFile (folder.getChildFile ("not there.wav"));
            if (i % 3 == 0)
                juce::Thread::sleep (1);
            node.setFile (folder.getChildFile ("b.wav"));
        }
        node.waitUntilLoaded (5000);
        check ("the last one asked for is loaded", node.getInfo().status == IRLoaderNode::Info::Status::loaded);

        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (2, 64);
        buffer.clear();
        buffer.setSample (0, 3, std::numeric_limits<float>::quiet_NaN());
        buffer.setSample (1, 4, std::numeric_limits<float>::infinity());
        node.getLowCutParameter().set (100.0f);
        node.processBlock (buffer, midi);
        node.getLowCutParameter().set (20.0f);
        const auto out = impulseResponse (node, 256);
        check ("plays on after a NaN and an infinity", std::abs (out.getSample (0, 10) - 0.5f) < 1.0e-3f && std::abs (out.getSample (1, 10) - 0.5f) < 1.0e-3f);
    }

    std::printf ("Rendering to a file\n");
    {
        const auto f = folder.getChildFile ("render.wav");
        writeWav (f, { click (64, 0, 1.0f) }, 48000.0);

        // The first block, with the file asked for only just before
        const auto first = [&] (bool settles)
        {
            IRLoaderNode node;
            node.getAutoLevelParameter().set (0.0f);
            node.setFile (f);
            node.prepareToPlay (48000.0, 64);
            if (settles)
                node.settleForRender();
            else
                node.waitUntilLoaded (5000);
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> buffer (2, 64);
            buffer.clear();
            buffer.setSample (0, 0, 1.0f);
            buffer.setSample (1, 0, 1.0f);
            node.processBlock (buffer, midi);
            return buffer.getSample (0, 0);
        };
        check ("playing live, a new IR fades in", first (false) < 0.1f);
        check ("rendering, it's heard whole from the first sample", std::abs (first (true) - 1.0f) < 0.001f);
    }

    std::printf ("Presets\n");
    {
        const auto presetFolder = folder.getChildFile ("presets");
        const auto a = folder.getChildFile ("a.wav"), b = folder.getChildFile ("b.wav");
        IRLoaderNode node;
        auto& presets = node.getEffectPresets();
        presets.setUserFolder (presetFolder);
        node.setFile (a);
        node.getLowCutParameter().set (90.0f);
        check ("saved", presets.saveUser ("Mine"));

        node.setCurrentProgram (0);
        check ("Default: the controls back, the file left as it is", std::abs (node.getLowCutParameter().get() - 20.0f) < 0.01f && node.getFile() == a);
        node.setFile (b);
        check ("another file isn't a change to Default", presets.getCurrentName() == "Default" && ! presets.isModified());

        node.getBypassParam().set (1.0f);
        check ("a user preset loads its file and controls", presets.loadUser ("Mine") && node.getFile() == a
                                                             && std::abs (node.getLowCutParameter().get() - 90.0f) < 0.01f && ! presets.isModified());
        check ("Bypass left as it was", node.getBypassParam().isOn());
        node.setFile (a);
        check ("the same file again isn't a change", ! presets.isModified());
        node.setFile (b);
        check ("another file is", presets.isModified());

        juce::MemoryBlock state;
        node.getStateInformation (state);
        IRLoaderNode other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        check ("restored: the file, the preset's name, and that it's changed", other.getFile() == b && other.getEffectPresets().isCurrentUser ("Mine")
                                                                               && other.getEffectPresets().isModified());
        node.waitUntilLoaded (10000);
        other.waitUntilLoaded (10000);
    }

    folder.deleteRecursively();
    std::printf (failures == 0 ? "\nAll passed\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
