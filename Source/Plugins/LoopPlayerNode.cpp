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


#include "LoopPlayerNode.h"
#include "AudioWake.h"

LoopPlayerNode::LoopPlayerNode()
    : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    formatManager.registerBasicFormats();

    InternalParameter::Options levelOptions;
    levelOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    auto levelP = std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, levelOptions);
    levelParam = levelP.get();
    addHostedParameter (std::move (levelP));

    readAhead.startThread (juce::Thread::Priority::normal);
    transport.addChangeListener (this);
}

LoopPlayerNode::~LoopPlayerNode()
{
    transport.removeChangeListener (this);
    transport.setSource (nullptr);
    readerSource = nullptr;
    readAhead.stopThread (1000);
}

bool LoopPlayerNode::audition (const juce::File& file)
{
    Curve::AudioWake::request();
    transport.stop();
    transport.setSource (nullptr);
    readerSource = nullptr;
    auditionFile = file;

    // Not an empty file, which, looped, would divide by its length. setSource() prepares it, if
    // the transport has been, and resamples it to the session's rate, so it keeps its own pitch
    if (std::unique_ptr<juce::AudioFormatReader> reader { formatManager.createReaderFor (file) };
        reader != nullptr && reader->lengthInSamples > 0 && reader->sampleRate > 0.0)
    {
        const auto rate = reader->sampleRate;
        readerSource = std::make_unique<juce::AudioFormatReaderSource> (reader.release(), true);
        readerSource->setLooping (true);
        transport.setSource (readerSource.get(), 32768, &readAhead, rate, 2);
        transport.setPosition (0.0);
        transport.start();
    }

    sendChangeMessage();
    return readerSource != nullptr;
}

void LoopPlayerNode::stopAudition()
{
    transport.stop();
    sendChangeMessage();
}

void LoopPlayerNode::changeListenerCallback (juce::ChangeBroadcaster*)
{
    sendChangeMessage();
}

void LoopPlayerNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    currentBlockSize = juce::jmax (1, samplesPerBlock);
    playBuffer.setSize (2, currentBlockSize);

    // Twice: the transport prepares its resampler before setting the ratio for the new rate, so a
    // loop at a higher rate than the interface's would otherwise resize it on the audio thread
    transport.prepareToPlay (currentBlockSize, currentSampleRate);
    transport.prepareToPlay (currentBlockSize, currentSampleRate);
    level.reset (currentSampleRate, 0.05);
    level.setCurrentAndTargetValue (levelParam->get());
}

void LoopPlayerNode::releaseResources()
{
    transport.releaseResources();
}

void LoopPlayerNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();

    // Nothing comes in: what's in the buffer is left from elsewhere in the graph
    buffer.clear();

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0)
                transportTempo.store (*bpm, std::memory_order_relaxed);

    if (playBuffer.getNumSamples() <= 0)
        return;

    // A bigger block than it was prepared for is played in parts
    for (int done = 0; done < numSamples;)
    {
        const auto chunk = juce::jmin (numSamples - done, playBuffer.getNumSamples());
        juce::AudioSourceChannelInfo info (&playBuffer, 0, chunk);
        transport.getNextAudioBlock (info);

        level.setTargetValue (levelParam->get());
        const bool mono = buffer.getNumChannels() == 1;

        for (int i = 0; i < chunk; ++i)
        {
            const auto gain = level.getNextValue();

            if (mono)
            {
                buffer.getWritePointer (0)[done + i] += 0.5f * (playBuffer.getSample (0, i) + playBuffer.getSample (1, i)) * gain;
                continue;
            }

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.getWritePointer (ch)[done + i] += playBuffer.getSample (juce::jmin (ch, 1), i) * gain;
        }

        done += chunk;
    }
}

void LoopPlayerNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("LOOPPLAYER");
    xml.setAttribute ("level", (double) levelParam->get());

    if (auto browser = browserState.createXml())
        xml.addChildElement (browser.release());

    copyXmlToBinary (xml, destData);
}

void LoopPlayerNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("LOOPPLAYER"))
    {
        levelParam->setValueNotifyingHost ((float) xml->getDoubleAttribute ("level", 1.0));

        // Copied into the tree the window listens to, rather than replacing it
        if (auto* browser = xml->getChildByName ("BROWSER"))
            browserState.copyPropertiesFrom (juce::ValueTree::fromXml (*browser), nullptr);

        sendChangeMessage();
    }
}

bool LoopPlayerNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet().isDisabled()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void LoopPlayerNode::describe (juce::PluginDescription& description)
{
    description.name = "Loop Player";
    description.descriptiveName = "Finds and plays loops from your loop folders";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "LoopPlayer";
    description.uniqueId = 0x4C504C59; // "LPLY"
    description.isInstrument = false;
    description.numInputChannels = 0;
    description.numOutputChannels = 2;
}
