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

#include "CrossfeedNode.h"
#include "ScalingEditor.h"
#include "../AudioConstants.h"

//==============================================================================
class CrossfeedEditor final : public Curve::ScalingEditor
{
public:
    explicit CrossfeedEditor (CrossfeedNode& owner)
        : ScalingEditor (owner, 300, 170, Bypass::withSwitch),
          crossfeedNode (owner)
    {
        amountSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        amountSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        amountSlider.setDoubleClickReturnValue (true, 100.0);
        amountSlider.setTooltip ("How much of each channel is blended into the other (double-click for 100%)");
        content.addAndMakeVisible (amountSlider);

        titleLabel.setText ("Crossfeed Amount", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setCompactName ("Crossfeed");
        openAtBaseSize();
    }

    ~CrossfeedEditor() override
    {
        crossfeedNode.editorBeingDeleted (this);
    }

private:
    // The amount on the left, the bypass switch on the right
    void layoutContent() override
    {
        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);
        amountSlider.setBounds (30, 40, 110, 110);
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 175, 38, 100, 118 };
    }

    CrossfeedNode& crossfeedNode;
    juce::Label titleLabel;
    juce::Slider amountSlider;
    InternalSliderBinding amountBinding { crossfeedNode.getAmountParameter(), amountSlider };
    InternalButtonBinding bypassBinding { crossfeedNode.getBypassParam(), bypassSwitch };
};

//==============================================================================
CrossfeedNode::CrossfeedNode()
    : AudioPluginInstance (BusesProperties()
                            .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                            .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };

    auto amount = std::make_unique<InternalParameter> ("amount", "Amount", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, options);
    amountParam = amount.get();
    addHostedParameter (std::move (amount));

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));
}

juce::AudioProcessorEditor* CrossfeedNode::createEditor()
{
    return new CrossfeedEditor (*this);
}

// Version 2: Amount blends the whole crossfeed in, so 0% passes the sound through. Version 1 (no
// version attribute): Amount scaled only the opposite-ear path, so the same-ear path's bass shelf stayed
// at every setting. A preset saved before version 2 with Amount below 100% keeps that curve, so it sounds
// as it did; at 100% the two are the same, so one saved at 100% gets the new curve.
void CrossfeedNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("CROSSFEED_SETTINGS");
    xml.setAttribute ("amount", (double) amountParam->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    xml.setAttribute ("version", legacyAmount.load() ? 1 : 2);
    copyXmlToBinary (xml, destData);
}

void CrossfeedNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName ("CROSSFEED_SETTINGS"))
        {
            const auto amount = (float) xml->getDoubleAttribute ("amount", 100.0);
            amountParam->set (amount);
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
            legacyAmount = xml->getIntAttribute ("version", 1) < 2 && amount < 100.0f;
        }
}

CrossfeedNode::~CrossfeedNode()
{
}

//==============================================================================
bool CrossfeedNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return true;
}

void CrossfeedNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    if (sampleRate <= 0.0)
        sampleRate = Curve::AudioConstants::defaultSampleRate;

    crossfeed.setLegacyAmount (legacyAmount.load());
    crossfeed.prepare (sampleRate);
    crossfeed.setAmountImmediately (amountParam->get() / 100.0);

    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock), false, true, false);
    currentSampleRate = sampleRate;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
}

void CrossfeedNode::reset()
{
    crossfeed.reset();
}

void CrossfeedNode::releaseResources()
{
    dryBuffer.setSize (0, 0);
}

void CrossfeedNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = buffer.getNumChannels();

    if (numSamples == 0 || numChannels < 2)
        return;

    const int maxCapacity = dryBuffer.getNumSamples();
    if (maxCapacity <= 0)
        return;

    crossfeed.setLegacyAmount (legacyAmount.load());
    crossfeed.setAmount (amountParam->get() / 100.0);

    // Bypassed and faded out: the input passes through, and the crossfeed doesn't run
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: afresh, rather than with what it was playing when it was bypassed, and at
    // the Amount set meanwhile rather than gliding there from the one before
    if (! bypassed && bypassMix >= 1.0f)
    {
        crossfeed.reset();
        crossfeed.setAmountImmediately (amountParam->get() / 100.0);
    }

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    if (! bypassed && bypassMix <= 0.0f)
    {
        crossfeed.process (left, right, numSamples);
        return;
    }

    // Fading, in pieces no longer than the dry copy prepared
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;

    for (int start = 0; start < numSamples; start += maxCapacity)
    {
        const int length = juce::jmin (maxCapacity, numSamples - start);
        for (int ch = 0; ch < 2; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        crossfeed.process (left + start, right + start, length);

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

void CrossfeedNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = "Headphone Crossfeed";
    description.descriptiveName = "Headphone Crossfeed";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.manufacturerName = "Curve";
    description.version = "1.0.0";
    description.fileOrIdentifier = "Crossfeed";
    description.uniqueId = 0x58464544; // 'XFED'
    description.isInstrument = false;
    description.numInputChannels = 2;
    description.numOutputChannels = 2;
    description.hasSharedContainer = false;
}
