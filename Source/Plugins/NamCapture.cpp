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

#include "NamCapture.h"
#include "NamCaptureSignal.h"
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <pthread/spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace
{
    constexpr int epochs = 100;
    NamCapture* instance = nullptr;
    std::atomic<juce::uint32> lastDropout { 0 };

    /** The trainer, running. What it prints is read a line at a time, and it's gone with this. */
    class Trainer
    {
    public:
        ~Trainer()
        {
            if (pid > 0)
            {
                kill (pid, SIGTERM);
                waitpid (pid, nullptr, 0);
            }
            for (int fd : { toIt, fromIt })
                if (fd >= 0)
                    close (fd);
        }

        bool start (const juce::File& program, const juce::StringArray& arguments)
        {
            int in[2], out[2];
            if (pipe (in) != 0)
                return false;
            if (pipe (out) != 0)
            {
                close (in[0]);
                close (in[1]);
                return false;
            }
            toIt = in[1];
            fromIt = out[0];
            // Or something else Curve starts would hold its input open after Curve's gone
            for (int fd : { in[0], in[1], out[0], out[1] })
                fcntl (fd, F_SETFD, FD_CLOEXEC);

            std::vector<std::string> texts { program.getFullPathName().toStdString() };
            for (const auto& a : arguments)
                texts.push_back (a.toStdString());
            std::vector<char*> argv;
            for (auto& t : texts)
                argv.push_back (t.data());
            argv.push_back (nullptr);

            posix_spawn_file_actions_t actions;
            posix_spawn_file_actions_init (&actions);
            posix_spawn_file_actions_adddup2 (&actions, in[0], STDIN_FILENO);
            posix_spawn_file_actions_adddup2 (&actions, out[1], STDOUT_FILENO);
            posix_spawn_file_actions_adddup2 (&actions, out[1], STDERR_FILENO);
            posix_spawnattr_t attributes;
            posix_spawnattr_init (&attributes);
            posix_spawnattr_setflags (&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
            posix_spawnattr_set_qos_class_np (&attributes, QOS_CLASS_UTILITY);
            const bool ok = posix_spawn (&pid, argv[0], &actions, &attributes, argv.data(), environ) == 0;
            posix_spawnattr_destroy (&attributes);
            posix_spawn_file_actions_destroy (&actions);
            close (in[0]);
            close (out[1]);
            if (! ok)
                pid = 0;
            return ok;
        }

        enum class Read { line, nothingYet, ended };

        /** Waits for a moment at most. */
        Read readLine (juce::String& line)
        {
            for (;;)
            {
                if (const auto end = pending.find ('\n'); end != std::string::npos)
                {
                    line = juce::String::fromUTF8 (pending.data(), (int) end);
                    pending.erase (0, end + 1);
                    return Read::line;
                }
                pollfd p { fromIt, POLLIN, 0 };
                if (poll (&p, 1, 100) <= 0)
                    return Read::nothingYet;
                char bytes[1024];
                const auto n = ::read (fromIt, bytes, sizeof (bytes));
                if (n < 0 && errno == EINTR)
                    return Read::nothingYet;
                if (n <= 0)
                    return Read::ended;
                pending.append (bytes, (size_t) n);
            }
        }

        /** Once it has ended. */
        bool succeeded()
        {
            int status = 0;
            const auto got = waitpid (pid, &status, 0);
            pid = 0;
            return got > 0 && WIFEXITED (status) && WEXITSTATUS (status) == 0;
        }

    private:
        pid_t pid = 0;
        int toIt = -1, fromIt = -1;
        std::string pending;
    };

    /** As it is, beside where it goes first, then moved, so a write that fails doesn't take a file it was replacing with it. */
    bool copyInto (const juce::File& from, const juce::File& to)
    {
        juce::TemporaryFile temporary (to);
        return from.copyFileTo (temporary.getFile()) && temporary.overwriteTargetFileWithTemporary();
    }
}

//==============================================================================
class NamCapture::Job final : public juce::Thread
{
public:
    Job (NamCapture& o, CaptureSource source, const juce::File& saveAs)
        : juce::Thread ("NAM Capture"), owner (o), files (o.files), destination (saveAs),
          chain (std::make_shared<CaptureChain> (std::move (source), (double) NamCaptureSignal::sampleRate, true)),
          folder (juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Curve NAM Capture", {}, false))
    {
    }

    ~Job() override
    {
        signalThreadShouldExit();
        goOn.signal();
        stopThread (20000);
        folder.deleteRecursively();
    }

    void begin()
    {
        chain->begin ([this] (const juce::String& why)
        {
            if (why.isNotEmpty())
                finish (why);
            else
                startThread (juce::Thread::Priority::normal);
        });
    }

    /** Message thread, once the test sound has been played: they'd go on taking memory, or a license. */
    void releaseCopies()        { chain = nullptr; }
    void trainAnyway()          { goOn.signal(); }
    const juce::File& getDestination() const noexcept   { return destination; }

    std::atomic<Stage> stage { Stage::playing };
    std::atomic<double> progress { 0.0 }, secondsLeft { -1.0 };

    // Once it's asking, done or failed
    NamCaptureSignal::Findings findings;
    juce::String error;
    juce::File savedAs;
    double errorDb = 0.0;

private:
    void run() override
    {
        try
        {
            const auto why = make();
            if (! threadShouldExit())
                finish (why);
        }
        catch (const std::bad_alloc&)
        {
            finish ("There isn't enough memory for the capture");
        }
    }

    void finish (const juce::String& why)
    {
        error = why;
        moveTo (why.isEmpty() ? Stage::done : Stage::failed);
    }

    void moveTo (Stage s)
    {
        progress = 0.0;
        stage = s;
        owner.triggerAsyncUpdate();
    }

    /** What went wrong, or empty. */
    juce::String make()
    {
        namespace Signal = NamCaptureSignal;
        if (! folder.createDirectory())
            return "Couldn't write to the temporary folder. Check that the disk isn't full";

        const auto input = folder.getChildFile ("input.wav"), target = folder.getChildFile ("target.wav"), model = folder.getChildFile ("model.nam");
        {
            const auto sound = Signal::make (readPlaying());
            if (sound.empty())
                return "The test sound is missing from Curve. Install Curve again";

            std::vector<float> answer;
            if (! play (sound, answer))
                return {};

            findings = Signal::examine (answer);
            if (findings.broken)
                return "A plug-in in the loop put out invalid audio";
            if (findings.silent)
                return "Nothing came back. Check that sound passes through every plug-in in the loop";
            if (! write (input, sound) || ! write (target, answer))
                return "Couldn't write to the temporary folder. Check that the disk isn't full";
        }

        if (findings.changesOverTime() || findings.ringsOn())
        {
            moveTo (Stage::asking);
            goOn.wait (-1);
            if (threadShouldExit())
                return {};
        }
        moveTo (Stage::training);

        const auto why = train (input, target, model);
        if (why.isNotEmpty() || threadShouldExit())
            return why;

        // Minutes went into it, so it's kept somewhere even if the disk it was for is gone
        savedAs = destination;
        if (copyInto (model, savedAs))
            return {};
        savedAs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                      .getNonexistentChildFile (destination.getFileNameWithoutExtension(), ".nam");
        return copyInto (model, savedAs) ? juce::String()
                                         : "Couldn't save " + destination.getFileName() + ". Check that the folder can be written to, and the disk isn't full";
    }

    std::vector<float> readPlaying() const
    {
        std::unique_ptr<juce::InputStream> stream = files.sounds.getChildFile ("playing.flac").createInputStream();
        if (stream == nullptr)
            return {};
        std::unique_ptr<juce::AudioFormatReader> reader (juce::FlacAudioFormat().createReaderFor (stream.release(), true));
        if (reader == nullptr || reader->numChannels != 1 || reader->lengthInSamples != NamCaptureSignal::playingLength)
            return {};
        std::vector<float> playing ((size_t) reader->lengthInSamples);
        float* channel = playing.data();
        return reader->read (&channel, 1, 0, (int) playing.size()) ? playing : std::vector<float>();
    }

    /** The left side of what the copies make of it, with the same at both inputs, less the latency they report. */
    bool play (const std::vector<float>& sound, std::vector<float>& answer)
    {
        if (! chain->settle (*this))
            return false;
        chain->restart (*this, 0.5);

        const int length = (int) sound.size(), latency = chain->getLatency();
        answer.assign (sound.size(), 0.0f);
        juce::AudioBuffer<float> block (2, CaptureChain::blockSize);
        for (int at = 0; at < length + latency; at += CaptureChain::blockSize)
        {
            if (threadShouldExit())
                return false;
            for (int i = 0; i < CaptureChain::blockSize; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    block.setSample (ch, i, at + i < length ? sound[(size_t) (at + i)] : 0.0f);
            chain->process (block.getArrayOfWritePointers(), CaptureChain::blockSize);
            for (int i = 0; i < CaptureChain::blockSize; ++i)
                if (const int to = at + i - latency; to >= 0 && to < length)
                    answer[(size_t) to] = block.getSample (0, i);
            progress = (double) at / (length + latency);
        }
        return true;
    }

    static bool write (const juce::File& to, const std::vector<float>& samples)
    {
        std::unique_ptr<juce::OutputStream> stream = to.createOutputStream();
        if (stream == nullptr)
            return false;
        const auto options = juce::AudioFormatWriterOptions().withSampleRate (NamCaptureSignal::sampleRate)
                                                             .withNumChannels (1)
                                                             .withBitsPerSample (32)
                                                             .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
        const float* channel = samples.data();
        return writer != nullptr && writer->writeFromFloatArrays (&channel, 1, (int) samples.size()) && writer->flush();
    }

    juce::String train (const juce::File& input, const juce::File& target, const juce::File& model)
    {
        Trainer trainer;
        if (! trainer.start (files.trainer, { input.getFullPathName(), target.getFullPathName(), model.getFullPathName(),
                                              "--epochs", juce::String (epochs), "--delay", juce::String (findings.delay),
                                              "--name", destination.getFileNameWithoutExtension(),
                                              "--loudness", files.sounds.getChildFile ("loudness.wav").getFullPathName(), "--stop-with-stdin" }))
            return "Couldn't start training";

        juce::String line, said;
        double best = 1.0, firstAt = 0.0;
        for (;;)
        {
            if (threadShouldExit())
                return {};
            const auto got = trainer.readLine (line);
            if (got == Trainer::Read::ended)
                break;
            if (got == Trainer::Read::nothingYet)
                continue;

            // An epoch: its number, the seconds so far, and the errors of the small and the full model
            const auto numbers = juce::StringArray::fromTokens (line, false);
            if (numbers.size() == 4 && line.containsOnly ("0123456789. "))
            {
                const int epoch = numbers[0].getIntValue();
                const double seconds = numbers[1].getDoubleValue(), fullError = numbers[3].getDoubleValue();
                // The first takes longer, as it gets ready
                if (epoch == 1)
                    firstAt = seconds;
                else
                    secondsLeft = (seconds - firstAt) / (epoch - 1) * (epochs - epoch);
                best = juce::jmin (best, fullError);
                progress = (double) epoch / epochs;
            }
            else if (line.startsWith ("error: "))
                said = line.fromFirstOccurrenceOf ("error: ", false, false);
        }

        if (! trainer.succeeded() || ! model.existsAsFile())
            return "Training stopped" + (said.isEmpty() ? juce::String (" unexpectedly") : ": " + said);
        errorDb = 10.0 * std::log10 (juce::jmax (1.0e-10, best));
        return {};
    }

    NamCapture& owner;
    const Files files;
    const juce::File destination;
    std::shared_ptr<CaptureChain> chain;
    const juce::File folder;
    juce::WaitableEvent goOn;
};

//==============================================================================
NamCapture::Files NamCapture::Files::ofApp()
{
    const auto contents = juce::File::getSpecialLocation (juce::File::currentApplicationFile).getChildFile ("Contents");
    return { contents.getChildFile ("Helpers/CurveNamTrainer"), contents.getChildFile ("Resources/NamCapture") };
}

NamCapture::NamCapture() : files (Files::ofApp()) {}

NamCapture::~NamCapture()
{
    job.reset();
    cancelPendingUpdate();
    if (instance == this)
        instance = nullptr;
}

NamCapture& NamCapture::get()
{
    if (instance == nullptr)
        instance = new NamCapture();
    return *instance;
}

NamCapture* NamCapture::getIfExists() noexcept   { return instance; }

juce::String NamCapture::whyNot() const
{
   #if JUCE_ARM
    return files.trainer.existsAsFile() ? juce::String() : juce::String ("The trainer is missing from Curve. Install Curve again");
   #else
    return "NAM Capture needs a Mac with Apple silicon";
   #endif
}

void NamCapture::start (CaptureSource source, const juce::File& saveAs)
{
    if (isBusy())
        return;
    if (source.error.isNotEmpty())
    {
        fail (source.error);
        return;
    }
    // Known now rather than in some minutes
    if (! saveAs.getParentDirectory().hasWriteAccess() || (saveAs.exists() && ! saveAs.hasWriteAccess()))
    {
        fail ("Couldn't save in " + saveAs.getParentDirectory().getFileName() + ". Choose another folder");
        return;
    }

    source.makeMono();
    error.clear();
    file = juce::File();
    changes = rings = elsewhere = false;
    stage = Stage::playing;
    job = std::make_unique<Job> (*this, std::move (source), saveAs);
    job->begin();
    sendChangeMessage();
}

void NamCapture::fail (const juce::String& why)
{
    if (isBusy())
        return;
    stage = Stage::failed;
    error = why;
    sendChangeMessage();
}

void NamCapture::trainAnyway()
{
    if (stage == Stage::asking && job != nullptr)
        job->trainAnyway();
}

void NamCapture::cancel()
{
    if (! isBusy())
        return;
    job.reset();
    cancelPendingUpdate();
    stage = Stage::idle;
    sendChangeMessage();
}

double NamCapture::getProgress() const      { return job != nullptr ? job->progress.load() : 0.0; }
double NamCapture::getSecondsLeft() const   { return job != nullptr ? job->secondsLeft.load() : -1.0; }

void NamCapture::handleAsyncUpdate()
{
    if (job == nullptr)
        return;

    stage = job->stage.load();
    if (stage == Stage::asking || stage == Stage::training)
    {
        changes = job->findings.changesOverTime();
        rings = job->findings.ringsOn();
        job->releaseCopies();
    }
    else if (stage == Stage::done || stage == Stage::failed)
    {
        // Its thread may still be on its way out
        job->waitForThreadToExit (-1);
        error = job->error;
        file = stage == Stage::done ? job->savedAs : juce::File();
        elsewhere = stage == Stage::done && job->savedAs != job->getDestination();
        errorDb = job->errorDb;
        job.reset();
    }
    sendChangeMessage();
}

void NamCapture::noteDropout() noexcept     { lastDropout = juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter()); }

bool NamCapture::hasDroppedOutLately() noexcept
{
    const auto at = lastDropout.load();
    return at != 0 && juce::Time::getMillisecondCounter() - at < 60000;
}

bool NamCapture::waitWhile (Stage s, int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (stage == s && juce::Time::getMillisecondCounter() < end)
       #if JUCE_MODAL_LOOPS_PERMITTED
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
       #else
        juce::Thread::sleep (10);
       #endif
    return stage != s;
}
