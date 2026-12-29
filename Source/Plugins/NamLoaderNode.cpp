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

#include "NamLoaderNode.h"
#include "SavedPath.h"
#include "../UI/CurveFolders.h"
#include "FileTree.h"

juce::PropertiesFile* getUserSettings();

//==============================================================================
namespace NamCalibration
{
    namespace
    {
        std::atomic<bool> on { false };
        std::atomic<double> level { defaultLevel };
        bool loaded = false;

        constexpr const char* onKey = "namCalibrateInput";
        constexpr const char* levelKey = "namInputCalibrationLevel";
    }

    void load()
    {
        if (loaded)
            return;

        loaded = true;
        if (auto* settings = getUserSettings())
        {
            on.store (settings->getBoolValue (onKey, false));
            level.store (juce::jlimit (minLevel, maxLevel, settings->getDoubleValue (levelKey, defaultLevel)));
        }
    }

    bool isOn() noexcept        { return on.load(); }
    double levelDbu() noexcept  { return level.load(); }

    void set (bool newOn, double newLevel)
    {
        newLevel = juce::jlimit (minLevel, maxLevel, newLevel);
        if (newOn == on.load() && juce::exactlyEqual (newLevel, level.load()))
            return;

        on.store (newOn);
        level.store (newLevel);
        if (auto* settings = getUserSettings())
        {
            settings->setValue (onKey, newOn);
            settings->setValue (levelKey, newLevel);   // saved a moment later, so a slider's drag isn't saved at every step
        }
        changes().sendChangeMessage();
    }

    juce::ChangeBroadcaster& changes()
    {
        static juce::ChangeBroadcaster broadcaster;
        return broadcaster;
    }
}

//==============================================================================
/** Reads the file and gets the model ready for the session, then offers it to the audio thread,
    off the audio and message threads. Only the newest request is worked on. Also deletes the
    models the audio thread has finished with. */
class NamLoaderNode::Loader final : public juce::Thread
{
public:
    struct Job
    {
        juce::File file;
        double rate = 0.0;      // 0: not prepared yet, so only read, for the window
        int block = 0;
        double slim = 0.0;

        bool operator== (const Job& o) const
        {
            return file == o.file && juce::exactlyEqual (rate, o.rate) && block == o.block && juce::exactlyEqual (slim, o.slim);
        }
    };

    explicit Loader (NamLoaderNode& o) : juce::Thread ("NAM Loader"), owner (o) {}

    ~Loader() override
    {
        signalThreadShouldExit();
        notify();
        stopThread (10000);
    }

    /** With force, even if it's what was asked for last (to read the file again). */
    void post (const Job& job, bool force)
    {
        {
            const juce::ScopedLock sl (lock);
            if (! force && hasPosted && job == lastPosted)
                return;

            // Until it's here, silence rather than the input; with no file, the input
            if (job.rate > 0.0)
                owner.expecting.store (job.file != juce::File());
            lastPosted = job;
            hasPosted = true;
            pending = job;
            hasPending = true;
            if (job.file != juce::File() && (force || job.file != info.file || info.status != Info::Status::loaded))
            {
                info = {};
                info.file = job.file;
                info.status = Info::Status::loading;
            }

            // Not until there's something to do: the plug-in list makes one of each node to
            // describe it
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

    juce::File getInfoFile() const
    {
        const juce::ScopedLock sl (lock);
        return info.file;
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
            owner.deleteRetired();
            if (owner.latencyToReport.exchange (false))
                owner.triggerAsyncUpdate();

            Job job;
            bool have = false;
            {
                const juce::ScopedLock sl (lock);
                if (hasPending)
                {
                    job = pending;
                    hasPending = false;
                    working = true;
                    have = true;
                }
            }

            if (! have)
            {
                wait (50);
                continue;
            }

            load (job);

            const juce::ScopedLock sl (lock);
            working = false;
        }
    }

private:
    struct InfoWithFile : Info
    {
        juce::File file;
    };

    void load (const Job& job)
    {
        if (job.file == juce::File())
        {
            finish (job, nullptr, Info::Status::none, {});
            return;
        }

        if (! job.file.existsAsFile())
        {
            finish (job, nullptr, Info::Status::missing, {});
            return;
        }

        // Not prepared yet: read it at 48 kHz, for the window only
        const double rate = job.rate > 0.0 ? job.rate : 48000.0;
        std::string error;
        auto model = NamDsp::Model::load (job.file.getFullPathName().toStdString(), rate, juce::jmax (32, job.block > 0 ? job.block : 512),
                                          job.slim, error);

        if (model == nullptr)
        {
            finish (job, nullptr, Info::Status::unreadable, error.empty() ? juce::String ("Can't read this file as a model") : juce::String (error));
            return;
        }

        // Asked for something else meanwhile: that instead
        if (newerJobWaiting())
            return;

        finish (job, std::move (model), Info::Status::loaded, {});
    }

    void finish (const Job& job, std::unique_ptr<NamDsp::Model> model, Info::Status status, const juce::String& error)
    {
        {
            const juce::ScopedLock sl (lock);

            // Asked for something else since (another rate, say): that's what's offered, not this
            if (hasPending)
                return;

            info = {};
            info.file = job.file;
            info.status = status;
            info.error = error;
            if (model != nullptr)
            {
                info.model = model->info();
                info.hostRate = model->hostRate();
                info.latency = model->latency();
            }

            // With the lock, so a job asked for meanwhile, which expects its own model, isn't undone
            if (job.rate > 0.0)
            {
                if (model == nullptr)
                    owner.expecting.store (false);   // nothing's coming: the input passes through
                owner.offer (std::move (model));
            }
        }

        owner.triggerAsyncUpdate();
    }

    bool newerJobWaiting() const
    {
        const juce::ScopedLock sl (lock);
        return hasPending;
    }

    NamLoaderNode& owner;
    juce::CriticalSection lock;
    Job pending, lastPosted;
    bool hasPending = false, hasPosted = false, working = false;
    InfoWithFile info;
};

//==============================================================================
NamLoaderNode::NamLoaderNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    NamCalibration::load();

    // As Gateway plays them: a close approximation, much cheaper
    static std::once_flag fastTanh;
    std::call_once (fastTanh, [] { NamDsp::useFastTanh(); });

    const auto decibels = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = decibels;
        inputParam = add (std::make_unique<InternalParameter> ("input", "Input", juce::NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 0.0f, options));
    }
    {
        InternalParameter::Options options;
        options.valueToText = [] (float v) { return juce::String (v, 1); };
        bassParam = add (std::make_unique<InternalParameter> ("bass", "Bass", juce::NormalisableRange<float> (0.0f, 10.0f, 0.1f), 5.0f, options));
        middleParam = add (std::make_unique<InternalParameter> ("middle", "Middle", juce::NormalisableRange<float> (0.0f, 10.0f, 0.1f), 5.0f, options));
        trebleParam = add (std::make_unique<InternalParameter> ("treble", "Treble", juce::NormalisableRange<float> (0.0f, 10.0f, 0.1f), 5.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = decibels;
        outputParam = add (std::make_unique<InternalParameter> ("output", "Output", juce::NormalisableRange<float> (-40.0f, 40.0f, 0.1f), 0.0f, options));
    }

    outputModeParam = add (InternalParameter::makeChoice ("outputMode", "Output Mode", { "Raw", "Normalized", "Calibrated" }, 1));

    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
        options.textToValue = [] (const juce::String& t) { return t.getFloatValue() / 100.0f; };
        slimParam = add (std::make_unique<InternalParameter> ("slim", "Slim", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, options));   // the whole model
    }

    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    // Momentary: each time one is set on, it steps to another model and goes back off
    nextParam = add (InternalParameter::makeBool ("nextModel", "Next Model", false));
    previousParam = add (InternalParameter::makeBool ("previousModel", "Previous Model", false));

    for (auto* p : { nextParam, previousParam, slimParam })
        p->addListener (this);

    loader = std::make_unique<Loader> (*this);
    presets.attach (*this);
}

NamLoaderNode::~NamLoaderNode()
{
    loader.reset();   // before the models it hands over, and before it can ask for another update
    cancelPendingUpdate();
    for (auto* p : { nextParam, previousParam, slimParam })
        p->removeListener (this);
}

InternalParameter* NamLoaderNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

//==============================================================================
bool NamLoaderNode::canOpen (const juce::File& f)
{
    return f.existsAsFile() && f.hasFileExtension ("nam") && ! f.getFileName().startsWith (".");
}

juce::Array<juce::File> NamLoaderNode::listModels (const juce::File& folder)
{
    return FileTree::list (folder, fileWildcard);
}

void NamLoaderNode::setFile (const juce::File& newFile)
{
    if (newFile != file)
        presets.savedSettingChanged();
    file = newFile;
    requestLoad (true);
    sendChangeMessage();
}

void NamLoaderNode::step (int direction)
{
    // With none open, the first or last in the chosen folder's tree, subfolders and all
    const auto folder = file.getParentDirectory();
    if (file == juce::File() || ! folder.isDirectory())
    {
        const auto tree = FileTree::scan (CurveFolders::get (CurveFolders::Kind::namModels), fileWildcard);
        const auto start = direction > 0 ? tree.first() : tree.last();
        if (start != juce::File())
            setFile (start);
        return;
    }

    // Otherwise through the file's own folder
    const auto list = listModels (folder);
    if (list.isEmpty())
        return;

    const int index = list.indexOf (file);
    const int count = list.size();
    const int next = index < 0 ? (direction > 0 ? 0 : count - 1)
                               : ((index + direction) % count + count) % count;
    if (list[next] != file)
        setFile (list[next]);
}

NamLoaderNode::Info NamLoaderNode::getInfo() const
{
    if (file == juce::File())
        return {};
    return loader->getInfo();
}

bool NamLoaderNode::waitUntilLoaded (int milliseconds)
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

void NamLoaderNode::requestLoad (bool force)
{
    // Slim only matters to a slimmable model: for others it stays as it was loaded with, or the
    // model would be loaded again for nothing
    const auto info = loader->getInfo();
    const bool knownNotSlimmable = info.status == Info::Status::loaded && ! info.model.slimmable && loader->getInfoFile() == file;
    if (! knownNotSlimmable)
        postedSlim = (double) slimParam->get();

    loader->post ({ file, preparedRate, preparedBlock, postedSlim }, force);
}

void NamLoaderNode::parameterValueChanged (int index, float newValue)
{
    if (index == slimParam->getParameterIndex())
    {
        slimChanged.store (true);
        triggerAsyncUpdate();
        return;
    }

    if (newValue < 0.5f)
        return;

    pendingSteps.fetch_add (index == nextParam->getParameterIndex() ? 1 : -1);
    triggerAsyncUpdate();
}

void NamLoaderNode::handleAsyncUpdate()
{
    // Back off, without telling anyone, so the next press sets them on again
    nextParam->setValue (0.0f);
    previousParam->setValue (0.0f);

    for (auto steps = pendingSteps.exchange (0); steps != 0; steps += steps > 0 ? -1 : 1)
        step (steps > 0 ? 1 : -1);

    if (slimChanged.exchange (false))
        requestLoad (false);

    // The resampling's delay, for the graph to line up parallel paths
    if (const int latency = playingLatency.load(); latency != getLatencySamples())
        setLatencySamples (latency);

    // And the loader's news, for the window
    sendChangeMessage();
}

//==============================================================================
void NamLoaderNode::offer (std::unique_ptr<NamDsp::Model> model)
{
    std::unique_ptr<NamDsp::Model> replaced;
    {
        const juce::SpinLock::ScopedLockType sl (handoff);
        replaced = std::move (offered);
        offered = std::move (model);
        hasOffer.store (true);
    }
    // `replaced` is deleted here, on the loader's thread
}

bool NamLoaderNode::takeOffer (bool onlyIfNone)
{
    const juce::SpinLock::ScopedTryLockType sl (handoff);
    if (! sl.isLocked())
        return false;

    if (! hasOffer.load())
        return true;

    if (onlyIfNone && offered != nullptr)
        return false;

    // Made for another rate or smaller blocks (prepared again while it loaded): not played. The
    // loader's next offer, for these, replaces it
    if (offered != nullptr && (! juce::exactlyEqual (offered->hostRate(), preparedRate) || offered->maxBlock() < preparedBlock))
        return false;

    if (current != nullptr)
    {
        auto slot = std::find_if (retired.begin(), retired.end(), [] (const auto& m) { return m == nullptr; });
        if (slot == retired.end())
            return false;   // the loader hasn't deleted the last ones yet: next block
        *slot = std::move (current);
    }

    current = std::move (offered);
    hasOffer.store (false);

    for (auto& t : toneStacks)
        t.reset();
    for (auto& d : dcBlockers)
        d.reset();

    playingLatency.store (current != nullptr ? current->latency() : 0);
    latencyToReport.store (true);
    return true;
}

void NamLoaderNode::deleteRetired()
{
    std::array<std::unique_ptr<NamDsp::Model>, maxRetired> toDelete;
    {
        const juce::SpinLock::ScopedLockType sl (handoff);
        for (size_t i = 0; i < retired.size(); ++i)
            toDelete[i] = std::move (retired[i]);
    }
}

//==============================================================================
void NamLoaderNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    preparedBlock = juce::jmax (32, samplesPerBlock);

    modelInput.assign ((size_t) preparedBlock, 0.0);
    for (auto& o : modelOutput)
        o.assign ((size_t) preparedBlock, 0.0);
    dryBuffer.setSize (2, preparedBlock);
    monoBuffer.setSize (2, preparedBlock);
    dryRing.setSize (2, juce::nextPowerOfTwo (preparedBlock + maxDryDelay));
    dryRing.clear();
    dryWritten = 0;

    for (auto& t : toneStacks)
        t.prepare (preparedRate);
    for (auto& d : dcBlockers)
        d.prepare (preparedRate);

    // The audio thread isn't running this node now. A model made for another rate or smaller
    // blocks can't play: it's deleted, and one made for these is loaded
    const auto fits = [this] (const std::unique_ptr<NamDsp::Model>& m)
    {
        return m != nullptr && juce::exactlyEqual (m->hostRate(), preparedRate) && m->maxBlock() >= preparedBlock;
    };
    if (current != nullptr && ! fits (current))
        current.reset();
    std::unique_ptr<NamDsp::Model> unfit;
    {
        const juce::SpinLock::ScopedLockType sl (handoff);
        if (offered != nullptr && ! fits (offered))
        {
            unfit = std::move (offered);
            hasOffer.store (false);
        }
    }
    unfit.reset();   // not while the loader might wait on the lock

    dip = Dip::none;
    dipGain = 1.0f;
    wasSilent = false;
    inGain = outGain = -1.0;   // set at once on the first block
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;

    // The delay at this rate, for the model loaded or nearly all models (48 kHz) until it's known.
    // None with no model to come (no file, or one that can't be read): the input passes straight
    const auto info = loader->getInfo();
    const bool known = info.status == Info::Status::loaded;
    const bool nothingToPlay = file == juce::File()
                            || (loader->getInfoFile() == file && (info.status == Info::Status::missing || info.status == Info::Status::unreadable));
    const int expected = current != nullptr ? current->latency()
                       : nothingToPlay ? 0
                       : (known && info.model.anyRate) ? 0
                       : NamDsp::resamplingLatency (preparedRate, known ? info.model.sampleRate : 48000.0);
    playingLatency.store (expected);
    setLatencySamples (expected);

    // The loader says when it's expecting a model, as it takes the job: one it has already done
    // (a file that couldn't be read) would leave it waiting for nothing
    requestLoad (false);   // for this rate, unless it's what's playing
}

void NamLoaderNode::releaseResources()
{
}

void NamLoaderNode::reset()
{
    for (auto& t : toneStacks)
        t.reset();
    for (auto& d : dcBlockers)
        d.reset();
}

void NamLoaderNode::pushDry (const float* left, const float* right, int frames) noexcept
{
    const int mask = dryRing.getNumSamples() - 1;
    auto* l = dryRing.getWritePointer (0);
    auto* r = dryRing.getWritePointer (1);
    for (int i = 0; i < frames; ++i)
    {
        l[(dryWritten + i) & mask] = left[i];
        r[(dryWritten + i) & mask] = right[i];
    }
    dryWritten = (dryWritten + frames) & mask;
}

/** The frames pushed last, as late as the model's are. */
void NamLoaderNode::readDry (float* left, float* right, int frames) const noexcept
{
    const int mask = dryRing.getNumSamples() - 1;
    const int from = dryWritten - frames - juce::jlimit (0, maxDryDelay, playingLatency.load());
    const auto* l = dryRing.getReadPointer (0);
    const auto* r = dryRing.getReadPointer (1);
    for (int i = 0; i < frames; ++i)
    {
        left[i] = l[(from + i) & mask];
        right[i] = r[(from + i) & mask];
    }
}

void NamLoaderNode::processChunk (float* left, float* right, int numInputs, int frames)
{
    // The gains, from where they were to where they're going over the chunk, so turning a knob
    // doesn't click
    static const NamDsp::Info noModel;
    const auto* model = current.get();
    const auto& info = model != nullptr ? model->info() : noModel;
    const double calibration = NamCalibration::levelDbu();

    double inDb = inputParam->get();
    if (NamCalibration::isOn() && info.inputLevel.has_value())
        inDb += calibration - *info.inputLevel;

    double outDb = outputParam->get();
    switch ((OutputMode) outputModeParam->getIndex())
    {
        case OutputMode::normalized:
            if (info.loudness.has_value())
                outDb += NamDsp::normalizedLoudness - *info.loudness;
            break;
        case OutputMode::calibrated:
            if (info.outputLevel.has_value())
                outDb += *info.outputLevel - calibration;
            break;
        case OutputMode::raw:
            break;
    }

    const double inTarget = juce::Decibels::decibelsToGain (inDb, -1000.0);
    const double outTarget = juce::Decibels::decibelsToGain (outDb, -1000.0);
    if (inGain < 0.0)
    {
        inGain = inTarget;
        outGain = outTarget;
    }

    if (model == nullptr)
    {
        // Still loading: silence. None: the input passes through, to both sides from a mono one
        wasSilent = expecting.load();
        if (wasSilent)
        {
            juce::FloatVectorOperations::clear (left, frames);
            juce::FloatVectorOperations::clear (right, frames);
        }
        else if (numInputs == 1)
        {
            juce::FloatVectorOperations::copy (right, left, frames);
        }
        inGain = inTarget;
        outGain = outTarget;
        return;
    }

    // A stereo input averaged, as Gateway does
    const double inStep = (inTarget - inGain) / frames;
    double g = inGain;
    for (int i = 0; i < frames; ++i)
    {
        g += inStep;
        const double x = numInputs == 1 ? (double) left[i] : 0.5 * ((double) left[i] + (double) right[i]);
        modelInput[(size_t) i] = std::isfinite (x) ? g * x : 0.0;   // one that isn't a number would stay in the filters for good
    }
    inGain = inTarget;

    double* outs[2] = { modelOutput[0].data(), modelOutput[1].data() };
    current->process (modelInput.data(), outs, frames);

    const int outputs = info.outputs;
    const double bass = bassParam->get(), middle = middleParam->get(), treble = trebleParam->get();
    const double outStep = (outTarget - outGain) / frames;

    for (int c = 0; c < outputs; ++c)
    {
        // As in the input: one that isn't a number would stay in the filters
        for (int i = 0; i < frames; ++i)
            if (! std::isfinite (outs[c][i]))
                outs[c][i] = 0.0;

        auto& tone = toneStacks[(size_t) c];
        tone.set (bass, middle, treble);
        if (! tone.isFlat())
            tone.process (outs[c], frames);
        dcBlockers[(size_t) c].process (outs[c], frames);

        double og = outGain;
        auto* dest = c == 0 ? left : right;
        for (int i = 0; i < frames; ++i)
        {
            og += outStep;
            dest[i] = (float) (og * outs[c][i]);
        }
    }
    outGain = outTarget;

    // A mono model on both sides
    if (outputs == 1)
        juce::FloatVectorOperations::copy (right, left, frames);
}

void NamLoaderNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    // One wire to a stereo input: both sides get it
    const int numInputs = getTotalNumInputChannels();
    fillFromSingleInput (buffer, numInputs);

    if (getTotalNumOutputChannels() == 1)
        Curve::processToMono (buffer, monoBuffer, numInputs, [this] (auto& stereo) { processStereo (stereo); });
    else
        processStereo (buffer);
}

void NamLoaderNode::processStereo (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // Not yet prepared: the input passes through
    const int chunk = preparedBlock;
    if (chunk <= 0 || preparedRate <= 0.0)
        return;

    const int numInputs = getTotalNumInputChannels() == 1 ? 1 : 2;
    const bool bypassed = bypassParam->isOn();

    // Bypassed and faded out: the input passes through (late by the latency), and nothing runs. A new model is taken
    // at once, as nothing's heard of the change
    if (bypassed && bypassMix >= 1.0f)
    {
        if (hasOffer.load())
            takeOffer();
        for (int start = 0; start < numSamples; start += chunk)
        {
            const int length = juce::jmin (chunk, numSamples - start);
            auto* left = buffer.getWritePointer (0, start);
            auto* right = buffer.getWritePointer (1, start);
            pushDry (left, numInputs == 1 ? left : right, length);
            readDry (left, right, length);
        }
        return;
    }

    // Switched back on: with nothing of what was playing when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        reset();

    // None for none (the loader's word that there's nothing to load): nothing to change, so no dip
    if (hasOffer.load() && current == nullptr && dip == Dip::none && ! wasSilent)
        takeOffer (true);

    // A model to change to: dip out first
    if (hasOffer.load() && dip != Dip::out)
        dip = Dip::out;

    const float dipStep = (float) (1.0 / (0.010 * preparedRate));
    const float bypassStep = (float) (1.0 / (0.015 * preparedRate));
    const float bypassTarget = bypassed ? 1.0f : 0.0f;
    const bool fadingBypass = ! juce::exactlyEqual (bypassMix, bypassTarget);

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        auto* left = buffer.getWritePointer (0, start);
        auto* right = buffer.getWritePointer (1, start);

        pushDry (left, numInputs == 1 ? left : right, length);
        if (fadingBypass)
            readDry (dryBuffer.getWritePointer (0), dryBuffer.getWritePointer (1), length);

        processChunk (left, right, numInputs, length);

        // Changing model: out to silence, change, then back in
        if (dip != Dip::none || dipGain < 1.0f)
        {
            float d = dipGain;
            for (int i = 0; i < length; ++i)
            {
                if (dip == Dip::out)
                    d = juce::jmax (0.0f, d - dipStep);
                else
                    d = juce::jmin (1.0f, d + dipStep);
                left[i] *= d;
                right[i] *= d;
            }
            dipGain = d;

            if (dip == Dip::out && dipGain <= 0.0f && takeOffer())
                dip = Dip::in;
            else if (dip == Dip::in && dipGain >= 1.0f)
                dip = Dip::none;
        }

        if (fadingBypass)
        {
            float mix = bypassMix;
            for (int i = 0; i < length; ++i)
            {
                mix = bypassTarget > mix ? juce::jmin (bypassTarget, mix + bypassStep) : juce::jmax (bypassTarget, mix - bypassStep);
                left[i] += mix * (dryBuffer.getSample (0, i) - left[i]);
                right[i] += mix * (dryBuffer.getSample (1, i) - right[i]);
            }
            bypassMix = mix;
        }
    }
}

bool NamLoaderNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;

    return inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo();
}

void NamLoaderNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "NAM Loader";
    description.uniqueId = 0x4e414d4c; // "NAML"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

//==============================================================================
void NamLoaderNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("NAM_LOADER_SETTINGS");
    xml.setAttribute ("file", Curve::SavedPath::fromFile (file));
    for (auto* p : { inputParam, bassParam, middleParam, trebleParam, outputParam, slimParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("outputMode", outputModeParam->getIndex());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void NamLoaderNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls and the file, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("NAM_LOADER_SETTINGS"))
        return;

    for (auto* p : { inputParam, bassParam, middleParam, trebleParam, outputParam, slimParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
    outputModeParam->set ((float) xml->getIntAttribute ("outputMode", (int) OutputMode::normalized));
    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
    slimChanged.store (false);   // the file's loaded with it, below

    // A missing file's path is kept, for when it's there again
    const auto path = xml->getStringAttribute ("file");
    const auto newFile = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    if (newFile != file)
        setFile (newFile);
    else
        requestLoad (false);
}
