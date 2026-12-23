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

#include "GainNode.h"
#include "ScalingEditor.h"

//==============================================================================
class GainEditor final : public Curve::ScalingEditor
{
public:
    explicit GainEditor (GainNode& owner)
        : ScalingEditor (owner, 300, 180, Bypass::inTitleRow),
          gainNode (owner)
    {
        gainSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        gainSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        gainSlider.setDoubleClickReturnValue (true, 0.0);
        gainSlider.setTooltip ("Volume trim");
        content.addAndMakeVisible (gainSlider);

        muteButton.setButtonText ("Mute");
        muteButton.setTooltip ("Mute the output");
        muteButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::red.darker (0.2f));
        content.addAndMakeVisible (muteButton);

        titleLabel.setText ("Gain", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        openAtBaseSize();
    }

    ~GainEditor() override
    {
        gainNode.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);
        gainSlider.setBounds (content.getWidth() / 2 - 55, 34, 110, 100);
        muteButton.setBounds (content.getWidth() / 2 - 40, 140, 80, 26);
    }

private:
    GainNode& gainNode;
    juce::Label titleLabel;
    juce::Slider gainSlider;
    juce::TextButton muteButton;

    // Keep the controls and parameters in sync both ways (e.g. under MIDI control)
    InternalSliderBinding gainBinding { gainNode.getGainParameter(), gainSlider };
    InternalButtonBinding muteBinding { gainNode.getMuteParameter(), muteButton };
    InternalButtonBinding bypassBinding { gainNode.getBypassParam(), bypassSwitch };
};

//==============================================================================
GainNode::GainNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    InternalParameter::Options gainOptions;
    gainOptions.label = "dB";
    gainOptions.valueToText = [] (float v) { return juce::String (v, 1) + " dB"; };

    // -96 dB to +24 dB, as in Logic's Gain plug-in, so a knob or MIDI control can't add 60 dB in
    // one sweep; chain Gain nodes for more. Skewed so 0 dB is at the middle of the knob and of a
    // MIDI control's travel, which gives the finest steps around unity gain.
    juce::NormalisableRange<float> gainRange (-96.0f, 24.0f, 0.1f);
    gainRange.setSkewForCentre (0.0f);

    auto gain = std::make_unique<InternalParameter> ("gain", "Gain", gainRange, 0.0f, gainOptions);
    gainParam = gain.get();
    addHostedParameter (std::move (gain));

    auto mute = InternalParameter::makeBool ("mute", "Mute", false);
    muteParam = mute.get();
    addHostedParameter (std::move (mute));

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    gainParam->addListener (this);
    muteParam->addListener (this);
    bypassParam->addListener (this);
    updateTargetGain();
}

GainNode::~GainNode()
{
    gainParam->removeListener (this);
    muteParam->removeListener (this);
    bypassParam->removeListener (this);
}

void GainNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    smoothedGain.reset (sampleRate > 0.0 ? sampleRate : 96000.0, 0.02); // 20ms smoothing
    updateTargetGain();
    smoothedGain.setCurrentAndTargetValue (targetGainLinear.load (std::memory_order_relaxed));
}

void GainNode::releaseResources()
{
}

void GainNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    float target = targetGainLinear.load (std::memory_order_acquire);
    if (std::abs (smoothedGain.getTargetValue() - target) > 0.0001f)
        smoothedGain.setTargetValue (target);

    if (smoothedGain.isSmoothing())
    {
        if (numChannels == 2 && buffer.getWritePointer (0) != nullptr && buffer.getWritePointer (1) != nullptr)
        {
            auto* out0 = buffer.getWritePointer (0);
            auto* out1 = buffer.getWritePointer (1);
            for (int s = 0; s < numSamples; ++s)
            {
                float g = smoothedGain.getNextValue();
                out0[s] *= g;
                out1[s] *= g;
            }
        }
        else
        {
            auto* const* channelPointers = buffer.getArrayOfWritePointers();
            for (int s = 0; s < numSamples; ++s)
            {
                float g = smoothedGain.getNextValue();
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    if (auto* channelData = channelPointers[ch])
                        channelData[s] *= g;
                }
            }
        }
    }
    else
    {
        float current = smoothedGain.getCurrentValue();
        if (current == 0.0f)
        {
            buffer.clear();
        }
        else if (current != 1.0f)
        {
            buffer.applyGain (current);
        }
    }
}

void GainNode::updateTargetGain()
{
    if (bypassParam->isOn())
    {
        targetGainLinear.store (1.0f, std::memory_order_release);
    }
    else if (muteParam->isOn())
    {
        targetGainLinear.store (0.0f, std::memory_order_release);
    }
    else
    {
        float db = gainParam->get();
        float lin = juce::Decibels::decibelsToGain (db);
        targetGainLinear.store (lin, std::memory_order_release);
    }
}

juce::AudioProcessorEditor* GainNode::createEditor()
{
    return new GainEditor (*this);
}

bool GainNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void GainNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Gain";
    description.uniqueId = 0x4741494E; // "GAIN"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void GainNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("GAIN_SETTINGS");
    xml.setAttribute ("gainDb", (double) gainParam->get());
    xml.setAttribute ("muted", muteParam->isOn());
    xml.setAttribute ("bypass", bypassParam->isOn());
    copyXmlToBinary (xml, destData);
}

void GainNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("GAIN_SETTINGS"))
        {
            gainParam->set ((float) xml->getDoubleAttribute ("gainDb", 0.0));
            muteParam->set (xml->getBoolAttribute ("muted", false) ? 1.0f : 0.0f);
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
