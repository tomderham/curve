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

#include "DeEsserNode.h"

//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> DeEsserNode::makeFactoryPresets()
{
    return {
        { "Gentle",            { { "sensitivity", 45.0 }, { "reduction", 5.0 } } },
        { "Firm",              { { "sensitivity", 60.0 }, { "reduction", 12.0 } } },
        { "Lower Voice",       { { "frequency", 4500.0 } } },
        { "Bright Microphone", { { "frequency", 7000.0 }, { "sensitivity", 60.0 }, { "reduction", 10.0 } } },
        { "Speech",            { { "mode", "Wide" }, { "sensitivity", 45.0 }, { "reduction", 6.0 } } },
    };
}

DeEsserNode::DeEsserNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    modeParam = add (InternalParameter::makeChoice ("mode", "Mode", { "Split", "Wide" }, 0));
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v) { return juce::String (v / 1000.0f, 2) + " kHz"; };
        options.textToValue = [] (const juce::String& text)
        {
            // Under 100 it's in kHz, with or without the k
            const float v = text.trim().getFloatValue();
            return v < 100.0f ? v * 1000.0f : v;
        };
        juce::NormalisableRange<float> range ((float) DeEsserDsp::minFrequencyHz, (float) DeEsserDsp::maxFrequencyHz, 10.0f);
        range.setSkewForCentre ((float) std::sqrt (DeEsserDsp::minFrequencyHz * DeEsserDsp::maxFrequencyHz));
        frequencyParam = add (std::make_unique<InternalParameter> ("frequency", "Frequency", range, 5500.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        sensitivityParam = add (std::make_unique<InternalParameter> ("sensitivity", "Sensitivity", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return juce::String (v, 1) + " dB"; };
        reductionParam = add (std::make_unique<InternalParameter> ("reduction", "Reduction",
            juce::NormalisableRange<float> (0.0f, (float) DeEsserDsp::maxReductionDb, 0.1f), 8.0f, options));
    }
    listenParam = add (InternalParameter::makeBool ("listen", "Listen", false));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    presets.attach (*this);
}

DeEsserNode::~DeEsserNode() = default;

InternalParameter* DeEsserNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

DeEsserDsp::Controls DeEsserNode::getControls() const noexcept
{
    DeEsserDsp::Controls c;
    c.active = ! bypassParam->isOn();
    c.mode = modeParam->getIndex();
    c.frequencyHz = frequencyParam->get();
    c.sensitivity = sensitivityParam->get() / 100.0;
    c.reductionDb = reductionParam->get();
    c.listen = listenParam->isOn();
    return c;
}

void DeEsserNode::prepareToPlay (double sampleRate, int)
{
    deEsser.setControls (getControls());
    deEsser.prepare (sampleRate > 0.0 ? sampleRate : 48000.0, juce::jmax (1, getTotalNumInputChannels()));
    gainReduction.store (noReduction, std::memory_order_relaxed);
    prepared = true;
}

void DeEsserNode::reset()
{
    deEsser.setControls (getControls());
    deEsser.reset();
}

void DeEsserNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended() || ! prepared)
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || numChannels == 0)
        return;

    // Bypassed, it stops turning anything down, and the sound passes unchanged
    deEsser.setControls (getControls());
    deEsser.process (buffer.getArrayOfWritePointers(), numChannels, numSamples);

    // Keeps the most until the editor reads it
    const auto db = (float) deEsser.gainReductionDb();
    auto previous = gainReduction.load (std::memory_order_relaxed);
    while (db > previous && ! gainReduction.compare_exchange_weak (previous, db, std::memory_order_relaxed))
    {
    }
}

bool DeEsserNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    return ! inSet.isDisabled() && inSet == outSet && inSet.size() > 0;
}

void DeEsserNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "De-Esser";
    description.uniqueId = 0x44455353; // "DESS"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void DeEsserNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("DE_ESSER_SETTINGS");
    xml.setAttribute ("mode", modeParam->getIndex() == DeEsserDsp::wide ? "wide" : "split");
    for (auto* p : { frequencyParam, sensitivityParam, reductionParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    for (auto* p : { listenParam, bypassParam })
        xml.setAttribute (p->getParameterID(), p->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void DeEsserNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("DE_ESSER_SETTINGS"))
        return;

    modeParam->set (xml->getStringAttribute ("mode") == "wide" ? 1.0f : 0.0f);
    for (auto* p : { frequencyParam, sensitivityParam, reductionParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
    for (auto* p : { listenParam, bypassParam })
        p->set (xml->getBoolAttribute (p->getParameterID(), false) ? 1.0f : 0.0f);
}
