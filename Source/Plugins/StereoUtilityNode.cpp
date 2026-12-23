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

#include "StereoUtilityNode.h"
#include "ScalingEditor.h"

//==============================================================================
class StereoUtilityEditor final : public Curve::ScalingEditor
{
public:
    explicit StereoUtilityEditor (StereoUtilityNode& owner)
        : ScalingEditor (owner, 300, 210, Bypass::inTitleRow),
          stereoNode (owner)
    {
        titleLabel.setText ("Stereo Utility", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        modeBox.addItemList (StereoUtilityNode::getModeNames(), 1);
        modeBox.setTooltip ("How the channels are routed");
        content.addAndMakeVisible (modeBox);

        widthSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        widthSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 110, 20);   // fits "200% width"
        widthSlider.setDoubleClickReturnValue (true, 100.0);
        widthSlider.setTooltip ("0% is mono, 100% unchanged, 200% twice as wide");
        content.addAndMakeVisible (widthSlider);

        modeBinding = std::make_unique<InternalComboBoxBinding> (stereoNode.getModeParameter(), modeBox);
        modeBinding->onParameterChanged = [this] { updateWidthEnablement(); };
        widthBinding = std::make_unique<InternalSliderBinding> (stereoNode.getWidthParameter(), widthSlider);

        updateWidthEnablement();

        openAtBaseSize();
    }

    ~StereoUtilityEditor() override
    {
        stereoNode.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);
        modeBox.setBounds (content.getWidth() / 2 - 60, 38, 120, 24);
        widthSlider.setBounds (content.getWidth() / 2 - 55, 74, 110, 120);
    }

private:
    void updateWidthEnablement()
    {
        widthSlider.setVisible (StereoUtilityNode::modeUsesWidth (stereoNode.getMode()));
    }

    StereoUtilityNode& stereoNode;
    juce::Label titleLabel;
    juce::ComboBox modeBox;
    juce::Slider widthSlider;

    // After the controls they bind, which need their items and styles set first
    std::unique_ptr<InternalComboBoxBinding> modeBinding;
    std::unique_ptr<InternalSliderBinding> widthBinding;
    InternalButtonBinding bypassBinding { stereoNode.getBypassParam(), bypassSwitch };
};

//==============================================================================
StereoUtilityNode::StereoUtilityNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto modeParameter = InternalParameter::makeChoice ("mode", "Mode", getModeNames(), (int) Mode::stereo);
    modeParam = modeParameter.get();
    addHostedParameter (std::move (modeParameter));

    InternalParameter::Options widthOptions;
    widthOptions.label = "%";
    widthOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "% width"; };

    auto widthParameter = std::make_unique<InternalParameter> ("width", "Width", juce::NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, widthOptions);
    widthParam = widthParameter.get();
    addHostedParameter (std::move (widthParameter));

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));
}

juce::StringArray StereoUtilityNode::getModeNames()
{
    // In Mode order
    return { "Stereo", "Swap L/R", "Mono (L+R)", "Left Only", "Right Only" };
}

StereoUtilityNode::~StereoUtilityNode() = default;

StereoUtilityNode::Matrix StereoUtilityNode::computeTargetMatrix() const
{
    if (bypassParam->isOn())
        return { 1.0f, 0.0f, 0.0f, 1.0f };

    // Width scales the side signal: L' = M + wS, R' = M - wS
    const float w = getWidth();
    const float same = (1.0f + w) * 0.5f;
    const float cross = (1.0f - w) * 0.5f;

    switch (getMode())
    {
        case Mode::swap:      return { cross, same, same, cross };
        case Mode::mono:      return { 0.5f, 0.5f, 0.5f, 0.5f };
        case Mode::leftOnly:  return { 1.0f, 0.0f, 1.0f, 0.0f };
        case Mode::rightOnly: return { 0.0f, 1.0f, 0.0f, 1.0f };
        case Mode::stereo:    break;
    }

    return { same, cross, cross, same };
}

void StereoUtilityNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);

    const auto target = computeTargetMatrix();

    for (size_t i = 0; i < smoothedMatrix.size(); ++i)
    {
        smoothedMatrix[i].reset (sampleRate > 0.0 ? sampleRate : 96000.0, 0.02); // 20ms smoothing
        smoothedMatrix[i].setCurrentAndTargetValue (target[i]);
    }
}

void StereoUtilityNode::releaseResources()
{
}

void StereoUtilityNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    if (left == nullptr || right == nullptr)
        return;

    const auto target = computeTargetMatrix();
    bool smoothing = false;

    for (size_t i = 0; i < smoothedMatrix.size(); ++i)
    {
        if (! juce::exactlyEqual (smoothedMatrix[i].getTargetValue(), target[i]))
            smoothedMatrix[i].setTargetValue (target[i]);

        smoothing = smoothing || smoothedMatrix[i].isSmoothing();
    }

    if (smoothing)
    {
        for (int s = 0; s < numSamples; ++s)
        {
            const float l = left[s];
            const float r = right[s];
            left[s]  = smoothedMatrix[0].getNextValue() * l + smoothedMatrix[1].getNextValue() * r;
            right[s] = smoothedMatrix[2].getNextValue() * l + smoothedMatrix[3].getNextValue() * r;
        }

        return;
    }

    if (target == Matrix { 1.0f, 0.0f, 0.0f, 1.0f })
        return;

    for (int s = 0; s < numSamples; ++s)
    {
        const float l = left[s];
        const float r = right[s];
        left[s]  = target[0] * l + target[1] * r;
        right[s] = target[2] * l + target[3] * r;
    }
}

juce::AudioProcessorEditor* StereoUtilityNode::createEditor()
{
    return new StereoUtilityEditor (*this);
}

bool StereoUtilityNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void StereoUtilityNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "StereoUtility";
    description.uniqueId = 0x53545554; // "STUT"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void StereoUtilityNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("STEREO_UTILITY_SETTINGS");
    xml.setAttribute ("mode", (int) getMode());
    xml.setAttribute ("width", (double) getWidth());
    xml.setAttribute ("bypass", bypassParam->isOn());
    copyXmlToBinary (xml, destData);
}

void StereoUtilityNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("STEREO_UTILITY_SETTINGS"))
        {
            modeParam->set ((float) juce::jlimit (0, 4, xml->getIntAttribute ("mode", (int) Mode::stereo)));
            widthParam->set ((float) xml->getDoubleAttribute ("width", 1.0) * 100.0f);
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
