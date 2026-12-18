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
#include "NodeBuses.h"

//==============================================================================
ABSwitchNode::ABSwitchNode()
    : AudioPluginInstance (BusesProperties().withInput ("A", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                           .withInput ("B", juce::AudioChannelSet::stereo(), true))
{
    auto parameter = InternalParameter::makeChoice ("select", "Input", { "A", "B", "C", "D" }, 0);
    selectParam = parameter.get();
    addHostedParameter (std::move (parameter));
    selectParam->addListener (this);
}

ABSwitchNode::~ABSwitchNode()
{
    selectParam->removeListener (this);
}

void ABSwitchNode::select (int input)
{
    input = std::clamp (input, 0, getNumInputs() - 1);
    if (selectParam->getIndex() == input)
        return;

    selectParam->beginChangeGesture();
    selectParam->set ((float) input);
    selectParam->endChangeGesture();
}

void ABSwitchNode::parameterValueChanged (int, float)
{
    // From any thread: a click, a key, a MIDI control or a preset
    const int now = selectParam->getIndex();
    if (const int was = current.exchange (now); was != now)
        previous.store (was);
}

void ABSwitchNode::setNumInputs (int count)
{
    count = std::clamp (count, minInputs, maxInputs);
    if (count == getNumInputs())
        return;

    Curve::NodeBuses::change (*this, [this, count]
    {
        while (getNumInputs() < count && addBus (true)) {}
        while (getNumInputs() > count && removeBus (true)) {}
    });

    if (selectParam->getIndex() >= getNumInputs())
        select (getNumInputs() - 1);
}

bool ABSwitchNode::canApplyBusCountChange (bool isInput, bool isAddingBuses, BusProperties& outNewBusProperties)
{
    if (! isInput)
        return false;

    const int count = getBusCount (true);
    if (! isAddingBuses)
        return count > minInputs;
    if (count >= maxInputs)
        return false;

    outNewBusProperties.busName = inputName (count);
    outNewBusProperties.defaultLayout = getChannelLayoutOfBus (true, 0);   // as wide as A
    outNewBusProperties.isActivatedByDefault = true;
    return true;
}

void ABSwitchNode::prepareToPlay (double sampleRate, int)
{
    step = 1.0 / (crossfadeSeconds * (sampleRate > 0.0 ? sampleRate : 48000.0));
    target = getSelected();
    from.fill (0.0);
    from[(size_t) target] = 1.0;
    position = 1.0;
}

void ABSwitchNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int channels = getMainBusNumOutputChannels();
    const int inputs = std::min (getNumInputs(), maxInputs);
    if (numSamples == 0 || channels == 0)
        return;

    // Each input's channels, or none where it's off or not that wide; A's are the output's
    std::array<std::array<const float*, 2>, maxInputs> in {};
    for (int k = 1; k < inputs; ++k)
    {
        const auto* bus = getBus (true, k);
        const int width = bus != nullptr && bus->isEnabled() ? bus->getNumberOfChannels() : 0;
        const int first = getChannelIndexInProcessBlockBuffer (true, k, 0);
        for (int c = 0; c < std::min (channels, 2); ++c)
            in[(size_t) k][(size_t) c] = c < width && first + c < buffer.getNumChannels() ? buffer.getReadPointer (first + c) : nullptr;
    }

    const auto shape = [] (double p) { return 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * p); };

    // A new choice: the fade starts from the mix as it stands, so a change of mind halfway is as
    // smooth as any switch
    if (const int chosen = getSelected(); chosen != target)
    {
        const double s = shape (position);
        for (int k = 0; k < maxInputs; ++k)
            from[(size_t) k] = (1.0 - s) * from[(size_t) k] + (k == target ? s : 0.0);
        target = chosen;
        position = 0.0;
    }

    if (position >= 1.0)   // settled
    {
        if (target == 0)
            return;   // A, already in place
        for (int c = 0; c < channels; ++c)
        {
            if (const auto* x = c < 2 ? in[(size_t) target][(size_t) c] : nullptr)
                buffer.copyFrom (c, 0, x, numSamples);
            else
                buffer.clear (c, 0, numSamples);
        }
        return;
    }

    // The crossfade: equal gain (the inputs are near alike), raised cosine
    const double start = position;
    for (int c = 0; c < std::min (channels, 2); ++c)
    {
        auto* out = buffer.getWritePointer (c);
        const auto* to = target == 0 ? nullptr : in[(size_t) target][(size_t) c];
        double p = start;
        for (int i = 0; i < numSamples; ++i)
        {
            p = std::min (1.0, p + step);
            const double s = shape (p);
            double mix = from[0] * out[i];
            for (int k = 1; k < inputs; ++k)
                if (const auto* x = in[(size_t) k][(size_t) c]; x != nullptr && from[(size_t) k] != 0.0)
                    mix += from[(size_t) k] * x[i];
            const double next = target == 0 ? out[i] : (to != nullptr ? to[i] : 0.0);
            out[i] = (float) ((1.0 - s) * mix + s * next);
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

    // The other inputs: off, or as wide as A
    for (int k = 1; k < layouts.inputBuses.size(); ++k)
    {
        const auto set = layouts.inputBuses[k];
        if (! set.isDisabled() && set.size() != inSet.size())
            return false;
    }
    return layouts.inputBuses.size() >= minInputs && layouts.inputBuses.size() <= maxInputs;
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

// The inputs are the node's buses, which the preset keeps with every node's
void ABSwitchNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("AB_SWITCH");
    xml.setAttribute ("version", 2);
    xml.setAttribute ("select", inputName (selectParam->getIndex()));
    copyXmlToBinary (xml, destData);
}

void ABSwitchNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("AB_SWITCH"))
    {
        const auto name = xml->getStringAttribute ("select", "A");
        const int input = name.isNotEmpty() ? (int) name[0] - 'A' : 0;
        selectParam->set ((float) std::clamp (input, 0, maxInputs - 1));
    }
}
