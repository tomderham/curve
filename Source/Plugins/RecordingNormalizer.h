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

#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <vector>

//==============================================================================
/** A file format the recorder saves in: WAV, FLAC or AIFF, at a bit depth. */
struct RecordingFormat
{
    enum class Codec { wav, flac, aiff };

    Codec codec = Codec::wav;
    int bits = 32;
    bool isFloat = true;

    juce::String getExtension() const;

    /** A writer for the stream, or nullptr if the format can't write this rate or channel count. */
    std::unique_ptr<juce::AudioFormatWriter> createWriter (std::unique_ptr<juce::OutputStream>& stream,
                                                           double sampleRate, int numChannels) const;

    /** Whether it can write this rate and channel count, tried on a stream in memory. */
    bool canWrite (double sampleRate, int numChannels) const;

    /** What a normalized recording is recorded to first: 32-bit float, which keeps what's over 0 dBFS. */
    static RecordingFormat temporary() { return {}; }
};

//==============================================================================
/**
    Saves recordings with their loudest sample at -1 dBFS. The recorder records to a temporary file,
    hidden beside the final one, and when it stops, a job here writes it into the chosen format,
    scaled, and deletes the temporary file.

    The take is never lost: if a job can't finish, e.g. the disk is full or Curve quits, the
    temporary file is renamed "<name> (not normalized).wav" instead. Leftover temporary files, from a
    crash, are recovered the same way at the next launch (recoverLeftovers()).

    One is shared app-wide (juce::SharedResourcePointer), so jobs carry on whatever happens to the
    recorder that started them, one at a time. The last to let go of it waits a few seconds for the
    running job, then stops it.
*/
class RecordingNormalizer : private juce::AsyncUpdater
{
public:
    RecordingNormalizer();
    ~RecordingNormalizer() override;

    /** -1 dBFS */
    static constexpr float targetDb = -1.0f;

    /** Below this, a recording is taken for silence, and isn't turned up. */
    static constexpr float silenceDb = -100.0f;

    /** How a recording with this peak is scaled: to -1 dBFS, up or down, unless it's silent. */
    static float getGain (float peak);

    /** How far a job has got, for the recorder's window. */
    struct Progress
    {
        std::atomic<float> fraction { 0.0f };
        std::atomic<bool> finished { false };
    };

    struct Result
    {
        juce::File file;            // The normalized file, or the temporary one kept as it was
        bool normalized = false;
        juce::String error;         // Why not, if not
    };

    struct Request
    {
        juce::File temporaryFile, target;
        RecordingFormat format;
        float peak = 0.0f;
        std::shared_ptr<Progress> progress;                 // Optional
        std::function<void (const Result&)> onFinished;     // On the message thread
    };

    void add (Request);

    /** Whether there are jobs running or waiting. */
    bool isBusy() const;

    /** How long it waits for the running job when it goes, as Curve quits, before stopping it. */
    int quitWaitMs = 10000;

    //==============================================================================
    /** Where a recording to `target` is recorded first: hidden beside it, named after it. */
    static juce::File getTemporaryFile (const juce::File& target);

    /** The recording a temporary file is for, or an empty File if it isn't one. */
    static juce::File getTargetOf (const juce::File& temporaryFile);

    /** The pattern temporary files in a folder match. */
    static juce::String getTemporaryFilePattern (const juce::String& prefix = {});

    /** What a recording to `target` that couldn't be normalized is kept as. */
    static juce::File getUnnormalizedFile (const juce::File& target);
    static constexpr const char* unnormalizedSuffix = " (not normalized)";

    /** A temporary file kept as the recording, not normalized, visible: the file it's kept as, or an
        empty File if there was nothing in it, so it's deleted. */
    static juce::File keepUnnormalized (const juce::File& temporaryFile, const juce::File& target);

    /** Temporary files left in the folder, e.g. by a crash: empty ones deleted, the others kept as
        not normalized. Only while no job is running, i.e. at launch. Returns the files kept. */
    static juce::Array<juce::File> recoverLeftovers (const juce::File& folder);

private:
    class Job;

    void finished (Result, std::function<void (const Result&)>);
    void handleAsyncUpdate() override;
    void deliverFinished();

    juce::CriticalSection finishedLock;
    std::vector<std::pair<Result, std::function<void (const Result&)>>> finishedJobs;

    // Deleted first, in the destructor, so every job has reported what it did before that's delivered
    std::unique_ptr<juce::ThreadPool> pool;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RecordingNormalizer)
};
