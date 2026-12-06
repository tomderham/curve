/*  The Audio Recorder's Normalize option: a recording saved in each format with its loudest sample
    at -1 dBFS, turned down as well as up, with silence and NaN left alone; the take kept, not
    normalized, when a job is stopped or never runs; leftovers from a crash recovered; names kept for
    recordings still being normalized; and the node, recording to a temporary file and normalizing
    it once it stops. Then dither, for 16 and 24-bit: TPDF that keeps what's below half a step and
    makes a steady noise, and leaves silence at exactly zero, recorded straight or normalized.

    Built against Curve's own RecordingNormalizer.cpp and AudioRecorderNode.cpp (see run.sh), with a
    settings file of its own, so recordings go to a folder of its own.
*/

#include "../../Source/Plugins/AudioRecorderNode.h"
#include <algorithm>
#include <cstdio>

juce::AudioProcessorEditor* AudioRecorderNode::createEditor() { return nullptr; }

static std::unique_ptr<juce::PropertiesFile> settings;
juce::PropertiesFile* getUserSettings() { return settings.get(); }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static const float target = juce::Decibels::decibelsToGain (-1.0f);

//==============================================================================
// A temporary file as the recorder writes one: 32-bit float WAV, a sine at these levels per channel
static void writeTemporary (const juce::File& file, std::vector<float> levels, int numSamples, bool withNaN = false)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    auto writer = RecordingFormat::temporary().createWriter (stream, rate, (int) levels.size());

    juce::AudioBuffer<float> buffer ((int) levels.size(), numSamples);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < numSamples; ++i)
            buffer.setSample (ch, i, levels[(size_t) ch] * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 441.0 * i / rate));

    if (withNaN)
        buffer.setSample (0, numSamples / 2, std::numeric_limits<float>::quiet_NaN());

    writer->writeFromAudioSampleBuffer (buffer, 0, numSamples);
}

struct Levels
{
    std::vector<float> peaks;
    bool finite = true;
    juce::int64 length = 0;
    double sampleRate = 0.0;
    int bits = 0;
};

static Levels readLevels (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    Levels levels;

    if (reader == nullptr)
        return levels;

    juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);

    levels.length = reader->lengthInSamples;
    levels.sampleRate = reader->sampleRate;
    levels.bits = (int) reader->bitsPerSample;

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        levels.peaks.push_back (buffer.getMagnitude (ch, 0, buffer.getNumSamples()));

        for (int i = 0; i < buffer.getNumSamples(); ++i)
            levels.finite = levels.finite && std::isfinite (buffer.getSample (ch, i));
    }

    return levels;
}

static bool near (float a, float b, float tolerance) { return std::abs (a - b) <= tolerance; }

// Until its jobs are done and what they did is delivered
static void waitFor (RecordingNormalizer& normalizer)
{
    for (int i = 0; i < 3000 && normalizer.isBusy(); ++i)
        juce::Thread::sleep (10);

    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
}

//==============================================================================
static void testFormats (const juce::File& folder)
{
    using F = AudioRecorderNode::Format;

    for (auto f : { F::wav16, F::wav24, F::wav32Float, F::flac16, F::flac24, F::aiff24 })
    {
        const auto format = AudioRecorderNode::getRecordingFormat (f);
        const auto name = AudioRecorderNode::getFormatNames()[(int) f];
        const auto final = folder.getChildFile ("Take" + format.getExtension());
        const auto temporary = RecordingNormalizer::getTemporaryFile (final);
        writeTemporary (temporary, { 0.25f, 0.125f }, 48000);

        RecordingNormalizer normalizer;
        RecordingNormalizer::Result result;
        auto progress = std::make_shared<RecordingNormalizer::Progress>();
        normalizer.add ({ temporary, final, format, 0.25f, progress, [&] (const auto& r) { result = r; } });
        waitFor (normalizer);

        const auto levels = readLevels (final);
        const auto quantum = format.isFloat ? 1.0e-6f : 2.0f / (float) (1 << (format.bits - 1));

        check ((name + ": normalized, to the final file").toRawUTF8(), result.normalized && result.file == final && result.error.isEmpty());
        check ((name + ": loudest sample at -1 dBFS").toRawUTF8(), levels.peaks.size() == 2 && near (levels.peaks[0], target, quantum));
        check ((name + ": channels keep their balance").toRawUTF8(), levels.peaks.size() == 2 && near (levels.peaks[1], target * 0.5f, quantum));
        check ((name + ": every sample, at its rate and depth").toRawUTF8(), levels.length == 48000 && levels.sampleRate == rate && levels.bits == format.bits);
        check ((name + ": temporary file deleted").toRawUTF8(), ! temporary.exists());
        check ((name + ": progress reaches the end").toRawUTF8(), progress->finished && near (progress->fraction, 1.0f, 1.0e-6f));

        final.deleteFile();
    }
}

static void testLevels (const juce::File& folder)
{
    const auto format = AudioRecorderNode::getRecordingFormat (AudioRecorderNode::Format::wav16);

    // Over 0 dBFS, as only the float temporary file can hold: turned down, not clipped
    {
        const auto final = folder.getChildFile ("Loud.wav");
        const auto temporary = RecordingNormalizer::getTemporaryFile (final);
        writeTemporary (temporary, { 2.0f }, 4800);

        RecordingNormalizer normalizer;
        normalizer.add ({ temporary, final, format, 2.0f, nullptr, nullptr });
        waitFor (normalizer);

        const auto levels = readLevels (final);
        check ("over 0 dBFS: turned down to -1 dBFS, not clipped", ! levels.peaks.empty() && near (levels.peaks[0], target, 1.0e-4f));
        final.deleteFile();
    }

    check ("silence isn't turned up", RecordingNormalizer::getGain (0.0f) == 1.0f
                                      && RecordingNormalizer::getGain (juce::Decibels::decibelsToGain (-120.0f)) == 1.0f);
    check ("a quiet take is", near (RecordingNormalizer::getGain (juce::Decibels::decibelsToGain (-60.0f)), 1000.0f * target, 0.01f));
    check ("a bad peak isn't used", RecordingNormalizer::getGain (std::numeric_limits<float>::infinity()) == 1.0f
                                    && RecordingNormalizer::getGain (std::numeric_limits<float>::quiet_NaN()) == 1.0f);

    // NaN in what was recorded: written as silence, the rest normalized
    {
        const auto final = folder.getChildFile ("NaN.wav");
        const auto temporary = RecordingNormalizer::getTemporaryFile (final);
        writeTemporary (temporary, { 0.5f }, 4800, true);

        RecordingNormalizer normalizer;
        normalizer.add ({ temporary, final, format, 0.5f, nullptr, nullptr });
        waitFor (normalizer);

        const auto levels = readLevels (final);
        check ("NaN: written as silence, the rest normalized", levels.finite && ! levels.peaks.empty() && near (levels.peaks[0], target, 1.0e-4f));
        final.deleteFile();
    }
}

// Curve quitting with one job part way and one waiting: both kept as they were recorded
static void testStopped (const juce::File& folder)
{
    const auto format = AudioRecorderNode::getRecordingFormat (AudioRecorderNode::Format::flac24);
    const juce::File finals[] = { folder.getChildFile ("Long 1.flac"), folder.getChildFile ("Long 2.flac") };
    std::vector<RecordingNormalizer::Result> results;

    for (const auto& final : finals)
        writeTemporary (RecordingNormalizer::getTemporaryFile (final), { 0.5f, 0.5f }, (int) rate * 120);

    {
        RecordingNormalizer normalizer;
        normalizer.quitWaitMs = 0;

        for (const auto& final : finals)
            normalizer.add ({ RecordingNormalizer::getTemporaryFile (final), final, format, 0.5f, nullptr,
                              [&] (const auto& r) { results.push_back (r); } });
    }

    check ("stopped: both reported, as Curve quits", results.size() == 2);

    // In either order: the waiting one's dropped while the running one stops
    for (const auto& final : finals)
    {
        const auto kept = folder.getChildFile (final.getFileNameWithoutExtension() + " (not normalized).wav");
        const auto result = std::find_if (results.begin(), results.end(), [&] (const auto& r) { return r.file == kept; });

        check ("stopped: kept as recorded, visible", result != results.end() && readLevels (kept).length == (juce::int64) rate * 120);
        check ("stopped: not normalized, and said why", result != results.end() && ! result->normalized && result->error.isNotEmpty());
        check ("stopped: no partial file left", ! final.exists());
        check ("stopped: no temporary file left", ! RecordingNormalizer::getTemporaryFile (final).exists());
        kept.deleteFile();
    }
}

static void testRecovery (const juce::File& folder)
{
    const auto empty = RecordingNormalizer::getTemporaryFile (folder.getChildFile ("Empty.wav"));
    const auto left = RecordingNormalizer::getTemporaryFile (folder.getChildFile ("Crashed 2.flac"));
    empty.create();
    writeTemporary (left, { 0.5f }, 4800);

    const auto kept = RecordingNormalizer::recoverLeftovers (folder);
    const auto expected = folder.getChildFile ("Crashed 2 (not normalized).wav");

    check ("recovery: an empty leftover is deleted", ! empty.exists());
    check ("recovery: another is kept, as recorded", kept.size() == 1 && kept[0] == expected && readLevels (expected).length == 4800);
    check ("recovery: nothing left hidden", folder.findChildFiles (juce::File::findFiles, false, RecordingNormalizer::getTemporaryFilePattern()).isEmpty());
    expected.deleteFile();
}

static void testNames (const juce::File& folder)
{
    AudioRecorderNode node;
    node.setFileName ("Verse");
    node.setFormat (AudioRecorderNode::Format::wav24);

    folder.getChildFile ("Verse 1.wav").create();
    const auto temporary = RecordingNormalizer::getTemporaryFile (folder.getChildFile ("Verse 2.flac"));
    temporary.create();
    check ("names: one being normalized is taken", node.getNextFile() == folder.getChildFile ("Verse 3.wav"));

    folder.getChildFile ("Verse 3 (not normalized).wav").create();
    check ("names: one that couldn't be normalized is counted", node.getNextFile() == folder.getChildFile ("Verse 4.wav"));

    for (auto name : { "Verse 1.wav", "Verse 3 (not normalized).wav" })
        folder.getChildFile (name).deleteFile();

    temporary.deleteFile();

    node.setFileName ({});
    const auto dated = node.getNextFile();
    RecordingNormalizer::getTemporaryFile (dated).create();
    const auto next = node.getNextFile();
    check ("names: a dated one being normalized is taken", next != dated && next.getFileName().startsWith (dated.getFileNameWithoutExtension()));
    RecordingNormalizer::getTemporaryFile (dated).deleteFile();
}

// Recorded by the node: to a temporary file, then normalized once it stops, and listed
static void testNode()
{
    juce::SharedResourcePointer<RecordingNormalizer> normalizer;
    juce::File final;
    float progressWhileRunning = -1.0f;

    {
        AudioRecorderNode node;
        node.setFileName ("Node");
        node.setFormat (AudioRecorderNode::Format::wav24);
        node.setNormalize (true);
        node.prepareToPlay (rate, 480);

        node.startRecording();
        const auto temporary = RecordingNormalizer::getTemporaryFile (node.getLastRecordedFile());
        check ("node: records to the temporary file", temporary.existsAsFile() && ! node.getLastRecordedFile().exists());

        juce::AudioBuffer<float> buffer (2, 480);
        juce::MidiBuffer midi;

        for (int block = 0; block < 200; ++block)
        {
            for (int i = 0; i < 480; ++i)
            {
                const auto s = 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 441.0 * (block * 480 + i) / rate);
                buffer.setSample (0, i, s);
                buffer.setSample (1, i, s * 0.5f);
            }

            node.processBlock (buffer, midi);
            juce::Thread::sleep (1);
        }

        juce::Thread::sleep (50);
        node.stopRecording();
        final = node.getLastRecordedFile();
        progressWhileRunning = node.getNormalizeProgress();

        waitFor (*normalizer);
        check ("node: done, so no longer normalizing", node.getNormalizeProgress() < 0.0f && node.getWriteError().isEmpty());
        check ("node: temporary file deleted", ! temporary.exists());
    }

    const auto levels = readLevels (final);
    check ("node: normalizing as it stops", progressWhileRunning >= 0.0f);
    check ("node: saved in its format", final.hasFileExtension ("wav") && levels.bits == 24);
    check ("node: loudest sample at -1 dBFS", levels.peaks.size() == 2 && near (levels.peaks[0], target, 1.0e-5f)
                                              && near (levels.peaks[1], target * 0.5f, 1.0e-5f));
    check ("node: everything it heard", levels.length == 200 * 480);
    check ("node: listed as the last recording", AudioRecorderNode::getRecentRecordings()[0] == final);
    final.deleteFile();

    // The option's kept with the preset, and off in older ones
    AudioRecorderNode saved, restored, older;
    saved.setNormalize (true);
    juce::MemoryBlock state;
    saved.getStateInformation (state);
    restored.setStateInformation (state.getData(), (int) state.getSize());
    older.setNormalize (true);
    juce::MemoryBlock olderState;
    juce::AudioProcessor::copyXmlToBinary (juce::XmlElement ("RECORDER"), olderState);
    older.setStateInformation (olderState.getData(), (int) olderState.getSize());
    check ("state: Normalize kept with the preset, off in older ones", restored.getNormalize() && ! older.getNormalize());
}

//==============================================================================
// What JUCE's writer makes of it, per channel, in steps. The half step the dither adds only comes
// right as the writer rounds it down, so it's checked on what's written, not on the floats
static std::vector<std::vector<float>> written (const juce::AudioBuffer<float>& buffer, RecordingFormat format, const juce::File& folder)
{
    const auto file = folder.getChildFile ("Written" + format.getExtension());
    file.deleteFile();

    {
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
        auto writer = format.createWriter (stream, rate, buffer.getNumChannels());
        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    std::vector<std::vector<float>> steps;

    if (reader != nullptr)
    {
        juce::AudioBuffer<float> read ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&read, 0, read.getNumSamples(), 0, true, true);
        const auto scale = std::ldexp (1.0f, format.bits - 1);

        for (int ch = 0; ch < read.getNumChannels(); ++ch)
        {
            steps.emplace_back();

            for (int i = 0; i < read.getNumSamples(); ++i)
                steps.back().push_back (read.getSample (ch, i) * scale);
        }
    }

    reader.reset();
    file.deleteFile();
    return steps;
}

static juce::AudioBuffer<float> sine (float amplitude, int numSamples, int numChannels = 1)
{
    juce::AudioBuffer<float> buffer (numChannels, numSamples);

    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < numSamples; ++i)
            buffer.setSample (ch, i, amplitude * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 441.0 * i / rate));

    return buffer;
}

static bool allZero (const std::vector<float>& samples, size_t from, size_t to)
{
    for (auto i = from; i < juce::jmin (to, samples.size()); ++i)
        if (samples[i] != 0.0f)
            return false;

    return true;
}

// A sine through the dither and a writer: how much of it is written (1 if all), and the error's mean
// (the offset) and mean square (the noise), in steps
struct Statistics { double amplitude = 0.0, mean = 0.0, meanSquare = 0.0; };

static Statistics throughDither (float amplitudeInSteps, RecordingFormat format, const juce::File& folder)
{
    RecordingDither dither;
    dither.prepare (format.bits, format.isFloat, rate);

    const auto input = sine (amplitudeInSteps * dither.getStep(), (int) rate * 2);
    auto buffer = input;
    dither.process (buffer, 0, buffer.getNumSamples());
    const auto out = written (buffer, format, folder);
    Statistics stats;

    if (out.empty() || out[0].size() != (size_t) input.getNumSamples())
        return stats;

    double projection = 0.0, sum = 0.0, sumSquares = 0.0;

    for (int i = 0; i < input.getNumSamples(); ++i)
    {
        const auto x = (double) input.getSample (0, i) / dither.getStep();
        const auto e = out[0][(size_t) i] - x;
        projection += out[0][(size_t) i] * x;
        sum += e;
        sumSquares += e * e;
    }

    const auto n = (double) input.getNumSamples();
    stats.amplitude = 2.0 * projection / ((double) amplitudeInSteps * amplitudeInSteps * n); // Of the sine's: 1 if it's all there
    stats.mean = sum / n;
    stats.meanSquare = sumSquares / n;
    return stats;
}

static void testDither (const juce::File& folder)
{
    using F = AudioRecorderNode::Format;
    const auto wav16 = AudioRecorderNode::getRecordingFormat (F::wav16);
    const auto flac24 = AudioRecorderNode::getRecordingFormat (F::flac24);

    RecordingDither dither;
    dither.prepare (16, false, rate);
    const auto step = dither.getStep();
    check ("dither: one step of 16-bit, as JUCE scales it", step == 1.0f / 32768.0f);

    // Below half a step, rounding alone loses a sine completely; dithered, it's all there on average.
    // With no offset: JUCE's writers round down, which the half step it adds makes right. And TPDF
    // with rounding is 1/6 + 1/12 of a step squared, steady, so it never stopped as the sine crossed
    // zero, below the blanking threshold, many times
    for (const auto& [format, name] : { std::pair { wav16, "WAV 16-bit" }, { flac24, "FLAC 24-bit" } })
    {
        const auto quiet = throughDither (0.4f, format, folder);
        const auto loud = throughDither (100.0f, format, folder);
        const auto label = [name = juce::String (name)] (const char* what) { return ("dither, " + name + ": " + what).toStdString(); };

        check (label ("a sine below half a step is kept, not rounded away").c_str(), near ((float) quiet.amplitude, 1.0f, 0.1f));
        check (label ("no offset, as written").c_str(), std::abs (quiet.mean) < 0.01 && std::abs (loud.mean) < 0.01);
        check (label ("steady noise on a quiet sine, as it crosses zero").c_str(), near ((float) quiet.meanSquare, 0.25f, 0.02f));
        check (label ("the same noise on a loud sine").c_str(), near ((float) loud.meanSquare, 0.25f, 0.02f));
    }

    // Silence after sound: dithered for 50 ms, then written as exactly zero
    {
        auto buffer = sine (100.0f * step, (int) rate * 2, 2);
        buffer.clear ((int) rate, (int) rate);
        dither.process (buffer, 0, buffer.getNumSamples());
        const auto out = written (buffer, wav16, folder);
        const auto hold = (size_t) (rate * 0.05);
        const auto end = (size_t) rate;

        check ("dither: carries on 50 ms into silence", out.size() == 2 && ! allZero (out[0], end, end + hold - 1));
        check ("dither: then silence is written as exactly zero", out.size() == 2 && allZero (out[0], end + hold, out[0].size())
                                                                  && allZero (out[1], end + hold, out[1].size()));
    }

    // Back from the first sample above a quarter of a step, on every channel
    {
        RecordingDither fresh;
        fresh.prepare (16, false, rate);
        juce::AudioBuffer<float> buffer (2, (int) rate);
        buffer.clear();
        buffer.setSample (1, 24000, 0.3f * step);
        fresh.process (buffer, 0, buffer.getNumSamples());
        const auto out = written (buffer, wav16, folder);

        check ("dither: silence from the start left at zero", out.size() == 2 && allZero (out[0], 0, 24000) && allZero (out[1], 0, 24000));
        check ("dither: back from the first sample above a quarter step, on every channel", out.size() == 2 && ! allZero (out[0], 24001, 24200));
    }

    // Below it, nothing's added but the half step: a tiny value either side of zero is written as 0,
    // not rounded down to -1
    {
        RecordingDither fresh;
        fresh.prepare (16, false, rate);
        juce::AudioBuffer<float> buffer (2, 4800);
        buffer.clear();
        buffer.setSample (0, 100, 0.2f * step);
        buffer.setSample (0, 200, -0.2f * step);
        buffer.setSample (1, 300, -1.0e-9f);
        fresh.process (buffer, 0, buffer.getNumSamples());
        const auto out = written (buffer, wav16, folder);

        check ("dither: not for less than a quarter step, either side of zero written as 0",
               out.size() == 2 && allZero (out[0], 0, 4800) && allZero (out[1], 0, 4800));
    }

    // 24-bit's step, and the same silence
    {
        RecordingDither fresh;
        fresh.prepare (24, false, rate);
        juce::AudioBuffer<float> buffer (1, 4800);
        buffer.clear();
        fresh.process (buffer, 0, buffer.getNumSamples());
        const auto out = written (buffer, flac24, folder);
        check ("dither: 24-bit's step, and silence written as zero", fresh.getStep() == std::ldexp (1.0f, -23) && out.size() == 1 && allZero (out[0], 0, 4800));
    }

    // None for float, not even the half step
    {
        RecordingDither none;
        none.prepare (32, true, rate);
        auto buffer = sine (0.5f, 4800);
        const auto input = buffer;
        none.process (buffer, 0, buffer.getNumSamples());

        bool same = true;

        for (int i = 0; i < 4800; ++i)
            same = same && buffer.getSample (0, i) == input.getSample (0, i);

        check ("dither: none for 32-bit float", ! none.isActive() && same);
    }
}

// What a file has, sample by sample, on its first channel
static std::vector<float> readSamples (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    std::vector<float> samples;

    if (reader != nullptr)
    {
        juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);
        samples.assign (buffer.getReadPointer (0), buffer.getReadPointer (0) + buffer.getNumSamples());
    }

    return samples;
}

// Silence, a quiet sine, then silence, recorded by the node: one second of each, then two of silence
static juce::File recordSilenceSoundSilence (AudioRecorderNode& node, float level)
{
    node.prepareToPlay (rate, 480);
    node.startRecording();

    juce::AudioBuffer<float> buffer (2, 480);
    juce::MidiBuffer midi;

    for (int block = 0; block < 400; ++block)
    {
        buffer.clear();

        if (block >= 100 && block < 200)
            for (int i = 0; i < 480; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, level * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 441.0 * (block * 480 + i) / rate));

        node.processBlock (buffer, midi);

        if (block % 20 == 0)
            juce::Thread::sleep (5);
    }

    juce::Thread::sleep (50);
    node.stopRecording();
    return node.getLastRecordedFile();
}

static void testDitherInFiles()
{
    // Recorded straight to 16-bit: the sound dithered, a short tail after it, silence left silent
    {
        AudioRecorderNode node;
        node.setFileName ("Dither");
        node.setFormat (AudioRecorderNode::Format::wav16);
        const auto file = recordSilenceSoundSilence (node, 0.3f);
        const auto samples = readSamples (file);

        check ("dither, recorded: every sample", samples.size() == 400 * 480);
        check ("dither, recorded: silence before the sound left at zero", allZero (samples, 0, 48000));
        check ("dither, recorded: a dithered tail after it", ! allZero (samples, 96000, 96000 + 2000));
        check ("dither, recorded: then silence at zero", allZero (samples, 96000 + 2500, samples.size()));
        file.deleteFile();
    }

    // Normalized to FLAC 16-bit: the same, after the gain. The sound is quiet, so it's turned up a lot
    {
        juce::SharedResourcePointer<RecordingNormalizer> normalizer;
        juce::File file;

        {
            AudioRecorderNode node;
            node.setFileName ("Dither normalized");
            node.setFormat (AudioRecorderNode::Format::flac16);
            node.setNormalize (true);
            file = recordSilenceSoundSilence (node, 0.001f);
            waitFor (*normalizer);
        }

        const auto samples = readSamples (file);
        check ("dither, normalized: every sample", samples.size() == 400 * 480);
        check ("dither, normalized: silence before the sound left at zero", allZero (samples, 0, 48000));
        check ("dither, normalized: then silence at zero", allZero (samples, 96000 + 2500, samples.size()));

        float peak = 0.0f;

        for (auto s : samples)
            peak = juce::jmax (peak, std::abs (s));

        check ("dither, normalized: at -1 dBFS", near (peak, target, 2.0f / 32768.0f));
        file.deleteFile();
    }
}

// A short take: a quiet sine, as the node hears it
static void recordTake (AudioRecorderNode& node)
{
    node.startRecording();
    juce::AudioBuffer<float> buffer (2, 480);
    juce::MidiBuffer midi;

    for (int block = 0; block < 20; ++block)
    {
        for (int i = 0; i < 480; ++i)
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 441.0 * (block * 480 + i) / rate));

        node.processBlock (buffer, midi);
    }

    juce::Thread::sleep (50);
    node.stopRecording();
}

// A take recorded, not normalized, while the one before is still being normalized: that's the last
// one, and the window says which is being normalized
static void testTakeOrder (const juce::File& folder)
{
    juce::SharedResourcePointer<RecordingNormalizer> normalizer;

    // A long job first, so the first take waits behind it
    const auto blocker = folder.getChildFile ("Blocker.flac");
    writeTemporary (RecordingNormalizer::getTemporaryFile (blocker), { 0.5f, 0.5f }, (int) rate * 60);
    normalizer->add ({ RecordingNormalizer::getTemporaryFile (blocker), blocker,
                       AudioRecorderNode::getRecordingFormat (AudioRecorderNode::Format::flac24), 0.5f, nullptr, nullptr });

    AudioRecorderNode node;
    node.setFileName ("Order");
    node.setFormat (AudioRecorderNode::Format::wav24);
    node.prepareToPlay (rate, 480);

    node.setNormalize (true);
    recordTake (node);
    const auto first = node.getLastRecordedFile();

    node.setNormalize (false);
    recordTake (node);
    const auto second = node.getLastRecordedFile();

    check ("order: the first still normalizing, as the second is made", node.getNormalizeProgress() >= 0.0f && normalizer->isBusy());
    check ("order: the window names the one being normalized", node.getNormalizingFile() == first && first != second);
    check ("order: the second is the last", second.existsAsFile());

    waitFor (*normalizer);
    check ("order: the second stays the last once the first's done", node.getLastRecordedFile() == second && first.existsAsFile());
    check ("order: nothing's normalizing then", node.getNormalizeProgress() < 0.0f && node.getNormalizingFile() == juce::File());

    for (const auto& f : { blocker, first, second })
        f.deleteFile();
}

// FLAC can't record more than 8 channels, or at 705.6 kHz or more: said, by its format, channel count
// and rate, and nothing's left behind or taken for the last recording. The stream's closed, not
// leaked, which JUCE's leak detector would report, as its FLAC writer did before Curve's fork fixed it
static void testFormatError (const juce::File& folder)
{
    struct Case { int channels; double sampleRate; const char* says; };

    for (const auto& c : { Case { 12, rate, "12 channels at 48.0 kHz" }, Case { 2, 768000.0, "2 channels at 768.0 kHz" } })
    {
        AudioRecorderNode node;
        node.setFileName ("Refused");
        node.setFormat (AudioRecorderNode::Format::flac24);
        node.setPlayConfigDetails (c.channels, 0, c.sampleRate, 480);
        node.prepareToPlay (c.sampleRate, 480);

        const auto label = [&c] (bool normalize, const char* what)
        {
            return juce::String ("format, ") + c.says + (normalize ? ", normalized: " : ", not normalized: ") + what;
        };

        check (label (false, "as many channels in").toRawUTF8(), node.getMainBusNumInputChannels() == c.channels);

        for (const auto normalize : { true, false })
        {
            node.setNormalize (normalize);
            node.startRecording();

            const auto error = node.getWriteError();

            check (label (normalize, "doesn't start, and says why").toRawUTF8(),
                   ! node.isRecording() && error.contains ("FLAC 24-bit") && error.contains (c.says));
            check (label (normalize, "nothing left behind, nor taken for the last recording").toRawUTF8(),
                   node.getLastRecordedFile() == juce::File()
                   && folder.findChildFiles (juce::File::findFiles, false, "Refused*").isEmpty()
                   && folder.findChildFiles (juce::File::findFiles, false, ".Refused*").isEmpty());
        }
    }
}

// A temporary file kept, not normalized, as when a write fails as it records
static void testKeepUnnormalized (const juce::File& folder)
{
    const auto target = folder.getChildFile ("Failed 1.flac");
    const auto temporary = RecordingNormalizer::getTemporaryFile (target);
    writeTemporary (temporary, { 0.5f }, 4800);

    const auto kept = RecordingNormalizer::keepUnnormalized (temporary, target);
    check ("kept: as recorded, visible", kept == folder.getChildFile ("Failed 1 (not normalized).wav") && readLevels (kept).length == 4800 && ! temporary.exists());
    kept.deleteFile();

    temporary.create();
    check ("kept: nothing, if nothing was recorded", RecordingNormalizer::keepUnnormalized (temporary, target) == juce::File() && ! temporary.exists());
}

//==============================================================================
int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    const auto root = juce::File::createTempFile ("curve-audio-recorder");
    const auto folder = root.getChildFile ("Recordings");
    folder.createDirectory();

    juce::PropertiesFile::Options options;
    settings = std::make_unique<juce::PropertiesFile> (root.getChildFile ("test.settings"), options);
    settings->setValue ("recordingsFolder", folder.getFullPathName());

    testFormats (folder);
    testLevels (folder);
    testStopped (folder);
    testRecovery (folder);
    testNames (folder);
    testNode();
    testDither (folder);
    testTakeOrder (folder);
    testFormatError (folder);
    testKeepUnnormalized (folder);
    testDitherInFiles();

    settings.reset();
    root.deleteRecursively();

    std::printf ("\n%s: %d failed\n", failures == 0 ? "All passed" : "Some failed", failures);
    return failures == 0 ? 0 : 1;
}
