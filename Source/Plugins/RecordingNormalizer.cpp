/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#include "RecordingNormalizer.h"
#include "RecordingDither.h"

namespace
{
    // Hidden, and not uploaded by iCloud Drive if the folder's synced, e.g. the Desktop
    constexpr const char* temporarySuffix = ".normalizing.nosync";

    constexpr int chunkSamples = 65536;
}

//==============================================================================
juce::String RecordingFormat::getExtension() const
{
    return codec == Codec::flac ? ".flac" : codec == Codec::aiff ? ".aif" : ".wav";
}

std::unique_ptr<juce::AudioFormatWriter> RecordingFormat::createWriter (std::unique_ptr<juce::OutputStream>& stream,
                                                                        double sampleRate, int numChannels) const
{
    std::unique_ptr<juce::AudioFormat> format;

    switch (codec)
    {
        case Codec::wav:  format = std::make_unique<juce::WavAudioFormat>();  break;
        case Codec::flac: format = std::make_unique<juce::FlacAudioFormat>(); break;
        case Codec::aiff: format = std::make_unique<juce::AiffAudioFormat>(); break;
    }

    using SampleFormat = juce::AudioFormatWriterOptions::SampleFormat;
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                         .withNumChannels (numChannels)
                                                         .withBitsPerSample (bits)
                                                         .withSampleFormat (isFloat ? SampleFormat::floatingPoint : SampleFormat::integral);

    return format->createWriterFor (stream, options);
}

bool RecordingFormat::canWrite (double sampleRate, int numChannels) const
{
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream>();
    return createWriter (stream, sampleRate, numChannels) != nullptr;
}

//==============================================================================
/*  One recording, from its temporary file into its format. Whatever happens, its destructor
    either finds it done, or keeps the temporary file as the recording: run and failed, stopped as
    Curve quits, or deleted without running.
*/
class RecordingNormalizer::Job final : public juce::ThreadPoolJob
{
public:
    Job (RecordingNormalizer& o, Request r)
        : ThreadPoolJob ("Normalize recording"), owner (o), request (std::move (r)) {}

    ~Job() override
    {
        if (! done)
            keepUnnormalized (error.isNotEmpty() ? error : juce::String ("Curve quit before it could normalize it."));

        if (request.progress != nullptr)
            request.progress->finished.store (true);

        owner.finished (std::move (result), std::move (request.onFinished));
    }

    JobStatus runJob() override
    {
        normalize();
        return jobHasFinished;
    }

private:
    void normalize()
    {
        const auto& source = request.temporaryFile;
        std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (source.createInputStream().release(), true));

        if (reader == nullptr)
        {
            error = "Couldn't read what was recorded.";
            return;
        }

        const auto numChannels = (int) reader->numChannels;
        const auto length = reader->lengthInSamples;

        // Room for all of it first, so a full disk fails now, not part way. FLAC is counted as if
        // it weren't compressed, which is safe
        const auto needed = length * numChannels * (request.format.bits / 8) + 1024 * 1024;

        if (request.target.getParentDirectory().getBytesFreeOnVolume() < needed)
        {
            error = "There isn't enough space on the disk.";
            return;
        }

        // The name's kept for it, but something else could have taken it meanwhile
        target = request.target.exists() ? request.target.getNonexistentSibling() : request.target;

        std::unique_ptr<juce::OutputStream> stream (target.createOutputStream().release());

        if (stream == nullptr)
        {
            error = "Couldn't create " + target.getFileName() + ".";
            return;
        }

        createdTarget = true;
        auto writer = request.format.createWriter (stream, reader->sampleRate, numChannels);

        if (writer == nullptr)
        {
            error = "Couldn't save in this format with " + juce::String (numChannels) + (numChannels == 1 ? " channel" : " channels")
                  + " at " + juce::String (reader->sampleRate / 1000.0, 1) + " kHz.";
            return;
        }

        const auto gain = getGain (request.peak);
        juce::AudioBuffer<float> buffer (numChannels, chunkSamples);

        // Once, here, after the gain: the temporary file is float, so it wasn't as it was recorded
        RecordingDither dither;
        dither.prepare (request.format.bits, request.format.isFloat, reader->sampleRate);

        for (juce::int64 pos = 0; pos < length;)
        {
            if (shouldExit())
            {
                error = "Curve quit before it finished.";
                return;
            }

            const auto n = (int) juce::jmin ((juce::int64) chunkSamples, length - pos);

            if (! reader->read (&buffer, 0, n, pos, true, true))
            {
                error = "Couldn't read what was recorded.";
                return;
            }

            // NaN or Inf from a plug-in written as silence, as they were left out of the peak
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* samples = buffer.getWritePointer (ch);

                for (int i = 0; i < n; ++i)
                    samples[i] = std::isfinite (samples[i]) ? samples[i] * gain : 0.0f;
            }

            dither.process (buffer, 0, n);

            if (! writer->writeFromAudioSampleBuffer (buffer, 0, n))
            {
                error = "Couldn't write " + target.getFileName() + ". The disk may be full or disconnected.";
                return;
            }

            pos += n;

            if (request.progress != nullptr)
                request.progress->fraction.store ((float) ((double) pos / (double) length));
        }

        writer.reset();
        reader.reset();

        if (! source.deleteFile())
            DBG ("Couldn't delete " + source.getFullPathName());

        done = true;
        result = { target, true, {} };
    }

    // The partial file deleted, and the temporary one renamed, visible: a valid 32-bit float WAV
    void keepUnnormalized (const juce::String& why)
    {
        if (createdTarget)
            target.deleteFile();

        result.error = why;
        result.file = RecordingNormalizer::keepUnnormalized (request.temporaryFile, request.target);
    }

    RecordingNormalizer& owner;
    Request request;
    Result result;
    juce::File target;
    juce::String error;
    bool createdTarget = false, done = false;
};

//==============================================================================
RecordingNormalizer::RecordingNormalizer()
    : pool (std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions().withThreadName ("CurveRecordingNormalizer").withNumberOfThreads (1)))
{
}

RecordingNormalizer::~RecordingNormalizer()
{
    // As Curve quits: the running job, for a few seconds, as quitting just after a take is common,
    // then stopped. Those that don't finish keep what was recorded, not normalized
    for (const auto start = juce::Time::getMillisecondCounter();
         isBusy() && juce::Time::getMillisecondCounter() - start < (juce::uint32) quitWaitMs;)
        juce::Thread::sleep (20);

    // Its thread joined, so every job, run or not, has been deleted, and has reported
    pool->removeAllJobs (true, 5000);
    pool.reset();

    cancelPendingUpdate();
    deliverFinished();
}

float RecordingNormalizer::getGain (float peak)
{
    if (! std::isfinite (peak) || peak <= juce::Decibels::decibelsToGain (silenceDb))
        return 1.0f;

    return juce::Decibels::decibelsToGain (targetDb) / peak;
}

void RecordingNormalizer::add (Request request)
{
    pool->addJob (new Job (*this, std::move (request)), true);
}

bool RecordingNormalizer::isBusy() const
{
    return pool->getNumJobs() > 0;
}

void RecordingNormalizer::finished (Result result, std::function<void (const Result&)> callback)
{
    {
        const juce::ScopedLock sl (finishedLock);
        finishedJobs.emplace_back (std::move (result), std::move (callback));
    }

    triggerAsyncUpdate();
}

void RecordingNormalizer::handleAsyncUpdate()
{
    deliverFinished();
}

void RecordingNormalizer::deliverFinished()
{
    std::vector<std::pair<Result, std::function<void (const Result&)>>> toDeliver;

    {
        const juce::ScopedLock sl (finishedLock);
        std::swap (toDeliver, finishedJobs);
    }

    for (auto& [result, callback] : toDeliver)
        if (callback != nullptr)
            callback (result);
}

//==============================================================================
juce::File RecordingNormalizer::getTemporaryFile (const juce::File& target)
{
    return target.getSiblingFile ("." + target.getFileName() + temporarySuffix);
}

juce::File RecordingNormalizer::getTargetOf (const juce::File& temporaryFile)
{
    const auto name = temporaryFile.getFileName();

    if (! name.startsWith (".") || ! name.endsWith (temporarySuffix) || name.length() <= 1 + (int) strlen (temporarySuffix))
        return {};

    return temporaryFile.getSiblingFile (name.substring (1).dropLastCharacters ((int) strlen (temporarySuffix)));
}

juce::String RecordingNormalizer::getTemporaryFilePattern (const juce::String& prefix)
{
    return "." + prefix + "*" + temporarySuffix;
}

juce::File RecordingNormalizer::getUnnormalizedFile (const juce::File& target)
{
    return target.getSiblingFile (target.getFileNameWithoutExtension() + unnormalizedSuffix + ".wav").getNonexistentSibling();
}

juce::File RecordingNormalizer::keepUnnormalized (const juce::File& temporaryFile, const juce::File& target)
{
    if (! temporaryFile.existsAsFile())
        return {};

    if (temporaryFile.getSize() == 0)
    {
        temporaryFile.deleteFile();
        return {};
    }

    const auto kept = getUnnormalizedFile (target);
    return temporaryFile.moveFileTo (kept) ? kept : temporaryFile;
}

juce::Array<juce::File> RecordingNormalizer::recoverLeftovers (const juce::File& folder)
{
    juce::Array<juce::File> kept;

    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, getTemporaryFilePattern()))
    {
        const auto target = getTargetOf (file);

        if (target == juce::File())
            continue;

        // Empty: nothing was recorded. Otherwise readable up to the writer's last flush
        if (const auto keptFile = keepUnnormalized (file, target); keptFile != juce::File() && keptFile != file)
            kept.add (keptFile);
    }

    return kept;
}
