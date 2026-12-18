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

#include "ABSwitchNode.h"

//==============================================================================
ABSwitchNode::ABSwitchNode()
    : AudioPluginInstance (BusesProperties().withInput ("A", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                           .withInput ("B", juce::AudioChannelSet::stereo(), true))
{
    auto parameter = InternalParameter::makeChoice ("select", "A/B", { "A", "B" }, 0);
    selectParam = parameter.get();
    addHostedParameter (std::move (parameter));
}

void ABSwitchNode::select (bool b)
{
    if (isB() == b)
        return;

    selectParam->beginChangeGesture();
    selectParam->set (b ? 1.0f : 0.0f);
    selectParam->endChangeGesture();
}

void ABSwitchNode::prepareToPlay (double sampleRate, int)
{
    step = 1.0 / (crossfadeSeconds * (sampleRate > 0.0 ? sampleRate : 48000.0));
    position = isB() ? 1.0 : 0.0;
}

void ABSwitchNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int channels = getMainBusNumOutputChannels();
    const auto* bBus = getBus (true, 1);
    const int bChannels = bBus != nullptr && bBus->isEnabled() ? bBus->getNumberOfChannels() : 0;
    const int bFirst = getChannelIndexInProcessBlockBuffer (true, 1, 0);
    if (numSamples == 0 || channels == 0)
        return;

    const double target = isB() ? 1.0 : 0.0;

    // B's channel c, or silence if B isn't connected that wide
    const auto bChannel = [&] (int c) -> const float*
    {
        return c < bChannels && bFirst + c < buffer.getNumChannels() ? buffer.getReadPointer (bFirst + c) : nullptr;
    };

    if (std::abs (position - target) < 1.0e-12)   // settled
    {
        if (target == 0.0)
            return;   // A, already in place
        for (int c = 0; c < channels; ++c)
        {
            if (const auto* b = bChannel (c))
                buffer.copyFrom (c, 0, b, numSamples);
            else
                buffer.clear (c, 0, numSamples);
        }
        return;
    }

    // The crossfade: equal gain (the two are near alike), raised cosine
    const double start = position;
    for (int c = 0; c < channels; ++c)
    {
        auto* out = buffer.getWritePointer (c);
        const auto* b = bChannel (c);
        double p = start;
        for (int i = 0; i < numSamples; ++i)
        {
            p = target > p ? std::min (target, p + step) : std::max (target, p - step);
            const double gb = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * p);
            out[i] = (float) ((1.0 - gb) * out[i] + gb * (b != nullptr ? b[i] : 0.0f));
        }
        position = p;
    }
}

bool ABSwitchNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();
    if (inSet.isDisabled() || inSet != outSet || inSet.size() > 2)
        return false;

    // B: off, or as wide as A
    if (layouts.inputBuses.size() > 1)
    {
        const auto b = layouts.inputBuses[1];
        if (! b.isDisabled() && b.size() != inSet.size())
            return false;
    }
    return true;
}

void ABSwitchNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.manufacturerName = "Curve";
    description.version = "1.0.0";
    description.fileOrIdentifier = "ABSwitch";
    description.uniqueId = 0x41425357; // "ABSW"
    description.isInstrument = false;
    description.numInputChannels = getTotalNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
    description.hasSharedContainer = false;
}

void ABSwitchNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("AB_SWITCH");
    xml.setAttribute ("version", 1);
    xml.setAttribute ("select", isB() ? "B" : "A");
    copyXmlToBinary (xml, destData);
}

void ABSwitchNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("AB_SWITCH"))
    {
        selectParam->set (xml->getStringAttribute ("select") == "B" ? 1.0f : 0.0f);
    }
}
