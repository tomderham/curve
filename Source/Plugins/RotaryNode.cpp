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

#include "RotaryNode.h"

namespace
{
    std::unique_ptr<InternalParameter> makePercent (const char* id, const char* name, float low, float high, float defaultPercent)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        juce::NormalisableRange<float> range (low, high, 0.1f);
        if (low > 0.0f)
            range.setSkewForCentre (100.0f);
        return std::make_unique<InternalParameter> (id, name, range, defaultPercent, options);
    }
}

//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> RotaryNode::makeFactoryPresets()
{
    return {
        { "Slow Organ",   { { "speed", false }, { "drive", 15.0 }, { "distance", 80.0 }, { "width", 80.0 } } },
        { "Fast Organ",   { { "speed", true }, { "drive", 15.0 }, { "distance", 80.0 }, { "width", 80.0 } } },
        { "Dirty Organ",  { { "speed", true }, { "drive", 65.0 }, { "balance", 10.0 }, { "distance", 60.0 } } },
        { "Guitar Drum",  { { "model", "Drum" }, { "speed", true }, { "drive", 25.0 }, { "distance", 60.0 }, { "width", 60.0 } } },
        { "Vocal Swirl",  { { "speed", false }, { "drive", 5.0 }, { "slow", 125.0 }, { "acceleration", 150.0 }, { "distance", 100.0 }, { "width", 80.0 } } },
    };
}

RotaryNode::RotaryNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    modelParam = add (InternalParameter::makeChoice ("model", "Model", { modelNames[0], modelNames[1] }, 0));
    speedParam = add (InternalParameter::makeBool ("speed", "Fast", false));
    brakeParam = add (InternalParameter::makeBool ("brake", "Brake", false));
    driveParam = add (makePercent ("drive", "Drive", 0.0f, 100.0f, 20.0f));
    slowParam = add (makePercent ("slow", "Slow Speed", 50.0f, 200.0f, 100.0f));
    fastParam = add (makePercent ("fast", "Fast Speed", 50.0f, 150.0f, 100.0f));
    accelerationParam = add (makePercent ("acceleration", "Acceleration", 25.0f, 400.0f, 100.0f));
    {
        InternalParameter::Options options;
        options.valueToText = [] (float v)
        {
            const int amount = juce::roundToInt (std::abs (v));
            return amount == 0 ? juce::String ("Even") : (v < 0.0f ? "Drum " : "Horn ") + juce::String (amount);
        };
        options.textToValue = [] (const juce::String& text)
        {
            const float amount = std::abs (text.retainCharacters ("0123456789.").getFloatValue());
            return text.containsIgnoreCase ("drum") || text.trimStart().startsWithChar ('-') ? -amount : amount;
        };
        balanceParam = add (std::make_unique<InternalParameter> ("balance", "Balance", juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "cm";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + " cm"; };
        juce::NormalisableRange<float> range (5.0f, 150.0f, 1.0f);
        range.setSkewForCentre (40.0f);
        distanceParam = add (std::make_unique<InternalParameter> ("distance", "Distance", range, 80.0f, options));
    }
    widthParam = add (makePercent ("width", "Width", 0.0f, 100.0f, 70.0f));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));
    speakerParam = add (InternalParameter::makeBool ("speaker", "Speaker", true));

    rotary.setControls (getControls());
    rotary.reset();
    showSpeeds();

    presets.attach (*this);
}

RotaryNode::~RotaryNode() = default;

InternalParameter* RotaryNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

RotaryDsp::Controls RotaryNode::getControls() const noexcept
{
    RotaryDsp::Controls c;
    c.active = ! bypassParam->isOn();
    c.model = modelParam->getIndex();
    c.speaker = speakerParam->isOn();
    c.fast = speedParam->isOn();
    c.brake = brakeParam->isOn();
    c.drive = driveParam->get() / 100.0;
    c.slowTrim = slowParam->get() / 100.0;
    c.fastTrim = fastParam->get() / 100.0;
    c.acceleration = accelerationParam->get() / 100.0;
    c.balance = balanceParam->get() / 100.0;
    c.distance = distanceParam->get() / 100.0;
    c.width = widthParam->get() / 100.0;
    return c;
}

void RotaryNode::showSpeeds() noexcept
{
    hornRpm.store ((float) rotary.hornRpm(), std::memory_order_relaxed);
    drumRpm.store ((float) rotary.drumRpm(), std::memory_order_relaxed);
}

void RotaryNode::prepareToPlay (double sampleRate, int)
{
    rotary.setControls (getControls());
    rotary.prepare (sampleRate > 0.0 ? sampleRate : 48000.0);
    showSpeeds();
    prepared = true;
}

void RotaryNode::reset()
{
    rotary.setControls (getControls());
    rotary.reset();
}

void RotaryNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended() || ! prepared)
        return;

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // One wire to a stereo input, or a mono input: both sides get it
    fillFromSingleInput (buffer, getTotalNumInputChannels());
    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    // Bypass fades inside it, and the rotors keep turning
    rotary.setControls (getControls());
    rotary.process (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);
    showSpeeds();
}

bool RotaryNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    return outSet == juce::AudioChannelSet::stereo()
           && (inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo());
}

void RotaryNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Rotary";
    description.uniqueId = 0x524F5459; // "ROTY"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void RotaryNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("ROTARY_SETTINGS");
    xml.setAttribute ("model", isDrumOnly() ? "drum" : "hornAndDrum");
    for (auto* p : { driveParam, slowParam, fastParam, accelerationParam, balanceParam, distanceParam, widthParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    for (auto* p : { speedParam, brakeParam, bypassParam, speakerParam })
        xml.setAttribute (p->getParameterID(), p->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void RotaryNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("ROTARY_SETTINGS"))
        return;

    modelParam->set (xml->getStringAttribute ("model") == "drum" ? 1.0f : 0.0f);
    for (auto* p : { driveParam, slowParam, fastParam, accelerationParam, balanceParam, distanceParam, widthParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
    for (auto* p : { speedParam, brakeParam, bypassParam })
        p->set (xml->getBoolAttribute (p->getParameterID(), false) ? 1.0f : 0.0f);
    speakerParam->set (xml->getBoolAttribute ("speaker", true) ? 1.0f : 0.0f);
}
