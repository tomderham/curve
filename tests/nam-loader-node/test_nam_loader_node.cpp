/*  The NAM Loader node: its parameters' text; playing the core's example models as NamModel plays
    them (with the 5 Hz DC blocker after), whatever the block sizes; Normalized and Calibrated
    output and Calibrate Input from the model's levels; the tone stack; the resampling latency at
    44.1 kHz; a missing or unreadable file passing the input through; stepping through a folder;
    its saved state (the path, not the file); bypass; a mono input; a slimmable model's Slim; and
    the dip when the model changes.

    Built against Curve's own NamLoaderNode.cpp and NamModel.cpp (see run.sh). NamModel itself was
    checked against the core directly: at 48 kHz, the same samples.
*/

#include "../../Source/Plugins/NamLoaderNode.h"
#include "../../Source/Plugins/FileTree.h"
#include <limits>
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* NamLoaderNode::createEditor() { return nullptr; }
juce::PropertiesFile* getUserSettings() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void pump (int ms = 30)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

/** A guitar-ish test signal: a decaying 110 Hz tone with harmonics, at the level given. */
static std::vector<float> signal (int length, double rate, float level = 0.3f)
{
    std::vector<float> v ((size_t) length);
    for (int i = 0; i < length; ++i)
    {
        const double t = i / rate;
        const double x = std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * t)
                       + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t)
                       + 0.25 * std::sin (2.0 * juce::MathConstants<double>::pi * 330.0 * t);
        v[(size_t) i] = (float) (level * x / 1.75 * std::exp (-t * 2.0));
    }
    return v;
}

/** Runs `seconds` of silence through it (letting a new model dip in), then `input` (on both sides,
    or the left alone), in blocks of `block`, and returns what comes out. */
static juce::AudioBuffer<float> run (NamLoaderNode& node, const std::vector<float>& input, int block, double rate,
                                     double seconds = 0.5, bool both = true)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, block);
    for (int i = 0; i < (int) (seconds * rate / block) + 1; ++i)
    {
        buffer.clear();
        node.processBlock (buffer, midi);
    }

    const int length = (int) input.size();
    juce::AudioBuffer<float> result (2, length);
    for (int start = 0; start < length; start += block)
    {
        const int n = juce::jmin (block, length - start);
        juce::AudioBuffer<float> piece (2, n);
        piece.clear();
        piece.copyFrom (0, 0, input.data() + start, n);
        if (both)
            piece.copyFrom (1, 0, input.data() + start, n);
        node.processBlock (piece, midi);
        for (int ch = 0; ch < 2; ++ch)
            result.copyFrom (ch, start, piece, ch, 0, n);
    }
    return result;
}

/** What NamModel makes of the input at 48 kHz after the same silence, with the DC blocker after. */
static std::vector<float> reference (const juce::File& file, const std::vector<float>& input, double gainIn, double gainOut,
                                     double seconds = 0.5)
{
    std::string error;
    auto model = NamDsp::Model::load (file.getFullPathName().toStdString(), 48000.0, 64, 0.0, error);
    if (model == nullptr)
        return {};

    // The blocker through the silence too: a model can put out a constant for it
    NamDsp::DcBlocker dc;
    dc.prepare (48000.0);
    std::vector<double> in (64), out0 (64), out1 (64);
    double* outs[2] = { out0.data(), out1.data() };
    for (int i = 0; i < (int) (seconds * 48000.0 / 64.0) + 1; ++i)
    {
        std::fill (in.begin(), in.end(), 0.0);
        model->process (in.data(), outs, 64);
        dc.process (out0.data(), 64);
    }

    std::vector<float> result (input.size());
    for (size_t start = 0; start < input.size(); start += 64)
    {
        const int n = (int) std::min<size_t> (64, input.size() - start);
        for (int i = 0; i < n; ++i)
            in[(size_t) i] = gainIn * input[start + (size_t) i];
        model->process (in.data(), outs, n);
        dc.process (out0.data(), n);
        for (int i = 0; i < n; ++i)
            result[start + (size_t) i] = (float) (gainOut * out0[(size_t) i]);
    }
    return result;
}

static double rms (const float* x, int n)
{
    double sum = 0.0;
    for (int i = 0; i < n; ++i)
        sum += (double) x[i] * x[i];
    return std::sqrt (sum / juce::jmax (1, n));
}

static float maxDifference (const juce::AudioBuffer<float>& b, int ch, const std::vector<float>& v)
{
    if (v.size() != (size_t) b.getNumSamples())
        return 1.0e9f;
    float worst = 0.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
        worst = juce::jmax (worst, std::abs (b.getSample (ch, i) - v[(size_t) i]));
    return worst;
}

static float peak (const std::vector<float>& v)
{
    float p = 0.0f;
    for (auto x : v)
        p = juce::jmax (p, std::abs (x));
    return p;
}

static NamLoaderNode& raw (NamLoaderNode& node)
{
    node.getOutputModeParameter().set ((float) NamLoaderNode::OutputMode::raw);
    return node;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;

    const juce::File models (argc > 1 ? juce::String (argv[1]) : juce::String());
    const auto wavenet = models.getChildFile ("wavenet.nam");
    const auto lstm = models.getChildFile ("lstm.nam");
    const auto slimmable = models.getChildFile ("slimmable_container.nam");
    if (! wavenet.existsAsFile() || ! lstm.existsAsFile() || ! slimmable.existsAsFile())
    {
        std::printf ("FAILED the core's example models aren't in %s\n", models.getFullPathName().toRawUTF8());
        return 1;
    }

    const auto folder = juce::File::createTempFile ("nam-loader-test");
    folder.createDirectory();
    const auto input = signal (9600, 48000.0);

    std::printf ("Text and defaults\n");
    {
        NamLoaderNode node;
        auto& in = node.getInputParameter();
        check ("Input shows 0.0 dB, and +3.0 dB", in.getText (in.getValue(), 16) == "0.0 dB" && in.getText (in.getRange().convertTo0to1 (3.0f), 16) == "+3.0 dB");
        auto& slim = node.getSlimParameter();
        check ("Slim shows 100%, the whole model", slim.getText (slim.getValue(), 16) == "100%");
        check ("the tone stack flat at 5", node.getBassParameter().get() == 5.0f && node.getMiddleParameter().get() == 5.0f && node.getTrebleParameter().get() == 5.0f);
        check ("Output Mode Normalized", node.getOutputModeParameter().getIndex() == (int) NamLoaderNode::OutputMode::normalized
                                          && node.getOutputModeParameter().getText (node.getOutputModeParameter().getValue(), 16) == "Normalized");
        check ("no file: nothing to show", node.getInfo().status == NamLoaderNode::Info::Status::none);
        check ("only .nam files open", ! NamLoaderNode::canOpen (folder) && NamLoaderNode::canOpen (wavenet));
    }

    std::printf ("Not prepared, and no model\n");
    {
        NamLoaderNode node;
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (2, 64);
        buffer.clear();
        buffer.setSample (0, 0, 1.0f);
        node.processBlock (buffer, midi);
        check ("before prepareToPlay(): the input passes through", buffer.getSample (0, 0) == 1.0f);

        node.prepareToPlay (48000.0, 64);
        const auto out = run (node, input, 64, 48000.0);
        check ("no model: the input passes through", maxDifference (out, 0, input) == 0.0f && maxDifference (out, 1, input) == 0.0f);
        check ("no latency", node.getLatencySamples() == 0);
    }

    std::printf ("A WaveNet model at 48 kHz\n");
    {
        NamLoaderNode node;
        raw (node);
        node.prepareToPlay (48000.0, 64);
        node.setFile (wavenet);
        check ("loads", node.waitUntilLoaded (10000));
        const auto info = node.getInfo();
        check ("it says: WaveNet, mono, 48 kHz, its levels", info.status == NamLoaderNode::Info::Status::loaded && info.model.architecture == "WaveNet"
                                                             && info.model.outputs == 1 && info.model.sampleRate == 48000.0 && ! info.model.slimmable
                                                             && info.model.loudness.has_value() && info.model.inputLevel.has_value()
                                                             && info.model.outputLevel.has_value());

        const auto expected = reference (wavenet, input, 1.0, 1.0);
        const auto out = run (node, input, 64, 48000.0);
        std::printf ("        largest difference %g (peak %g)\n", (double) maxDifference (out, 0, expected), (double) peak (expected));
        check ("plays it as NamModel does", peak (expected) > 1.0e-3f && maxDifference (out, 0, expected) < 1.0e-5f);
        check ("on both sides", maxDifference (out, 1, expected) < 1.0e-5f);
        check ("no latency at its own rate", node.getLatencySamples() == 0);

        // Normalized: to -18 dB from its loudness
        node.getOutputModeParameter().set ((float) NamLoaderNode::OutputMode::normalized);
        const double normalize = juce::Decibels::decibelsToGain (NamDsp::normalizedLoudness - *info.model.loudness);
        const auto normalized = run (node, input, 64, 48000.0);
        check ("Normalized: brought to -18 dB from its loudness", maxDifference (normalized, 0, reference (wavenet, input, 1.0, normalize)) < 1.0e-5f);

        // Calibrated: from its output level and the interface's (12 dBu, the default)
        node.getOutputModeParameter().set ((float) NamLoaderNode::OutputMode::calibrated);
        const double calibrate = juce::Decibels::decibelsToGain (*info.model.outputLevel - NamCalibration::defaultLevel);
        const auto calibrated = run (node, input, 64, 48000.0);
        check ("Calibrated: from its output level and the interface's", maxDifference (calibrated, 0, reference (wavenet, input, 1.0, calibrate)) < 1.0e-5f);

        // Calibrate Input: the interface's level against the model's, added to Input
        raw (node);
        NamCalibration::set (true, 15.0);
        const double inputGain = juce::Decibels::decibelsToGain (15.0 - *info.model.inputLevel + 2.0);
        node.getInputParameter().set (2.0f);
        const auto driven = run (node, input, 64, 48000.0);
        check ("Calibrate Input: Input plus the interface's level against the model's", maxDifference (driven, 0, reference (wavenet, input, inputGain, 1.0)) < 1.0e-5f);
        NamCalibration::set (false, NamCalibration::defaultLevel);
        node.getInputParameter().set (0.0f);

        // Other block sizes: the same, prepared for 64 or not
        const auto big = run (node, input, 1000, 48000.0);
        const auto odd = run (node, input, 37, 48000.0);
        check ("in blocks larger than prepared: the same", maxDifference (big, 0, expected) < 1.0e-5f);
        check ("in odd blocks: the same", maxDifference (odd, 0, expected) < 1.0e-5f);

        // The tone stack: off at 5, something at 10
        node.getBassParameter().set (10.0f);
        const auto boomy = run (node, input, 64, 48000.0);
        check ("Bass up: louder", rms (boomy.getReadPointer (0), boomy.getNumSamples()) > 1.5 * rms (out.getReadPointer (0), out.getNumSamples()));
        node.getBassParameter().set (5.0f);
        check ("back at 5: as it was", maxDifference (run (node, input, 64, 48000.0), 0, expected) < 1.0e-5f);

        // Bypass: the input
        node.getBypassParam().set (1.0f);
        const auto bypassed = run (node, input, 64, 48000.0);
        check ("bypassed: the input", maxDifference (bypassed, 0, input) == 0.0f);
        node.getBypassParam().set (0.0f);
        check ("on again: the model", maxDifference (run (node, input, 64, 48000.0), 0, expected) < 1.0e-5f);
    }

    std::printf ("An LSTM model, and a mono input\n");
    {
        NamLoaderNode node;
        raw (node);
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check ("takes a mono input", node.setBusesLayout (layout));
        node.prepareToPlay (48000.0, 64);
        node.setFile (lstm);
        check ("loads", node.waitUntilLoaded (10000));
        const auto expected = reference (lstm, input, 1.0, 1.0);
        const auto out = run (node, input, 64, 48000.0, 0.5, false);
        check ("plays it, on both sides", peak (expected) > 1.0e-3f && maxDifference (out, 0, expected) < 1.0e-5f && maxDifference (out, 1, expected) < 1.0e-5f);

        juce::MidiBuffer midi;
        juce::AudioBuffer<float> bad (2, 64);
        bad.clear();
        bad.setSample (0, 5, std::numeric_limits<float>::quiet_NaN());
        bad.setSample (0, 9, std::numeric_limits<float>::infinity());
        node.processBlock (bad, midi);
        const auto after = run (node, input, 64, 48000.0, 0.5, false);
        const double level = rms (after.getReadPointer (0), after.getNumSamples());
        check ("plays on after a NaN and an infinity", std::isfinite (level) && level > 1.0e-3);
    }

    std::printf ("One wire to a stereo input, and a mono output\n");
    {
        const auto expected = reference (wavenet, input, 1.0, 1.0);
        NamLoaderNode node;
        raw (node);
        node.prepareToPlay (48000.0, 64);
        node.setFile (wavenet);
        node.waitUntilLoaded (10000);
        node.setSingleInput (0);
        const auto one = run (node, input, 64, 48000.0, 0.5, false);
        check ("one wire reaches the model at full level", peak (expected) > 1.0e-3f && maxDifference (one, 0, expected) < 1.0e-5f && maxDifference (one, 1, expected) < 1.0e-5f);

        NamLoaderNode mono;
        raw (mono);
        check ("takes a mono output", mono.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::mono() } }));
        mono.prepareToPlay (48000.0, 64);
        mono.setFile (wavenet);
        mono.waitUntilLoaded (10000);
        const auto out = run (mono, input, 64, 48000.0, 0.5, false);
        check ("at the same level", maxDifference (out, 0, expected) < 1.0e-5f);

        // A buffer with only the one channel
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (1, 64);
        float worst = 0.0f;
        for (int b = 0; b < 100; ++b)
        {
            for (int n = 0; n < 64; ++n)
                buffer.setSample (0, n, 0.2f * std::sin ((float) (b * 64 + n) * 0.05f));
            mono.processBlock (buffer, midi);
            worst = juce::jmax (worst, buffer.getMagnitude (0, 64));
        }
        check ("plays with one channel", worst > 1.0e-3f && std::isfinite (worst));
    }

    std::printf ("A stereo input\n");
    {
        NamLoaderNode node;
        raw (node);
        node.prepareToPlay (48000.0, 64);
        node.setFile (wavenet);
        node.waitUntilLoaded (10000);
        const auto half = run (node, input, 64, 48000.0, 0.5, false);
        std::vector<float> halved (input.size());
        for (size_t i = 0; i < input.size(); ++i)
            halved[i] = 0.5f * input[i];
        check ("averaged: the left alone is played at half its level", maxDifference (half, 0, reference (wavenet, halved, 1.0, 1.0)) < 1.0e-5f);
    }

    std::printf ("At 44.1 kHz\n");
    {
        NamLoaderNode node;
        raw (node);
        node.prepareToPlay (44100.0, 128);
        check ("no file: no latency, as the input passes straight through", node.getLatencySamples() == 0);
        node.setFile (folder.getChildFile ("not there.nam"));
        node.waitUntilLoaded (5000);
        pump();
        node.prepareToPlay (44100.0, 128);
        check ("a missing file, prepared again: still none", node.getLatencySamples() == 0);
        node.setFile (wavenet);
        node.prepareToPlay (44100.0, 128);
        check ("a file loading: the resampling's latency (for 48 kHz, nearly every model's)", node.getLatencySamples() == 27);
        check ("loads", node.waitUntilLoaded (10000));
        pump();
        const auto info = node.getInfo();
        check ("it says: resampled from 44.1 kHz, 27 samples", info.hostRate == 44100.0 && info.latency == 27);
        const auto in441 = signal (8820, 44100.0);
        const auto out = run (node, in441, 128, 44100.0);
        const auto expected = reference (wavenet, signal (9600, 48000.0), 1.0, 1.0);
        const double a = rms (out.getReadPointer (0), out.getNumSamples()), b = rms (expected.data(), (int) expected.size());
        std::printf ("        rms %g against %g at 48 kHz\n", a, b);
        check ("plays it, about as loud as at 48 kHz", a > 0.9 * b && a < 1.1 * b);
        pump();
        check ("still 27 samples once it's playing", node.getLatencySamples() == 27);

        // Bypassed, as late as it says, so it stays lined up with parallel paths
        node.getBypassParam().set (1.0f);
        const auto bypassed = run (node, in441, 128, 44100.0);
        bool late = true;
        for (int i = 0; i < bypassed.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch)
                late = late && juce::exactlyEqual (bypassed.getSample (ch, i), i < 27 ? 0.0f : in441[(size_t) (i - 27)]);
        check ("bypassed: the input, 27 samples late", late);
    }

    std::printf ("Missing and unreadable files\n");
    {
        NamLoaderNode node;
        node.prepareToPlay (48000.0, 64);
        node.setFile (folder.getChildFile ("not there.nam"));
        node.waitUntilLoaded (5000);
        check ("missing: says so", node.getInfo().status == NamLoaderNode::Info::Status::missing);
        check ("and the input passes through", maxDifference (run (node, input, 64, 48000.0), 0, input) == 0.0f);

        // Prepared again as it was (any change to the graph): the same job, already done, so
        // nothing's coming, and it mustn't wait for something
        node.prepareToPlay (48000.0, 64);
        node.waitUntilLoaded (5000);
        check ("prepared again: still the input, not silence", maxDifference (run (node, input, 64, 48000.0), 0, input) == 0.0f);

        const auto junk = folder.getChildFile ("junk.nam");
        junk.replaceWithText ("not a model");
        node.setFile (junk);
        node.waitUntilLoaded (5000);
        check ("unreadable: says so, and why", node.getInfo().status == NamLoaderNode::Info::Status::unreadable && node.getInfo().error.isNotEmpty());
        check ("and the input passes through", maxDifference (run (node, input, 64, 48000.0), 0, input) == 0.0f);

        // Damaged: a rate that would ask for more memory than there is, and levels no model has
        const auto damaged = folder.getChildFile ("damaged.nam");
        auto json = juce::JSON::parse (wavenet);
        json.getDynamicObject()->setProperty ("sample_rate", 1.0e15);
        damaged.replaceWithText (juce::JSON::toString (json));
        node.setFile (damaged);
        node.waitUntilLoaded (10000);
        check ("an impossible sample rate: unreadable", node.getInfo().status == NamLoaderNode::Info::Status::unreadable);

        json.getDynamicObject()->setProperty ("sample_rate", 48000.0);
        for (const auto* name : { "loudness", "input_level_dbu", "output_level_dbu" })
            json["metadata"].getDynamicObject()->setProperty (name, -1.0e9);
        const auto levels = folder.getChildFile ("levels.nam");
        levels.replaceWithText (juce::JSON::toString (json));
        node.setFile (levels);
        node.waitUntilLoaded (10000);
        const auto model = node.getInfo().model;
        const auto played = run (node, input, 64, 48000.0);
        bool finite = true;
        for (int n = 0; n < played.getNumSamples(); ++n)
            finite = finite && std::isfinite (played.getSample (0, n));
        check ("impossible levels: left out, and it plays", node.getInfo().status == NamLoaderNode::Info::Status::loaded && ! model.loudness.has_value()
                                                             && ! model.inputLevel.has_value() && ! model.outputLevel.has_value() && finite);

        damaged.deleteFile();
        levels.deleteFile();

        // From a model to one that can't be read: the model goes, and the input passes through
        node.setFile (wavenet);
        node.waitUntilLoaded (10000);
        run (node, input, 64, 48000.0);
        node.setFile (junk);
        node.waitUntilLoaded (5000);
        check ("from a model to a file that can't be read: the input", maxDifference (run (node, input, 64, 48000.0), 0, input) == 0.0f);
    }

    std::printf ("The dip when the model changes\n");
    {
        NamLoaderNode node;
        raw (node);
        node.prepareToPlay (48000.0, 64);
        node.setFile (wavenet);
        node.waitUntilLoaded (10000);
        run (node, input, 64, 48000.0);

        // A steady tone through it, then another model: the sound dips to silence and back
        std::vector<float> tone (48000);
        for (size_t i = 0; i < tone.size(); ++i)
            tone[i] = 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (double) i / 48000.0);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> block (2, 64);
        std::vector<float> out;
        bool changed = false;
        for (size_t start = 0; start + 64 <= tone.size(); start += 64)
        {
            if (start == 4800)
            {
                node.setFile (lstm);
                node.waitUntilLoaded (10000);
                changed = true;
            }
            block.copyFrom (0, 0, tone.data() + start, 64);
            block.copyFrom (1, 0, tone.data() + start, 64);
            node.processBlock (block, midi);
            out.insert (out.end(), block.getReadPointer (0), block.getReadPointer (0) + 64);
        }
        int quiet = 0;
        for (size_t i = 4800; i < 4800 + 2400 && i < out.size(); ++i)
            quiet += std::abs (out[i]) < 1.0e-6f ? 1 : 0;
        check ("changed", changed && node.getInfo().status == NamLoaderNode::Info::Status::loaded);
        check ("dips to silence as it changes", quiet > 0);
        bool smooth = true;
        for (size_t i = 4801; i < 4800 + 2400 && i < out.size(); ++i)
            smooth = smooth && std::abs (out[i] - out[i - 1]) < 0.1f;
        check ("without a click", smooth);
    }

    std::printf ("A slimmable model\n");
    {
        NamLoaderNode node;
        raw (node);
        node.prepareToPlay (48000.0, 64);
        node.setFile (slimmable);
        check ("loads", node.waitUntilLoaded (10000));
        check ("it says it's slimmable", node.getInfo().model.slimmable);
        const auto full = run (node, input, 64, 48000.0);

        node.getSlimParameter().set (0.0f);
        pump();
        check ("Slim loads it again", node.waitUntilLoaded (10000));
        const auto small = run (node, input, 64, 48000.0);
        float difference = 0.0f;
        for (int i = 0; i < full.getNumSamples(); ++i)
            difference = juce::jmax (difference, std::abs (full.getSample (0, i) - small.getSample (0, i)));
        check ("and it sounds otherwise", difference > 1.0e-4f);
    }

    std::printf ("Stepping through a folder\n");
    {
        for (auto name : { "b.nam", "a.nam", "b 10.nam", "b 9.nam", "c.nam" })
            wavenet.copyFileTo (folder.getChildFile (name));
        folder.getChildFile ("notes.txt").replaceWithText ("x");
        folder.getChildFile ("._a.nam").replaceWithText ("x");
        folder.getChildFile ("junk.nam").deleteFile();

        juce::StringArray names;
        for (const auto& f : NamLoaderNode::listModels (folder))
            names.add (f.getFileName());
        check ("lists the models by name, numbers in order, without other files", names.joinIntoString (",") == "a.nam,b.nam,b 9.nam,b 10.nam,c.nam");

        NamLoaderNode node;
        node.setFile (folder.getChildFile ("b 10.nam"));
        node.step (1);
        check ("next", node.getFile().getFileName() == "c.nam");
        node.step (1);
        check ("next, round to the start", node.getFile().getFileName() == "a.nam");

        // As parameters, for MIDI: a press steps once, and goes back off
        node.getPreviousParameter().setValueNotifyingHost (1.0f);
        pump();
        check ("Previous Model, round to the end", node.getFile().getFileName() == "c.nam");
        check ("and back off", ! node.getPreviousParameter().isOn());
        node.waitUntilLoaded (10000);
    }

    std::printf ("Subfolders\n");
    {
        // amps/Amp 10/x.nam, amps/Amp 9/y.nam, amps/z.nam, pedals/.hidden/h.nam, empty/, top.nam
        const auto tree = folder.getChildFile ("tree");
        for (auto path : { "amps/Amp 10/x.nam", "amps/Amp 9/y.nam", "amps/z.nam", "pedals/.hidden/h.nam", "top.nam" })
        {
            tree.getChildFile (path).getParentDirectory().createDirectory();
            wavenet.copyFileTo (tree.getChildFile (path));
        }
        tree.getChildFile ("empty").createDirectory();
        tree.getChildFile ("amps/notes.txt").replaceWithText ("x");

        const auto scanned = FileTree::scan (tree, NamLoaderNode::fileWildcard);
        juce::StringArray names;
        for (const auto& f : scanned.folders)
            names.add (f.folder.getFileName());
        check ("subfolders with models, by name; none empty or hidden", names.joinIntoString (",") == "amps");
        check ("their subfolders, numbers in order", scanned.folders[0].folders.size() == 2
                                                     && scanned.folders[0].folders[0].folder.getFileName() == "Amp 9"
                                                     && scanned.folders[0].files.size() == 1);
        check ("the top folder's own models", scanned.files.size() == 1 && scanned.files[0].getFileName() == "top.nam");
        check ("first: down the first subfolders", scanned.first() == tree.getChildFile ("amps/Amp 9/y.nam"));
        check ("last: the top folder's last model", scanned.last() == tree.getChildFile ("top.nam"));
        check ("an empty folder: nothing", FileTree::scan (tree.getChildFile ("empty"), NamLoaderNode::fileWildcard).isEmpty());

        // Packs nest deeply, names have accents, extensions are in capitals, and a link can lead back up
        auto deep = tree.getChildFile ("empty");
        for (int i = 0; i < 12; ++i)
            deep = deep.getChildFile ("level " + juce::String (i));
        deep.createDirectory();
        const auto accented = deep.getChildFile (juce::String::fromUTF8 ("Pr\xc3\xa9" "amp.NAM"));
        wavenet.copyFileTo (accented);
        const auto nested = FileTree::scan (tree.getChildFile ("empty"), NamLoaderNode::fileWildcard);
        check ("twelve folders down, by the name it was saved with", nested.first() == accented && nested.last() == accented);
        tree.createSymbolicLink (deep.getChildFile ("back up"), true);
        const auto looped = FileTree::scan (tree, NamLoaderNode::fileWildcard);
        check ("a link back up isn't followed round", looped.folders.size() == 2 && looped.folders[1].last() == accented);
        check ("stopped at once: nothing", FileTree::scan (tree, NamLoaderNode::fileWildcard, [] { return true; }).isEmpty());

        check ("the list starts at the chosen folder for a file in it", FileTree::root (tree.getChildFile ("amps/Amp 9/y.nam"), tree) == tree);
        check ("at the file's own folder for one elsewhere", FileTree::root (wavenet, tree) == models);
        check ("at the chosen folder with none", FileTree::root ({}, tree) == tree);

        NamLoaderNode node;
        node.setFile (tree.getChildFile ("amps/Amp 9/y.nam"));
        node.step (1);
        check ("stepping stays in the file's folder", node.getFile() == tree.getChildFile ("amps/Amp 9/y.nam"));
        node.waitUntilLoaded (10000);
    }

    std::printf ("Saved state\n");
    {
        NamLoaderNode node;
        node.setFile (folder.getChildFile ("c.nam"));
        node.getInputParameter().set (4.5f);
        node.getBassParameter().set (7.0f);
        node.getOutputParameter().set (-6.0f);
        node.getSlimParameter().set (0.5f);
        node.getOutputModeParameter().set ((float) NamLoaderNode::OutputMode::calibrated);
        juce::MemoryBlock state;
        node.getStateInformation (state);

        NamLoaderNode other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        check ("the file's path", other.getFile() == folder.getChildFile ("c.nam"));
        check ("Input, Bass, Output, Slim, Output Mode", std::abs (other.getInputParameter().get() - 4.5f) < 1.0e-3f && std::abs (other.getBassParameter().get() - 7.0f) < 1.0e-3f
                                                         && std::abs (other.getOutputParameter().get() + 6.0f) < 1.0e-3f && std::abs (other.getSlimParameter().get() - 0.5f) < 1.0e-3f
                                                         && other.getOutputModeParameter().getIndex() == (int) NamLoaderNode::OutputMode::calibrated);
        check ("only the path: no model in it", state.getSize() < 1000);
        node.waitUntilLoaded (10000);
        other.waitUntilLoaded (10000);

        juce::XmlElement xml ("NAM_LOADER_SETTINGS");
        xml.setAttribute ("file", folder.getChildFile ("not there.nam").getFullPathName());
        juce::MemoryBlock missingState;
        juce::AudioProcessor::copyXmlToBinary (xml, missingState);
        NamLoaderNode missing;
        missing.setStateInformation (missingState.getData(), (int) missingState.getSize());
        check ("a missing file's path is kept", missing.getFile() == folder.getChildFile ("not there.nam"));
        missing.waitUntilLoaded (5000);
    }

    std::printf ("Presets\n");
    {
        const auto presetFolder = folder.getChildFile ("presets");
        const auto a = folder.getChildFile ("a.nam"), b = folder.getChildFile ("c.nam");
        NamLoaderNode node;
        auto& presets = node.getEffectPresets();
        presets.setUserFolder (presetFolder);
        node.setFile (a);
        node.getBassParameter().set (7.0f);
        check ("saved", presets.saveUser ("Mine"));

        node.setCurrentProgram (0);
        check ("Default: the controls back, the file left as it is", std::abs (node.getBassParameter().get() - 5.0f) < 0.01f && node.getFile() == a);
        node.setFile (b);
        check ("another file isn't a change to Default", presets.getCurrentName() == "Default" && ! presets.isModified());

        node.getBypassParam().set (1.0f);
        check ("a user preset loads its file and controls", presets.loadUser ("Mine") && node.getFile() == a
                                                             && std::abs (node.getBassParameter().get() - 7.0f) < 0.01f && ! presets.isModified());
        check ("Bypass left as it was", node.getBypassParam().isOn());
        node.setFile (a);
        check ("the same file again isn't a change", ! presets.isModified());
        node.setFile (b);
        check ("another file is", presets.isModified());

        juce::MemoryBlock state;
        node.getStateInformation (state);
        NamLoaderNode other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        check ("restored: the file, the preset's name, and that it's changed", other.getFile() == b && other.getEffectPresets().isCurrentUser ("Mine")
                                                                               && other.getEffectPresets().isModified());
        node.waitUntilLoaded (10000);
        other.waitUntilLoaded (10000);
    }

    pump();
    folder.deleteRecursively();
    std::printf (failures == 0 ? "\nAll passed\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
