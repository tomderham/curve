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

#include "GraphicEqNode.h"

namespace
{
    const char* const voicingIds[] { "guitar", "bass" };
    const char* const voicingNames[] { "Guitar", "Bass" };

    juce::String dbText (float v)
    {
        // -0.0 shows as 0.0
        const float shown = std::abs (v) < 0.05f ? 0.0f : v;
        return (shown > 0.0f ? "+" : "") + juce::String (shown, 1) + " dB";
    }

    std::unique_ptr<InternalParameter> makeDb (const juce::String& id, const juce::String& name, double range)
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = dbText;
        options.textToValue = [range] (const juce::String& text)
        {
            return juce::jlimit ((float) -range, (float) range, text.trim().getFloatValue());
        };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> ((float) -range, (float) range, 0.1f), 0.0f, options);
    }

    /** A band's id, such as "guitar1k6", "bass10k" or "bass50": the panel's label, with "k" for
        the point. */
    juce::String bandId (int voicing, int band)
    {
        const juce::String label (GraphicEqDsp::bandNames ((GraphicEqDsp::Voicing) voicing)[(size_t) band].label);
        const auto id = label.contains (".") ? label.upToFirstOccurrenceOf (".", false, false) + "k"
                                                   + label.fromFirstOccurrenceOf (".", false, false).dropLastCharacters (1)
                                             : label;
        return juce::String (voicingIds[voicing]) + id;
    }
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> GraphicEqNode::makeFactoryPresets()
{
    return {
        { "Solo Boost",    { { "model", "Guitar" }, { "guitar800", 4.0 }, { "guitar1k6", 4.0 }, { "guitarLevel", 4.0 } } },
        { "Tight Low End", { { "model", "Guitar" }, { "guitar100", -6.0 }, { "guitar200", -3.0 }, { "guitarLevel", 3.0 } } },
        { "Tame Fizz",     { { "model", "Guitar" }, { "guitar3k2", -4.0 }, { "guitar6k4", -6.0 } } },
        { "Mid Scoop",     { { "model", "Guitar" }, { "guitar100", 2.0 }, { "guitar400", -4.0 }, { "guitar800", -6.0 }, { "guitar1k6", -3.0 },
                             { "guitar6k4", 2.0 }, { "guitarLevel", 3.0 } } },
        { "Bass Growl",    { { "model", "Bass" }, { "bass125", 2.0 }, { "bass500", 4.0 }, { "bass1k", 5.0 }, { "bassLevel", -3.0 } } },
        { "Bass Slap",     { { "model", "Bass" }, { "bass62", 3.0 }, { "bass250", -4.0 }, { "bass500", -5.0 }, { "bass2k", 3.0 }, { "bass4k", 5.0 } } },
        { "Warm Bass",     { { "model", "Bass" }, { "bass125", 3.0 }, { "bass2k", -3.0 }, { "bass4k", -6.0 }, { "bassLevel", -2.0 } } },
    };
}

GraphicEqNode::GraphicEqNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    modelParam = add (InternalParameter::makeChoice ("model", "Model", { "Guitar", "Bass" }, 0));

    for (int v = 0; v < 2; ++v)
    {
        const auto& names = GraphicEqDsp::bandNames ((Voicing) v);
        for (int k = 0; k < GraphicEqDsp::numBands; ++k)
        {
            const juce::String label (names[(size_t) k].label);
            const auto hzText = label.endsWithChar ('k') ? label.dropLastCharacters (1) + " kHz" : label + " Hz";
            bandParams[(size_t) v][(size_t) k] = add (makeDb (bandId (v, k), juce::String (voicingNames[v]) + " " + hzText,
                                                              GraphicEqDsp::sliderRangeDb));
        }
        levelParams[(size_t) v] = add (makeDb (juce::String (voicingIds[v]) + "Level", juce::String (voicingNames[v]) + " Level",
                                               GraphicEqDsp::levelRangeDb));
    }

    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    presets.attach (*this);
}

GraphicEqNode::~GraphicEqNode() = default;

InternalParameter* GraphicEqNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

GraphicEqDsp::Controls GraphicEqNode::getControls (Voicing voicing) const noexcept
{
    GraphicEqDsp::Controls c;
    c.voicing = voicing;
    const auto v = (size_t) (voicing == Voicing::bass ? 1 : 0);
    for (size_t k = 0; k < (size_t) GraphicEqDsp::numBands; ++k)
        c.sliderDb[k] = bandParams[v][k]->get();
    c.levelDb = levelParams[v]->get();
    return c;
}

void GraphicEqNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    preparedRate.store (rate);
    const int channels = juce::jmax (1, getTotalNumInputChannels());

    equalizer.setControls (getControls (getVoicing()));
    equalizer.prepare (rate, channels);
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    partPointers.assign ((size_t) channels, nullptr);
}

void GraphicEqNode::releaseResources()
{
}

void GraphicEqNode::reset()
{
    equalizer.setControls (getControls (getVoicing()));
    equalizer.reset();
}

void GraphicEqNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || numChannels == 0)
        return;

    // Not yet prepared: the input passes through
    const int chunk = dryBuffer.getNumSamples();
    if (dryBuffer.getNumChannels() == 0 || (int) partPointers.size() < numChannels)
        return;

    equalizer.setControls (getControls (getVoicing()));

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: from silence, at the sliders as set, as when the pedal is switched on
    if (! bypassed && bypassMix >= 1.0f)
        equalizer.reset();

    auto* const* data = buffer.getArrayOfWritePointers();
    if (! bypassed && bypassMix <= 0.0f)
    {
        equalizer.process (data, numChannels, numSamples);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * preparedRate.load()));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        for (int ch = 0; ch < numChannels; ++ch)
            partPointers[(size_t) ch] = data[ch] + start;
        equalizer.process (partPointers.data(), numChannels, length);

        float mix = bypassMix;
        for (int n = 0; n < length; ++n)
        {
            mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* out = data[ch] + start;
                out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
            }
        }
        bypassMix = mix;
    }
}

bool GraphicEqNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void GraphicEqNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Graphic EQ";
    description.uniqueId = 0x47455120; // "GEQ "
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void GraphicEqNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("GRAPHIC_EQ_SETTINGS");
    xml.setAttribute ("model", voicingIds[getVoicing() == Voicing::bass ? 1 : 0]);
    for (const auto& voicing : bandParams)
        for (auto* p : voicing)
            xml.setAttribute (p->getParameterID(), (double) p->get());
    for (auto* p : levelParams)
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void GraphicEqNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("GRAPHIC_EQ_SETTINGS"))
        return;

    modelParam->set (xml->getStringAttribute ("model") == "bass" ? 1.0f : 0.0f);
    for (const auto& voicing : bandParams)
        for (auto* p : voicing)
            p->set ((float) xml->getDoubleAttribute (p->getParameterID(), 0.0));
    for (auto* p : levelParams)
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), 0.0));
    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
}
