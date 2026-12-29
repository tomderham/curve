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

#include "IRLoaderNode.h"
#include "SavedPath.h"
#include "../UI/CurveFolders.h"
#include "FileTree.h"

//==============================================================================
/** Reads the file, brings it to the session's rate, builds the engine and offers it to the
    player, off the audio and message threads. Only the newest request is worked on. Also deletes
    the engines the player has finished with. */
class IRLoaderNode::Loader final : public juce::Thread
{
public:
    struct Job
    {
        juce::File file;
        double rate = 0.0;      // 0: not prepared yet, so only read
        int inputs = 2;
        double length = 1.0;

        bool operator== (const Job& o) const
        {
            return file == o.file && juce::exactlyEqual (rate, o.rate) && inputs == o.inputs && juce::exactlyEqual (length, o.length);
        }
    };

    explicit Loader (IRLoaderNode& o) : juce::Thread ("IR Loader"), owner (o)
    {
        formats.registerBasicFormats();
    }

    ~Loader() override
    {
        signalThreadShouldExit();
        notify();
        stopThread (4000);
    }

    /** With force, even if it's what was asked for last (to read the file again). */
    void post (const Job& job, bool force)
    {
        {
            const juce::ScopedLock sl (lock);
            if (! force && hasPosted && job == lastPosted)
                return;

            // Until it's loaded, the IR's share of Mix is silent; with no file, or if this one fails, the
            // input passes through. Only for a job that will run: one already done has set it
            owner.player.setExpecting (job.file != juce::File());
            lastPosted = job;
            hasPosted = true;
            pending = job;
            hasPending = true;
            if (job.file != juce::File() && (force || job.file != info.file))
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
                    job = pending;
                    hasPending = false;
                    working = true;
                    have = true;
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
    struct InfoWithFile : Info
    {
        juce::File file;
    };

    void load (const Job& job)
    {
        if (job.file == juce::File())
        {
            raw.clear();
            cachedFile = juce::File();
            fail (job, Info::Status::none);
            return;
        }

        const auto modified = job.file.getLastModificationTime();
        if (job.file != cachedFile || modified != cachedTime || raw.empty())
        {
            raw.clear();
            resampled.clear();
            resampledRate = 0.0;
            cachedFile = job.file;
            cachedTime = modified;

            if (! job.file.existsAsFile())
            {
                fail (job, Info::Status::missing);
                return;
            }

            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (job.file));
            // A rate no real file has (a damaged header) would ask for more memory than there is
            if (reader == nullptr || reader->lengthInSamples <= 0 || ! (reader->sampleRate >= minFileRate)
                || reader->sampleRate > maxFileRate || reader->numChannels == 0)
            {
                fail (job, Info::Status::unreadable);
                return;
            }

            // 1, 2 or 4 channels: 3 are read as stereo, more than 4 as true stereo
            const int fileChannels = (int) reader->numChannels;
            const int channels = fileChannels >= 4 ? 4 : juce::jmin (2, fileChannels);
            const auto limit = (juce::int64) (maxSeconds * reader->sampleRate);
            const int length = (int) juce::jmin (reader->lengthInSamples, limit);

            raw.assign ((size_t) channels, std::vector<float> ((size_t) length, 0.0f));
            std::vector<float*> pointers;
            for (auto& c : raw)
                pointers.push_back (c.data());
            if (! reader->read (pointers.data(), channels, 0, length))
            {
                raw.clear();
                fail (job, Info::Status::unreadable);
                return;
            }

            // Its trailing silence left off (below -120 dB of the peak), as the engine would, so
            // the picture and Length match what plays
            // A NaN or infinity in the file is left out, as it would silence everything after it
            float peak = 0.0f;
            for (auto& c : raw)
                for (float& v : c)
                {
                    if (! std::isfinite (v))
                        v = 0.0f;
                    peak = juce::jmax (peak, std::abs (v));
                }
            size_t audible = 0;
            for (const auto& c : raw)
                for (size_t n = c.size(); n > audible; --n)
                    if (std::abs (c[n - 1]) > peak * 1.0e-6f)
                    {
                        audible = n;
                        break;
                    }
            for (auto& c : raw)
                c.resize (juce::jmax ((size_t) 1, audible));

            fileRate = reader->sampleRate;
            fileChannelCount = fileChannels;
            wasCut = reader->lengthInSamples > limit;
            envelope = ConvolutionDsp::envelopeDb (raw, 400);
            isCabinet = ConvolutionDsp::ringSeconds (raw, fileRate) < cabinetSeconds;
        }

        // A silent file has nothing to draw, and says so
        const bool isSilent = std::all_of (raw.begin(), raw.end(), [] (const auto& c)
                                           { return std::all_of (c.begin(), c.end(), [] (float x) { return x == 0.0f; }); });
        if (isSilent)
            envelope.clear();

        const auto response = isCabinet && ! isSilent ? ConvolutionDsp::responseDb (raw, fileRate, job.length, 160, responseLowHz, responseHighHz)
                                        : std::vector<float>();

        // At the session's rate, kept for Length's changes
        if (job.rate > 0.0 && ! juce::exactlyEqual (resampledRate, job.rate))
        {
            resampled.clear();
            for (const auto& c : raw)
            {
                if (threadShouldExit())
                    return;
                resampled.push_back (ConvolutionDsp::resample (c, fileRate, job.rate, [this] { return threadShouldExit(); }));
            }
            if (threadShouldExit())
            {
                resampled.clear();
                return;
            }
            resampledRate = job.rate;
        }

        // Asked for something else meanwhile: that instead
        if (newerJobWaiting())
            return;

        auto engine = job.rate > 0.0 ? ConvolutionDsp::makeEngine (resampled, job.rate, job.inputs, job.length) : nullptr;

        {
            // Looked at again, and all of it with the lock, so a job asked for meanwhile isn't undone
            const juce::ScopedLock sl (lock);
            if (hasPending)
                return;

            if (engine != nullptr)
            {
                owner.player.offer (std::move (engine));
                owner.player.setExpecting (true);
            }

            info = {};
            info.file = job.file;
            info.status = Info::Status::loaded;
            info.numChannels = fileChannelCount;
            info.fileSampleRate = fileRate;
            info.seconds = raw.empty() ? 0.0 : (double) raw[0].size() / fileRate;
            info.cut = wasCut;
            info.envelopeDb = envelope;
            info.responseDb = response;
        }
        owner.triggerAsyncUpdate();
    }

    /** No IR to play: the input passes through. Unless something else has been asked for since. */
    void fail (const Job& job, Info::Status status)
    {
        auto engine = job.rate > 0.0 ? ConvolutionDsp::makeEngine ({}, job.rate, job.inputs, 1.0) : nullptr;

        {
            const juce::ScopedLock sl (lock);
            if (hasPending)
                return;

            owner.player.setExpecting (false);
            if (engine != nullptr)
                owner.player.offer (std::move (engine));

            info = {};
            info.file = job.file;
            info.status = status;
        }
        owner.triggerAsyncUpdate();
    }

    bool newerJobWaiting() const
    {
        const juce::ScopedLock sl (lock);
        return hasPending;
    }

    IRLoaderNode& owner;
    juce::AudioFormatManager formats;
    juce::CriticalSection lock;
    Job pending, lastPosted;
    bool hasPending = false, hasPosted = false, working = false;
    InfoWithFile info;

    // Only the loader's thread uses these
    juce::File cachedFile;
    juce::Time cachedTime;
    std::vector<std::vector<float>> raw, resampled;
    double fileRate = 0.0, resampledRate = 0.0;
    int fileChannelCount = 0;
    bool wasCut = false, isCabinet = false;
    std::vector<float> envelope;
};

//==============================================================================
IRLoaderNode::IRLoaderNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    const auto percent = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };

    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = percent;
        mixParam = add (std::make_unique<InternalParameter> ("mix", "Mix", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = percent;
        lengthParam = add (std::make_unique<InternalParameter> ("length", "Length", juce::NormalisableRange<float> (1.0f, 100.0f, 0.1f), 100.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "ms";
        options.valueToText = [] (float v) { return (v < 9.95f ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " ms"; };
        juce::NormalisableRange<float> range (0.0f, (float) ConvolutionDsp::maxPreDelayMs, 0.1f);
        range.setSkewForCentre (40.0f);
        preDelayParam = add (std::make_unique<InternalParameter> ("preDelay", "Pre-delay", range, 0.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v) { return v <= 20.01f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            return t == "off" ? 20.0f : t.getFloatValue();
        };
        juce::NormalisableRange<float> range (20.0f, 1000.0f, 1.0f);
        range.setSkewForCentre (150.0f);
        lowCutParam = add (std::make_unique<InternalParameter> ("lowCut", "Low Cut", range, 20.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v)
        {
            return v >= 19999.0f ? juce::String ("Off") : (v < 9950.0f ? juce::String (v / 1000.0f, 1) : juce::String (juce::roundToInt (v / 1000.0f))) + " kHz";
        };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            if (t == "off")
                return 20000.0f;
            const float v = t.getFloatValue();
            return t.contains ("k") || v < 100.0f ? v * 1000.0f : v;
        };
        juce::NormalisableRange<float> range (1000.0f, 20000.0f, 10.0f);
        range.setSkewForCentre (5000.0f);
        highCutParam = add (std::make_unique<InternalParameter> ("highCut", "High Cut", range, 20000.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = percent;
        widthParam = add (std::make_unique<InternalParameter> ("width", "Width", juce::NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
        // With Auto Level off, an IR is as loud as its file, and files can be 40 dB apart
        levelParam = add (std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (-48.0f, 48.0f, 0.1f), 0.0f, options));
    }

    autoLevelParam = add (InternalParameter::makeBool ("autoLevel", "Auto Level", true));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    // Momentary: each time one is set on, it steps to another IR and goes back off
    nextParam = add (InternalParameter::makeBool ("nextIr", "Next IR", false));
    previousParam = add (InternalParameter::makeBool ("previousIr", "Previous IR", false));

    // Last, so the others keep their places for a host that goes by them
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return v < 0.05f ? juce::String ("Off") : juce::String (juce::jmax (1, juce::roundToInt (v))) + "%"; };
        options.textToValue = [] (const juce::String& text) { return text.trim().getFloatValue(); };   // "Off" is 0
        overloadParam = add (std::make_unique<InternalParameter> ("overload", "Overload", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, options));
    }

    for (auto* p : { nextParam, previousParam, lengthParam })
        p->addListener (this);

    loader = std::make_unique<Loader> (*this);
    presets.attach (*this);
}

IRLoaderNode::~IRLoaderNode()
{
    for (auto* p : { nextParam, previousParam, lengthParam })
        p->removeListener (this);
    loader.reset();   // before the player it hands engines to

    // Once the loader's stopped, so it can't ask for another
    cancelPendingUpdate();
}

InternalParameter* IRLoaderNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

//==============================================================================
bool IRLoaderNode::canOpen (const juce::File& f)
{
    return f.existsAsFile() && f.hasFileExtension ("wav;wave;aif;aiff;flac;caf") && ! f.getFileName().startsWith (".");
}

juce::Array<juce::File> IRLoaderNode::listIrs (const juce::File& folder)
{
    return FileTree::list (folder, fileWildcard);
}

void IRLoaderNode::setFile (const juce::File& newFile)
{
    if (newFile != file)
        presets.savedSettingChanged();
    file = newFile;
    loader->post ({ file, preparedRate, preparedInputs, lengthParam->get() / 100.0 }, true);
    sendChangeMessage();
}

void IRLoaderNode::step (int direction)
{
    // With none open, the first or last in the chosen folder's tree, subfolders and all
    const auto folder = file.getParentDirectory();
    if (file == juce::File() || ! folder.isDirectory())
    {
        const auto tree = FileTree::scan (CurveFolders::get (CurveFolders::Kind::impulseResponses), fileWildcard);
        const auto start = direction > 0 ? tree.first() : tree.last();
        if (start != juce::File())
            setFile (start);
        return;
    }

    // Otherwise through the file's own folder
    const auto list = listIrs (folder);
    if (list.isEmpty())
        return;

    const int index = list.indexOf (file);
    const int count = list.size();
    const int next = index < 0 ? (direction > 0 ? 0 : count - 1)
                               : ((index + direction) % count + count) % count;
    if (list[next] != file)
        setFile (list[next]);
}

IRLoaderNode::Info IRLoaderNode::getInfo() const
{
    auto info = loader->getInfo();
    if (file == juce::File())
        return {};
    return info;
}

bool IRLoaderNode::waitUntilLoaded (int milliseconds)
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

void IRLoaderNode::requestLoad()
{
    loader->post ({ file, preparedRate, preparedInputs, lengthParam->get() / 100.0 }, false);
}

void IRLoaderNode::parameterValueChanged (int index, float newValue)
{
    if (index == lengthParam->getParameterIndex())
    {
        lengthChanged.store (true);
        triggerAsyncUpdate();
        return;
    }

    if (newValue < 0.5f)
        return;

    pendingSteps.fetch_add (index == nextParam->getParameterIndex() ? 1 : -1);
    triggerAsyncUpdate();
}

void IRLoaderNode::handleAsyncUpdate()
{
    // Back off, without telling anyone, so the next press sets them on again
    nextParam->setValue (0.0f);
    previousParam->setValue (0.0f);

    for (auto steps = pendingSteps.exchange (0); steps != 0; steps += steps > 0 ? -1 : 1)
        step (steps > 0 ? 1 : -1);

    if (lengthChanged.exchange (false))
        requestLoad();

    // And the loader's news, for the window
    sendChangeMessage();
}

//==============================================================================
ConvolutionDsp::Settings IRLoaderNode::currentSettings() const
{
    ConvolutionDsp::Settings s;
    s.mix = mixParam->get() / 100.0;
    s.preDelayMs = preDelayParam->get();
    s.lowCutHz = lowCutParam->get();
    s.highCutHz = highCutParam->get();
    s.width = widthParam->get() / 100.0;
    s.levelDb = levelParam->get();
    s.overload = overloadParam->get() / 100.0;
    s.autoLevel = autoLevelParam->isOn();
    return s;
}

double IRLoaderNode::cutsDb (double hz, double lowCutHz, double highCutHz) const
{
    // As the player has them
    const double rate = preparedRate > 0.0 ? preparedRate : 48000.0;
    if (hz >= 0.5 * rate)
        return 0.0;
    double db = 0.0;
    ConvolutionDsp::Biquad f;
    if (lowCutHz > ConvolutionDsp::lowCutOffHz + 0.01)
    {
        f.set (true, lowCutHz, rate);
        db += f.gainDb (hz, rate);
    }
    if (highCutHz < ConvolutionDsp::highCutOffHz - 0.01)
    {
        f.set (false, highCutHz, rate);
        db += f.gainDb (hz, rate);
    }
    return db;
}

double IRLoaderNode::getTailLengthSeconds() const
{
    return player.irSeconds() + preDelayParam->get() / 1000.0;
}

void IRLoaderNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    preparedInputs = getTotalNumInputChannels() == 1 ? 1 : 2;
    player.setSettings (currentSettings());
    player.prepare (preparedRate, preparedInputs, juce::jmax (1, samplesPerBlock));
    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    monoBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    requestLoad();   // for this rate, unless it's what's playing
}

void IRLoaderNode::releaseResources()
{
}

void IRLoaderNode::reset()
{
    player.setSettings (currentSettings());
    player.reset();
}

void IRLoaderNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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

void IRLoaderNode::processStereo (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // Not yet prepared: the input passes through
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0 || preparedRate <= 0.0)
        return;

    player.setSettings (currentSettings());
    const bool monoInput = getTotalNumInputChannels() == 1;

    // Bypassed and faded out: the input passes through (to both sides, from a mono input), and
    // nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
    {
        if (monoInput)
            buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
        return;
    }

    // Switched back on: with nothing of what was playing when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        player.reset();

    if (! bypassed && bypassMix <= 0.0f)
    {
        player.process (buffer.getWritePointer (0), buffer.getWritePointer (1), monoInput, numSamples);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * preparedRate));
    const float target = bypassed ? 1.0f : 0.0f;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        dryBuffer.copyFrom (0, 0, buffer, 0, start, length);
        dryBuffer.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);

        player.process (buffer.getWritePointer (0, start), buffer.getWritePointer (1, start), monoInput, length);

        float mix = bypassMix;
        for (int n = 0; n < length; ++n)
        {
            mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* out = buffer.getWritePointer (ch, start);
                out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
            }
        }
        bypassMix = mix;
    }
}

bool IRLoaderNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;

    return inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo();
}

void IRLoaderNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "IR Loader";
    description.uniqueId = 0x49524c44; // "IRLD"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

//==============================================================================
void IRLoaderNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("IR_LOADER_SETTINGS");
    xml.setAttribute ("file", Curve::SavedPath::fromFile (file));
    for (auto* p : { mixParam, lengthParam, preDelayParam, lowCutParam, highCutParam, widthParam, levelParam, overloadParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    for (auto* p : { autoLevelParam, bypassParam })
        xml.setAttribute (p->getParameterID(), p->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void IRLoaderNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls and the file, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("IR_LOADER_SETTINGS"))
        return;

    for (auto* p : { mixParam, lengthParam, preDelayParam, lowCutParam, highCutParam, widthParam, levelParam, overloadParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
    autoLevelParam->set (xml->getBoolAttribute ("autoLevel", true) ? 1.0f : 0.0f);
    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);

    // A missing file's path is kept, for when it's there again
    const auto path = xml->getStringAttribute ("file");
    const auto newFile = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    if (newFile != file)
        setFile (newFile);
    else
        requestLoad();
}
