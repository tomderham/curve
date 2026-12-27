/*  The Matrix Convolver node: reading jconvolver's configuration format, and refusing mistakes with
    their line; IRs playing sample for sample from each input to each output, added up where they
    share one; gain, delay, offset, length and channel; silence with no set, one that's broken, or
    too few channels; a set's channels; bypass; changing sets; its saved state; reading changed
    files again; another sample rate; and what a large set costs.

    Built against Curve's own MatrixConvolverNode.cpp (see run.sh). The engine is tested against
    plain convolution in tests/convolution-dsp too.
*/

#include "../../Source/Plugins/MatrixConvolverNode.h"
#include "../../Source/Plugins/MatrixConfig.h"
#include <CoreFoundation/CoreFoundation.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>

juce::AudioProcessorEditor* MatrixConvolverNode::createEditor() { return nullptr; }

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

using Signal = std::vector<std::vector<float>>;
using Status = MatrixConvolverNode::Info::Status;

static std::vector<float> noise (int length, int seed)
{
    juce::Random random (seed);
    std::vector<float> v ((size_t) length);
    for (auto& x : v)
        x = 0.1f * (random.nextFloat() - 0.5f);
    return v;
}

static bool setChannels (MatrixConvolverNode& node, int in, int out)
{
    const auto set = [] (int n) { return n == 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n); };
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (set (in));
    layout.outputBuses.add (set (out));
    return node.setBusesLayout (layout);
}

/** Plays a signal through it, in blocks. */
static Signal play (MatrixConvolverNode& node, const Signal& in, int length, int block = 64)
{
    const int numIn = node.getTotalNumInputChannels(), numOut = node.getTotalNumOutputChannels();
    Signal out ((size_t) numOut, std::vector<float> ((size_t) length));
    juce::MidiBuffer midi;
    for (int start = 0; start < length; start += block)
    {
        const int n = juce::jmin (block, length - start);
        juce::AudioBuffer<float> buffer (juce::jmax (numIn, numOut), n);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)      // what's in the extra ones is left over
            for (int k = 0; k < n; ++k)
                buffer.setSample (ch, k, ch >= numIn ? 0.7f : ch < (int) in.size() && start + k < (int) in[(size_t) ch].size() ? in[(size_t) ch][(size_t) (start + k)] : 0.0f);
        node.processBlock (buffer, midi);
        for (int ch = 0; ch < numOut; ++ch)
            std::copy (buffer.getReadPointer (ch), buffer.getReadPointer (ch) + n, out[(size_t) ch].begin() + start);
    }
    return out;
}

/** Lets a new set fade in. */
static void settle (MatrixConvolverNode& node)
{
    node.waitUntilLoaded (20000);
    play (node, {}, 12000);
}

static float peak (const std::vector<float>& v)
{
    float p = 0.0f;
    for (float x : v) p = juce::jmax (p, std::abs (x));
    return p;
}

static float peak (const Signal& s)
{
    float p = 0.0f;
    for (auto& v : s) p = juce::jmax (p, peak (v));
    return p;
}

static float difference (const std::vector<float>& a, const std::vector<float>& b)
{
    float d = 0.0f;
    for (size_t n = 0; n < juce::jmax (a.size(), b.size()); ++n)
        d = juce::jmax (d, std::abs ((n < a.size() ? a[n] : 0.0f) - (n < b.size() ? b[n] : 0.0f)));
    return d;
}

/** An impulse into one input. */
static Signal impulse (int input)
{
    Signal s ((size_t) input + 1, std::vector<float> (1, 0.0f));
    s[(size_t) input][0] = 1.0f;
    return s;
}

static juce::String errorOf (const juce::String& text)
{
    return MatrixConfig::parse (text, juce::File ("/tmp")).error;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto folder = juce::File::createTempFile ("matrix");
    folder.createDirectory();
    const auto write = [&] (const char* name, const juce::String& text) { const auto f = folder.getChildFile (name); f.replaceWithText (text); return f; };

    std::printf ("Reading the format\n");
    {
        const auto c = MatrixConfig::parse (juce::String::charToString ((juce::juce_wchar) 0xfeff) + "# a comment\r\n\r\n/jack/client room\r\n/convolver/new 6 7 256 65536 0.5\r\n/input/name 1 left\r\n/cd irs\r\n"
                                            "/impulse/read 1 7 -0.5 12 3 400 2 my left.wav\r\n/impulse/read\t2  1 1e-1 0 0 0 1 \"/a b/c.wav\"\r\n"
                                            "/impulse/dirac 3 3 1 5\r\n/impulse/copy 4 4 3 3\r\n", juce::File ("/sets"));
        check ("a whole file, with what doesn't matter ignored", c.error.isEmpty() && c.numInputs == 6 && c.numOutputs == 7 && c.impulses.size() == 4);
        if (c.impulses.size() == 4)
        {
            const auto& i = c.impulses[0];
            check ("a line's numbers", i.in == 0 && i.out == 6 && juce::approximatelyEqual (i.gain, -0.5) && i.delay == 12 && i.offset == 3 && i.length == 400 && i.channel == 1 && i.line == 7);
            check ("a file name with spaces, in the folder /cd gives, relative to the list's", i.file == juce::File ("/sets/irs/my left.wav"));
            check ("a quoted, full path", c.impulses[1].file == juce::File ("/a b/c.wav"));
            check ("a copy", c.impulses[3].in == 3 && c.impulses[3].out == 3 && c.impulses[3].delay == 5);
        }
        const auto undeclared = MatrixConfig::parse ("/impulse/read 2 5 1 0 0 0 1 a.wav", folder);
        check ("without /convolver/new, the highest numbers used", undeclared.error.isEmpty() && undeclared.numInputs == 2 && undeclared.numOutputs == 5);

        check ("an unknown command is refused, with its line", errorOf ("# x\n/impulse/hilbert 1 1 1 0 64") == "Line 2: Curve doesn't have /impulse/hilbert");
        check ("an output past the number declared", errorOf ("/convolver/new 2 2 64 64\n/impulse/dirac 1 3 1 0").startsWith ("Line 2: output 3"));
        check ("numbers from 0", errorOf ("/impulse/dirac 0 1 1 0").contains ("count from 1"));
        check ("17 channels", errorOf ("/convolver/new 17 2 64 64").isNotEmpty() && errorOf ("/impulse/dirac 17 1 1 0").isNotEmpty());
        check ("a gain that isn't a number", errorOf ("/impulse/dirac 1 1 loud 0").contains ("gain") && errorOf ("/impulse/dirac 1 1 0.5x 0").contains ("gain"));
        check ("a gain far too high", errorOf ("/impulse/dirac 1 1 1e40 0") == "Line 1: the gain is too high" && errorOf ("/impulse/dirac 1 1 -1e7 0").isNotEmpty());
        check ("missing fields", errorOf ("/impulse/read 1 1 1 0 0 0 a.wav").isNotEmpty() && errorOf ("/impulse/read 1 1 1 0 0 0 1").contains ("file name"));
        check ("a negative delay", errorOf ("/impulse/dirac 1 1 1 -5").contains ("delay"));
        check ("a copy of nothing", errorOf ("/impulse/dirac 1 1 1 0\n/impulse/copy 1 2 2 2").startsWith ("Line 2"));
        check ("no IRs", errorOf ("# nothing").isNotEmpty());
    }

    // Six in and seven out, as with two subwoofers
    const auto a = noise (6000, 1), b = noise (300, 2), sub = noise (9000, 3);
    writeWav (folder.getChildFile ("a.wav"), { a }, 48000.0);
    auto padded = b;
    padded.resize (sub.size(), 0.0f);
    writeWav (folder.getChildFile ("two.wav"), { padded, sub }, 48000.0);
    const auto set = write ("set.conf", "/convolver/new 6 7 256 65536\n/impulse/read 1 1 1 0 0 0 1 a.wav\n/impulse/read 1 6 0.5 100 0 0 2 two.wav\n"
                                        "/impulse/read 2 6 1 0 50 200 1 two.wav\n/impulse/read 1 6 1 0 0 0 1 two.wav\n/impulse/dirac 6 7 1 0\n");

    std::printf ("Playing\n");
    {
        MatrixConvolverNode node;
        check ("1 to 16 channels, in and out set separately", setChannels (node, 1, 16) && setChannels (node, 16, 1) && setChannels (node, 6, 7));
        bool survives = true;
        for (int n = 1; n <= 16; ++n)
        {
            const bool set = setChannels (node, n, 17 - n);
            for (const bool isInput : { true, false })
            {
                const auto layout = node.getChannelLayoutOfBus (isInput, 0);
                survives = survives && set && juce::AudioChannelSet::fromAbbreviatedString (layout.getSpeakerArrangementAsString()) == layout;
            }
        }
        check ("every number of channels, as a preset saves it", survives && setChannels (node, 6, 7));
        check ("not 17, nor none", ! setChannels (node, 17, 2) && ! setChannels (node, 2, 0));
        node.setRateAndBufferSizeDetails (48000.0, 64);   // as the graph does, for addChannels()
        node.prepareToPlay (48000.0, 64);
        check ("with no set, silent", peak (play (node, Signal (6, noise (1000, 9)), 1000)) == 0.0f);

        node.setFile (set);
        settle (node);
        check ("loaded, with a row for each IR", node.getInfo().status == Status::loaded && node.getInfo().rows.size() == 5 && ! node.needsMoreChannels());

        auto out = play (node, impulse (0), 12000);
        check ("an IR is as it is in its file, from the first sample", difference (out[0], a) < 2.0e-6f);
        std::vector<float> sum (9100, 0.0f);
        for (size_t n = 0; n < sub.size(); ++n) sum[n + 100] += 0.5f * sub[n];
        for (size_t n = 0; n < b.size(); ++n)   sum[n] += b[n];
        check ("two to the same output add up, one with its gain and delay", difference (out[5], sum) < 2.0e-6f);
        check ("the other outputs are silent", peak (out[1]) + peak (out[2]) + peak (out[3]) + peak (out[4]) + peak (out[6]) == 0.0f);

        out = play (node, impulse (1), 12000);
        check ("offset and length", difference (out[5], std::vector<float> (b.begin() + 50, b.begin() + 250)) < 2.0e-6f);
        out = play (node, impulse (5), 12000, 37);
        check ("a direct path", difference (out[6], { 1.0f }) < 1.0e-6f && peak (out[0]) < 1.0e-6f);

        Signal bad (6, noise (500, 4));
        bad[0][10] = std::numeric_limits<float>::quiet_NaN();
        play (node, bad, 500);
        play (node, {}, 24000);
        check ("a sample that isn't a number doesn't stay", peak (play (node, {}, 1000)) < 1.0e-6f);

        std::printf ("Bypass\n");
        node.getBypassParam().set (1.0f);
        play (node, {}, 2000);
        out = play (node, impulse (2), 500);
        check ("each input to the output with its number, the seventh silent", difference (out[2], { 1.0f }) == 0.0f && peak (out[0]) == 0.0f && peak (out[6]) == 0.0f);
        node.getBypassParam().set (0.0f);
        play (node, {}, 2000);
        check ("and back", difference (play (node, impulse (0), 12000)[0], a) < 2.0e-6f);

        std::printf ("Channels\n");
        setChannels (node, 2, 2);
        node.prepareToPlay (48000.0, 64);
        check ("too few: silent, and says so", node.needsMoreChannels() && peak (play (node, Signal (2, noise (1000, 9)), 1000)) == 0.0f);
        node.addChannels();
        check ("added, and it plays again", node.getTotalNumInputChannels() == 6 && node.getTotalNumOutputChannels() == 7
                                            && difference (play (node, impulse (0), 12000)[0], a) < 2.0e-6f);

        std::printf ("Another set\n");
        node.setFile (write ("other.conf", "/impulse/dirac 1 1 0.25 0"));
        node.waitUntilLoaded (10000);
        const auto constant = Signal (1, std::vector<float> (12000, 1.0f));
        out = play (node, constant, 12000);
        float jump = 0.0f;
        for (size_t n = 4001; n < 12000; ++n) jump = juce::jmax (jump, std::abs (out[0][n] - out[0][n - 1]));
        check ("once changed, only the new one", std::abs (out[0][11999] - 0.25f) < 1.0e-6f && peak (out[5]) < 10.0f && jump < 1.0e-3f);

        for (const auto& [name, text, expected] : std::vector<std::tuple<const char*, juce::String, juce::String>> {
                 { "a missing IR", "/impulse/dirac 1 1 1 0\n/impulse/read 1 2 1 0 0 0 1 gone.wav", "Line 2: file not found" },
                 { "an IR that isn't audio", "/impulse/read 1 2 1 0 0 0 1 set.conf", "Line 1: can't read" },
                 { "a channel it doesn't have", "/impulse/read 1 2 1 0 0 0 2 a.wav", "Line 1: a.wav has no channel 2" },
                 { "IRs that add up to far too much", "/impulse/dirac 1 2 900000 0\n/impulse/dirac 1 2 900000 0", "Line 2: the IR is far too loud" },
                 { "an offset past its end", "/impulse/read 1 2 1 0 6000 0 1 a.wav", "Line 1: the offset" } })
        {
            node.setFile (write ("bad.conf", text));
            settle (node);
            check (name, node.getInfo().status == Status::failed && node.getInfo().error.startsWith (expected)
                             && peak (play (node, Signal (6, noise (1000, 9)), 1000)) == 0.0f);
        }

        std::printf ("State\n");
        node.setFile (set);
        settle (node);
        juce::MemoryBlock state;
        node.getStateInformation (state);
        MatrixConvolverNode other;
        setChannels (other, 6, 7);
        other.setStateInformation (state.getData(), (int) state.getSize());
        other.prepareToPlay (48000.0, 64);
        settle (other);
        check ("restored before it's prepared", other.getFile() == set && difference (play (other, impulse (0), 12000)[0], a) < 2.0e-6f);

        play (other, Signal (1, noise (64, 5)), 64);
        other.setStateInformation (state.getData(), (int) state.getSize());
        other.waitUntilLoaded (10000);
        check ("the same set again plays on", peak (play (other, {}, 64)) > 0.0f);

        writeWav (folder.getChildFile ("a.wav"), { b }, 48000.0);
        other.setStateInformation (state.getData(), (int) state.getSize());
        settle (other);
        check ("an IR that's changed is read again", difference (play (other, impulse (0), 12000)[0], b) < 2.0e-6f);

        // Two scenes, switched there and back before the loader has looked
        const auto stateOf = [&] (const juce::File& f)
        {
            MatrixConvolverNode n;
            n.setFile (f);
            juce::MemoryBlock s;
            n.getStateInformation (s);
            return s;
        };
        const auto second = stateOf (folder.getChildFile ("other.conf"));
        bool isLoaded = true;
        for (int k = 0; k < 300; ++k)
        {
            other.setStateInformation (second.getData(), (int) second.getSize());
            other.setStateInformation (state.getData(), (int) state.getSize());
            isLoaded = isLoaded && other.waitUntilLoaded (10000) && other.getInfo().status == Status::loaded && other.getInfo().rows.size() == 5;
        }
        check ("switched quickly there and back, the window still shows the set", isLoaded);
        settle (other);

        MatrixConvolverNode fresh;
        fresh.setFile (write ("bad.conf", "/impulse/dirac 1 x 1 0"));
        fresh.waitUntilLoaded (10000);
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.1, false);
        fresh.setFile (set);
        fresh.waitUntilLoaded (10000);
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.1, false);
        check ("the first good set gives its channels, though a bad one came before",
               fresh.getTotalNumInputChannels() == 6 && fresh.getTotalNumOutputChannels() == 7);

        std::printf ("Sample rates\n");
        other.prepareToPlay (96000.0, 64);
        settle (other);
        check ("converted, and says so", juce::approximatelyEqual (other.getInfo().convertedFrom, 48000.0) && peak (play (other, impulse (0), 2000)) > 0.0f);
        other.prepareToPlay (44100.0, 64);
        other.prepareToPlay (48000.0, 64);
        settle (other);
        check ("there and back", difference (play (other, impulse (0), 12000)[0], b) < 2.0e-6f);
    }

    std::printf ("Cost\n");
    {
        // 7.1.4 with each speaker to the subwoofer too, 65536 taps, in 64-sample blocks at 48 kHz
        std::vector<ConvolutionDsp::Path> paths;
        for (int i = 0; i < 12; ++i)
        {
            paths.push_back ({ i, i, noise (65536, i) });
            if (i != 3)
                paths.push_back ({ i, 3, noise (65536, 50 + i) });
        }
        MatrixConvolverDsp::Player player;
        player.prepare (48000.0, 12, 12, 64);
        player.offer (std::make_unique<ConvolutionDsp::Engine> (paths, 12, 12, 48000.0));
        juce::AudioBuffer<float> buffer (12, 64);
        std::vector<double> times;
        for (int k = 0; k < 4000; ++k)
        {
            for (int ch = 0; ch < 12; ++ch)
                for (int n = 0; n < 64; ++n)
                    buffer.setSample (ch, n, 0.1f * std::sin (0.01f * (float) (n + ch + 64 * k)));
            const auto start = std::chrono::steady_clock::now();
            player.process (buffer.getArrayOfWritePointers(), 64);
            times.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - start).count());
        }
        std::sort (times.begin(), times.end());
        double total = 0.0;
        for (double t : times) total += t;
        std::printf ("        23 IRs of 65536: average %.0f us, 99th percentile %.0f us, worst %.0f us, of a 1333 us block (sanitized build)\n",
                     total / (double) times.size(), times[times.size() * 99 / 100], times.back());
    }

    folder.deleteRecursively();
    std::printf (failures == 0 ? "\nAll passed\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
