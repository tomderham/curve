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

#include "SpeakerEmulationNode.h"
#include "../AudioConstants.h"

//==============================================================================
/** Makes the responses again when the settings change, off the audio thread, and deletes the ones the
    player has finished with. Looks every 30 ms. */
class SpeakerEmulationNode::Builder final : public juce::Thread
{
public:
    explicit Builder (SpeakerEmulationNode& o) : juce::Thread ("Speaker Emulation"), owner (o) {}

    ~Builder() override
    {
        signalThreadShouldExit();
        notify();
        stopThread (4000);
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            owner.player.takeRetired();   // deleted here

            const double rate = owner.preparedRate.load();
            if (rate > 0.0)
            {
                busy = true;
                owner.build (rate, owner.currentSettings());
                busy = false;
            }

            wait (30);
        }
    }

    std::atomic<bool> busy { false };

private:
    SpeakerEmulationNode& owner;
};

//==============================================================================
SpeakerEmulationNode::SpeakerEmulationNode()
    : AudioPluginInstance (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v)
        {
            if (v <= (float) SpeakerEmulationDsp::ambienceOffDb)
                return juce::String ("Off");
            return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
        };
        options.textToValue = [] (const juce::String& t)
        {
            return t.trim().equalsIgnoreCase ("off") ? (float) SpeakerEmulationDsp::ambienceOffDb : t.getFloatValue();
        };
        auto p = std::make_unique<InternalParameter> ("ambience", "Ambience",
                                                      juce::NormalisableRange<float> ((float) SpeakerEmulationDsp::ambienceOffDb, 10.0f, 0.1f),
                                                      0.0f, options);
        ambienceParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        juce::NormalisableRange<float> range (100.0f * (float) SpeakerEmulationDsp::minSize, 100.0f * (float) SpeakerEmulationDsp::maxSize, 1.0f);
        range.setSkewForCentre (100.0f);
        auto p = std::make_unique<InternalParameter> ("size", "Size", range, 100.0f, options);
        sizeParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        auto p = std::make_unique<InternalParameter> ("damping", "Damping", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, options);
        dampingParam = p.get();
        addHostedParameter (std::move (p));
    }

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    builder = std::make_unique<Builder> (*this);
}

SpeakerEmulationNode::~SpeakerEmulationNode()
{
    builder.reset();   // before the player it hands responses to
}

SpeakerEmulationDsp::Settings SpeakerEmulationNode::currentSettings() const
{
    SpeakerEmulationDsp::Settings s;
    s.ambienceDb = ambienceParam->get();
    s.size = sizeParam->get() / 100.0;
    s.damping = dampingParam->get() / 100.0;
    return s;
}

double SpeakerEmulationNode::getTailLengthSeconds() const
{
    return SpeakerEmulationDsp::responseSeconds (currentSettings());
}

void SpeakerEmulationNode::build (double rate, const SpeakerEmulationDsp::Settings& settings)
{
    const std::lock_guard<std::mutex> lock (buildLock);
    if (std::abs (rate - builtRate) < 0.01 && settings == builtSettings)
        return;

    player.offer (std::make_unique<ConvolutionDsp::Engine> (SpeakerEmulationDsp::makeClassic (rate, settings), 2, false, rate, 1.0));
    builtRate = rate;
    builtSettings = settings;
}

bool SpeakerEmulationNode::waitUntilBuilt (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (juce::Time::getMillisecondCounter() < end)
    {
        {
            const std::lock_guard<std::mutex> lock (buildLock);
            if (std::abs (preparedRate.load() - builtRate) < 0.01 && currentSettings() == builtSettings && ! builder->busy)
                return true;
        }
        juce::Thread::sleep (5);
    }
    return false;
}

// Version 1. A preset from before Speaker Emulation had settings has no state: the defaults, which are
// the room as it was.
void SpeakerEmulationNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("SPEAKER_EMULATION_SETTINGS");
    for (auto* p : { ambienceParam, sizeParam, dampingParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    xml.setAttribute ("version", 1);
    copyXmlToBinary (xml, destData);
}

void SpeakerEmulationNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName ("SPEAKER_EMULATION_SETTINGS"))
        {
            ambienceParam->set ((float) xml->getDoubleAttribute ("ambience", 0.0));
            sizeParam->set ((float) xml->getDoubleAttribute ("size", 100.0));
            dampingParam->set ((float) xml->getDoubleAttribute ("damping", 0.0));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
}

//==============================================================================
bool SpeakerEmulationNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SpeakerEmulationNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    if (sampleRate <= 0.0)
        sampleRate = Curve::AudioConstants::defaultSampleRate;

    const int maxBlock = juce::jmax (1, samplesPerBlock);
    ConvolutionDsp::Settings s;
    s.autoLevel = false;   // the responses' own level
    player.setSettings (s);
    player.prepare (sampleRate, 2, maxBlock);   // keeps what's playing, if it's for this rate

    // Here, so there's a room from the start; changes are made by the builder (a few tens of ms)
    build (sampleRate, currentSettings());
    preparedRate = sampleRate;
    if (! builder->isThreadRunning())
        builder->startThread (juce::Thread::Priority::normal);

    dryBuffer.setSize (2, maxBlock, false, true, false);
    currentSampleRate = sampleRate;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
}

void SpeakerEmulationNode::reset()
{
    player.reset();
}

void SpeakerEmulationNode::releaseResources()
{
    dryBuffer.setSize (0, 0);
}

void SpeakerEmulationNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples();
    const int capacity = dryBuffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2 || capacity <= 0)
        return;

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: with nothing of what was playing when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        player.reset();

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    if (! bypassed && bypassMix <= 0.0f)
    {
        player.process (left, right, false, numSamples);
        return;
    }

    // Fading, in pieces no longer than the dry copy prepared
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;

    for (int start = 0; start < numSamples; start += capacity)
    {
        const int length = juce::jmin (capacity, numSamples - start);
        for (int ch = 0; ch < 2; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        player.process (left + start, right + start, false, length);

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

void SpeakerEmulationNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.manufacturerName = "Thomas Derham";
    description.version = "1.0";
    description.fileOrIdentifier = "SpeakerEmulation";
    description.uniqueId = 0x53504B52; // "SPKR"
    description.isInstrument = false;
    description.numInputChannels = 2;
    description.numOutputChannels = 2;
}
