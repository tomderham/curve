/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#include "MasterNodes.h"

using MasterBus = Curve::Master::Bus;

juce::AudioChannelSet MasterBusNode::getBusChannelSet()
{
    const auto n = MasterBus::getNumChannels();
    return n == 2 ? juce::AudioChannelSet::stereo()
         : n == 1 ? juce::AudioChannelSet::mono()
                  : juce::AudioChannelSet::discreteChannels (n);
}

juce::AudioProcessor::BusesProperties MasterBusNode::makeBuses (End end)
{
    const auto set = MasterBusNode::getBusChannelSet();

    return end == End::master
             ? BusesProperties().withInput ("To Master", set, true)
             : BusesProperties().withOutput ("From Preset", set, true);
}

MasterBusNode::MasterBusNode (End e)
    : AudioPluginInstance (makeBuses (e)), end (e)
{
}

// Only the bus's width, so a preset saved with another keeps the setting's
bool MasterBusNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto set = getBusChannelSet();

    if (end == End::master)
        return layouts.outputBuses.isEmpty() && layouts.inputBuses.size() == 1 && layouts.getMainInputChannels() == set.size();

    return layouts.inputBuses.isEmpty() && layouts.outputBuses.size() == 1 && layouts.getMainOutputChannels() == set.size();
}

void MasterBusNode::applyBusWidth()
{
    auto layout = getBusesLayout();
    const auto set = getBusChannelSet();

    if (end == End::master)
        layout.inputBuses.getReference (0) = set;
    else
        layout.outputBuses.getReference (0) = set;

    setBusesLayout (layout);
}

void MasterBusNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    auto& bus = MasterBus::get();

    if (end == End::master)
        bus.write (buffer.getArrayOfReadPointers(), getTotalNumInputChannels(), buffer.getNumSamples());
    else
        bus.read (buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), buffer.getNumSamples());
}

juce::PluginDescription MasterBusNode::makeDescription (End end)
{
    juce::PluginDescription d;
    d.name = d.descriptiveName = end == End::master ? masterName : fromPresetName;
    d.pluginFormatName = "Internal";
    d.category = category;
    d.manufacturerName = "Curve";
    d.version = "1.0.0";
    d.fileOrIdentifier = end == End::master ? "Master" : "FromPreset";
    d.uniqueId = end == End::master ? masterUniqueId : fromPresetUniqueId;
    d.isInstrument = false;
    d.numInputChannels = end == End::master ? MasterBus::getNumChannels() : 0;
    d.numOutputChannels = end == End::master ? 0 : MasterBus::getNumChannels();
    d.hasSharedContainer = false;
    return d;
}

void MasterBusNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description = makeDescription (end);
}
