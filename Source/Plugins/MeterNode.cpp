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

#include "MeterNode.h"

//==============================================================================
MeterNode::MeterNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), false))
{
}

void MeterNode::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    for (auto& dsp : dsps)
        dsp.prepare (sampleRate);

    loudnessMatch.prepare (sampleRate);
    loudnessOffset.store (noOffset, std::memory_order_relaxed);
    currentSampleRate.store (sampleRate, std::memory_order_relaxed);
}

void MeterNode::setMeasuring (bool shouldMeasure) noexcept
{
    measuring.store (shouldMeasure, std::memory_order_relaxed);

    for (auto& dsp : dsps)
        dsp.setMeasuring (shouldMeasure);

    if (shouldMeasure)
        matchResetRequested.store (true, std::memory_order_relaxed);
}

void MeterNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (getMainBusNumInputChannels(), buffer.getNumChannels(), MeterDsp::maxChannels);
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    LoudnessMatch::Inputs inputs {};
    const int numInputs = juce::jmin (getBusCount (true), maxInputs);
    const bool copying = spectrumWanted.load (std::memory_order_relaxed);
    const auto sampleRate = currentSampleRate.load (std::memory_order_relaxed);

    for (int k = 0; k < numInputs; ++k)
    {
        const auto* bus = getBus (true, k);
        const int first = getChannelIndexInProcessBlockBuffer (true, k, 0);

        // B can be off, in Configure Audio I/O
        if (bus == nullptr || bus->getNumberOfChannels() < numChannels || first + numChannels > buffer.getNumChannels())
            continue;

        const auto* const* data = buffer.getArrayOfReadPointers() + first;
        dsps[(size_t) k].process (data, numChannels, numSamples);

        for (int ch = 0; ch < numChannels; ++ch)
            inputs[(size_t) k][(size_t) ch] = data[ch];

        if (copying)
            spectrumFifos[(size_t) k].push (data[0], data[numChannels - 1], numSamples, sampleRate);    // drops samples if the window stalls
    }

    if (numInputs < 2 || ! measuring.load (std::memory_order_relaxed))
        return;

    if (matchResetRequested.exchange (false, std::memory_order_relaxed))
    {
        loudnessMatch.reset();
        loudnessOffset.store (noOffset, std::memory_order_relaxed);
    }

    loudnessMatch.setWindow (averageTime.load (std::memory_order_relaxed) * LoudnessMatch::blocksPerSecond);

    if (loudnessMatch.process (inputs, numSamples))
    {
        const auto a = loudnessMatch.getLoudness (0), b = loudnessMatch.getLoudness (1);
        const bool both = a > LoudnessMatch::noLoudness && b > LoudnessMatch::noLoudness;
        loudnessOffset.store (both ? b - a : noOffset, std::memory_order_relaxed);
    }
}

void MeterNode::setComparing (bool shouldCompare)
{
    if (shouldCompare == isComparing())
        return;

    Curve::NodeBuses::change (*this, [this, shouldCompare]
    {
        if (shouldCompare)
            addBus (true);
        else
            removeBus (true);
    });

    resetComparison();
}

void MeterNode::setAverageSeconds (int seconds) noexcept
{
    // The nearest it can be, e.g. from a preset made by hand
    const auto* nearest = std::min_element (std::begin (averageSeconds), std::end (averageSeconds),
                                            [seconds] (int a, int b) { return std::abs (a - seconds) < std::abs (b - seconds); });
    averageTime.store (*nearest, std::memory_order_relaxed);
}

void MeterNode::resetComparison() noexcept
{
    for (auto& dsp : dsps)
        dsp.requestLoudnessReset();

    matchResetRequested.store (true, std::memory_order_relaxed);
    loudnessOffset.store (noOffset, std::memory_order_relaxed);
}

bool MeterNode::canApplyBusCountChange (bool isInput, bool isAddingBuses, BusProperties& outNewBusProperties)
{
    if (! isAddingBuses)
        return canRemoveBus (isInput);
    if (! canAddBus (isInput))
        return false;

    outNewBusProperties.busName = "B";
    outNewBusProperties.defaultLayout = getChannelLayoutOfBus (true, 0);   // as wide as the first
    outNewBusProperties.isActivatedByDefault = true;
    return true;
}

juce::String MeterNode::getBusDisplayName (bool isInput, int bus) const
{
    if (! isInput)
        return "Output";
    return ! isComparing() ? "Input" : bus == 0 ? "A" : "B";
}

bool MeterNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (layouts.inputBuses.size() > maxInputs || layouts.outputBuses.size() > 1)
        return false;

    // The second input: off, or as wide as the first
    if (layouts.inputBuses.size() > 1)
        if (const auto& second = layouts.inputBuses.getReference (1); ! second.isDisabled() && second != inSet)
            return false;

    return (inSet.size() == 1 || inSet.size() == 2) && (outSet.isDisabled() || outSet == inSet);
}

void MeterNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Meter";
    description.uniqueId = 0x4D455452; // "METR"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void MeterNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("METER_SETTINGS");
    xml.setAttribute ("mode", (int) mode);
    xml.setAttribute ("vuReferenceDb", vuReferenceDb);
    xml.setAttribute ("spectrumSplit", spectrumStyle == SpectrumStyle::split);      // as before it had a spectrogram
    xml.setAttribute ("spectrumStyle", (int) spectrumStyle);
    xml.setAttribute ("matchLevels", matchLevels);
    xml.setAttribute ("averageSeconds", getAverageSeconds());
    xml.setAttribute ("width", editorSize.x);
    xml.setAttribute ("height", editorSize.y);
    copyXmlToBinary (xml, destData);
}

void MeterNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("METER_SETTINGS"))
        {
            mode = (Mode) juce::jlimit (0, (int) Mode::stereo, xml->getIntAttribute ("mode"));
            vuReferenceDb = xml->getIntAttribute ("vuReferenceDb", vuReferenceDb);
            spectrumStyle = (SpectrumStyle) juce::jlimit (0, (int) SpectrumStyle::spectrogram,
                                                          xml->getIntAttribute ("spectrumStyle", xml->getBoolAttribute ("spectrumSplit") ? 1 : 0));
            matchLevels = xml->getBoolAttribute ("matchLevels", true);
            setAverageSeconds (xml->getIntAttribute ("averageSeconds", 10));
            editorSize = { xml->getIntAttribute ("width", editorSize.x), xml->getIntAttribute ("height", editorSize.y) };
        }
    }
}
