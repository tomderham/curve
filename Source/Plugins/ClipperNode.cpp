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

#include "ClipperNode.h"
#include "ScalingEditor.h"

//==============================================================================
/** Lights for about a second when the Clipper clips. */
class ClipLight final : public juce::Component
{
public:
    void setLit (bool shouldBeLit)
    {
        if (lit != shouldBeLit)
        {
            lit = shouldBeLit;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto led = juce::Rectangle<float> (0.0f, 0.5f * ((float) getHeight() - 12.0f), 12.0f, 12.0f);
        g.setColour (lit ? Curve::Colours::danger : Curve::Colours::danger.withAlpha (0.18f));
        g.fillEllipse (led);
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("CLIP", getLocalBounds().toFloat().withTrimmedLeft (16.0f), juce::Justification::centredLeft);
    }

private:
    bool lit = false;
};

//==============================================================================
class ClipperEditor final : public Curve::ScalingEditor,
                            private juce::Timer
{
public:
    explicit ClipperEditor (ClipperNode& owner)
        : ScalingEditor (owner, 300, 210, Bypass::withSwitch),
          clipperNode (owner)
    {
        titleLabel.setText ("Clipper", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        ceilingSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        ceilingSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        ceilingSlider.setDoubleClickReturnValue (true, -1.0);
        ceilingSlider.setTooltip ("Ceiling (double-click for -1 dBFS)");
        content.addAndMakeVisible (ceilingSlider);

        content.addAndMakeVisible (clipLight);

        infoLabel.setText ("Hard clips at the ceiling, with no latency.\nHas no effect at 0 dBFS.",
                           juce::dontSendNotification);
        infoLabel.setFont (juce::FontOptions (11.0f));
        infoLabel.setJustificationType (juce::Justification::centred);
        infoLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (infoLabel);

        openAtBaseSize();
        startTimerHz (30);
    }

    ~ClipperEditor() override
    {
        stopTimer();
        clipperNode.editorBeingDeleted (this);
    }

private:
    // The ceiling and its light on the left, the bypass switch on the right
    void layoutContent() override
    {
        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);
        ceilingSlider.setBounds (30, 34, 110, 100);
        clipLight.setBounds (63, 138, 50, 18);
        infoLabel.setBounds (10, 166, content.getWidth() - 20, 34);
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 175, 36, 100, 122 };
    }

    void timerCallback() override
    {
        if (clipperNode.consumeClipFlag())
            clipHoldTicks = 30; // hold for ~1 second
        else if (clipHoldTicks > 0)
            --clipHoldTicks;

        clipLight.setLit (clipHoldTicks > 0);
    }

    ClipperNode& clipperNode;
    juce::Label titleLabel;
    juce::Slider ceilingSlider;
    ClipLight clipLight;
    juce::Label infoLabel;
    int clipHoldTicks = 0;

    InternalSliderBinding ceilingBinding { clipperNode.getCeilingParameter(), ceilingSlider };
    InternalButtonBinding bypassBinding  { clipperNode.getBypassParam(), bypassSwitch };
};

//==============================================================================
ClipperNode::ClipperNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    InternalParameter::Options options;
    options.label = "dBFS";
    options.valueToText = [] (float v) { return juce::String (v, 1) + " dBFS"; };

    auto ceiling = std::make_unique<InternalParameter> ("ceiling", "Ceiling",
                                                        juce::NormalisableRange<float> (minCeilingDb, maxCeilingDb, 0.1f), -1.0f, options);
    ceilingParam = ceiling.get();
    addHostedParameter (std::move (ceiling));
    ceilingParam->addListener (this);

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));
}

ClipperNode::~ClipperNode()
{
    ceilingParam->removeListener (this);
}

void ClipperNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    clipped.store (false, std::memory_order_relaxed);
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (juce::jmax (1, getTotalNumInputChannels(), getTotalNumOutputChannels()), juce::jmax (1, samplesPerBlock));
}

void ClipperNode::releaseResources()
{
}

void ClipperNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    // Bypassed and faded out: the input passes through
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    auto* const* data = buffer.getArrayOfWritePointers();
    bool anyClipped = false;

    if (! bypassed && bypassMix <= 0.0f)
    {
        anyClipped = clip (data, numChannels, 0, numSamples);
    }
    else
    {
        // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here.
        // Not yet prepared, it passes the input through
        const float step = (float) (1.0 / (0.015 * currentSampleRate));
        const float target = bypassed ? 1.0f : 0.0f;
        const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());
        const int chunk = dryBuffer.getNumSamples();

        if (chunk <= 0)
            return;

        for (int start = 0; start < numSamples; start += chunk)
        {
            const int length = juce::jmin (chunk, numSamples - start);
            for (int ch = 0; ch < channels; ++ch)
                dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

            anyClipped = clip (data, numChannels, start, length) || anyClipped;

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

    if (anyClipped)
        clipped.store (true, std::memory_order_relaxed);
}

bool ClipperNode::clip (float* const* data, int numChannels, int startSample, int numSamples) const noexcept
{
    const float ceiling = ceilingLinear.load (std::memory_order_relaxed);
    bool anyClipped = false;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        if (data[ch] != nullptr)
        {
            auto* channelData = data[ch] + startSample;
            const auto range = juce::FloatVectorOperations::findMinAndMax (channelData, numSamples);

            if (range.getStart() < -ceiling || range.getEnd() > ceiling)
            {
                juce::FloatVectorOperations::clip (channelData, channelData, -ceiling, ceiling, numSamples);
                anyClipped = true;
            }
        }
    }

    return anyClipped;
}

void ClipperNode::parameterValueChanged (int, float)
{
    ceilingLinear.store (juce::Decibels::decibelsToGain (ceilingParam->get()), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* ClipperNode::createEditor()
{
    return new ClipperEditor (*this);
}

bool ClipperNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void ClipperNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Clipper";
    description.uniqueId = 0x434C4950; // "CLIP"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void ClipperNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("CLIPPER_SETTINGS");
    xml.setAttribute ("ceilingDb", (double) getCeilingDb());
    xml.setAttribute ("bypass", bypassParam->isOn());
    copyXmlToBinary (xml, destData);
}

void ClipperNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("CLIPPER_SETTINGS"))
        {
            ceilingParam->set ((float) xml->getDoubleAttribute ("ceilingDb", -1.0));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
