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
#include "FaceplateGraph.h"
#include "../AudioConstants.h"

//==============================================================================
/*  The Crossfeed's window: Classic or Natural, Amount, Natural's Angle; on and off in the title row. */
class CrossfeedEditor final : public Curve::ScalingEditor,
                              private juce::Timer
{
public:
    explicit CrossfeedEditor (CrossfeedNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          crossfeedNode (owner)
    {
        content.addAndMakeVisible (graph);

        titleLabel.setText ("Headphone Crossfeed", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        const std::array<const char*, 2> modelTips {
            "Crossfeed with a strong bass blend",
            "Like speakers in front of you, placed with Angle"
        };
        for (size_t i = 0; i < modelButtons.size(); ++i)
        {
            auto& b = modelButtons[i];
            b.setButtonText (i == 0 ? "Classic" : "Natural");
            b.setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setTooltip (modelTips[i]);
            content.addAndMakeVisible (b);
        }

        setUpKnob (amountSlider, amountLabel, "Amount", 100.0,
                   "How much of each channel is blended into the other");
        setUpKnob (angleSlider, angleLabel, "Angle", 30.0,
                   "How far to each side the speakers are");

        modelBinding.onParameterChanged = [this] { showModel(); };
        setCompactName ("Crossfeed");
        openAtBaseSize();
        showModel();
        showResponse();
        startTimerHz (15);
    }

    ~CrossfeedEditor() override
    {
        stopTimer();
        crossfeedNode.editorBeingDeleted (this);
    }

private:
    static constexpr int slotWidth = 146, wellHeight = 78,
                         knobsTop = 158, panelBottom = 258;
    static constexpr int baseWidth = 20 + 2 * slotWidth, baseHeight = panelBottom + 6;

    // The model, what each ear gets of one side's sound, then the knobs
    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        titleLabel.setBounds (L::title (content.getWidth()));
        graph.setAreas (L::panel (baseWidth, panelBottom), L::well (baseWidth, L::wellTop, wellHeight));
        graph.setBounds (content.getLocalBounds());
        L::placeTabs ({ &modelButtons[0], &modelButtons[1] }, baseWidth, 90);

        // Amount alone is centred over both slots
        L::placeKnobInSlot (amountSlider, amountLabel, angleSlider.isVisible() ? 0.0f : 0.5f, slotWidth, knobsTop);
        L::placeKnobInSlot (angleSlider, angleLabel, 1.0f, slotWidth, knobsTop);
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return getTitleRowBypassArea();
    }

    std::vector<float> pictureKey() const
    {
        return { crossfeedNode.getAmountParameter().get(), crossfeedNode.getAngleParameter().get(),
                 (float) crossfeedNode.getModelParameter().getIndex() };
    }

    void showResponse()
    {
        shownKey = pictureKey();
        auto response = crossfeedNode.previewResponse (Curve::Faceplate::GraphPanel::spectrumLowHz, Curve::Faceplate::GraphPanel::spectrumHighHz, 96);
        graph.setSpectrum ({ { std::move (response.sameEar), "same ear", true }, { std::move (response.oppositeEar), "opposite ear" } },
                           Curve::Colours::accent, {}, -42.0f, 6.0f);
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            showResponse();
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    /** Angle is Natural's. */
    void showModel()
    {
        const bool natural = crossfeedNode.getModelParameter().getIndex() == 1;
        angleSlider.setVisible (natural);
        angleLabel.setVisible (natural);
        layoutContent();
    }

    CrossfeedNode& crossfeedNode;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    juce::Label titleLabel, amountLabel, angleLabel;
    std::array<juce::TextButton, 2> modelButtons;
    juce::Slider amountSlider, angleSlider;

    InternalChoiceButtonsBinding modelBinding { crossfeedNode.getModelParameter(), { &modelButtons[0], &modelButtons[1] }, 1 };
    InternalSliderBinding amountBinding { crossfeedNode.getAmountParameter(), amountSlider };
    InternalSliderBinding angleBinding  { crossfeedNode.getAngleParameter(), angleSlider };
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

    auto model = InternalParameter::makeChoice ("model", "Model", { "Classic", "Natural" }, 0);
    modelParam = model.get();
    addHostedParameter (std::move (model));

    InternalParameter::Options angleOptions;
    angleOptions.label = juce::String::fromUTF8 ("\xc2\xb0");
    angleOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0"); };
    auto angle = std::make_unique<InternalParameter> ("angle", "Angle",
                                                      juce::NormalisableRange<float> ((float) CrossfeedDsp::minAngleDegrees,
                                                                                      (float) CrossfeedDsp::maxAngleDegrees, 1.0f),
                                                      30.0f, angleOptions);
    angleParam = angle.get();
    addHostedParameter (std::move (angle));
}

juce::AudioProcessorEditor* CrossfeedNode::createEditor()
{
    return new CrossfeedEditor (*this);
}

// Version 2: Amount blends the whole crossfeed in, so 0% passes the sound through. Version 1 (no
// version attribute): Amount scaled only the opposite-ear path, so the same-ear path's bass shelf stayed
// at every setting. A preset saved before version 2 with Amount below 100% keeps that curve, so it sounds
// as it did; at 100% the two are the same, so one saved at 100% gets the new curve. A state without a
// model (all from before Natural) is Classic.
void CrossfeedNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("CROSSFEED_SETTINGS");
    xml.setAttribute ("amount", (double) amountParam->get());
    xml.setAttribute ("model", modelParam->getIndex() == 1 ? "natural" : "classic");
    xml.setAttribute ("angle", (double) angleParam->get());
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
            modelParam->set (xml->getStringAttribute ("model", "classic") == "natural" ? 1.0f : 0.0f);
            angleParam->set ((float) xml->getDoubleAttribute ("angle", 30.0));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
            legacyAmount = xml->getIntAttribute ("version", 1) < 2 && amount < 100.0f;
        }
}

CrossfeedNode::~CrossfeedNode()
{
}

CrossfeedDsp::Settings CrossfeedNode::currentSettings() const noexcept
{
    return { modelParam->getIndex() == 1 ? CrossfeedDsp::Model::natural : CrossfeedDsp::Model::classic,
             (double) angleParam->get() };
}

CrossfeedDsp::Response CrossfeedNode::previewResponse (double lowHz, double highHz, int points) const
{
    return CrossfeedDsp::previewResponse (currentSettings(), amountParam->get() / 100.0, legacyAmount.load(), lowHz, highHz, points);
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
    crossfeed.setSettingsImmediately (currentSettings());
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
    crossfeed.setSettings (currentSettings());

    // Bypassed and faded out: the input passes through, and the crossfeed doesn't run
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: afresh, rather than with what it was playing when it was bypassed, and at
    // the Amount and model set meanwhile rather than gliding there from the ones before
    if (! bypassed && bypassMix >= 1.0f)
    {
        crossfeed.setSettingsImmediately (currentSettings());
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
