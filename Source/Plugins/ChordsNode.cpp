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

// The node's processing, its thread and its state. Its window is in ChordsEditor.cpp.

#include "ChordsNode.h"
#include "ChordModel.h"
#include "FiniteInput.h"

#include <thread>

ChordsNode::ChordsNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("Chords")
{
    InternalParameter::Options options;
    options.label = "s";
    options.valueToText = [] (float v) { return juce::String (v, 1) + " s"; };
    options.textToValue = [] (const juce::String& t) { return juce::jlimit (minDelay, maxDelay, t.getFloatValue()); };
    auto delay = std::make_unique<InternalParameter> ("delay", "Delay", juce::NormalisableRange<float> (minDelay, maxDelay, 0.1f), defaultDelay, options);
    delayParam = delay.get();
    addHostedParameter (std::move (delay));

    auto capo = InternalParameter::makeChoice ("capo", "Capo", getCapoNames(), 0);
    capoParam = capo.get();
    addHostedParameter (std::move (capo));

    auto spelling = InternalParameter::makeChoice ("spelling", "Spelling", { "Auto", "Sharps", "Flats" }, 0);
    spellingParam = spelling.get();
    addHostedParameter (std::move (spelling));
}

const juce::StringArray& ChordsNode::getCapoNames()
{
    static const juce::StringArray names { "No capo", "Capo 1", "Capo 2", "Capo 3", "Capo 4", "Capo 5", "Capo 6", "Capo 7", "Capo 8", "Capo 9",
                                           "Tuned down 1", "Tuned down 2", "Tuned down 3" };
    return names;
}

int ChordsNode::getSemitonesDown() const noexcept
{
    const int index = capoParam->getIndex();
    return index <= 9 ? index : 9 - index;
}

ChordsNode::~ChordsNode()
{
    cancelPendingUpdate();
    stopTimer();
    signalThreadShouldExit();
    wake.signal();
    stopThread (-1);
}

//==============================================================================
void ChordsNode::prepareToPlay (double sampleRate, int)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    fadeLength = juce::jmax (1, (int) (0.03 * rate));
    line.setSize (juce::jmax (1, getTotalNumInputChannels()), (int) std::ceil (maxDelay * rate) + fadeLength + 1);     // with room to fade in at the longest
    line.clear();
    writePosition = kept = 0;
    fadeLeft = 0;
    currentDelay = nextDelay = delaySamples (rate);

    wantedLatency.store (isBypassed.load() ? 0 : currentDelay);
    setLatencySamples (wantedLatency.load());

    {
        const std::lock_guard<std::mutex> held (ringLock);
        if (const auto size = (size_t) std::ceil (ringSeconds * rate); ring.size() != size)
            ring = std::vector<std::atomic<float>> (size);
        validFrom.store (written.load());
        preparedRate.store (rate);
        restart.store (true);
    }
}

int ChordsNode::delaySamples (double sampleRate) const noexcept
{
    return juce::jlimit (0, juce::jmax (0, line.getNumSamples() - 1), juce::roundToInt (delayParam->get() * sampleRate));
}

void ChordsNode::timerCallback()
{
    stopTimer();
    setLatencySamples (wantedLatency.load());
}

void ChordsNode::reset()
{
    // The graph resets it as its bypass is turned off, taking it not to have been processed meanwhile.
    // But it was, so what it has is up to date. Unmuted after a while, it's suspended, and what it has is old
    if (isBypassed.load() && ! isSuspended())
        return;

    emptyLine.store (true);
}

void ChordsNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)            { process (buffer, false); }
void ChordsNode::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)    { process (buffer, true); }

void ChordsNode::process (juce::AudioBuffer<float>& buffer, bool bypassed) noexcept
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples(), length = line.getNumSamples();
    const int numChannels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels(), line.getNumChannels());

    if (numSamples == 0 || numChannels == 0 || length < 2)
        return;

    isBypassed.store (bypassed, std::memory_order_relaxed);

    if (emptyLine.exchange (false))
    {
        kept = 0;
        validFrom.store (written.load (std::memory_order_relaxed));
        restart.store (true);
    }

    // One that isn't a number would be heard again after the delay, and spoil the detection for seconds
    replaceNonFiniteSamples (buffer, numChannels);

    if (const auto size = (int64_t) ring.size(); size > 0)
    {
        const int64_t start = written.load (std::memory_order_relaxed);
        size_t place = (size_t) (start % size);
        const float gain = 1.0f / (float) numChannels;
        for (int n = 0; n < numSamples; ++n)
        {
            float sum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                sum += buffer.getSample (ch, n);
            ring[place].store (sum * gain, std::memory_order_relaxed);
            if (++place == (size_t) size)
                place = 0;
        }
        written.store (start + numSamples);
    }

    const int wanted = delaySamples (preparedRate.load (std::memory_order_relaxed));

    if (const int latency = bypassed ? 0 : wanted; wantedLatency.exchange (latency) != latency)
        triggerAsyncUpdate();

    for (int n = 0; n < numSamples; ++n)
    {
        if (fadeLeft == 0 && wanted != currentDelay)
        {
            nextDelay = wanted;
            fadeLeft = fadeLength;
        }

        const auto place = [&] (int delay) { const int p = writePosition - delay; return p < 0 ? p + length : p; };
        const int from = place (currentDelay), to = place (nextDelay);

        // Silent until there's something from that long ago, then faded in
        kept = juce::jmin (length, kept + 1);
        const auto level = [&] (int delay) { return juce::jlimit (0.0f, 1.0f, (float) (kept - delay) / (float) fadeLength); };
        const float fade = (float) fadeLeft / (float) fadeLength;
        const float fromLevel = level (currentDelay) * (fadeLeft > 0 ? fade : 1.0f);
        const float toLevel = fadeLeft > 0 ? level (nextDelay) * (1.0f - fade) : 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* const data = buffer.getWritePointer (ch);
            auto* const held = line.getWritePointer (ch);
            held[writePosition] = data[n];

            if (! bypassed)
                data[n] = (fromLevel > 0.0f ? held[from] * fromLevel : 0.0f) + (toLevel > 0.0f ? held[to] * toLevel : 0.0f);
        }

        if (fadeLeft > 0 && --fadeLeft == 0)
            currentDelay = nextDelay;
        if (++writePosition == length)
            writePosition = 0;
    }
}

//==============================================================================
void ChordsNode::addViewer()
{
    if (viewers++ > 0)
        return;

    restart.store (true);
    listening.store (true);
    wake.signal();
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::normal);     // not low: on a busy Mac the chords would come too late
}

void ChordsNode::removeViewer()
{
    if (viewers > 0 && --viewers == 0)
        listening.store (false);
}

double ChordsNode::lookaheadFor (double delay) const noexcept
{
    // The rest of the delay is notice of the chord before it's heard
    return juce::jlimit (0.5, 2.0, delay - 1.5);
}

// Loads the model on a thread that isn't waited for: the first time on a Mac it takes several seconds and
// can't be cut short, and the node may be removed meanwhile. Whichever's done with it last deletes it
struct ChordsNode::Loader
{
    ChordModel model;
    bool loaded = false;            // once it's done
    juce::WaitableEvent done { true };

    static std::shared_ptr<Loader> start()
    {
        auto loader = std::make_shared<Loader>();
        const auto folder = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                                .getChildFile ("Contents/Resources/ChordModel").getFullPathName().toStdString();
        std::thread ([loader, folder]
        {
            loader->loaded = loader->model.load (folder);
            loader->done.signal();
        }).detach();
        return loader;
    }
};

void ChordsNode::run()
{
    std::shared_ptr<Loader> loader;
    ChordDsp::Detector detector;
    double rate = 0.0;              // the detector's
    int64_t consumed = 0, origin = 0;
    int failedRuns = 0;             // in a row

    const auto fail = [this] (const std::string& error)
    {
        const std::lock_guard<std::mutex> held (lock);
        published.state = State::failed;
        published.error = juce::String (error);
    };
    std::vector<float> chunk (4096);

    while (! threadShouldExit())
    {
        if (! listening.load())
        {
            {
                const std::lock_guard<std::mutex> held (lock);
                if (published.state != State::failed)
                    published.state = State::idle;
            }
            wake.wait (-1);
            continue;
        }

        if (loader == nullptr)
        {
            {
                const std::lock_guard<std::mutex> held (lock);
                published.state = State::loading;
            }

            loader = Loader::start();
            while (! loader->done.wait (20))
                if (threadShouldExit())
                    return;

            if (! loader->loaded)
                return fail (loader->model.getError());

            restart.store (true);
        }

        if (preparedRate.load() <= 0.0)
        {
            // Loaded, but there's no audio yet
            {
                const std::lock_guard<std::mutex> held (lock);
                published.state = State::listening;
            }
            wake.wait (20);
            continue;
        }

        const double lookahead = lookaheadFor (delayParam->get());

        if (restart.exchange (false))
        {
            // Read after the flag's taken: if it changes from here on, the flag is set again
            rate = preparedRate.load();
            failedRuns = 0;

            // From a little before what's heard now, as far as there's anything from then
            const auto back = (int64_t) ((delayParam->get() + catchUpSeconds) * rate);
            origin = consumed = std::max (validFrom.load(), written.load() - back);

            ChordDsp::Detector::Settings settings;
            settings.lookahead = lookahead;
            detector.prepare (rate, [&model = loader->model, &failedRuns] (const float* in, float* out)
            {
                const bool ran = model.run (in, out);
                failedRuns = ran ? 0 : failedRuns + 1;
                return ran;
            }, settings);
        }

        detector.setLookahead (lookahead);

        while (! threadShouldExit() && ! restart.load() && listening.load())
        {
            int count = 0;
            {
                const std::lock_guard<std::mutex> held (ringLock);
                const auto size = (int64_t) ring.size();
                const int64_t ready = written.load() - consumed;

                // Too far behind, so what's next is about to be written over: it starts afresh
                if (ready > size - (int64_t) (0.5 * rate))
                {
                    restart.store (true);
                    break;
                }

                count = (int) std::min<int64_t> (ready, (int64_t) chunk.size());
                for (int i = 0; i < count; ++i)
                    chunk[(size_t) i] = ring[(size_t) ((consumed + i) % size)].load (std::memory_order_relaxed);
            }

            if (count <= 0)
                break;

            detector.push (chunk.data(), count);
            consumed += count;
        }

        // Once may be chance, but not a second or so of it
        if (failedRuns >= 5)
            return fail (loader->model.getError());

        // Its chords would be on the old clock
        if (restart.load() || ! listening.load())
            continue;

        {
            const std::lock_guard<std::mutex> held (lock);
            published.state = State::listening;
            published.settled = detector.getSettledSeconds();
            published.tuning = detector.getTuning();
            published.neuralEngine = loader->model.isOnNeuralEngine();
            publishedOrigin = origin;
            publishedRate = rate;

            // From the last one that began before the window's history
            const auto& all = detector.getChanges();
            const double oldest = published.settled - maxDelay - historySeconds;
            auto first = all.end() - 1;
            while (first != all.begin() && first->start > oldest)
                --first;
            published.changes.assign (first, all.end());
        }

        wake.wait (10);
    }
}

ChordsNode::Snapshot ChordsNode::getSnapshot() const
{
    const std::lock_guard<std::mutex> held (lock);
    auto s = published;
    s.bypassed = isBypassed.load (std::memory_order_relaxed);
    if (publishedRate > 0.0)
        s.heard = (double) (written.load() - publishedOrigin) / publishedRate - (double) delayParam->get();
    return s;
}

//==============================================================================
bool ChordsNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    return ! in.isDisabled() && in == layouts.getMainOutputChannelSet();
}

void ChordsNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Chords";
    description.uniqueId = 0x43485244; // "CHRD"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void ChordsNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("CHORDS_SETTINGS");
    xml.setAttribute ("delay", delayParam->get());
    xml.setAttribute ("capo", capoParam->getIndex());
    xml.setAttribute ("spelling", spellingParam->getIndex());
    copyXmlToBinary (xml, destData);
}

void ChordsNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("CHORDS_SETTINGS"))
    {
        const auto delay = (float) xml->getDoubleAttribute ("delay", defaultDelay);
        delayParam->set (std::isfinite (delay) ? juce::jlimit (minDelay, maxDelay, delay) : defaultDelay);
        capoParam->set ((float) juce::jlimit (0, getCapoNames().size() - 1, xml->getIntAttribute ("capo", 0)));
        spellingParam->set ((float) juce::jlimit (0, 2, xml->getIntAttribute ("spelling", 0)));

        // At once as a preset loads, rather than rebuilding the graph again just after
        if (line.getNumSamples() > 0 && ! isBypassed.load() && juce::MessageManager::existsAndIsCurrentThread())
        {
            wantedLatency.store (delaySamples (preparedRate.load()));
            setLatencySamples (wantedLatency.load());
        }
    }
}
