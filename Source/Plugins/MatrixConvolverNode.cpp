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

#include "MatrixConvolverNode.h"
#include "SavedPath.h"
#include "MatrixConfig.h"
#include "NodeBuses.h"
#include <map>

//==============================================================================
/** Reads the set, brings its IRs to the session's rate, builds the engine and offers it to the
    player, off the audio and message threads. Also deletes the engines the player has finished
    with. */
class MatrixConvolverNode::Loader final : public juce::Thread
{
public:
    explicit Loader (MatrixConvolverNode& o) : juce::Thread ("Matrix Convolver"), owner (o)
    {
        formats.registerBasicFormats();
    }

    ~Loader() override
    {
        signalThreadShouldExit();
        notify();
        stopThread (4000);
    }

    /** Loads a file for a sample rate (0: not prepared yet, so it's only read). Without force, not
        if it's what's playing and nothing in it has changed. */
    void post (const juce::File& wanted, double rate, bool force)
    {
        {
            const juce::ScopedLock sl (lock);
            pending = { wanted, rate, force || (hasPending && pending.force) };
            hasPending = true;
            if (force || wanted != infoFile)
            {
                info = {};
                info.status = wanted == juce::File() ? Info::Status::none : Info::Status::loading;
                infoFile = wanted;
            }
            if (! isThreadRunning())
                startThread (juce::Thread::Priority::normal);
        }
        notify();
    }

    Info getInfo() const
    {
        const juce::ScopedLock sl (lock);
        return info;
    }

    bool isIdle() const
    {
        const juce::ScopedLock sl (lock);
        return ! hasPending && ! working;
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            owner.player.takeRetired();   // deleted here

            Job job;
            bool have = false;
            {
                const juce::ScopedLock sl (lock);
                if (hasPending)
                {
                    job = std::exchange (pending, {});
                    hasPending = false;
                    working = have = true;
                }
            }

            if (! have)
            {
                wait (100);
                continue;
            }

            load (job);

            const juce::ScopedLock sl (lock);
            working = false;
        }
    }

private:
    struct Job
    {
        juce::File file;
        double rate = 0.0;
        bool force = false;
    };

    /** A file as it was when it was read, to see whether it's changed since. */
    struct Stamp
    {
        explicit Stamp (const juce::File& f) : file (f), time (f.getLastModificationTime()), size (f.getSize()) {}
        bool isCurrent() const { return file.getLastModificationTime() == time && file.getSize() == size; }
        juce::File file;
        juce::Time time;
        juce::int64 size;
    };

    void load (const Job& job)
    {
        if (! job.force && loadedFile == job.file && juce::exactlyEqual (loadedRate, job.rate)
            && std::all_of (stamps.begin(), stamps.end(), [] (const Stamp& s) { return s.isCurrent(); }))
        {
            // Asked for another and back before it was looked at: post() has cleared what's shown
            {
                const juce::ScopedLock sl (lock);
                if (hasPending)
                    return;
                info = loadedInfo;
                infoFile = job.file;
            }
            owner.triggerAsyncUpdate();
            return;
        }

        loadedFile = juce::File();
        loadedRate = job.rate;
        stamps.clear();

        Info result;
        std::vector<ConvolutionDsp::Path> paths;
        if (job.file != juce::File())
        {
            try
            {
                result.error = read (job, result, paths);
            }
            catch (const std::bad_alloc&)
            {
                result.error = notEnoughMemory;
            }
            if (shouldStop())
                return;
            result.status = result.error.isEmpty() ? Info::Status::loaded : Info::Status::failed;
        }

        std::unique_ptr<MatrixConvolverDsp::Engine> engine;
        const auto build = [&]
        {
            if (result.error.isNotEmpty())
            {
                paths = {};
                result.rows.clear();
            }
            if (job.rate > 0.0)
                engine = std::make_unique<MatrixConvolverDsp::Engine> (paths, result.numInputs, result.numOutputs, job.rate);
        };

        try
        {
            build();
        }
        catch (const std::bad_alloc&)
        {
            // An empty one, as for any set that can't be loaded
            result.error = notEnoughMemory;
            result.status = Info::Status::failed;
            build();
        }

        {
            // With the lock, so a job asked for meanwhile isn't undone
            const juce::ScopedLock sl (lock);
            if (hasPending)
                return;
            if (engine != nullptr)
                owner.player.offer (std::move (engine));
            info = result;
            infoFile = job.file;
        }

        // One that failed is tried again whenever it's asked for
        if (result.status != Info::Status::failed)
        {
            loadedFile = job.file;
            loadedInfo = result;
        }
        owner.triggerAsyncUpdate();
    }

    static constexpr const char* notEnoughMemory = "There isn't enough memory for these IRs";

    /** What's wrong, or empty. */
    juce::String read (const Job& job, Info& result, std::vector<ConvolutionDsp::Path>& paths)
    {
        if (! job.file.existsAsFile())
            return "File not found: " + job.file.getFullPathName();
        if (job.file.getSize() > 1 << 20)
            return "This isn't a list of IRs";

        stamps.emplace_back (job.file);
        const auto config = MatrixConfig::parse (job.file.loadFileAsString(), job.file.getParentDirectory());
        if (config.error.isNotEmpty())
            return config.error;

        result.numInputs = config.numInputs;
        result.numOutputs = config.numOutputs;

        std::map<std::pair<int, int>, std::vector<float>> sums;
        juce::int64 total = 0;

        for (const auto& impulse : config.impulses)
        {
            if (shouldStop())
                return "Stopped";

            const auto at = "Line " + juce::String (impulse.line) + ": ";
            const auto name = impulse.file.getFileName();
            std::vector<float> ir;
            double rate = job.rate;

            if (impulse.file == juce::File())
            {
                ir = { (float) impulse.gain };
            }
            else
            {
                if (! impulse.file.existsAsFile())
                    return at + "file not found: " + impulse.file.getFullPathName();

                stamps.emplace_back (impulse.file);
                std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (impulse.file));
                if (reader == nullptr || reader->lengthInSamples <= 0 || ! (reader->sampleRate >= 1000.0) || reader->sampleRate > 768000.0)
                    return at + "can't read " + name + " as audio";
                if (impulse.channel >= (int) reader->numChannels)
                    return at + name + " has no channel " + juce::String (impulse.channel + 1);
                if (impulse.offset >= reader->lengthInSamples)
                    return at + "the offset is past the end of " + name;

                rate = reader->sampleRate;
                auto length = reader->lengthInSamples - impulse.offset;
                if (impulse.length > 0)
                    length = juce::jmin (length, impulse.length);
                if ((double) (length + impulse.delay) > maxSeconds * rate)
                    return at + name + " is longer than " + juce::String ((int) maxSeconds) + " seconds";

                // Read in pieces: only one of the channels is kept, and there can be many
                ir.reserve ((size_t) length);
                juce::AudioBuffer<float> piece ((int) reader->numChannels, (int) juce::jmin ((juce::int64) 65536, length));
                for (juce::int64 done = 0; done < length;)
                {
                    const int n = (int) juce::jmin ((juce::int64) piece.getNumSamples(), length - done);
                    if (! reader->read (piece.getArrayOfWritePointers(), piece.getNumChannels(), impulse.offset + done, n))
                        return at + "can't read " + name + " as audio";
                    const auto* from = piece.getReadPointer (impulse.channel);
                    for (int k = 0; k < n; ++k)
                    {
                        if (! std::isfinite (from[k]))
                            return at + name + " is damaged: it has samples that aren't numbers";
                        ir.push_back ((float) (impulse.gain * from[k]));
                    }
                    done += n;
                }
            }

            // A single sample's delay is in the session's samples, as it has no file to count in
            if (rate > 0.0 && (double) impulse.delay > maxSeconds * rate)
                return at + "the delay is longer than " + juce::String ((int) maxSeconds) + " seconds";
            ir.insert (ir.begin(), (size_t) impulse.delay, 0.0f);

            if (rate > 0.0)
                result.seconds = juce::jmax (result.seconds, (double) ir.size() / rate);

            if (job.rate > 0.0 && std::abs (rate - job.rate) > 0.01)
            {
                ir = ConvolutionDsp::resample (ir, rate, job.rate, [this] { return shouldStop(); });
                result.convertedFrom = rate;
            }

            auto& sum = sums[{ impulse.in, impulse.out }];
            if (ir.size() > sum.size())
            {
                total += (juce::int64) (ir.size() - sum.size());
                if (total > MatrixConfig::maxSamples)
                    return "The IRs are too long together";
                sum.resize (ir.size(), 0.0f);
            }
            for (size_t k = 0; k < ir.size(); ++k)
            {
                sum[k] += ir[k];
                if (! (std::abs (sum[k]) <= (float) MatrixConfig::maxGain))     // or not a number
                    return at + "the IR is far too loud";
            }

            auto text = impulse.file == juce::File() ? juce::String ("Direct") : name;
            if (impulse.channel > 0)
                text << "  channel " << impulse.channel + 1;
            if (! juce::exactlyEqual (impulse.gain, 1.0))
                text << "  x " << juce::String (impulse.gain, 4).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
            if (impulse.delay > 0)
                text << "  + " << impulse.delay << (impulse.delay == 1 ? " sample" : " samples");
            result.rows.push_back ({ impulse.in, impulse.out, text });
        }

        for (auto& [route, ir] : sums)
            paths.push_back ({ route.first, route.second, std::move (ir) });
        return {};
    }

    bool shouldStop() const
    {
        const juce::ScopedLock sl (lock);
        return hasPending || threadShouldExit();
    }

    MatrixConvolverNode& owner;
    juce::AudioFormatManager formats;
    juce::CriticalSection lock;
    Job pending;
    bool hasPending = false, working = false;
    Info info;
    juce::File infoFile;

    // Only the loader's thread uses these
    juce::File loadedFile;
    Info loadedInfo;
    double loadedRate = -1.0;
    std::vector<Stamp> stamps;
};

//==============================================================================
MatrixConvolverNode::MatrixConvolverNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));
    loader = std::make_unique<Loader> (*this);
}

MatrixConvolverNode::~MatrixConvolverNode()
{
    loader.reset();   // before the player it hands engines to
    cancelPendingUpdate();
}

bool MatrixConvolverNode::canOpen (const juce::File& f)
{
    return f.existsAsFile() && f.hasFileExtension ("conf") && ! f.getFileName().startsWith (".");
}

void MatrixConvolverNode::setFile (const juce::File& newFile)
{
    addsChannels = addsChannels || file == juce::File();
    file = newFile;
    reload();
}

void MatrixConvolverNode::reload()
{
    loader->post (file, preparedRate, true);
    sendChangeMessage();
}

MatrixConvolverNode::Info MatrixConvolverNode::getInfo() const { return loader->getInfo(); }

bool MatrixConvolverNode::needsMoreChannels() const
{
    const auto info = getInfo();
    return info.status == Info::Status::loaded
        && (info.numInputs > getTotalNumInputChannels() || info.numOutputs > getTotalNumOutputChannels());
}

static juce::AudioChannelSet channelSet (int channels)
{
    return channels == 1 ? juce::AudioChannelSet::mono()
         : channels == 2 ? juce::AudioChannelSet::stereo()
                         : juce::AudioChannelSet::discreteChannels (channels);
}

void MatrixConvolverNode::addChannels()
{
    if (! needsMoreChannels())
        return;

    const auto info = getInfo();
    auto layout = getBusesLayout();
    layout.inputBuses.getReference (0) = channelSet (juce::jmax (getTotalNumInputChannels(), info.numInputs));
    layout.outputBuses.getReference (0) = channelSet (juce::jmax (getTotalNumOutputChannels(), info.numOutputs));
    Curve::NodeBuses::change (*this, [this, layout] { setBusesLayout (layout); });
    sendChangeMessage();
}

bool MatrixConvolverNode::waitUntilLoaded (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (! loader->isIdle())
    {
        if (juce::Time::getMillisecondCounter() > end)
            return false;
        juce::Thread::sleep (5);
    }
    return true;
}

void MatrixConvolverNode::handleAsyncUpdate()
{
    if (getInfo().status == Info::Status::loaded && std::exchange (addsChannels, false))
        addChannels();
    sendChangeMessage();
}

//==============================================================================
void MatrixConvolverNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const bool newRate = ! juce::exactlyEqual (std::exchange (preparedRate, rate), rate);
    const int blockSize = juce::jmax (1, samplesPerBlock);

    preparedInputs = getTotalNumInputChannels();
    preparedOutputs = getTotalNumOutputChannels();
    player.prepare (rate, preparedInputs, preparedOutputs, blockSize);
    dryBuffer.setSize (juce::jmax (1, preparedOutputs), blockSize);
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;

    // At a new rate the player has dropped its engine, whatever the loader last made
    if (newRate && file != juce::File())
        loader->post (file, rate, true);
}

void MatrixConvolverNode::reset()
{
    player.reset();
}

void MatrixConvolverNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    // Not prepared for this: silent, as with no set
    if (preparedRate <= 0.0 || buffer.getNumChannels() < juce::jmax (preparedInputs, preparedOutputs))
    {
        buffer.clear();
        return;
    }

    const bool bypassed = bypassParam->isOn();
    const int numSamples = buffer.getNumSamples();
    const auto clearExtraOutputs = [this] (juce::AudioBuffer<float>& b, int start, int length)
    {
        for (int ch = preparedInputs; ch < preparedOutputs; ++ch)
            b.clear (ch, start, length);
    };

    if (bypassed && bypassMix >= 1.0f)
    {
        clearExtraOutputs (buffer, 0, numSamples);
        return;
    }

    // Switched back on: with nothing of what was playing when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        player.reset();

    if (! bypassed && bypassMix <= 0.0f)
    {
        player.process (buffer.getArrayOfWritePointers(), numSamples);
        return;
    }

    // Fading, over 15 ms, in pieces no longer than the dry copy prepared
    const float step = (float) (1.0 / (0.015 * preparedRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int chunk = dryBuffer.getNumSamples();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < juce::jmin (preparedInputs, preparedOutputs); ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);
        clearExtraOutputs (dryBuffer, 0, length);

        float* pointers[MatrixConfig::maxChannels];
        for (int ch = 0; ch < juce::jmax (preparedInputs, preparedOutputs); ++ch)
            pointers[ch] = buffer.getWritePointer (ch, start);
        player.process (pointers, length);

        for (int n = 0; n < length; ++n)
        {
            bypassMix = target > bypassMix ? juce::jmin (target, bypassMix + step) : juce::jmax (target, bypassMix - step);
            for (int ch = 0; ch < preparedOutputs; ++ch)
                pointers[ch][n] += bypassMix * (dryBuffer.getSample (ch, n) - pointers[ch][n]);
        }
    }
}

bool MatrixConvolverNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Just a number of channels, whichever speakers they're for
    const auto isSupported = [] (const juce::AudioChannelSet& set)
    {
        return set.size() >= 1 && set.size() <= MatrixConfig::maxChannels && set == channelSet (set.size());
    };
    return isSupported (layouts.getMainInputChannelSet()) && isSupported (layouts.getMainOutputChannelSet());
}

void MatrixConvolverNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Matrix Convolver";
    description.uniqueId = 0x4d584356; // "MXCV"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

//==============================================================================
void MatrixConvolverNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("MATRIX_CONVOLVER_SETTINGS");
    xml.setAttribute ("file", Curve::SavedPath::fromFile (file));
    xml.setAttribute ("bypass", bypassParam->isOn());
    copyXmlToBinary (xml, destData);
}

void MatrixConvolverNode::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("MATRIX_CONVOLVER_SETTINGS"))
        return;

    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);

    // A missing file's path is kept, for when it's there again. The channels are the preset's
    const auto path = xml->getStringAttribute ("file");
    file = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    addsChannels = false;
    loader->post (file, preparedRate, false);
    sendChangeMessage();
}
