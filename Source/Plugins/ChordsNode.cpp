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

// The node's processing and its state. Its window is in ChordsEditor.cpp.

#include "ChordsNode.h"
#include "FiniteInput.h"

ChordsNode::ChordsNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      listener ("Chords", 4.0, maxDelay + historySeconds, [this] { return ChordListener::Timing { delayParam->get(), lookaheadFor (delayParam->get()) }; })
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

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));
}

ChordsNode::~ChordsNode()
{
    stopTimer();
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

//==============================================================================
void ChordsNode::prepareToPlay (double sampleRate, int)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    fadeLength = juce::jmax (1, (int) (0.03 * rate));
    line.setSize (juce::jmax (1, getTotalNumInputChannels()), (int) std::ceil (maxDelay * rate) + fadeLength + 1);     // with room to fade in at the longest
    line.clear();
    writePosition = kept = 0;
    fadeLeft = 0;
    preparedRate = rate;
    currentDelay = nextDelay = delaySamples();

    bypassMix = isBypassed() ? 1.0f : 0.0f;
    bypassStep = (float) (1.0 / (0.015 * rate));

    wantedLatency.store (isBypassed() ? 0 : currentDelay);
    setLatencySamples (wantedLatency.load());

    listener.prepare (rate);
}

int ChordsNode::delaySamples() const noexcept
{
    return juce::jlimit (0, juce::jmax (0, line.getNumSamples() - 1), juce::roundToInt (delayParam->get() * preparedRate));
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
    if (graphBypasses.load() && ! isSuspended())
        return;

    emptyLine.store (true);
}

void ChordsNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)            { process (buffer, false); }
void ChordsNode::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)    { process (buffer, true); }

void ChordsNode::process (juce::AudioBuffer<float>& buffer, bool bypassedByGraph) noexcept
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples(), length = line.getNumSamples();
    const int numChannels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels(), line.getNumChannels());

    if (numSamples == 0 || numChannels == 0 || length < 2)
        return;

    // The graph fades to and from its own bypass, so that's switched at once. Its own is faded here
    const bool wasBypassedByGraph = graphBypasses.exchange (bypassedByGraph, std::memory_order_relaxed);
    const bool bypassed = isBypassed();
    const float mixTarget = bypassed ? 1.0f : 0.0f;
    if (bypassedByGraph || wasBypassedByGraph)
        bypassMix = mixTarget;

    if (emptyLine.exchange (false))
    {
        kept = 0;
        listener.forget();
    }

    // One that isn't a number would be heard again after the delay, and spoil the detection for seconds
    replaceNonFiniteSamples (buffer, numChannels);

    listener.push (buffer, numChannels);

    const int wanted = delaySamples();

    if (const int latency = bypassed ? 0 : wanted; wantedLatency.exchange (latency) != latency)
        latencyChanged.notify();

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

            if (bypassMix < 1.0f)
            {
                const float delayed = (fromLevel > 0.0f ? held[from] * fromLevel : 0.0f) + (toLevel > 0.0f ? held[to] * toLevel : 0.0f);
                data[n] = bypassMix > 0.0f ? delayed + bypassMix * (data[n] - delayed) : delayed;
            }
        }

        bypassMix = bypassMix < mixTarget ? juce::jmin (mixTarget, bypassMix + bypassStep) : juce::jmax (mixTarget, bypassMix - bypassStep);

        if (fadeLeft > 0 && --fadeLeft == 0)
            currentDelay = nextDelay;
        if (++writePosition == length)
            writePosition = 0;
    }
}

//==============================================================================
double ChordsNode::lookaheadFor (double delay) const noexcept
{
    // The rest of the delay is notice of the chord before it's heard
    return juce::jlimit (0.5, 2.0, delay - 1.5);
}

ChordsNode::Snapshot ChordsNode::getSnapshot() const
{
    auto s = listener.getSnapshot();
    s.bypassed = isBypassed();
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
    xml.setAttribute ("bypass", bypassParam->isOn());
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

        bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);

        // At once as a preset loads, rather than rebuilding the graph again just after
        if (line.getNumSamples() > 0 && juce::MessageManager::existsAndIsCurrentThread())
        {
            const int latency = isBypassed() ? 0 : delaySamples();
            wantedLatency.store (latency);
            setLatencySamples (latency);
        }
    }
}
